#include <algorithm>
#include <cinttypes>
#include <optional>

#include "app/app.h"
#include "battery.h"
#include "ble.h"
#include "board.h"
#include "buttons.h"
#include "config.h"
#include "console.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "esp_app_desc.h"
#include "events.h"
#include "gatt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "history/recorder.h"
#include "history_flash.h"
#include "portal.h"
#include "portal/portal.h"
#include "selftest/selftest.h"
#include "power.h"
#include "power/session.h"
#include "rtc.h"
#include "sim/sim.h"
#include "sleep_mode.h"
#include "storage.h"
#include "sticky_charger.h"
#include "sticky_display.h"
#include "sticky_sht40.h"
#include "touch.h"
#include "ui/panel.h"

namespace {

constexpr char kTag[] = "sticky_van";

App s_app;
SemaphoreHandle_t s_lock = nullptr;  // schützt s_app (BLE-Task, Konsole, Hauptschleife)
QueueHandle_t s_events = nullptr;
std::optional<Canvas> s_canvas;  // erst, wenn das Display läuft
PanelRetry s_retry;
Session s_session;
BatteryState s_battery;
PartitionFlash s_flash;
History s_history;
Recorder s_recorder;
uint32_t s_innen_read_s = 0;

// Der laufende Wachzyklus.
DateTime s_woke{};
bool s_woke_valid = false;
Wake s_reason = Wake::Cold;
uint32_t s_wake_s = 0;
unsigned s_errors = 0;
bool s_cycle_open = true;
int64_t s_open_since_us = 0;

// Uhrzeit in Ortszeit als Sekunden seit Mitternacht (-1: ungültig) und die
// Grundzeit (UTC+1) seit 2000 für den Verlauf (0: ungültig).
int read_clock(uint32_t &base_s)
{
    DateTime t{};
    base_s = 0;
    if (rtc_read(t) != ESP_OK) return -1;
    base_s = local_seconds(t);
    return static_cast<int>(zone_local(s_app.clock.zone, base_s) % 86400);
}

// Zeitzone ins NVS und Grundzeit in die Echtzeituhr. false: nichts geändert.
bool write_clock(uint32_t base_s, const ClockInfo &info)
{
    if (!storage_save_clock(info)) return false;
    const esp_err_t result = rtc_write(local_datetime(base_s));
    if (result == ESP_OK) return true;
    ESP_LOGE(kTag, "Uhr stellen: %s", esp_err_to_name(result));
    storage_save_clock(s_app.clock);  // noch die bisherige Zone
    return false;
}

// Konsolenbefehl "zeit" (Konsolen-Task): Ortszeit der eingestellten Zone.
bool set_time(const DateTime &local)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const Zone zone = s_app.clock.zone;
    const bool ok = s_app.apply_clock(zone_base(zone, local_seconds(local)), zone);
    xSemaphoreGive(s_lock);
    if (ok) post_event(EventType::Refresh);
    return ok;
}

std::string time_report()
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const Zone zone = s_app.clock.zone;
    xSemaphoreGive(s_lock);
    DateTime t{};
    if (rtc_read(t) != ESP_OK) return "Uhrzeit ungültig\n";
    const uint32_t base = local_seconds(t);
    const DateTime v = local_datetime(zone_local(zone, base));
    char out[96];
    std::snprintf(out, sizeof(out), "%04d-%02d-%02d %02d:%02d:%02d (%s%s)\n", v.year, v.month, v.day, v.hour,
                  v.minute, v.second, zone_name(zone).c_str(), zone_summer(zone, base) ? ", Sommerzeit" : "");
    return out;
}

// Eingebauter Sensor. true: unter 0 Grad (ohne Korrektur).
bool measure_innen()
{
    s_innen_read_s = sleep_now_s();
    Sht40Reading reading{};
    if (sticky_sht40_read(reading) != ESP_OK) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_app.model.on_innen(reading.temperature_c, s_innen_read_s);
    xSemaphoreGive(s_lock);
    return reading.temperature_c < 0;
}

void open_history()
{
    const int64_t start = esp_timer_get_time();
    if (!s_flash.open() || !s_history.begin(s_flash)) {
        ESP_LOGE(kTag, "Kein Speicher für den Verlauf");
        return;
    }
    ESP_LOGI(kTag, "Verlauf: geöffnet in %lld ms", (esp_timer_get_time() - start) / 1000);
    s_app.set_history(&s_history);
}

