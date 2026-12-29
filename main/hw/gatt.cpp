#include "gatt.h"

#include <algorithm>
#include <atomic>
#include <cstring>

#include "ble.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "os/os_mbuf.h"

namespace {

constexpr char kTag[] = "gatt";
constexpr uint32_t kCloseMs = 3000;  // Abbau ohne Rückmeldung: aufgeben

enum class State : int { Idle, Connecting, Open, Closing };

// Jede Verbindung hat eine Nummer; Rückrufe älterer werden verworfen.
std::atomic<uint32_t> s_generation{0};
std::atomic<State> s_state{State::Idle};
std::atomic<uint16_t> s_conn{BLE_HS_CONN_HANDLE_NONE};
uint32_t s_closing_ms = 0;
QueueHandle_t s_queue = nullptr;

// Nur der Host-Task schreibt diese, bevor er "Connected" meldet.
conn::Device s_device = conn::Device::SuperSense;
uint16_t s_start = 0, s_end = 0;
uint16_t s_read_handle = 0;    // Werte: Füllstand bzw. JBD-Meldungen
uint16_t s_write_handle = 0;   // Befehlskanal
uint16_t s_value_end = 0;      // letztes Handle des Merkmals mit den Werten
uint16_t s_cccd = 0;
uint8_t s_write_properties = 0;

uint32_t now_ms() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }
void *arg_of(uint32_t generation) { return reinterpret_cast<void *>(static_cast<uintptr_t>(generation)); }
bool current(void *arg) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(arg)) == s_generation; }

void push(conn::Event::Type type, const os_mbuf *data = nullptr, bool from_read = false)
{
    conn::Event event = {};
    event.type = type;
    event.from_read = from_read;
    if (data != nullptr) {
        const uint16_t length = std::min<uint16_t>(OS_MBUF_PKTLEN(data), conn::kEventBytes);
        if (os_mbuf_copydata(data, 0, length, event.data) == 0) event.length = length;
    }
    if (xQueueSend(s_queue, &event, 0) != pdTRUE) ESP_LOGW(kTag, "Ereignis verworfen");
}

int fail(const char *what, int status)
{
    ESP_LOGW(kTag, "%s: %d", what, status);
    push(conn::Event::Failed);
    return BLE_HS_EDONE;  // beendet eine laufende Suche nach Merkmalen
}

int on_subscribed(uint16_t, const ble_gatt_error *error, ble_gatt_attr *, void *arg)
{
    if (!current(arg)) return 0;
    if (error->status != 0) return fail("Abonnieren", error->status);
    push(conn::Event::Connected);
    return 0;
}

int on_descriptor(uint16_t conn, const ble_gatt_error *error, uint16_t, const ble_gatt_dsc *dsc, void *arg)
{
    if (!current(arg)) return BLE_HS_EDONE;
    if (error->status == 0) {
        if (ble_uuid_u16(&dsc->uuid.u) == BLE_GATT_DSC_CLT_CFG_UUID16 && s_cccd == 0) s_cccd = dsc->handle;
        return 0;
    }
    if (error->status != BLE_HS_EDONE || s_cccd == 0) return fail("Merkmal ohne Meldungen", error->status);
    static const uint8_t kNotify[] = {1, 0};
    const int result = ble_gattc_write_flat(conn, s_cccd, kNotify, sizeof(kNotify), on_subscribed, arg);
    if (result != 0) return fail("Abonnieren", result);
    return 0;
}

bool is(const ble_uuid_any_t &uuid, const conn::Uuid128 &wanted)
{
    return uuid.u.type == BLE_UUID_TYPE_128 && std::memcmp(uuid.u128.value, wanted.bytes, 16) == 0;
}

