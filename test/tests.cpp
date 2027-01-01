#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "app/app.h"
#include "check.h"
#include "config.h"
#include "history/recorder.h"
#include "power/battery.h"
#include "power/session.h"
#include "power/state.h"
#include "settings/clock.h"
#include "ui/orientation.h"
#include "ui/panel.h"

namespace {

const Mac kA{0x02, 0, 0, 0, 0x8F, 0x21}, kB{0x02, 0, 0, 0, 0x3C, 0xA7};

// Baut ein Werbepaket. MAC-Bytes in den Nutzdaten sind erfunden.
std::vector<uint8_t> advert(const std::vector<uint8_t> &payload, bool uuid)
{
    std::vector<uint8_t> data{2, 0x01, 0x06};
    if (uuid) data.insert(data.end(), {3, 0x03, 0xE5, 0xFE});
    data.insert(data.end(), {uint8_t(payload.size() + 3), 0xFF, 0x59, 0x00});
    data.insert(data.end(), payload.begin(), payload.end());
    return data;
}

mopeka::Result decode(const std::vector<uint8_t> &data, mopeka::Reading &r)
{
    return mopeka::decode(parse_advert(data.data(), data.size()), r);
}

mopeka::Reading reading(float mm, int quality = 3, bool button = false)
{
    mopeka::Reading r{};
    r.model = 0x03;
    r.battery_percent = 90;
    r.quality = quality;
    r.level_mm = mm;
    r.button = button;
    return r;
}

void test_decoder()
{
    mopeka::Reading r{};
    // Aus den Testfällen der Referenz (Modell 0x08), Qualität 3.
    const std::vector<uint8_t> good{0x08, 0x70, 0x43, 0xB6, 0xC3, 0xAA, 0xBB, 0xCC, 0xFA, 0xE3};
    CHECK(decode(advert(good, true), r) == mopeka::Result::Ok);
    CHECK(std::fabs(r.battery_volt - 3.5f) < 0.001f);
    CHECK(r.battery_percent == 100);
    CHECK(r.temperature_c == 27);
    CHECK(!r.button);
    CHECK(r.quality == 3);
    CHECK(static_cast<int>(r.level_mm) == 341);  // Referenz: 341 mm
    // Ohne Service-UUID angenommen, wenn ID, Länge und Modell passen.
    CHECK(decode(advert(good, false), r) == mopeka::Result::Ok);
    // Knopf und Batterie-Grenzen
    CHECK(decode(advert({0x03, 70, 0xC3, 0, 0, 0, 0, 0, 0, 0}, true), r) == mopeka::Result::Ok);
    CHECK(r.button && r.battery_percent == 0 && r.quality == 0);
    // Unbekanntes Modell: nur mit UUID gemeldet.
    std::vector<uint8_t> unknown = good;
    unknown[0] = 0x55;
    CHECK(decode(advert(unknown, true), r) == mopeka::Result::UnknownModel);
    CHECK(decode(advert(unknown, false), r) == mopeka::Result::NotMopeka);
    // Falsche Länge, fremde Kennung, abgeschnittenes Paket
    CHECK(decode(advert({0x03, 1, 2}, true), r) == mopeka::Result::NotMopeka);
    std::vector<uint8_t> other = advert(good, false);
    other[5] = 0x4C;
    CHECK(decode(other, r) == mopeka::Result::NotMopeka);
    std::vector<uint8_t> cut = advert(good, true);
    cut.resize(cut.size() - 1);
    CHECK(decode(cut, r) == mopeka::Result::NotMopeka);
}

void test_percent()
{
    // Abgleich mit der Mopeka-App
    CHECK(std::lround(gas_percent(145, 11)) == 33);
    CHECK(std::lround(gas_percent(261, 5)) == 92);
    for (int size : {11, 5}) {
        CHECK(gas_percent(38, size) == 0 && gas_percent(37, size) == 0 && gas_percent(0, size) == 0);
        CHECK(gas_percent(999, size) == 100);
    }
    CHECK(gas_percent(366, 11) == 100 && gas_percent(365, 11) < 100);
    CHECK(gas_percent(280, 5) == 100 && gas_percent(279, 5) < 100);
    CHECK(signal_bars(-50) == 4 && signal_bars(-65) == 3 && signal_bars(-75) == 2 && signal_bars(-90) == 1);
}

void test_aging_and_bad_quality()
{
    Model m;
    m.settings.assign(kSlot1, kA, 11);
    CHECK(!m.field(kGas1, 0).has);
    m.on_reading(kA, reading(202), -50, 100);
    m.on_reading(kA, reading(0, 0), -50, 200);  // schlechte Messung
    Value v = m.field(kGas1, 200);
    CHECK(v.has && v.value == 50 && v.time_s == 100);
    CHECK(m.field(kGas1, 100 + 4499).has);  // 75 Minuten
    m.on_reading(kA, reading(0, 0), -50, 100 + 4500);
    CHECK(!m.field(kGas1, 100 + 4500).has);  // erst jetzt "--"
    CHECK(!m.field(kWasser, 0).has && !m.field(kAufbau, 0).has);  // keine Beispieldaten

    // "--" nach dem 2,5-fachen Intervall, mindestens 75 Minuten.
    for (const auto &[interval, limit] : {std::pair<int, uint32_t>{5, 4500}, {30, 4500},
                                          {35, 5250}, {120, 18000}}) {
        m.settings.interval_min = static_cast<uint8_t>(interval);
        CHECK(m.settings.stale_s() == limit);
        CHECK(m.field(kGas1, 100 + limit - 1).has && !m.field(kGas1, 100 + limit).has);
    }
}

void test_innen()
{
    Model m;
    float c = 0;
    CHECK(!m.innen_value(0, c) && !m.field(kInnen, 0).has);
    m.on_innen(21.5f, 100);
    CHECK(m.innen_value(100, c) && c == 21.5f);
    CHECK(!m.field(kInnen, 100).has);  // erst mit Zuordnung
    m.settings.set_innen(InnenSource::Sticky);
    CHECK(m.field(kInnen, 100).has && m.field(kInnen, 100 + 4499).has && !m.field(kInnen, 100 + 4500).has);
}

void test_assignment()
{
    Settings s;
    CHECK(s.size[kSlot1] == 11 && s.size[kSlot2] == 5 && s.interval_min == 30);
    s.assign(kSlot1, kA, 11);
    s.assign(kSlot2, kB, 5);
    s.assign(kSlot2, kA, 5);  // umziehen
    CHECK(!s.used[kSlot1] && s.used[kSlot2] && s.mac[kSlot2] == kA);
    CHECK(s.slot_of(kB) == kNoSlot);
    s.set_innen(InnenSource::Sticky);
    s.interval_min = 45;
    uint8_t blob[kSettingsBytes];
    settings_save(s, blob);
    Settings loaded;
    CHECK(settings_load(blob, sizeof(blob), loaded));
    CHECK(!loaded.used[kSlot1] && loaded.used[kSlot2] && loaded.mac[kSlot2] == kA);
    CHECK(loaded.innen == InnenSource::Sticky && loaded.interval_min == 45);
    CHECK(std::memcmp(loaded.generation, s.generation, sizeof(s.generation)) == 0);
    CHECK(!settings_load(blob, 3, loaded));
}

// Die Zuordnung aus v0.3.1 bleibt: 11 kg -> Gas 1, 5 kg -> Gas 2.
void test_old_assignment()
{
    uint8_t old[kSettingsV1Bytes] = {1};
    for (int slot = 0; slot < 2; ++slot) {
        old[1 + slot * 7] = 1;
        std::memcpy(old + 2 + slot * 7, (slot == 0 ? kA : kB).data(), 6);
    }
    Settings s;
    CHECK(settings_load(old, sizeof(old), s));
    CHECK(s.used[kSlot1] && s.mac[kSlot1] == kA && s.size[kSlot1] == 11);
    CHECK(s.used[kSlot2] && s.mac[kSlot2] == kB && s.size[kSlot2] == 5);
    CHECK(s.innen == InnenSource::None && s.interval_min == 30);
}

void test_sizes_and_labels()
{
    for (int slot : {kSlot1, kSlot2}) {
        for (int size : {5, 11}) {
            Model m;
            m.settings.assign(slot, kA, size);
            m.on_reading(kA, reading(202), -50, 1);
            const Value v = m.field(static_cast<FieldId>(gas_field(slot)), 1);
            CHECK(v.has && v.value == gas_percent(202, size));
            CHECK(m.settings.gas_label(slot) == (size == 5 ? "Gas 5 kg" : "Gas 11 kg"));
            CHECK(m.settings.gas_label(1 - slot) == gas_name(1 - slot));  // ohne Sensor
        }
    }
    Settings s;
    s.assign(kSlot1, kA, 11);
    s.assign(kSlot2, kB, 11);  // zwei gleiche
    CHECK(s.gas_label(kSlot1) == "Gas 1" && s.gas_label(kSlot2) == "Gas 2");
    s.assign(kSlot2, kB, 5);
    CHECK(s.gas_label(kSlot1) == "Gas 11 kg" && s.gas_label(kSlot2) == "Gas 5 kg");
}

// Der Verlauf eines Felds beginnt neu, die anderen bleiben.
void test_history_restart_per_field()
{
    Settings s;
    s.assign(kSlot1, kA, 11);
    s.assign(kSlot2, kB, 5);
    const auto gen = [&](int field) { return s.generation[field]; };
    const uint8_t one = gen(kGas1), two = gen(kGas2), innen = gen(kInnen);
    s.assign(kSlot1, kA, 11);  // unverändert
    CHECK(gen(kGas1) == one);
    s.assign(kSlot1, kA, 5);  // andere Größe
    CHECK(gen(kGas1) == one + 1 && gen(kGas2) == two);
    s.remove(kSlot1);
    CHECK(gen(kGas1) == one + 2 && gen(kGas2) == two);
    s.assign(kSlot1, kB, 5);  // Sensor wandert: beide Felder
    CHECK(gen(kGas1) == one + 3 && gen(kGas2) == two + 1);
    s.set_innen(InnenSource::Sticky);
    CHECK(gen(kInnen) == innen + 1 && gen(kGas1) == one + 3);
    s.set_innen(InnenSource::Sticky);
    CHECK(gen(kInnen) == innen + 1);
}

void test_interval_limits()
{
    Settings s;
    for (int i = 0; i < 40; ++i) s.change_interval(-1);
    CHECK(s.interval_min == 5 && !s.change_interval(-1) && s.interval_min == 5);
    for (int i = 0; i < 40; ++i) s.change_interval(1);
    CHECK(s.interval_min == 120 && !s.change_interval(1) && s.interval_s() == 7200);
}

void test_redraw_policy()
{
    RedrawPolicy p;
    CHECK(p.due(10, 1800, 0b01));
    p.drawn(10, 0b01);
    CHECK(!p.due(20, 1800, 0b01));
    CHECK(!p.due(1809, 1800, 0b01));  // nur im Intervall
    CHECK(p.due(1810, 1800, 0b01));
    CHECK(!p.due(309, 300, 0b01) && p.due(310, 300, 0b01));
    CHECK(p.due(20, 1800, 0b11));     // erster Wert sofort
    p.drawn(20, 0b11);
    p.drawn(30, 0b01);                // Feld fällt aus
    CHECK(!p.due(40, 1800, 0b11));    // und kommt wieder: keine zweite Ausnahme
    p.reset_field(1);                 // Neuzuordnung
    CHECK(p.due(40, 1800, 0b11));
}

struct MemoryFlash : HistoryFlash {
    std::vector<uint8_t> data = std::vector<uint8_t>(4 * kSectorBytes, 0xFF);
    size_t size() const override { return data.size(); }
    bool read(size_t o, void *p, size_t n) override { std::memcpy(p, data.data() + o, n); return true; }
    bool broken = false;  // Schreiben schlägt fehl
    bool write(size_t o, const void *p, size_t n) override
    {
        if (broken) return false;
        std::memcpy(data.data() + o, p, n);
        return true;
    }
    bool erase(size_t o) override { std::fill_n(data.begin() + o, kSectorBytes, 0xFF); return true; }
};

struct Rig {
    App app;
    std::vector<uint8_t> buffer = std::vector<uint8_t>(kFrameBytes);
    Canvas canvas{buffer.data(), false};
    DrawMode poll(uint32_t now) { return app.poll(canvas, now, 14 * 3600 + 32 * 60); }
};

void test_boot_and_overview()
{
    Rig r;
    r.app.model.settings.assign(kSlot1, kA, 11);
    r.app.model.settings.assign(kSlot2, kB, 5);
    CHECK(r.poll(1) == DrawMode::None);  // wartet auf Sensoren
    r.app.model.on_reading(kA, reading(175), -50, 2);
    CHECK(r.poll(3) == DrawMode::None);
    CHECK(r.poll(10) == DrawMode::Gray);
    r.app.model.on_reading(kB, reading(140), -50, 12);
    CHECK(r.poll(12) == DrawMode::Gray);  // zweite Flasche: Ausnahme
    r.app.model.on_reading(kB, reading(70), -50, 20);
    CHECK(r.poll(312) == DrawMode::None);  // Änderung erst im Intervall
    CHECK(r.poll(12 + 1800) == DrawMode::Gray);
    r.app.home(1813);
    CHECK(r.poll(1813) == DrawMode::Gray);  // Taste AI sofort
    CHECK(r.app.overview(0, -1).stand == "--:--");
}

// Solange eine Handy-Seite offen ist, schläft das Gerät nicht.
void test_portal_keeps_awake()
{
    Rig r;
    r.app.model.assign_water(kA, 0, "SSBT1A2B");
    r.app.model.on_reading(kA, reading(175), -50, 1);
    r.app.home(100);
    r.poll(100);
    for (const auto &[x, y] : {std::pair<int, int>{340, 760}, {240, 513}, {240, 634}, {240, 742}}) {
        r.app.tap(x, y, 100);
        r.poll(100);
    }
    CHECK(r.app.page() == Page::TankPortal && r.app.busy());
    r.app.home(101);
    CHECK(!r.app.busy());
}

// Tippt auf die Knöpfe der Einstellungen: Zeile 0..5.
void tap_row(Rig &r, int row, uint32_t now) { r.app.tap(240, 393 + row * 60, now); }
constexpr int kRowInnen = 0, kRowAussen = 1, kRowGas1 = 3, kRowBatterien = 5;

void test_assign_flow()
{
    Rig r;
    CHECK(r.poll(0) == DrawMode::Gray);
    r.app.tap(100, 400, 1);  // Gas 1 ohne Sensor: direkt zur Sensorseite
    CHECK(r.poll(1) == DrawMode::Gray && r.app.page() == Page::Gas);
    r.app.tap(240, 730, 2);  // Sensor zuordnen
    CHECK(r.poll(2) == DrawMode::Mono && r.app.scanning());
    r.app.model.on_reading(kA, reading(175), -80, 3);
    r.app.model.on_reading(kB, reading(287, 3, true), -90, 3);
    CHECK(r.poll(5) == DrawMode::Partial);
    CHECK(r.poll(9) == DrawMode::None);  // nichts geändert
    CHECK(r.poll(32) == DrawMode::Partial && !r.app.scanning());
    r.app.tap(240, 280, 33);  // oberste Zeile: gedrückter Knopf, trotz schwächerem Signal
    CHECK(r.poll(33) == DrawMode::Gray && r.app.page() == Page::Size);
    r.app.tap(100, 300, 34);  // 5 kg
    CHECK(r.poll(34) == DrawMode::Gray);
    r.app.tap(240, 730, 35);  // Abbrechen
    r.poll(35);
    CHECK(r.app.page() == Page::List);
    CHECK(!r.app.take_save_request() && !r.app.model.settings.used[kSlot1]);
    r.app.tap(240, 280, 36);
    r.poll(36);
    r.app.tap(100, 300, 36);  // 5 kg auf Gas 1: bleibt auf Gas 1
    r.poll(36);
    r.app.tap(240, 630, 37);  // Zuordnen
    const Settings &s = r.app.model.settings;
    CHECK(r.app.take_save_request() && s.mac[kSlot1] == kB && s.size[kSlot1] == 5 && !s.used[kSlot2]);
    CHECK(r.poll(37) == DrawMode::Gray && r.app.page() == Page::Gas);
    CHECK(r.poll(96) == DrawMode::None);
    CHECK(r.poll(97) == DrawMode::Gray && r.app.page() == Page::Overview);  // 60 s ohne Eingabe
}

// -5/+5: nur Teil-Refresh, gespeichert erst beim Verlassen und nur bei Änderung.
void test_settings_page()
{
    for (int way = 0; way < 4; ++way) {
        Rig r;
        r.poll(0);
        r.app.tap(340, 760, 1);
        CHECK(r.poll(1) == DrawMode::Mono && r.app.page() == Page::Settings);
        r.app.tap(400, 224, 2);  // +5
        CHECK(r.poll(2) == DrawMode::Partial && r.app.model.settings.interval_min == 35);
        CHECK(!r.app.take_save_request());
        if (way == 0) r.app.tap(60, 60, 3);    // Zurück
        if (way == 1) r.app.home(3);           // AI
        if (way == 2) r.poll(62);              // 60 s ohne Eingabe
        if (way == 3) tap_row(r, kRowGas1, 3);  // Sensorzeile
        CHECK(r.app.take_save_request());
    }
    Rig r;
    r.poll(0);
    r.app.tap(340, 760, 1);
    r.poll(1);
    r.app.tap(400, 224, 2);
    r.poll(2);
    r.app.tap(80, 224, 3);  // wieder 30
    r.poll(3);
    r.app.tap(60, 60, 4);
    CHECK(!r.app.take_save_request());  // unverändert
    r.app.model.settings.interval_min = 5;
    r.app.tap(340, 760, 5);
    r.poll(5);
    r.app.tap(340, 760, 5);
    r.poll(5);
    r.app.tap(80, 224, 6);  // an der Grenze passiert nichts
    CHECK(r.poll(6) == DrawMode::None);
    r.app.tap(400, 224, 7);  // die Knöpfe gelten weiter
    CHECK(r.poll(7) == DrawMode::Partial && r.app.model.settings.interval_min == 10);
}

void test_overview_targets_and_back()
{
    Rig r;
    Settings &s = r.app.model.settings;
    r.poll(0);
    const struct { int x, y; Page page; } empty[] = {
        {100, 120, Page::Innen}, {340, 120, Page::Aussen}, {200, 270, Page::Water},
        {100, 400, Page::Gas}, {350, 400, Page::Gas}, {100, 620, Page::Batteries},
        {350, 620, Page::Batteries},
    };
    for (const auto &t : empty) {
        r.app.tap(t.x, t.y, 1);
        CHECK(r.app.page() == t.page);
        r.poll(1);
        r.app.tap(60, 60, 1);  // Sensorseite -> Einstellungen -> Übersicht
        r.poll(1);
        CHECK(r.app.page() == Page::Settings);
        r.app.tap(60, 60, 1);
        r.poll(1);
        CHECK(r.app.page() == Page::Overview);
    }
    s.assign(kSlot1, kA, 11);
    s.set_innen(InnenSource::Sticky);
    r.app.invalidate();
    r.poll(2);
    for (const auto &[x, y] : {std::pair<int, int>{100, 120}, {100, 400}}) {
        r.app.tap(x, y, 3);  // Feld mit Sensor: Verlauf
        r.poll(3);
        CHECK(r.app.page() == Page::History);
        r.app.tap(60, 60, 3);
        r.poll(3);
        CHECK(r.app.page() == Page::Overview);
    }
    r.app.tap(340, 760, 4);
    r.poll(4);
    tap_row(r, kRowAussen, 4);
    CHECK(r.app.page() == Page::Aussen);
    r.poll(4);
    r.app.tap(60, 60, 4);
    r.poll(4);
    tap_row(r, kRowBatterien, 4);
    CHECK(r.app.page() == Page::Batteries);
}

void test_innen_flow()
{
    Rig r;
    r.app.model.on_innen(21.5f, 0);
    r.poll(0);
    r.app.tap(100, 120, 1);
    r.poll(1);
    r.app.tap(240, 730, 2);  // Sensor zuordnen
    r.poll(2);
    CHECK(r.app.page() == Page::InnenList && r.app.scanning());  // sucht Ruuvis
    r.app.tap(60, 60, 2);
    r.poll(2);
    CHECK(r.app.page() == Page::Innen);
    r.app.tap(240, 730, 2);
    r.poll(2);
    r.app.tap(240, 280, 3);  // Sticky
    r.poll(3);
    CHECK(r.app.page() == Page::Innen && r.app.take_save_request());
    CHECK(r.app.model.settings.innen == InnenSource::Sticky);
    r.app.tap(240, 730, 4);  // löschen
    r.poll(4);
    CHECK(r.app.page() == Page::InnenDelete);
    r.app.tap(240, 730, 4);  // Abbrechen
    r.poll(4);
    CHECK(r.app.page() == Page::Innen && !r.app.take_save_request());
    r.app.tap(240, 730, 5);
    r.poll(5);
    r.app.tap(240, 630, 5);  // Löschen
    CHECK(r.app.take_save_request() && r.app.model.settings.innen == InnenSource::None);
}

// Verlaufsseite mit gespeicherten Sätzen, auch nach einem Neustart.
void test_history_page()
{
    MemoryFlash flash;
    const uint32_t local = local_seconds({2026, 12, 26, 14, 32, 0});
    {
        History history;
        history.begin(flash);
        Settings settings;
        settings.assign(kSlot1, kA, 11);
        for (int i = 4; i >= 0; --i) {
            HistoryRecord record;
            record.time_s = local - i * 1800;
            record.set(kGas1, 50.0f + i);
            record.generation[kGas1] = settings.generation[kGas1];
            CHECK(history.append(record));
        }
    }
    History history;  // Neustart
    CHECK(history.begin(flash));
    Rig r;
    r.app.model.settings.assign(kSlot1, kA, 11);
    r.app.set_history(&history);
    r.app.set_local_time(local);
    r.poll(20);
    r.app.tap(100, 400, 21);
    CHECK(r.poll(21) == DrawMode::Gray && r.app.page() == Page::History);
    HistoryView v = r.app.history_view(21, 3600);
    CHECK(v.title == "Gas 11 kg" && v.data.series[0].count == 5 && v.range == 0);
    r.app.tap(350, 690, 22);  // 30 Tage
    CHECK(r.poll(22) == DrawMode::Gray && r.app.history_view(22, 3600).range == 2);
    r.app.tap(350, 690, 23);  // schon gewählt
    CHECK(r.poll(23) == DrawMode::None);
    r.app.model.settings.remove(kSlot1);
    r.app.model.settings.assign(kSlot1, kB, 11);
    CHECK(r.app.history_view(24, 3600).data.series[0].count == 0);  // neuer Sensor
}

void test_paging()
{
    Rig r;
    r.poll(0);
    r.app.tap(350, 400, 1);
    r.poll(1);
    r.app.tap(240, 730, 2);
    r.poll(2);
    for (uint8_t i = 0; i < 5; ++i) r.app.model.on_reading({2, 0, 0, 0, 0, i}, reading(100), -50 - i, 3);
    r.poll(6);
    r.app.down(7);
    CHECK(r.poll(7) == DrawMode::Partial);
    r.app.down(8);
    CHECK(r.poll(8) == DrawMode::None);
    ListView v;
    v.rows.resize(5);
    v.page = 1;
    CHECK(list_footer(v) == "5 Mopeka-Sensoren gefunden · Seite 2/2");
    v.scanning = true;
    v.rows.clear();
    v.page = 0;
    CHECK(list_footer(v) == "Suche läuft …");
}

void test_text_widths()
{
    const auto w = [](int weight, int size, const char *s) { return text_width(font_get(weight, size), s); };
    CHECK(w(600, 80, "-12,5°") <= 216);
    CHECK(w(600, 68, "100") + w(600, 40, " L") <= 214);
    CHECK(117 + w(600, 52, "100") + w(600, 34, " %") < 250);  // bis zur zweiten Flasche
    CHECK(343 + w(600, 52, "100") + w(600, 34, " %") <= 460);
    CHECK(w(600, 58, "14,4") + w(600, 34, " V") <= 186);
    CHECK(286 + w(600, 28, "Einstellungen") <= 450);
    CHECK(112 + w(700, 36, "Sticky-Van") <= 319 - 10);  // bis zum Mond
    CHECK(w(700, 27, "100") + 3 + w(700, 20, "%") <= 66);
    CHECK(font_glyph(font_get(700, 27), '-').codepoint == '-');
    CHECK(font_glyph(font_get(600, 44), 0x2212).codepoint == 0x2212);  // "−"
    CHECK(w(700, 64, "Sticky-Van") <= 432);
    CHECK(w(500, 30, "Einschalten: Taste oben rechts") <= 432);
    CHECK(w(600, 44, "Noch nicht konfiguriert") <= 432);
    CHECK(w(600, 36, "Sensor oder Größe ändern") <= 424);
    CHECK(w(500, 32, "Füllstand mehr. Der bisherige") <= 432);
}

void test_utf8_and_orientation()
{
    const char *s = "Ö°…x";
    CHECK(utf8_next(s) == 0xD6 && utf8_next(s) == 0xB0 && utf8_next(s) == 0x2026 &&
          utf8_next(s) == 'x' && utf8_next(s) == 0);
    for (uint32_t cp : {0xC4u, 0xD6u, 0xDCu, 0xE4u, 0xF6u, 0xFCu, 0xDFu, 0xB0u, 0x25u, 0x2Cu, 0x2Du}) {
        CHECK(font_glyph(font_get(600, 30), cp).codepoint == cp);
    }
    for (bool flip : {false, true}) {
        for (int px : {0, 123, 479}) {
            for (int py : {0, 456, 799}) {
                int x, y, bx, by;
                orientation::to_panel(px, py, flip, x, y);
                CHECK(x >= 0 && x < 800 && y >= 0 && y < 480);
                orientation::to_portrait(x, y, flip, bx, by);
                CHECK(bx == px && by == py);
            }
        }
    }
}

void test_clock()
{
    DateTime t{};
    CHECK(datetime_parse("2026-12-25", "14:32", t) && t.hour == 14 && t.second == 0);
    CHECK(weekday(t) == 5);  // Freitag
    CHECK(datetime_parse("2028-02-29", "23:59:59", t));
    CHECK(!datetime_parse("2026-02-29", "12:00", t));
    CHECK(!datetime_parse("2026-12-25", "24:00", t));
    CHECK(!datetime_parse("25.12.2026", "12:00", t));
    CHECK(!datetime_parse("2026-12-25", "12:00x", t));
}

void test_standby_rule()
{
    CHECK(!may_standby(DrawMode::Partial, false, 100000));  // nie nach Teil-Refresh
    CHECK(!may_standby(DrawMode::Mono, true, 5000));        // nicht während der Suche
    CHECK(!may_standby(DrawMode::Mono, false, 999));
    CHECK(may_standby(DrawMode::Mono, false, 1000));
    CHECK(may_standby(DrawMode::Gray, false, 1000));
}

void test_panel_retry()
{
    PanelRetry r;
    CHECK(!r.needs_reset() && !r.take_due(0));
    r.failed(100);  // 1. Versuch gescheitert
    CHECK(r.needs_reset() && r.take_due(100) && !r.take_due(100));
    r.failed(108);  // 2.
    CHECK(r.take_due(108));
    r.failed(116);  // 3.: jetzt Pause
    CHECK(!r.take_due(116) && !r.take_due(145) && r.take_due(146));
    r.failed(154);
    CHECK(!r.take_due(183) && r.take_due(184) && r.needs_reset());
    r.succeeded();
    CHECK(!r.needs_reset() && !r.take_due(1000));
    r.failed(2000);
    CHECK(r.take_due(2000));  // danach wieder sofort
}

// Die Liste (Panel bleibt nach Teil-Refresh unter Spannung) endet ohne Eingabe
// immer in der Graustufen-Übersicht, auch aus der Bestätigung heraus.
void test_list_is_left_without_input()
{
    Rig r;
    r.poll(0);
    r.app.tap(100, 400, 1);
    r.poll(1);
    r.app.tap(240, 730, 2);
    CHECK(r.poll(2) == DrawMode::Mono);
    for (uint32_t t = 3; t < 62; ++t) {
        r.app.model.on_reading(kA, reading(100 + t), -60, t);
        r.poll(t);
    }
    CHECK(r.app.page() == Page::List);
    CHECK(r.poll(62) == DrawMode::Gray && r.app.page() == Page::Overview);
}

// Bringt die App auf die gewünschte Seite (Gas 1).
void go_to(Rig &r, Page page)
{
    r.app.model.settings.assign(kSlot1, kA, 11);
    r.app.model.on_reading(kA, reading(175), -50, 0);
    r.app.take_save_request();  // einmal für die gelernte Bauart
    r.poll(10);
    if (page == Page::Overview) return;
    r.app.tap(340, 760, 11);
    r.poll(11);
    if (page == Page::Settings) return;
    tap_row(r, page == Page::Innen || page == Page::InnenList ? kRowInnen : kRowGas1, 11);
    r.poll(11);
    if (page == Page::Gas || page == Page::Innen) return;
    if (page == Page::Delete || page == Page::InnenList) {
        r.app.tap(240, 730, 12);  // Zuordnung löschen bzw. Sensor zuordnen
        r.poll(12);
        return;
    }
    r.app.tap(240, 630, 12);  // Sensor oder Größe ändern
    r.app.model.on_reading(kB, reading(140, 3, true), -50, 12);
    r.poll(13);
    if (page == Page::List) return;
    r.poll(16);
    r.app.tap(240, 280, 17);
    r.poll(17);
}

void test_home_from_every_page()
{
    for (Page page : {Page::Overview, Page::Settings, Page::Gas, Page::List, Page::Size, Page::Delete,
                      Page::Innen, Page::InnenList}) {
        Rig r;
        go_to(r, page);
        CHECK(r.app.page() == page);
        r.app.home(20);
        CHECK(!r.app.scanning());  // Suche beendet, Scan wieder passiv
        // Schon wartende Berührungen treffen die alten Knöpfe nicht mehr.
        r.app.tap(240, 630, 20);
        r.app.tap(240, 730, 20);
        CHECK(r.poll(20) == DrawMode::Gray && r.app.page() == Page::Overview);
        CHECK(!r.app.take_save_request());
        CHECK(r.app.model.settings.used[kSlot1] && r.app.model.settings.mac[kSlot1] == kA);
        CHECK(r.poll(21) == DrawMode::None);  // nur ein Aufbau
    }
}

// Der Befehl "zeit" zeichnet neu, wechselt die Seite nicht und verlängert nichts.
void test_redraw_keeps_page()
{
    Rig r;
    go_to(r, Page::Gas);
    r.app.invalidate();
    CHECK(r.poll(50) == DrawMode::Gray && r.app.page() == Page::Gas);
    CHECK(r.poll(71) == DrawMode::Gray && r.app.page() == Page::Overview);  // 60 s nach dem Antippen
}

// Beide Flaschen zugeordnet, Rückfrage "Löschen?" für Gas 1 offen.
void ask_delete(Rig &r)
{
    r.app.model.settings.assign(kSlot2, kB, 5);
    r.app.model.on_reading(kB, reading(140), -60, 0);
    go_to(r, Page::Delete);
    CHECK(r.app.page() == Page::Delete);
}

bool both_assigned(const Rig &r)
{
    const Settings &s = r.app.model.settings;
    return s.used[kSlot1] && s.mac[kSlot1] == kA && s.used[kSlot2] && s.mac[kSlot2] == kB;
}

void test_delete_cancel()
{
    for (int way = 0; way < 3; ++way) {
        Rig r;
        ask_delete(r);
        if (way == 0) r.app.tap(240, 730, 20);  // Abbrechen
        if (way == 1) r.app.tap(60, 60, 20);    // Zurück
        const uint32_t now = way == 2 ? 72 : 20;  // 60 s ohne Eingabe
        CHECK(r.poll(now) == DrawMode::Gray);
        CHECK(r.app.page() == (way == 2 ? Page::Overview : Page::Gas));
        CHECK(both_assigned(r) && !r.app.take_save_request());
    }
}

void test_delete_and_reassign()
{
    Rig r;
    ask_delete(r);
    r.app.tap(240, 630, 20);  // Löschen
    CHECK(r.app.take_save_request());
    const Settings &s = r.app.model.settings;
    CHECK(!s.used[kSlot1] && s.used[kSlot2] && s.mac[kSlot2] == kB && s.size[kSlot1] == 11);

    CHECK(r.poll(20) == DrawMode::Gray && r.app.page() == Page::Gas);  // "ohne Sensor"
    CHECK(!r.app.overview(20, -1).gas[kSlot1].assigned);
    r.app.tap(240, 630, 21);  // hier liegt kein Knopf
    CHECK(r.poll(21) == DrawMode::None);
    r.app.tap(240, 730, 22);  // Sensor zuordnen
    CHECK(r.poll(22) == DrawMode::Mono && r.app.scanning());
    r.app.model.on_reading(kA, reading(175, 3, true), -50, 23);
    r.poll(25);
    r.app.tap(240, 280, 26);  // gelöschter Sensor, wieder wählbar
    CHECK(r.poll(26) == DrawMode::Gray && r.app.page() == Page::Size);
    r.app.tap(240, 630, 27);  // Zuordnen (bisherige Größe vorgewählt)
    CHECK(r.app.take_save_request() && both_assigned(r) && s.size[kSlot1] == 11);
}

// Zugeordnet, aber ohne Empfang: Sensorseite mit beiden Knöpfen.
void test_assigned_without_reception()
{
    Rig r;
    r.app.model.settings.assign(kSlot1, kA, 11);
    r.poll(100);
    r.app.tap(340, 760, 101);
    r.poll(101);
    tap_row(r, kRowGas1, 101);
    r.poll(101);
    r.app.tap(240, 730, 102);  // Zuordnung löschen
    r.poll(102);
    CHECK(r.app.page() == Page::Delete);
}

void test_gas_hit_areas()
{
    const struct { int x, y; Page page; } cases[] = {
        {24, 349, Page::Gas},       {249, 520, Page::Gas},      {250, 349, Page::Gas},
        {455, 520, Page::Gas},      {100, 344, Page::Water}, {100, 525, Page::Batteries},
        {456, 400, Page::Overview}, {214, 724, Page::Settings}, {479, 799, Page::Settings},
        {213, 760, Page::Overview}, {240, 30, Page::Overview},
    };
    for (const auto &c : cases) {
        Rig r;
        r.poll(0);
        r.app.tap(c.x, c.y, 1);
        CHECK(r.app.page() == c.page);
    }
}

void test_battery_percent()
{
    CHECK(battery_shown_percent(87, 7500, 6500) == 87);
    CHECK(battery_shown_percent(10, 7500, 750) == 5);
    CHECK(battery_shown_percent(19, 7500, 9000) == 20);
    CHECK(battery_shown_percent(19, 7500, 400) == 0);
    CHECK(battery_shown_percent(10, 750, 75) == 10);  // unbekanntes Profil
    CHECK(battery_shown_percent(10, 7500, -1) == 10);
    CHECK(battery_shown_percent(-1, 7500, 1000) == -1);
    CHECK(battery_shown_percent(101, 7500, 1000) == -1);
}

// Kabel und "unter 20 %" zeichnen sofort, der Prozentwert allein nie.
void test_power_triggers_redraw()
{
    Rig r;
    r.app.set_power(false, 50);
    CHECK(r.poll(20) == DrawMode::Gray);
    r.app.set_power(false, 20);
    CHECK(r.poll(21) == DrawMode::None);
    r.app.set_power(false, 19);
    CHECK(r.poll(22) == DrawMode::Gray);
    r.app.set_power(false, 5);
    CHECK(r.poll(23) == DrawMode::None);
    r.app.set_power(true, 5);  // eingesteckt
    CHECK(r.poll(24) == DrawMode::Gray);
    r.app.set_power(false, 5);  // abgezogen
    CHECK(r.poll(25) == DrawMode::Gray);
    r.app.set_power(false, -1);
    CHECK(r.poll(26) == DrawMode::Gray);  // nicht lesbar: kein "!"
}

// Werte überleben mehrere Schlafzyklen und altern dabei mit.
void test_age_over_cycles()
{
    PersistState state;
    state_reset(state);
    Model first;
    first.settings.assign(kSlot1, kA, 11);
    first.on_reading(kA, reading(175), -50, 100);
    uint32_t now = 100;
    for (int cycle = 0; cycle < 3; ++cycle) {
        first.remember(state.sensors, state.shunt);
        state_seal(state, now);
        now += 30 * 60;
        CHECK(state_valid(state, now));
        Model woken;
        woken.settings.assign(kSlot1, kA, 11);
        woken.recall(state.sensors, state.shunt);
        const Value v = woken.field(kGas1, now);
        CHECK(v.has == (now - 100 < 75 * 60));
        CHECK(!woken.measured_since(now));  // alter Wert zählt nicht als neu
        first = woken;
    }
    Model other;  // Zuordnung inzwischen gelöscht
    other.recall(state.sensors, state.shunt);
    CHECK(other.find(kA) == nullptr && other.measured_since(0));
}

void test_rtc_memory()
{
    PersistState state;
    std::memset(&state, 0xA5, sizeof(state));  // Zufallsinhalt nach dem Einschalten
    CHECK(!state_valid(state, 1000));
    state_reset(state);
    state_seal(state, 500);
    CHECK(state_valid(state, 500) && state_valid(state, 9000));
    CHECK(!state_valid(state, 499));  // Zeit rückwärts
    state.sensors[0].value = 1;    // verändert, nicht versiegelt
    CHECK(!state_valid(state, 500));
}

void test_cycle_log()
{
    CycleLog log{};
    for (int i = 0; i < 53; ++i) {
        CycleRecord r{26, 12, 25, 14, 0, 0, static_cast<uint8_t>(Wake::Timer), 0,
                      static_cast<uint16_t>(100 + i), 2, 2, 87, static_cast<uint16_t>(6000 - i), {}, {}};
        log.add(r);
    }
    CHECK(log.count == 50 && log.total == 53 && log.at(0).awake_ds == 103 && log.at(49).awake_ds == 152);
    const std::string text = format_log(log);
    CHECK(text.find("Summe: 50 Zyklen (53 seit Kaltstart), 637.5 s wach, 0 Fehler") != std::string::npos);
    CHECK(text.find("Mittel Timer: 12.8 s wach (50 Zyklen)") != std::string::npos);
    CHECK(text.find("Akku: 599.7 -> 594.8 mAh") != std::string::npos);
}

void test_log_saved_once_per_battery_phase()
{
    PersistState state;
    state_reset(state);
    CHECK(!state_note_power(state, true));   // noch keine Akkuphase
    CHECK(!state_note_power(state, false));
    state.log.add({});
    CHECK(!state_note_power(state, false));
    CHECK(state_note_power(state, true));    // eingesteckt: einmal sichern
    CHECK(!state_note_power(state, true));
    state.log.add({});
    CHECK(!state_note_power(state, true));   // Zyklen am Kabel sichern nichts
    state_note_power(state, false);
    CHECK(state_note_power(state, true));    // nächste Akkuphase
    PersistState empty;
    state_reset(empty);
    state_note_power(empty, false);
    CHECK(!state_note_power(empty, true));   // leeres Protokoll überschreibt nichts
}

void test_sleep_test_counter()
{
    TestRun t{};
    CHECK(t.on_wake(Wake::Timer) == Wake::Timer && !t.active);
    t.begin(60, 2, false);
    CHECK(t.on_wake(Wake::Timer) == Wake::Timer && t.active && t.remaining == 1);
    CHECK(t.on_wake(Wake::Timer) == Wake::Timer && t.active && t.remaining == 0);
    CHECK(t.on_wake(Wake::Timer) == Wake::Timer && !t.active);  // danach normaler Betrieb
    t.begin(60, 5, false);
    CHECK(t.on_wake(Wake::Button) == Wake::Button && !t.active);  // AI bricht ab
    t.begin(60, 1, true);
    CHECK(t.on_wake(Wake::Timer) == Wake::Button && t.active);
    t.abort();
    CHECK(!t.active && t.on_wake(Wake::Timer) == Wake::Timer);
}

SessionInput input(uint32_t now, bool complete = false, bool external = false)
{
    return {now, external, 0, false, complete, false};
}

void test_session_timer()
{
    Session s;
    s.start(Wake::Timer, 1000);
    CHECK(s.background());
    CHECK(s.step(input(1000)) == Step::None);
    CHECK(s.step(input(1012, true)) == Step::DrawAsleep);  // früher Abbruch
    CHECK(s.asleep_drawn(1014, true, false, false) == Step::Sleep);

    s.start(Wake::Timer, 1000);
    CHECK(s.step(input(1039)) == Step::None);
    CHECK(s.step(input(1040)) == Step::DrawAsleep);  // höchstens 40 s
    CHECK(s.asleep_drawn(1042, false, false, false) == Step::DrawAsleep);
    CHECK(s.asleep_drawn(1044, false, false, false) == Step::DrawAsleep);
    CHECK(s.asleep_drawn(1046, false, false, false) == Step::Sleep);  // drei Versuche

    s.start(Wake::Timer, 1000);
    CHECK(s.step(input(1090)) == Step::Sleep);  // 90-s-Grenze

    s.start(Wake::Timer, 1000);
    SessionInput cold = input(1005, true);
    cold.frost = true;
    CHECK(s.step(cold) == Step::Sleep);  // unter 0 Grad nicht zeichnen

    s.start(Wake::Timer, 1000);  // mit Kabel: wach bleiben
    CHECK(s.step(input(1005, true, true)) == Step::DrawAwake && !s.background());
    CHECK(s.step(input(2000, true, true)) == Step::None);
}

void test_session_ai()
{
    Session s;
    s.start(Wake::Button, 100);
    CHECK(s.holding());
    SessionInput cold = input(100);
    cold.frost = true;
    CHECK(s.step(cold) == Step::DrawAwake);  // nach AI auch bei Frost
    CHECK(s.step(input(105)) == Step::None);
    CHECK(s.step(input(110)) == Step::DrawIfChanged && !s.holding());
    CHECK(s.step(input(159)) == Step::None);
    SessionInput last = input(160);
    last.frost = true;
    CHECK(s.step(last) == Step::DrawAsleep);  // letztes Bild auch bei Frost

    // AI während des letzten Bildaufbaus: wach bleiben, Mond wieder weg.
    CHECK(s.asleep_drawn(162, true, true, false) == Step::DrawAwake);
    CHECK(s.step(input(221)) == Step::None);
    CHECK(s.step(input(222)) == Step::DrawAsleep);
    CHECK(s.asleep_drawn(224, true, false, false) == Step::Sleep);

    s.start(Wake::Timer, 300);  // AI während eines Timer-Zyklus
    CHECK(s.ai_during_background(303) == Step::DrawAwake && !s.background());
    CHECK(s.step(input(305, true)) == Step::DrawIfChanged);
    CHECK(s.step(input(362)) == Step::None);
    CHECK(s.step(input(363)) == Step::DrawAsleep);
    CHECK(s.ai_during_background(364) == Step::None);
}

void test_session_awake()
{
    Session s;
    s.start(Wake::Cold, 0);
    CHECK(s.step(input(59)) == Step::None);
    SessionInput typed = input(70);
    typed.last_input_s = 30;
    CHECK(s.step(typed) == Step::None);  // 60 s ab der letzten Eingabe
    SessionInput searching = input(200);
    searching.scanning = true;
    CHECK(s.step(searching) == Step::None);  // nie während der Suche
    CHECK(s.step(input(500, false, true)) == Step::None);   // am Kabel nie
    CHECK(s.step(input(1000, false, true)) == Step::None);
    CHECK(s.step(input(1001)) == Step::None);   // abgezogen: neue Frist
    CHECK(s.step(input(1060)) == Step::None);
    CHECK(s.step(input(1061)) == Step::DrawAsleep);
    CHECK(s.asleep_drawn(1063, true, false, true) == Step::DrawAwake);  // eingesteckt
}

void test_show_overview()
{
    Rig r;
    r.app.model.settings.assign(kSlot1, kA, 11);
    r.app.model.on_reading(kA, reading(175), -50, 100);
    r.app.begin(1000);
    r.app.set_power(false, 80);
    r.app.hold_auto_redraw(true);
    CHECK(r.app.show_overview(r.canvas, 1000, 3600, false) == DrawMode::Gray);
    CHECK(!r.app.overview_changed(1001, 3600));
    CHECK(r.app.overview_changed(1001, 3660));  // anderer "Stand"
    r.app.model.on_reading(kA, reading(70), -50, 1002);
    CHECK(r.app.overview_changed(1002, 3600) && r.poll(1400) == DrawMode::None);  // angehalten
    r.app.tap(100, 440, 1401);
    r.poll(1401);
    CHECK(r.app.page() == Page::History && !r.app.overview_changed(1402, 3660));
}

// Fälligkeit der Sätze, fehlende Werte, "schlaf test" und ungültige Uhr.
void test_recorder()
{
    MemoryFlash flash;
    History history;
    history.begin(flash);
    Model m;
    m.settings.assign(kSlot1, kA, 11);
    m.settings.set_innen(InnenSource::Sticky);
    const uint32_t local = 800000000;
    HistoryRecord last;
    Recorder rec;
    rec.start(1000, 0);
    m.on_innen(20, 1000);
    CHECK(!rec.poll(history, m, 1000, local, true, true));    // schlaf test
    CHECK(!rec.poll(history, m, 1000, 0, false, true));       // Uhr ungültig
    CHECK(!rec.poll(history, m, 1001, local, false, false));  // wartet auf Gas
    m.on_reading(kA, reading(202), -50, 1005);
    CHECK(rec.poll(history, m, 1005, local + 5, false, false) && rec.record_s() == 1005);
    CHECK(history.last(last) && last.has(kGas1) && last.has(kInnen) && !last.has(kAussen));
    CHECK(!rec.poll(history, m, 1200, local + 200, false, true));  // noch kein Intervall um

    // Nächster Zyklus nach dem Schlaf: ohne Empfang nach 40 s "fehlt".
    rec.start(2800, rec.record_s());
    m.on_innen(21, 2800);
    CHECK(!rec.poll(history, m, 2800, local + 1800, false, false));
    CHECK(!rec.poll(history, m, 2839, local + 1839, false, false));
    CHECK(rec.poll(history, m, 2840, local + 1840, false, false));
    CHECK(history.last(last) && last.has(kInnen) && !last.has(kGas1));  // alter Wert zählt nicht

    // Uhr zurückgestellt: sofort wieder fällig.
    rec.start(2900, rec.record_s());
    m.on_reading(kA, reading(202), -50, 2901);
    m.on_innen(21, 2901);
    CHECK(rec.poll(history, m, 2902, local - 1000, false, false));
}

std::string tick_labels(const std::vector<TimeTick> &ticks)
{
    std::string out;
    for (const TimeTick &t : ticks) out += t.label + "|";
    return out;
}

// Die Markierungen stehen bei den echten Zeitpunkten, nichts überlappt.
void test_time_axis()
{
    const DateTime times[] = {{2026, 12, 27, 11, 35, 0}, {2026, 12, 27, 0, 0, 0},
                              {2026, 12, 27, 23, 59, 0}, {2027, 1, 3, 11, 35, 0}};
    for (const DateTime &when : times) {
        const uint32_t now = local_seconds(when);
        for (uint32_t span : kRangeS) {
            const auto ticks = time_ticks(now, span);
            int right = 0;
            bool unit = false;
            for (const TimeTick &t : ticks) {
                const uint32_t at = now - span + static_cast<uint32_t>(static_cast<uint64_t>(t.x - 82) * span / 364);
                const uint32_t step = span == kRangeS[0] ? 21600 : 86400;
                const uint32_t pixel = span / 364 + 2;    // Rundung auf Bildpunkte
                CHECK(t.x >= 82 && t.x <= 446 && (at + pixel) % step <= pixel);
                if (t.label.empty()) continue;
                const int w = text_width(font_get(500, 24), t.label.c_str());
                CHECK(t.x - w / 2 >= 8 && t.x + w / 2 <= 472 && t.x - w / 2 > right);
                right = t.x + w / 2;
                unit = unit || t.label.find("Uhr") != std::string::npos;
            }
            CHECK(unit == (span == kRangeS[0]));
        }
    }
    const uint32_t noon = local_seconds(times[0]);
    CHECK(tick_labels(time_ticks(noon, kRangeS[0])) == "12 Uhr|18|0|6 Uhr|");
    CHECK(tick_labels(time_ticks(noon, kRangeS[1])) == "21.|22.|23.|24.|25.|26.|27.|");
    CHECK(tick_labels(time_ticks(noon, kRangeS[2])) == "7.12.|17.12.|27.12.|");
    CHECK(time_ticks(noon, kRangeS[0])[3].x < 370);  // 6 Uhr, nicht am rechten Rand
    CHECK(tick_labels(time_ticks(local_seconds(times[1]), kRangeS[0])) == "0 Uhr|6|12|18|0 Uhr|");
    CHECK(tick_labels(time_ticks(local_seconds(times[2]), kRangeS[0])).find("0 Uhr|6|12|18") == 0);
    CHECK(tick_labels(time_ticks(local_seconds(times[3]), kRangeS[1])) == "28.|29.|30.|31.|1.|2.|3.|");
    CHECK(tick_labels(time_ticks(local_seconds(times[3]), kRangeS[2])) == "14.12.|24.12.|3.1.|");
    CHECK(time_ticks(0, kRangeS[0]).empty());
}

// Geschlafen wird bis zum nächsten fälligen Satz.
void test_sleep_duration()
{
    MemoryFlash flash;
    History history;
    history.begin(flash);
    Model m;
    m.settings.set_innen(InnenSource::Sticky);
    const uint32_t local = 800000000;
    Recorder rec;
    rec.start(1000, 0);
    CHECK(sleep_until_record(nullptr, local, 1800) == 1800);  // noch kein Satz
    m.on_innen(20, 1000);
    CHECK(rec.poll(history, m, 1010, local, false, false));
    // Normaler Timer-Zyklus: 20 s nach dem Satz, plus 1 % für die Schlafuhr.
    CHECK(rec.before_sleep(history, m, 1030, local + 20) == 1797);
    CHECK(rec.before_sleep(history, m, 1130, local + 120) == 1696);  // AI kurz nach dem Satz
    CHECK(rec.before_sleep(history, m, 2690, local + 1680) == 121);  // AI kurz vor dem nächsten
    CHECK(rec.record_s() == 1010);
    CHECK(rec.before_sleep(history, m, 1030, 0) == 1800);              // Uhr ungültig
    // Inzwischen fällig: wird vor dem Schlafen noch geschrieben.
    m.on_innen(20, 2745);
    CHECK(rec.before_sleep(history, m, 2750, local + 1740) == 1800 && rec.record_s() == 2750);
    // Geändertes Intervall.
    m.settings.interval_min = 120;
    CHECK(rec.before_sleep(history, m, 2850, local + 1840) == 7171);
    m.settings.interval_min = 5;
    CHECK(rec.before_sleep(history, m, 2850, local + 1840) == 202);
    CHECK(sleep_until_record(nullptr, local, 300) == 300);
    HistoryRecord last;
    last.time_s = local;
    CHECK(sleep_until_record(&last, local + 239, 300) == 61);
    CHECK(sleep_until_record(&last, local + 240, 300) == 300);  // schon fällig
    CHECK(sleep_until_record(&last, local - 3600, 300) == 300);  // Uhr zurückgestellt

    // Schreiben schlägt fehl: keine Folge kurzer Schlafphasen.
    m.settings.interval_min = 30;
    flash.broken = true;
    for (int i = 0; i < 3; ++i) {
        const uint32_t later = 1800 * (i + 2);
        m.on_innen(20, 1000 + later);
        CHECK(rec.before_sleep(history, m, 1000 + later, local + later) == 1800);
    }
}

}  // namespace

