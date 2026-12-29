#include "ble.h"

#include <algorithm>
#include <atomic>

#include "esp_log.h"
#include "gatt.h"
#include "host/ble_gap.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

namespace {

constexpr char kTag[] = "ble";

AdvertHandler s_handler = nullptr;
uint8_t s_address_type = 0;
std::atomic<bool> s_synced{false};
std::atomic<bool> s_want_active{false};
bool s_is_active = false;
bool s_started = false;

int on_gap(ble_gap_event *event, void *)
{
    if (event->type != BLE_GAP_EVENT_DISC) return 0;
    const auto &disc = event->disc;
    Mac mac;
    std::reverse_copy(disc.addr.val, disc.addr.val + 6, mac.begin());
    s_handler(mac, disc.data, disc.length_data, disc.rssi, disc.addr.type);
    return 0;
}

void scan(bool active)
{
    ble_gap_disc_params params = {};
    params.passive = active ? 0 : 1;
    params.filter_duplicates = 0;  // jeder neue Messwert und Knopfdruck muss ankommen
    params.itvl = 160;    // 100 ms
    params.window = 144;  // 90 ms
    const int result = ble_gap_disc(s_address_type, BLE_HS_FOREVER, &params, on_gap, nullptr);
    if (result != 0) {
        ESP_LOGE(kTag, "Scan-Start fehlgeschlagen: %d", result);
        return;
    }
    s_is_active = active;
    ESP_LOGI(kTag, "Scan läuft (%s)", active ? "aktiv" : "passiv");
}

void on_sync()
{
    ble_hs_util_ensure_addr(0);
    ble_hs_id_infer_auto(0, &s_address_type);
    s_synced = true;
}

void on_reset(int reason)
{
    s_synced = false;
    ESP_LOGW(kTag, "Neustart des BLE-Stacks: %d", reason);
}

void host_task(void *)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

}  // namespace

void ble_start(AdvertHandler handler)
{
    if (s_started) return;
    s_handler = handler;
    const esp_err_t result = nimble_port_init();
    if (result != ESP_OK) {
        ESP_LOGE(kTag, "NimBLE-Start fehlgeschlagen: %s", esp_err_to_name(result));
        return;
    }
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    nimble_port_freertos_init(host_task);
    s_started = true;
}

void ble_stop()
{
    if (!s_started) return;
    gatt_close();
    if (s_synced && ble_gap_disc_active()) ble_gap_disc_cancel();
    s_synced = false;
    if (nimble_port_stop() == 0) nimble_port_deinit();
    s_started = false;
}

bool ble_ready(uint8_t &own)
{
    own = s_address_type;
    return s_synced;
}

void ble_scan_cancel()
{
    if (s_synced && ble_gap_disc_active()) ble_gap_disc_cancel();
}

// Nur aus der Hauptschleife aufrufen.
void ble_set_active(bool active)
{
    s_want_active = active;
    if (!s_synced || gatt_busy()) return;  // während einer Verbindung ruht der Scan
    if (ble_gap_disc_active()) {
        if (s_is_active == active) return;
        ble_gap_disc_cancel();
    }
    scan(active);
}