void log_settings()
{
    const Settings &s = s_app.model.settings;
    std::string out;
    for (int slot = 0; slot < kSlotCount; ++slot) {
        out += std::string(gas_name(slot)) + ": " +
               (s.used[slot] ? sensor_name(s.mac[slot], s.gas_family[slot], s.gas_model[slot])
                            : std::string("kein Sensor")) + ", " +
               std::to_string(s.size[slot]) + " kg; ";
    }
    const std::string innen = s.innen == InnenSource::Sticky ? std::string("Sticky")
        : s.innen == InnenSource::Funk ? thermo_name(s.innen_type, s.innen_mac) : std::string("kein Sensor");
    out += "Innen: " + innen + "; Außen: " +
           (s.aussen_used ? thermo_name(s.aussen_type, s.aussen_mac) : std::string("kein Sensor")) + "; Batterien: " +
           (s.shunt_used ? shunt_name(s.shunt_mac) : std::string("kein Sensor"));
    out += "; Wasser: " + (s.water_used ? std::string(s.water_name.data()) : std::string("kein Sensor")) + ", " +
           std::to_string(s.tank_l) + " L";
    for (int slot = 0; slot < kBatteries; ++slot) {
        out += "; " + supervolt_title(slot) + ": " +
               (s.battery_used[slot] ? battery_name(s.battery_mac[slot]) : std::string("kein Gerät"));
    }
    ESP_LOGI(kTag, "%s; alle %d min", out.c_str(), s.interval_min);
}

// Ausgabe von "verlauf" (Konsolen-Task).
std::string history_report()
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    std::string out = format_history(s_history, 20, s_app.clock.zone);
    xSemaphoreGive(s_lock);
    return out;
}

// Echte und vorgespielte Werbepakete.
void on_advert(const Mac &mac, const uint8_t *data, size_t length, int rssi, uint8_t addr_type)
{
    static uint32_t s_logged_s = 0;
    static Mac s_logged{};
    const uint32_t now = sleep_now_s();
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const Received got = s_app.model.receive(mac, data, length, rssi, now, addr_type);
    xSemaphoreGive(s_lock);
    if (got.what == Received::UnknownMopeka) {
        // Beim Standard-Sensor nur das erste Mal; die letzten Bytes sind die Adresse.
        ESP_LOGW(kTag, "Unbekanntes Mopeka-Modell (Sensor %02X%02X):", mac[4], mac[5]);
        ESP_LOG_BUFFER_HEX_LEVEL(kTag, got.advert.payload, got.advert.length, ESP_LOG_WARN);
    } else if (got.what == Received::OtherRuuviFormat) {
        ESP_LOGW(kTag, "%s sendet ein anderes Datenformat (%u), nicht angezeigt", ruuvi_name(mac).c_str(),
                 got.advert.payload[0]);
    } else if (got.what == Received::UnknownSensorBlue) {
        // Ohne Adresse: nur das, was für eine neue Bauart gebraucht wird.
        ESP_LOGW(kTag, "Thermometer mit unbekannter Kennung 0x%04X, %u Bytes, nicht angezeigt",
                 static_cast<unsigned>(got.advert.company), static_cast<unsigned>(got.advert.length));
    } else if (got.what == Received::Mopeka) {
        // Zum Abgleich mit der Mopeka-App; nur die letzten zwei Bytes der Adresse.
        const mopeka::Reading &reading = got.mopeka;
        if (reading.button || mac != s_logged || now - s_logged_s >= 30) {
            const bool standard = reading.family == mopeka::Family::Standard;
            ESP_LOGI(kTag, "%s: %.0f mm, %s %u, %d dBm%s",
                     sensor_name(mac, reading.family, reading.model).c_str(),
                     static_cast<double>(reading.level_mm), standard ? "Echo" : "Qualität",
                     standard ? reading.strength : reading.quality, rssi, reading.button ? ", Knopf" : "");
            s_logged = mac;
            s_logged_s = now;
        }
    }
}

// Ergebnis einer Verbindung. Werte 2 bis 4 des SuperSense stehen nur hier.
void log_query(const conn::Finished &done)
{
    const conn::Result &r = done.result;
    const std::string name = done.target == conn::kWater
        ? "SuperSense " + short_id(done.mac)
        : supervolt_title(done.target - 1) + " " + short_id(done.mac);
    const double seconds = r.duration_ms / 1000.0;
    if (r.early && r.early_valid) {
        ESP_LOGI(kTag, "%s: Meldung vor dem Weckbefehl, Werte %04u %04u %04u %04u", name.c_str(),
                 r.early_level.value[0], r.early_level.value[1], r.early_level.value[2], r.early_level.value[3]);
    } else if (r.early) {
        ESP_LOGI(kTag, "%s: ungültige Meldung vor dem Weckbefehl", name.c_str());
    }
    if (r.outcome != conn::Outcome::Ok && r.outcome != conn::Outcome::NoValue) {
        ESP_LOGW(kTag, "%s: %s nach %.1f s", name.c_str(), conn::outcome_name(r.outcome), seconds);
    } else if (done.target == conn::kWater) {
        ESP_LOGI(kTag, "%s: %s nach %.1f s, %s, Werte %04u %04u %04u %04u", name.c_str(),
                 conn::outcome_name(r.outcome), seconds, r.notified ? "gemeldet" : "gelesen", r.level.value[0],
                 r.level.value[1], r.level.value[2], r.level.value[3]);
        if (r.notified) {
            char read[8] = "--";
            if (r.has_read) std::snprintf(read, sizeof(read), "%04u", r.read.value[0]);
            ESP_LOGI(kTag, "%s: Meldung %.1f s nach dem Weckbefehl, vorher gelesen %s", name.c_str(),
                     r.after_wake_ms / 1000.0, read);
        }
    } else {
        const jbd::Reading &b = r.battery;
        ESP_LOGI(kTag, "%s: ok nach %.1f s, %u %%, %.2f V, %.2f A, %.1f von %.1f Ah, %.1f Grad", name.c_str(),
                 seconds, b.soc, static_cast<double>(b.voltage), static_cast<double>(b.current_a),
                 static_cast<double>(b.remaining_ah), static_cast<double>(b.nominal_ah),
                 static_cast<double>(b.temp_c));
    }
}