void test_history();  // history_tests.cpp
void test_radio();    // radio_tests.cpp
void test_links();    // link_tests.cpp
void test_zone();     // zone_tests.cpp
void test_standard(); // standard_tests.cpp

int main()
{
    test_history();
    test_radio();
    test_links();
    test_zone();
    test_standard();
    test_decoder();
    test_percent();
    test_aging_and_bad_quality();
    test_assignment();
    test_redraw_policy();
    test_boot_and_overview();
    test_innen();
    test_old_assignment();
    test_sizes_and_labels();
    test_history_restart_per_field();
    test_interval_limits();
    test_portal_keeps_awake();
    test_assign_flow();
    test_settings_page();
    test_overview_targets_and_back();
    test_innen_flow();
    test_history_page();
    test_recorder();
    test_time_axis();
    test_sleep_duration();
    test_paging();
    test_text_widths();
    test_utf8_and_orientation();
    test_clock();
    test_standby_rule();
    test_panel_retry();
    test_list_is_left_without_input();
    test_home_from_every_page();
    test_redraw_keeps_page();
    test_delete_cancel();
    test_delete_and_reassign();
    test_assigned_without_reception();
    test_gas_hit_areas();
    test_battery_percent();
    test_power_triggers_redraw();
    test_age_over_cycles();
    test_rtc_memory();
    test_cycle_log();
    test_log_saved_once_per_battery_phase();
    test_sleep_test_counter();
    test_session_timer();
    test_session_ai();
    test_session_awake();
    test_show_overview();
    std::printf("%d Prüfungen, %d Fehler\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