int on_characteristic(uint16_t conn, const ble_gatt_error *error, const ble_gatt_chr *chr, void *arg)
{
    if (!current(arg)) return BLE_HS_EDONE;
    const bool supersense = s_device == conn::Device::SuperSense;
    if (error->status == 0) {
        // Das nächste Merkmal begrenzt das gesuchte.
        if (s_read_handle != 0 && s_value_end == s_end && chr->def_handle > s_read_handle) {
            s_value_end = static_cast<uint16_t>(chr->def_handle - 1);
        }
        if (supersense ? is(chr->uuid, conn::kSuperSenseLevel) : ble_uuid_u16(&chr->uuid.u) == conn::kJbdNotify) {
            s_read_handle = chr->val_handle;
        } else if (supersense ? is(chr->uuid, conn::kSuperSenseCommand)
                              : ble_uuid_u16(&chr->uuid.u) == conn::kJbdWrite) {
            s_write_handle = chr->val_handle;
            s_write_properties = chr->properties;
        }
        return 0;
    }
    if (error->status != BLE_HS_EDONE || s_read_handle == 0 || s_write_handle == 0 ||
        s_read_handle == s_write_handle) {
        return fail("Merkmale fehlen", error->status);
    }
    const int result = ble_gattc_disc_all_dscs(conn, s_read_handle, s_value_end, on_descriptor, arg);
    if (result != 0) return fail("Beschreibungen", result);
    return 0;
}

int on_service(uint16_t conn, const ble_gatt_error *error, const ble_gatt_svc *service, void *arg)
{
    if (!current(arg)) return BLE_HS_EDONE;
    if (error->status == 0) {
        s_start = service->start_handle;
        s_end = s_value_end = service->end_handle;
        return 0;
    }
    if (error->status != BLE_HS_EDONE || s_start == 0) return fail("Dienst fehlt", error->status);
    const int result = ble_gattc_disc_all_chrs(conn, s_start, s_end, on_characteristic, arg);
    if (result != 0) return fail("Merkmale", result);
    return 0;
}

void discover(uint16_t conn, void *arg)
{
    int result;
    if (s_device == conn::Device::SuperSense) {
        static ble_uuid128_t s_uuid;
        s_uuid.u.type = BLE_UUID_TYPE_128;
        std::memcpy(s_uuid.value, conn::kSuperSenseService.bytes, 16);
        result = ble_gattc_disc_svc_by_uuid(conn, &s_uuid.u, on_service, arg);
    } else {
        static const ble_uuid16_t s_uuid = BLE_UUID16_INIT(conn::kJbdService);
        result = ble_gattc_disc_svc_by_uuid(conn, &s_uuid.u, on_service, arg);
    }
    if (result != 0) fail("Dienst", result);
}

int on_event(ble_gap_event *event, void *arg)
{
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status != 0) {
            if (current(arg)) push(conn::Event::Failed);
            s_state = State::Idle;
        } else if (!current(arg)) {  // zu spät: gleich wieder trennen
            s_conn = event->connect.conn_handle;
            ble_gap_terminate(event->connect.conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        } else {
            s_conn = event->connect.conn_handle;
            s_state = State::Open;
            discover(event->connect.conn_handle, arg);
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        if (current(arg)) push(conn::Event::Disconnected);
        s_conn = BLE_HS_CONN_HANDLE_NONE;
        s_state = State::Idle;
        break;
    case BLE_GAP_EVENT_NOTIFY_RX:
        if (current(arg) && event->notify_rx.attr_handle == s_read_handle) {
            push(conn::Event::Data, event->notify_rx.om);
        }
        break;
    default:
        break;
    }
    return 0;
}

int on_read(uint16_t, const ble_gatt_error *error, ble_gatt_attr *attr, void *arg)
{
    if (current(arg) && error->status == 0) push(conn::Event::Data, attr->om, true);
    return 0;
}

int on_written(uint16_t, const ble_gatt_error *error, ble_gatt_attr *, void *arg)
{
    if (!current(arg) || error->status == 0) return 0;
    ESP_LOGW(kTag, "Befehl abgelehnt: %d", error->status);
    // Beim SuperSense beendet das die Abfrage; auch ein Abbruch vor der Bestätigung landet hier.
    if (s_device == conn::Device::SuperSense) push(conn::Event::Rejected);
    return 0;
}