std::string portal_page()
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    std::string page = s_app.portal_page();
    xSemaphoreGive(s_lock);
    return page;
}

// Gesendete Form (Task des Webservers). Der Schlüssel erscheint in keiner Ausgabe.
std::string on_post_form(const std::string &body)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    std::string page = s_app.handle_post(body, sleep_now_s());
    xSemaphoreGive(s_lock);
    return page;
}

// Eigenes WLAN an oder aus; Bluetooth ruht währenddessen.
void sync_portal(bool wanted, const std::string &ssid, const std::string &password)
{
    if (wanted == portal_running()) return;
    esp_task_wdt_reset();
    if (wanted) {
        ble_stop();
        if (portal_start(ssid, password, portal_page, on_post_form)) return;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_app.home(sleep_now_s());
        xSemaphoreGive(s_lock);
    } else {
        portal_stop();
    }
    ble_start(on_advert);
}

struct Selftest {
    std::string out;
    bool ok = true;
};

void heap_line(const char *when)
{
    std::printf("selbsttest: freier Arbeitsspeicher %s: intern %u (größter Block %u), PSRAM %u\n", when,
                static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)),
                static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
}

// 50 vorgespielte Abfragen durch Ablauf und Decoder, dann 50 echte
// Verbindungsversuche zu einer erfundenen Adresse. Danach darf nichts fehlen.
bool selftest_links()
{
    const auto free_heap = [] { return heap_caps_get_free_size(MALLOC_CAP_8BIT); };
    static sim::LinkSim s_sim;
    s_sim = sim::LinkSim{};
    static conn::Query s_query;
    conn::Result result;
    bool all_ok = true;
    const auto simulated = [&](int i) {
        const bool water = i % 2 == 0;
        uint32_t ms = 0;
        const conn::Device device = water ? conn::Device::SuperSense : conn::Device::Sx100;
        s_query.start(s_sim, device, water ? sim::kWaterMac : sim::kBatteryMacA, 0, ms,
                      conn::limits(device, true));
        while (!s_query.poll(ms, result) && ms < 40000) ms += 100;
        all_ok &= result.outcome == conn::Outcome::Ok;
    };
    conn::Transport &real = gatt_transport();
    const Mac nowhere{0x02, 0, 0, 0, 0, 0x01};
    const auto attempt = [&real, &nowhere] {
        uint8_t own = 0;
        for (int i = 0; i < 300 && !(real.idle() && ble_ready(own)); ++i) vTaskDelay(pdMS_TO_TICKS(10));
        const bool started = real.connect(conn::Device::Sx100, nowhere, 1, conn::kTimerConnectMs, 0);
        vTaskDelay(pdMS_TO_TICKS(300));
        real.disconnect();
        esp_task_wdt_reset();
        return started;
    };
    simulated(0);
    simulated(1);
    attempt();  // Einmaliges (Warteschlange, Puffer) zählt nicht mit
    vTaskDelay(pdMS_TO_TICKS(500));
    heap_line("vor den Verbindungen");
    const size_t before = free_heap();
    for (int i = 0; i < 50; ++i) simulated(i);
    int started = 0;
    for (int i = 0; i < 50; ++i) started += attempt();
    vTaskDelay(pdMS_TO_TICKS(1000));
    heap_line("nach den Verbindungen");
    const long lost = static_cast<long>(before) - static_cast<long>(free_heap());
    std::printf("selbsttest: 50 vorgespielte Abfragen %s, %d von 50 Verbindungsversuchen gestartet, "
                "fehlender Speicher %ld Byte, freier Stack Hauptschleife %u Byte\n",
                all_ok ? "ok" : "FEHLERHAFT", started, lost,
                static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
    return all_ok && started == 50 && lost < 1024;
}

// Konsolenbefehl "selbsttest": einmal hier, einmal im Task des Webservers bei
// laufendem WLAN. Ändert nichts an Zuordnungen und Seiten.
void selftest()
{
    Selftest test;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_app.linker.abort();  // der Test braucht die Verbindung für sich
    xSemaphoreGive(s_lock);
    test.out = selftest_run("Hauptschleife", test.ok);
    std::fputs(test.out.c_str(), stdout);
    heap_line("vor dem WLAN");
    ble_stop();
    const std::string password = portal::make_password(esp_random);
    const bool wifi = portal_start(portal::make_ssid(esp_random), password, portal_page, on_post_form) &&
                      portal_run([](void *arg) {
                          Selftest &t = *static_cast<Selftest *>(arg);
                          t.out = selftest_run("Webserver mit WLAN", t.ok);
                      }, &test);
    heap_line("mit WLAN");
    portal_stop();
    heap_line("nach dem WLAN");
    ble_start(on_advert);
    if (wifi) std::fputs(test.out.c_str(), stdout);
    test.ok &= selftest_links();
    std::printf("selbsttest: %s\n", wifi && test.ok ? "BESTANDEN" : "NICHT BESTANDEN");
}

void warn(const char *what, esp_err_t result)
{
    if (result != ESP_OK) ESP_LOGE(kTag, "%s: %s", what, esp_err_to_name(result));
}

void seal() { state_seal(sleep_state(), sleep_now_s()); }

esp_err_t refresh(DrawMode mode)
{
    switch (mode) {
    case DrawMode::Gray: return sticky_display_refresh();
    case DrawMode::Mono: return sticky_display_refresh_monochrome();
    case DrawMode::Partial: return sticky_display_refresh_partial();
    case DrawMode::None: break;
    }
    return ESP_OK;
}

// Zeichnet den Puffer; nach einem früheren Fehler zuerst Panel zurücksetzen.
// Jeder Schritt meldet sich beim Watchdog, damit Timeouts ihn nicht auslösen.
bool show(DrawMode mode)
{
    if (s_retry.needs_reset()) {
        esp_task_wdt_reset();
        ESP_LOGW(kTag, "Panel wird zurückgesetzt");
        warn("Panel-Reset", sticky_display_reset());
    }
    esp_task_wdt_reset();
    const int64_t start = esp_timer_get_time();
    const esp_err_t result = refresh(mode);
    warn("Anzeige", result);
    if (result == ESP_OK) {
        s_retry.succeeded();
    } else {
        s_retry.failed(sleep_now_s());
        ++s_errors;
    }
    ESP_LOGI(kTag, "Bild: %lld ms, %s", (esp_timer_get_time() - start) / 1000, esp_err_to_name(result));
    return result == ESP_OK;
}

void ensure_display()
{
    if (s_canvas) return;
    ESP_ERROR_CHECK(sticky_display_init());
    s_canvas.emplace(sticky_display_buffer(), config::kDrehen180);
}

// Ausgabe von "schlaf" (Konsolen-Task).
std::string sleep_report()
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const CycleLog log = sleep_state().log;
    const bool lost = sleep_state().lost;
    const Zone zone = s_app.clock.zone;
    xSemaphoreGive(s_lock);
    std::string out;
    static CycleLog saved;
    if (lost && storage_load_log(saved)) {
        out += "Gesicherte Fassung aus dem NVS (RTC-Speicher ging verloren):\n" + format_log(saved, zone) +
               "\nSeitdem:\n";
    }
    return out + format_log(log, zone);
}

// Alles für die Bedienung; im Timer-Zyklus erst, wenn wirklich jemand da ist.
void ensure_ui()
{
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    buttons_set_background(false);
    ble_start(on_advert);
    ensure_display();
    warn("Touch", touch_init());
    warn("Konsole", console_start(sleep_report, history_report, time_report, set_time));
}

void close_cycle()
{
    if (!s_cycle_open) return;
    s_cycle_open = false;
    PersistState &state = sleep_state();
    CycleRecord r = {};
    if (s_woke_valid) {
        r.year = static_cast<uint8_t>(s_woke.year - 2000);
        r.month = static_cast<uint8_t>(s_woke.month);
        r.day = static_cast<uint8_t>(s_woke.day);
        r.hour = static_cast<uint8_t>(s_woke.hour);
        r.minute = static_cast<uint8_t>(s_woke.minute);
        r.second = static_cast<uint8_t>(s_woke.second);
    }
    r.reason = static_cast<uint8_t>(s_reason) | (state.test.active ? kTestBit : 0);
    r.errors = static_cast<uint8_t>(s_errors > 255 ? 255 : s_errors);
    const int64_t awake_ds = (esp_timer_get_time() - s_open_since_us) / 100000;
    r.awake_ds = static_cast<uint16_t>(awake_ds > 0xffff ? 0xffff : awake_ds);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    // Als Timer-Zyklus zählt nur einer, der lange genug zugehört hat.
    state_count_misses(state, s_app.model, s_wake_s,
                       s_reason == Wake::Timer && sleep_now_s() - s_wake_s >= config::kTimerMinS);
    r.found = static_cast<uint8_t>(s_app.model.measured_count(s_wake_s));
    r.expected = static_cast<uint8_t>(s_app.model.assigned_count());
    r.percent = static_cast<int16_t>(s_battery.percent);
    r.mah_x10 = s_battery.mah_x10 < 0 ? 0xffff : static_cast<uint16_t>(s_battery.mah_x10);
    const conn::Stats stats = s_app.linker.take_stats();
    std::copy(std::begin(stats.ds), std::end(stats.ds), r.link_ds);
    std::copy(std::begin(stats.outcome), std::end(stats.outcome), r.link_outcome);
    state.log.add(r);
    xSemaphoreGive(s_lock);
    seal();
    ESP_LOGI(kTag, "Zyklus %" PRIu32 ": wach %.1f s, Sensoren %u/%u, Akku %d %% (%d.%d mAh), Fehler %u",
             state.log.total, r.awake_ds / 10.0, r.found, r.expected, r.percent, s_battery.mah_x10 / 10,
             s_battery.mah_x10 % 10, r.errors);
}