class Gatt : public conn::Transport {
public:
    bool connect(conn::Device device, const Mac &mac, uint8_t addr_type, uint32_t connect_ms,
                 uint32_t) override
    {
        uint8_t own = 0;
        if (!idle() || !ble_ready(own)) return false;
        ble_scan_cancel();
        const uint32_t generation = ++s_generation;
        xQueueReset(s_queue);
        s_device = device;
        s_start = s_end = s_read_handle = s_write_handle = s_cccd = 0;
        ble_addr_t address = {};
        address.type = addr_type;
        std::reverse_copy(mac.begin(), mac.end(), address.val);
        s_state = State::Connecting;
        const int result = ble_gap_connect(own, &address, static_cast<int32_t>(connect_ms), nullptr, on_event, arg_of(generation));
        if (result != 0) {
            ESP_LOGW(kTag, "Verbindungsaufbau: %d", result);
            s_state = State::Idle;
            return false;
        }
        return true;
    }

    bool read_level(uint32_t) override
    {
        if (s_state != State::Open) return false;
        return ble_gattc_read(s_conn, s_read_handle, on_read, arg_of(s_generation)) == 0;
    }

    // Geschrieben wird nur in den Befehlskanal; nie in das gelesene Merkmal.
    bool send(conn::Command command, uint32_t) override
    {
        const conn::CommandBytes bytes = conn::command_bytes(command);
        const bool matches = (bytes.target == conn::Target::SuperSenseCommand) ==
                             (s_device == conn::Device::SuperSense);
        if (s_state != State::Open || !matches || s_write_handle == 0 || s_write_handle == s_read_handle) {
            return false;
        }
        if (s_write_properties & BLE_GATT_CHR_PROP_WRITE) {
            return ble_gattc_write_flat(s_conn, s_write_handle, bytes.data, bytes.length, on_written,
                                        arg_of(s_generation)) == 0;
        }
        return ble_gattc_write_no_rsp_flat(s_conn, s_write_handle, bytes.data, bytes.length) == 0;
    }

    void disconnect() override
    {
        ++s_generation;
        if (s_queue != nullptr) xQueueReset(s_queue);
        const State state = s_state;
        if (state == State::Idle || state == State::Closing) return;
        s_state = State::Closing;
        s_closing_ms = now_ms();
        if (state == State::Connecting) {
            // Kam die Verbindung gerade doch zustande, trennt on_event sie.
            if (ble_gap_conn_cancel() != 0) ESP_LOGD(kTag, "nichts abzubrechen");
        } else if (ble_gap_terminate(s_conn, BLE_ERR_REM_USER_CONN_TERM) != 0) {
            s_state = State::Idle;
        }
    }

    bool ready() const override
    {
        uint8_t own = 0;
        return ble_ready(own);
    }

    bool idle() const override
    {
        uint8_t own = 0;
        if (s_state == State::Closing && now_ms() - s_closing_ms >= kCloseMs) s_state = State::Idle;
        return s_state == State::Idle && ble_ready(own);
    }

    bool poll(conn::Event &event, uint32_t) override
    {
        return s_queue != nullptr && xQueueReceive(s_queue, &event, 0) == pdTRUE;
    }
};

Gatt s_gatt;

}  // namespace

conn::Transport &gatt_transport()
{
    if (s_queue == nullptr) s_queue = xQueueCreate(12, sizeof(conn::Event));
    return s_gatt;
}

bool gatt_busy() { return s_state != State::Idle; }

void gatt_close()
{
    s_gatt.disconnect();
    for (int i = 0; i < 50 && s_state != State::Idle; ++i) vTaskDelay(pdMS_TO_TICKS(10));
    s_state = State::Idle;
    s_conn = BLE_HS_CONN_HANDLE_NONE;
}