// Kabel melden; nach einer Akkuphase das Protokoll genau einmal sichern.
// running: eingesteckt im Betrieb, dann zählt der laufende Zyklus noch dazu.
void note_power(bool external, bool running)
{
    PersistState &state = sleep_state();
    if (running && external && state.battery_phase) close_cycle();
    // Nach dem Abziehen beginnt ein neuer Zyklus.
    if (running && !external && !state.battery_phase && !s_cycle_open) {
        s_cycle_open = true;
        s_open_since_us = esp_timer_get_time();
        s_woke_valid = rtc_read(s_woke) == ESP_OK;
        s_wake_s = sleep_now_s();
        s_errors = 0;
    }
    if (state_note_power(state, external)) {
        storage_save_log(state.log);
        state.lost = 0;
    }
    seal();
}

[[noreturn]] void go_to_sleep(uint32_t seconds)
{
    portal_stop();
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_app.linker.abort();
    xSemaphoreGive(s_lock);
    s_battery = battery_read();
    close_cycle();
    if (s_canvas) warn("Panel schlafen", sticky_display_sleep());
    ble_stop();
    PersistState &state = sleep_state();
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_app.forget_key();
    s_app.model.remember(state.sensors, state.shunt);
    state.values = s_app.model.link;
    state.link = s_app.linker.memory;
    state.innen_has = s_app.model.has_innen;
    state.innen_c = s_app.model.innen_c;
    state.innen_s = s_app.model.innen_s;
    xSemaphoreGive(s_lock);
    state.background = 0;
    seal();
    sleep_enter(seconds);
}

uint32_t sleep_seconds()
{
    const TestRun &test = sleep_state().test;
    return test.active ? test.sleep_s : s_app.model.settings.interval_s();
}

// Schlafdauer im normalen Betrieb: bis der nächste Verlaufssatz fällig ist.
uint32_t next_sleep()
{
    PersistState &state = sleep_state();
    if (state.test.active) return state.test.sleep_s;
    uint32_t local = 0;
    read_clock(local);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const uint32_t seconds = s_recorder.before_sleep(s_history, s_app.model, sleep_now_s(), local);
    state.record_s = s_recorder.record_s();
    xSemaphoreGive(s_lock);
    ESP_LOGI(kTag, "Schlafe %" PRIu32 " s", seconds);
    return seconds;
}

// Unabhängig von der Hauptschleife: ein Timer-Zyklus endet spätestens nach 90 s.
void backstop(void *)
{
    ESP_LOGE(kTag, "90 s ohne Ende des Timer-Zyklus, schlafe");
    sleep_state().background = 0;
    seal();
    sleep_enter(sleep_seconds());
}

}  // namespace

void post_event(EventType type, int x, int y, int64_t time_us)
{
    const Event event{type, x, y, time_us};
    if (s_events != nullptr && xQueueSend(s_events, &event, 0) != pdTRUE) {
        ESP_LOGW(kTag, "Ereignis verworfen");
    }
}

extern "C" void app_main()
{
    const Wake real = sleep_wake_cause();
    ESP_ERROR_CHECK(board_init());
    if (esp_reset_reason() == ESP_RST_TASK_WDT) ESP_LOGW(kTag, "Neustart durch den Watchdog");
    warn("Ladefreigabe", sticky_charger_init());
    s_lock = xSemaphoreCreateMutex();
    s_events = xQueueCreate(16, sizeof(Event));
    storage_init(s_app.model.settings, s_app.model.has_key, s_app.model.key);
    storage_load_clock(s_app.clock);
    s_app.version = esp_app_get_description()->version;
    s_app.write_clock = write_clock;
    s_app.random = esp_random;
    s_app.set_transport(&gatt_transport());
    log_settings();
    warn("SHT40", sticky_sht40_init(board_sensor_i2c_bus()));
    warn("RTC", rtc_init(board_sensor_i2c_bus()));
    warn("Akku", battery_init(board_sensor_i2c_bus()));
    s_battery = battery_read();
    s_woke_valid = rtc_read(s_woke) == ESP_OK;
    s_wake_s = sleep_now_s();

    PersistState &state = sleep_state();
    const bool valid = state_valid(state, s_wake_s);
    if (!valid) {
        state_reset(state);
        state.lost = 1;
    }
    // Neustart mitten in einem Timer-Zyklus (Watchdog, Absturz).
    const bool crashed = valid && real == Wake::Cold && state.background;
    bool external = false;
    sticky_charger_read(external);
    const Wake wake = valid ? state.test.on_wake(real) : Wake::Cold;
    s_reason = crashed ? Wake::Timer : wake;
    note_power(external && !state.test.active, false);  // vor allem anderen
    if (valid) {
        s_app.model.recall(state.sensors, state.shunt);
        s_app.model.link = state.values;
        s_app.linker.memory = state.link;
        s_app.model.has_innen = state.innen_has;
        s_app.model.innen_c = state.innen_c;
        s_app.model.innen_s = state.innen_s;
    }
    ESP_LOGI(kTag, "Start: Grund %d, Kabel %d, Test %d (noch %u), RTC-Speicher %s", static_cast<int>(wake),
             external, state.test.active, state.test.remaining, valid ? "gültig" : "neu");
    if (crashed && !(external && !state.test.active)) {
        ++s_errors;
        ESP_LOGE(kTag, "Abbruch im Timer-Zyklus, schlafe wieder");
        go_to_sleep(sleep_seconds());
    }

    s_app.begin(s_wake_s);
    s_app.linker.begin_cycle(s_wake_s, static_cast<uint32_t>(esp_timer_get_time() / 1000));
    if (wake == Wake::Button) s_app.request_values();  // nach AI
    s_session.start(wake, s_wake_s);
    const bool background = s_session.background();
    state.background = background;
    seal();

    buttons_set_background(background);
    warn("Tasten", buttons_init());
    // Vor Funk und Display messen, solange das Gerät noch nicht warm ist.
    const bool cold = measure_innen();
    const bool frost = background && cold;
    open_history();
    s_recorder.start(s_wake_s, state.record_s);
    esp_timer_handle_t backstop_timer = nullptr;
    if (background) {
        if (s_app.model.assigned_count() > 0 || conn::Linker::scheduled(s_app.model) != 0) {
            ble_start(on_advert);  // sonst kein Scan
        }
        if (!external || state.test.active) {
            esp_timer_create_args_t args = {};
            args.callback = backstop;
            args.name = "schlaf";
            ESP_ERROR_CHECK(esp_timer_create(&args, &backstop_timer));
            ESP_ERROR_CHECK(esp_timer_start_once(backstop_timer, config::kTimerMaxS * 1000000ULL));
        }
    } else {
        ensure_ui();
    }

    int64_t screen_since_us = 0, idle_since_us = 0, battery_read_us = esp_timer_get_time();
    DrawMode last_mode = DrawMode::None;
    bool first_ai_draw = wake == Wake::Button;
    int same_level = 0;
    bool level = external;
    uint32_t sim_s = 0;
    uint32_t adverts_since_s = s_wake_s;  // Aufwachen bzw. AI
    uint16_t sim_counter = 0;
    bool sim_fixed = false;  // "sim an fest": immer derselbe Zähler
    // Neustart, wenn die Hauptschleife 60 s stillsteht (sdkconfig.defaults).
    ESP_ERROR_CHECK(esp_task_wdt_add(nullptr));
    while (true) {
        esp_task_wdt_reset();
        Event event{};
        bool got = xQueueReceive(s_events, &event, pdMS_TO_TICKS(200)) == pdTRUE;
        const bool had_event = got;
        bool off = false;
        int command_s = 0, command_cycles = 0;
        bool run_selftest = false;
        Step step = Step::None;

        // Kabel entprellen: drei gleiche Werte.
        bool reading = external;
        sticky_charger_read(reading);
        same_level = reading == level ? same_level + 1 : 0;
        level = reading;
        if (same_level >= 2) external = level;
        const bool powered = external && !state.test.active;
        note_power(powered, true);

        uint32_t local = 0;
        const int clock = read_clock(local);
        const uint32_t now = sleep_now_s();
        // Testmodus: jede Sekunde die vorgespielten Pakete.
        if (s_app.sim() && now != sim_s) {
            sim_s = now;
            for (const sim::Packet &p : sim::packets(sim_fixed ? 1 : ++sim_counter)) {
                on_advert(p.mac, p.data.data(), p.data.size(), p.rssi, 0);
            }
        }
        if (!s_session.background() && now - s_innen_read_s >= config::kInnenAbstandS) measure_innen();
        if (esp_timer_get_time() - battery_read_us >= 10'000'000) {
            s_battery = battery_read();
            battery_read_us = esp_timer_get_time();
        }

        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_app.set_power(powered, s_battery.percent);
        s_app.set_local_time(local);
        if (s_app.sim() && !external) {
            ESP_LOGI(kTag, "Kabel gezogen, Testmodus aus");
            s_app.sim_stop();
        }
        for (; got; got = xQueueReceive(s_events, &event, 0) == pdTRUE) {
            switch (event.type) {
            case EventType::Tap:
                // Berührungen, die noch dem alten Bild galten, verwerfen.
                if (event.time_us >= screen_since_us) s_app.tap(event.x, event.y, now);
                break;
            case EventType::Up: s_app.up(now); break;
            case EventType::Down: s_app.down(now); break;
            case EventType::Home:
                state.test.abort();  // die Taste beendet "schlaf test"
                s_app.ai_pressed(now);
                adverts_since_s = now;
                break;
            case EventType::Refresh: s_app.invalidate(); break;
            case EventType::PowerOff:
                s_app.sim_stop();
                s_app.home(now);  // Einstellungen speichern
                off = true;
                break;
            case EventType::Wake:
                state.test.abort();
                step = s_session.ai_during_background(now);
                if (step == Step::DrawAwake) {
                    s_reason = Wake::Button;
                    s_app.begin(now);
                    s_app.request_values();
                    adverts_since_s = now;
                    first_ai_draw = true;
                }
                break;
            case EventType::SleepCommand:
                if (s_app.sim()) {
                    ESP_LOGW(kTag, "Im Testmodus wird nicht geschlafen (sim aus)");
                    break;
                }
                s_app.home(now);
                command_s = event.x;
                command_cycles = event.y;
                break;
            case EventType::Selftest:
                if (external) run_selftest = true;
                else ESP_LOGW(kTag, "Selbsttest nur am Kabel");
                break;
            case EventType::SimFault:
                if (!s_app.sim()) {
                    ESP_LOGW(kTag, "Zuerst \"sim an\"");
                    break;
                }
                (event.x == 0 ? s_app.sim_link.water : s_app.sim_link.battery) = static_cast<sim::Fault>(event.y);
                break;
            case EventType::Sim:
                if (event.x == 0) {
                    s_app.sim_stop();
                    ESP_LOGI(kTag, "Testmodus aus");
                } else if (external) {
                    state.test.abort();
                    s_app.sim_stop();  // neu beginnen, ohne alte Pakete
                    s_app.sim_start();
                    sim_fixed = event.x == 2;
                    ESP_LOGI(kTag, "Testmodus an%s", sim_fixed ? ", fester Zähler" : "");
                } else {
                    ESP_LOGW(kTag, "Testmodus nur am Kabel");
                }
                break;
            }
        }
        const uint8_t missing = state_missing(state, s_app.model);
        const bool complete = s_app.model.measured_since(s_wake_s, missing);
        const bool background_now = s_session.background();
        // Erst die Werbepakete, dann verbinden: während einer Verbindung ruht der Scan.
        const bool adverts_done = complete || now - adverts_since_s >= (background_now ? config::kTimerScanS
                                                                                      : config::kAiScanS);
        std::optional<conn::Finished> queried;
        if (!off && command_s == 0 && !s_session.sleeping()) {
            queried = s_app.service_link(static_cast<uint32_t>(esp_timer_get_time() / 1000), now, background_now,
                                         adverts_done);
        }
        const bool pending = s_app.linker.pending(s_app.model, now, background_now);
        // "Stand" nach AI: Zeit der jüngsten gespeicherten Messung.
        int stand = clock;
        uint32_t measured = 0;
        if (clock >= 0 && s_app.model.latest_time(measured) && measured <= now && local > now - measured) {
            // In der Grundzeit zurückrechnen, damit es über eine Umstellung stimmt.
            stand = static_cast<int>(zone_local(s_app.clock.zone, local - (now - measured)) % 86400);
        }
        const SessionInput input{now,
                                 powered || s_app.sim(),
                                 s_app.last_input_s(),
                                 s_app.busy(),
                                 complete,
                                 frost,
                                 missing ? config::kTimerMinS : 0,
                                 pending};
        if (step == Step::None) step = s_session.step(input);
        if (s_session.take_abandon()) {
            ESP_LOGW(kTag, "Abfrage nach %" PRIu32 " s verworfen, schlafe", config::kAbfrageMaxS);
            s_app.linker.discard();
        }
        s_app.hold_auto_redraw(s_session.holding());

        const bool flush = step == Step::DrawAsleep || step == Step::Sleep || off || command_s > 0;
        const int64_t record_start = esp_timer_get_time();
        if (s_recorder.poll(s_history, s_app.model, now, local, state.test.active || s_app.sim(), flush, pending)) {
            state.record_s = s_recorder.record_s();
            ESP_LOGI(kTag, "Verlauf: gespeichert in %lld ms", (esp_timer_get_time() - record_start) / 1000);
        }

        // Welches Bild?
        DrawMode mode = DrawMode::None;
        if (!s_session.background() || step == Step::DrawAsleep) {
            if (step == Step::DrawAsleep) {
                ensure_display();
                mode = s_app.show_overview(*s_canvas, now, clock, true);
            } else if (step != Step::Sleep && !off && command_s == 0) {
                ensure_ui();
                if (step == Step::DrawAwake) {
                    mode = s_app.show_overview(*s_canvas, now, first_ai_draw ? stand : clock, false);
                    first_ai_draw = false;
                } else if (step == Step::DrawIfChanged && s_app.overview_changed(now, stand)) {
                    mode = s_app.show_overview(*s_canvas, now, stand, false);
                } else {
                    mode = s_app.poll(*s_canvas, now, clock);
                }
            }
        }
        const bool save = s_app.take_save_request();
        const bool scanning = s_app.scanning();
        const bool active = s_app.scan_active();
        const bool wifi = s_app.portal_wanted() && !s_session.background();
        const std::string password = s_app.portal_password();
        const std::string ssid = s_app.portal_ssid();
        const Settings settings = s_app.model.settings;
        const bool has_key = s_app.model.has_key;
        victron::Key key = s_app.model.key;
        const victron::Verdict rejection = s_app.take_rejection();
        xSemaphoreGive(s_lock);
        if (queried) log_query(*queried);
        // Nur der Grund, nie der Schlüssel.
        if (rejection != victron::Verdict::Ok) {
            ESP_LOGW(kTag, "Schlüssel abgelehnt: %s",
                     rejection == victron::Verdict::WrongKey ? "erstes Byte falsch"
                     : rejection == victron::Verdict::TooShort ? "Paket zu kurz" : "Werte unplausibel");
        }

        if (save) storage_save(settings, has_key, key);
        key.fill(0);
        sync_portal(wifi && !off && command_s == 0, ssid, password);
        if (run_selftest && !portal_running()) selftest();
        ble_set_active(active);
        if (off) {
            ESP_LOGI(kTag, "Ausschalten");
            close_cycle();
            if (state_note_power(state, true)) storage_save_log(state.log);  // RTC-Speicher geht verloren
            ensure_display();
            draw_off(*s_canvas);
            show(DrawMode::Gray);
            warn("Panel schlafen", sticky_display_sleep());
            power_off();
        }
        if (command_s > 0) {
            xSemaphoreTake(s_lock, portMAX_DELAY);
            s_app.linker.abort();
            xSemaphoreGive(s_lock);
            ESP_LOGI(kTag, "Befehl schlaf: %d s, %d Zyklen", command_s, command_cycles / 2);
            if (command_cycles > 0) {
                state.test.begin(command_s, command_cycles / 2, command_cycles & 1);
            } else {
                state.test.abort();
            }
            xSemaphoreTake(s_lock, portMAX_DELAY);
            s_app.set_power(false, s_battery.percent);
            s_app.show_overview(*s_canvas, now, clock, true);
            xSemaphoreGive(s_lock);
            show(DrawMode::Gray);
            s_cycle_open = false;  // die Zeit am Kabel davor ist kein Zyklus
            go_to_sleep(command_s);
        }
        if (mode != DrawMode::None) {
            const bool ok = show(mode);
            last_mode = mode;
            screen_since_us = idle_since_us = esp_timer_get_time();
            // Timer-Zyklus mit Kabel: Scan und Bild fertig, Zyklus abschließen.
            if (step == Step::DrawAwake && s_reason == Wake::Timer) close_cycle();
            if (step == Step::DrawAsleep) {
                const bool pending = uxQueueMessagesWaiting(s_events) > 0;
                // Im Timer-Zyklus behandelt die nächste Runde das Ereignis Wake.
                if (!(pending && s_session.background())) {
                    step = s_session.asleep_drawn(sleep_now_s(), ok, pending, powered);
                    if (step == Step::DrawAwake) {  // Mond wieder weg
                        xSemaphoreTake(s_lock, portMAX_DELAY);
                        s_app.invalidate();
                        xSemaphoreGive(s_lock);
                    }
                }
            }
        } else if (had_event) {
            idle_since_us = esp_timer_get_time();
        } else if (s_canvas && may_standby(last_mode, scanning,
                               static_cast<uint32_t>((esp_timer_get_time() - idle_since_us) / 1000))) {
            esp_task_wdt_reset();
            const esp_err_t result = sticky_display_standby();
            warn("Standby", result);
            if (result != ESP_OK) {
                s_retry.failed(now);
                ++s_errors;
            }
        }
        if (step == Step::Sleep) {
            // Ein Druck in diesem Moment verhindert das Einschlafen.
            sleep_wait_ai_release();
            if (uxQueueMessagesWaiting(s_events) == 0) go_to_sleep(next_sleep());
            if (!s_session.background()) {
                s_session.asleep_drawn(sleep_now_s(), true, true, powered);
                xSemaphoreTake(s_lock, portMAX_DELAY);
                s_app.invalidate();  // Mond wieder weg
                xSemaphoreGive(s_lock);
            }
        }
        if (backstop_timer != nullptr && (!s_session.background() || powered)) {
            esp_timer_stop(backstop_timer);
            state.background = 0;
            seal();
            backstop_timer = nullptr;
        }
        // Fehlgeschlagenes Bild im Wachbetrieb neu versuchen.
        if (!s_session.background() && s_retry.take_due(sleep_now_s())) {
            xSemaphoreTake(s_lock, portMAX_DELAY);
            s_app.invalidate();
            xSemaphoreGive(s_lock);
        }
    }
}
