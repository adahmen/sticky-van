// Ruuvi, SmartShunt, Schlüsseleingabe, Warteregel, Seitenwechsel und Testmodus.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "app/app.h"
#include "check.h"
#include "config.h"
#include "portal/portal.h"
#include "selftest/selftest.h"
#include "power/session.h"
#include "power/state.h"
#include "sim/sim.h"
#include "ui/version_label.h"

namespace {

using Bytes = std::vector<uint8_t>;

const Mac kWarm{0x02, 0, 0, 0, 0x4C, 0x1E}, kCold{0x02, 0, 0, 0, 0xB7, 0x2A},
    kShunt{0x02, 0, 0, 0, 0x7D, 0x30}, kGas{0x02, 0, 0, 0, 0x8F, 0x21};

Bytes hex(const std::string &text)
{
    Bytes out;
    for (size_t i = 0; i + 1 < text.size(); i += 2) {
        out.push_back(static_cast<uint8_t>(std::stoi(text.substr(i, 2), nullptr, 16)));
    }
    return out;
}

Bytes advertisement(uint16_t company, const Bytes &payload)
{
    Bytes data{2, 0x01, 0x06, uint8_t(payload.size() + 3), 0xFF, uint8_t(company), uint8_t(company >> 8)};
    data.insert(data.end(), payload.begin(), payload.end());
    return data;
}

Advert with_payload(int company, const Bytes &payload)
{
    Advert a;
    a.company = company;
    a.payload = payload.data();
    a.length = payload.size();
    return a;
}

bool near(float a, float b) { return std::fabs(a - b) < 0.0006f; }

// Testvektoren der Ruuvi-Dokumentation; die MAC in den letzten 6 Bytes ist
// durch eine erfundene ersetzt.
const std::string kFakeMac = "020000000001";

ruuvi::Result ruuvi_decode(const Bytes &payload, ruuvi::Reading &r)
{
    return ruuvi::decode(with_payload(ruuvi::kCompanyId, payload), r);
}

void test_ruuvi_vectors()
{
    ruuvi::Reading r;
    CHECK(ruuvi_decode(hex("0512FC5394C37C0004FFFC040CAC364200CD" + kFakeMac), r) == ruuvi::Result::Ok);
    CHECK(r.has_temperature && near(r.temperature_c, 24.3f));
    CHECK(r.has_humidity && near(r.humidity, 53.49f));
    CHECK(r.has_battery && near(r.battery_volt, 2.977f) && r.tx_power_dbm == 4);
    CHECK(ruuvi_decode(hex("057FFFFFFEFFFE7FFF7FFF7FFFFFDEFEFFFE" + kFakeMac), r) == ruuvi::Result::Ok);
    CHECK(near(r.temperature_c, 163.835f) && near(r.humidity, 163.835f) && near(r.battery_volt, 3.646f));
    CHECK(ruuvi_decode(hex("058001000000008001800180010000000000" + kFakeMac), r) == ruuvi::Result::Ok);
    CHECK(near(r.temperature_c, -163.835f) && near(r.humidity, 0) && near(r.battery_volt, 1.6f));
    CHECK(ruuvi_decode(hex("058000FFFFFFFF800080008000FFFFFFFFFFFFFFFFFFFFFF"), r) == ruuvi::Result::Ok);
    CHECK(!r.has_temperature && !r.has_humidity && !r.has_battery);
    CHECK(ruuvi_decode(hex("0512FC5394"), r) == ruuvi::Result::TooShort);
    CHECK(ruuvi_decode(hex("03291A1ECE1EFC18F94202CA0B53"), r) == ruuvi::Result::OtherFormat);
    CHECK(ruuvi::decode(with_payload(0x0059, hex("05")), r) == ruuvi::Result::NotRuuvi);

    // Andere Formate werden je Sensor nur einmal gemeldet und nicht angezeigt.
    Model m;
    const Bytes old = advertisement(ruuvi::kCompanyId, hex("03291A1ECE1EFC18F94202CA0B53"));
    CHECK(m.receive(kWarm, old.data(), old.size(), -50, 1).what == Received::OtherRuuviFormat);
    CHECK(m.receive(kWarm, old.data(), old.size(), -50, 2).what == Received::Ignored);
    CHECK(m.find(kWarm) == nullptr);
    // Zu kurze und kaputte Pakete.
    for (const Bytes &broken : {Bytes{}, Bytes{30, 0xFF, 0x99}, Bytes{2, 0xFF, 0x99},
                                advertisement(ruuvi::kCompanyId, {5, 1, 2}),
                                advertisement(victron::kCompanyId, hex("100289a302b040"))}) {
        CHECK(m.receive(kCold, broken.data(), broken.size(), -50, 3).what == Received::Ignored);
    }
}

// Testdaten aus tests/test_battery_monitor.py von github.com/keshavdv/victron-ble
// (gemeinfrei).
const char *kPacket = "100289a302b040af925d09a4d89aa0128bdef48c6298a9";

void test_victron_vectors()
{
    const victron::Key &key = sim::kPublicTestKey;
    victron::Reading r{};
    const Bytes packet = hex(kPacket);
    CHECK(victron::decode(with_payload(victron::kCompanyId, packet), key, r) == victron::Result::Ok);
    CHECK(r.has_voltage && near(r.voltage, 12.53f) && r.has_current && r.current_a == 0);
    CHECK(r.has_soc && near(r.soc, 50.0f) && near(r.consumed_ah, -50.0f));
    CHECK(!r.has_ttg && r.alarm == 0 && r.aux == victron::Aux::Off && !r.has_starter);

    const auto record = [](const char *text) {
        const Bytes data = hex(text);
        return victron::parse_record(data.data(), data.size());
    };
    r = record("ffffe6040000feff000000000080feac");
    CHECK(r.aux == victron::Aux::Starter && r.has_starter && near(r.starter, -0.02f) && near(r.voltage, 12.54f));
    r = record("ffffe6040000feff010000000080fe0c");
    CHECK(r.aux == victron::Aux::Midpoint && !r.has_starter);
    r = record("ffffe6040000ffff020000000080fede");
    CHECK(r.aux == victron::Aux::Temperature && !r.has_starter);
    r = record("ffffe50400000000030000f40140df03");
    CHECK(r.aux == victron::Aux::Off && near(r.soc, 50.0f));
    // Ungültige Werte: Restlaufzeit, Spannung, Starter, Strom, Ladestand.
    r = record("ffffff7f0000ff7ffcffff0000f0ff");
    CHECK(!r.has_ttg && !r.has_voltage && !r.has_starter && !r.has_current && !r.has_soc);
    CHECK(!victron::plausible(r));

    CHECK(victron::decode(with_payload(victron::kCompanyId, hex("100289a302bb01af129087600b9b97bc2c32867c8238da")),
                          victron::Key{0xff, 0xff}, r) == victron::Result::WrongKey);
    victron::Key other = key;
    other[5] ^= 1;  // erstes Byte passt, der Rest nicht
    CHECK(victron::decode(with_payload(victron::kCompanyId, packet), other, r) != victron::Result::Ok);
    Bytes cut(packet.begin(), packet.begin() + 22);
    CHECK(victron::decode(with_payload(victron::kCompanyId, cut), key, r) == victron::Result::TooShort);
    CHECK(victron::decode(with_payload(victron::kCompanyId, hex("100289")), key, r) == victron::Result::NotVictron);
    Bytes solar = packet;
    solar[4] = 0x01;
    CHECK(victron::decode(with_payload(victron::kCompanyId, solar), key, r) == victron::Result::OtherRecord);
    Model m;  // nur Batteriemonitore werden angeboten
    const Bytes advert = advertisement(victron::kCompanyId, solar);
    CHECK(m.receive(kShunt, advert.data(), advert.size(), -50, 1).what == Received::Ignored && !m.find(kShunt));
}

void feed(Model &m, uint32_t now, uint16_t counter = 7)
{
    for (const sim::Packet &p : sim::packets(counter)) m.receive(p.mac, p.data.data(), p.data.size(), p.rssi, now);
}

// Ein SmartShunt-Paket mit frei gewählten entschlüsselten Bytes.
Bytes shunt_advert(const Bytes &record, const victron::Key &key)
{
    Bytes cipher = record;
    victron::crypt(key, 1, cipher.data(), cipher.size());
    Bytes payload = hex("100289a3020100");
    payload.push_back(key[0]);
    payload.insert(payload.end(), cipher.begin(), cipher.end());
    return advertisement(victron::kCompanyId, payload);
}

void test_values_and_aux_modes()
{
    Model m;
    m.settings.assign_thermo(kInnen, kWarm);
    m.settings.assign_thermo(kAussen, kCold);
    m.assign_shunt(kShunt, sim::kPublicTestKey);
    feed(m, 100);
    CHECK(near(m.field(kInnen, 100).value, 21.0f) && near(m.field(kAussen, 100).value, 3.0f));
    CHECK(near(m.field(kAufbau, 100).value, 87.0f) && near(m.field(kStarter, 100).value, 12.7f));
    CHECK(near(m.shunt.voltage, 13.28f) && near(m.shunt.last.current_a, -4.2f) && m.shunt.last.ttg_min == 41 * 60);
    CHECK(m.assigned_count() == 3 && m.measured_count(100) == 3 && m.measured_since(100));

    // Passt der Schlüssel nicht mehr, veralten die Werte zu "--".
    m.key[3] ^= 1;
    const uint32_t later = 100 + m.settings.stale_s();
    feed(m, later);
    CHECK(!m.field(kAufbau, later).has && !m.field(kStarter, later).has);
    CHECK(m.field(kAussen, later).has);

    // Jede andere Aux-Art: keine Starterbatterie.
    for (const char *record : {"ffffe6040000feff010000000080fe0c", "ffffe6040000ffff020000000080fede",
                               "ffffe50400000000030000f40140df03"}) {
        Model other;
        other.assign_shunt(kShunt, sim::kPublicTestKey);
        CHECK(other.configured(kStarter));  // noch unbekannt
        const Bytes advert = shunt_advert(hex(record), sim::kPublicTestKey);
        other.receive(kShunt, advert.data(), advert.size(), -50, 5);
        CHECK(other.shunt.valid && !other.configured(kStarter) && !other.field(kStarter, 5).has);
        CHECK(other.configured(kAufbau) && other.field(kAufbau, 5).has);
    }
}

void test_upgrade_settings()
{
    // v0.4.0: 32 Bytes, Version 2.
    Bytes v2{2, 1, 2, 0, 0, 0, 0x8F, 0x21, 11, 1, 2, 0, 0, 0, 0x3C, 0xA7, 5,
             1, 0, 0, 0, 0, 0, 0, 45, 3, 0, 0, 4, 5, 0, 0};
    CHECK(v2.size() == kSettingsV2Bytes);
    Settings s;
    CHECK(settings_load(v2.data(), v2.size(), s));
    CHECK(s.used[kSlot1] && s.mac[kSlot1] == kGas && s.size[kSlot1] == 11 && s.used[kSlot2] && s.size[kSlot2] == 5);
    CHECK(s.innen == InnenSource::Sticky && s.interval_min == 45);
    CHECK(s.generation[kInnen] == 3 && s.generation[kGas1] == 4 && s.generation[kGas2] == 5);
    CHECK(!s.aussen_used && !s.shunt_used);
    // v0.3.1
    Bytes v1{1, 1, 2, 0, 0, 0, 0x8F, 0x21, 1, 2, 0, 0, 0, 0x3C, 0xA7};
    CHECK(settings_load(v1.data(), v1.size(), s) && s.used[kSlot1] && s.used[kSlot2] && s.interval_min == 30);
    // Neue Fassung hin und zurück.
    s.assign_thermo(kInnen, kWarm);
    s.assign_thermo(kAussen, kCold);
    s.assign_shunt(kShunt);
    uint8_t blob[kSettingsBytes];
    settings_save(s, blob);
    Settings loaded;
    CHECK(settings_load(blob, sizeof(blob), loaded));
    CHECK(loaded.innen == InnenSource::Funk && loaded.innen_mac == kWarm);
    CHECK(loaded.aussen_used && loaded.aussen_mac == kCold && loaded.shunt_used && loaded.shunt_mac == kShunt);
    CHECK(std::memcmp(loaded.generation, s.generation, sizeof(s.generation)) == 0);
}

void test_move_ruuvi()
{
    Settings s;
    s.assign_thermo(kInnen, kWarm);
    s.assign_thermo(kAussen, kCold);
    const uint8_t inside = s.generation[kInnen], outside = s.generation[kAussen];
    s.assign_thermo(kAussen, kCold);  // unverändert
    CHECK(s.generation[kAussen] == outside);
    s.assign_thermo(kAussen, kWarm);  // umhängen: beide Felder beginnen neu
    CHECK(s.innen == InnenSource::None && s.aussen_mac == kWarm);
    CHECK(s.generation[kInnen] == inside + 1 && s.generation[kAussen] == outside + 1);
    s.set_innen(InnenSource::Sticky);
    s.assign_thermo(kInnen, kWarm);
    CHECK(!s.aussen_used && s.innen == InnenSource::Funk && s.thermo_field(kWarm) == kInnen);
    const uint8_t aufbau = s.generation[kAufbau];
    s.assign_shunt(kShunt);
    s.assign_shunt(kShunt);  // nur ein neuer Schlüssel
    CHECK(s.generation[kAufbau] == aufbau + 1 && s.generation[kStarter] == aufbau + 1);
}

// Drei Timer-Zyklen ohne gültigen Wert: nicht mehr abwarten.
void wait_rule(Model &m, int source, const Mac &mac, const Bytes &bad, const Bytes &good)
{
    PersistState state;
    state_reset(state);
    uint32_t now = 100;
    for (int cycle = 1; cycle <= 3; ++cycle, now += 1800) {
        CHECK(state_missing(state, m) == 0);
        m.receive(mac, bad.data(), bad.size(), -50, now);
        state_count_misses(state, m, now, true);
        CHECK(state.misses[source] == cycle);
    }
    CHECK(state_missing(state, m) == 1u << source);
    CHECK(m.measured_since(now, state_missing(state, m)) && !m.measured_since(now));
    // Empfang ohne gültigen Wert ändert nichts, ein AI-Zyklus zählt nicht.
    m.receive(mac, bad.data(), bad.size(), -50, now);
    state_count_misses(state, m, now, false);
    CHECK(state.misses[source] == 3);
    m.receive(mac, good.data(), good.size(), -50, now + 1);
    state_count_misses(state, m, now, true);
    CHECK(state.misses[source] == 0 && state_missing(state, m) == 0);
}

void test_wait_for_missing_sensors()
{
    {  // Mopeka mit Qualität 0
        Model m;
        m.settings.assign(kSlot1, kGas, 11);
        const Bytes bad = advertisement(0x0059, hex("087043B603AABBCCFAE3"));
        const Bytes good = advertisement(0x0059, hex("087043B6C3AABBCCFAE3"));
        wait_rule(m, kSrcGas1, kGas, bad, good);
    }
    {  // Ruuvi mit ungültiger Temperatur
        Model m;
        m.settings.assign_thermo(kAussen, kCold);
        const Bytes bad = advertisement(ruuvi::kCompanyId, hex("0580005394C37C0004FFFC040CAC364200CD" + kFakeMac));
        const Bytes good = advertisement(ruuvi::kCompanyId, hex("0512FC5394C37C0004FFFC040CAC364200CD" + kFakeMac));
        wait_rule(m, kSrcAussen, kCold, bad, good);
    }
    for (int kind = 0; kind < 2; ++kind) {  // SmartShunt: falscher Schlüssel bzw. unplausibel
        Model m;
        m.assign_shunt(kShunt, sim::kPublicTestKey);
        victron::Key wrong = sim::kPublicTestKey;
        wrong[0] ^= 1;
        const Bytes bad = kind == 0 ? shunt_advert(hex("ffffe6040000feff000000000080feac"), wrong)
                                    : shunt_advert(hex("ffffff7f0000ff7ffcffff0000f0ff"), sim::kPublicTestKey);
        const Bytes good = shunt_advert(hex("ffffe6040000feff000000000080feac"), sim::kPublicTestKey);
        wait_rule(m, kSrcShunt, kShunt, bad, good);
    }
    // Ein neu zugeordneter Sensor beginnt wieder bei null.
    Model m;
    m.settings.assign(kSlot1, kGas, 11);
    PersistState state;
    state_reset(state);
    for (int i = 0; i < 3; ++i) state_count_misses(state, m, 100, true);
    m.settings.assign(kSlot1, kWarm, 11);
    CHECK(state_missing(state, m) == 0);
    state_count_misses(state, m, 100, true);
    CHECK(state.misses[kSrcGas1] == 1);

    // Trotzdem mindestens 10 s zuhören.
    Session s;
    s.start(Wake::Timer, 1000);
    SessionInput in{1005, false, 1000, false, true, false, config::kTimerMinS};
    CHECK(s.step(in) == Step::None);
    in.now_s = 1010;
    CHECK(s.step(in) == Step::DrawAsleep);
}

void test_portal_input()
{
    victron::Key key{};
    // Öffentlicher Testschlüssel aus victron-ble, kein Geheimnis.
    const std::string good = "aff4d0995b7d1e176c0c33ecb9e70dcd";
    CHECK(portal::parse_key(good, key) == portal::KeyError::None && key == sim::kPublicTestKey);
    key = {};
    CHECK(portal::parse_key("  AFF4 D099 5B7D 1E17 6C0C 33EC B9E7 0DCD\r\n", key) == portal::KeyError::None);
    CHECK(key == sim::kPublicTestKey);
    CHECK(portal::parse_key(good.substr(0, 31), key) == portal::KeyError::Length);
    CHECK(portal::parse_key(good + "0", key) == portal::KeyError::Length);
    CHECK(portal::parse_key("", key) == portal::KeyError::Length);
    CHECK(portal::parse_key(good.substr(0, 31) + "g", key) == portal::KeyError::Characters);
    CHECK(portal::key_error_text(portal::KeyError::Length, "abc d") == "Der Schlüssel hat 4 statt 32 Zeichen.");

    std::string value;
    CHECK(portal::form_value("a=1&key=AF+F4%0D%0A", "key", value) && value == "AF F4\r\n");
    CHECK(!portal::form_value("monkey=1", "key", value));
    CHECK(portal::form_value("key=%zz%4", "key", value) && value == "%zz%4");

    uint32_t n = 0;
    const auto random = [&n] { return n++ * 7 + 1; };
    const std::string first = portal::make_password(random), second = portal::make_password(random);
    CHECK(first.size() == 10 && first != second);
    CHECK((first + second).find_first_of("0O1IL") == std::string::npos);
    CHECK(portal::wifi_qr_text("Sticky-Van-7K3M", "ABC") == "WIFI:T:WPA;S:Sticky-Van-7K3M;P:ABC;;");
    const std::string ssid = portal::make_ssid(random);
    CHECK(ssid.size() == 15 && ssid.rfind("Sticky-Van-", 0) == 0 && ssid != portal::make_ssid(random));
    CHECK(ssid.substr(11).find_first_of("0O1IL") == std::string::npos);
    const std::string page = portal::key_page("Fehler", "Sticky-Van-7K3M");
    CHECK(page.find("Sticky-Van-7K3M") != std::string::npos);
    CHECK(page.find("Fehler") != std::string::npos && page.find("http://") == std::string::npos);
    CHECK(page.find("https://") == std::string::npos);
}

struct Rig {
    App app;
    std::vector<uint8_t> buffer = std::vector<uint8_t>(kFrameBytes);
    Canvas canvas{buffer.data(), false};
    uint32_t now = 100;
    uint32_t n = 0;
    Rig()
    {
        app.random = [this] { return n++ * 11 + 3; };
        app.begin(now);
        poll();
    }
    DrawMode poll() { return app.poll(canvas, now, 14 * 3600 + 32 * 60); }
    Page tap(int x, int y)
    {
        app.tap(x, y, now);
        poll();
        return app.page();
    }
    Page back() { return tap(60, 60); }
    Page first() { return tap(240, 630); }   // oberer Knopf
    Page second() { return tap(240, 730); }  // unterer Knopf
    Page row(int i)
    {
        app.tap(240, 393 + i * 60, now);
        poll();
        return app.page();
    }
    void home()
    {
        app.home(now);
        poll();
    }
    void settings_page()
    {
        home();
        tap(340, 760);
    }
    void wait(uint32_t seconds)
    {
        now += seconds;
        poll();
    }
    void packets(uint16_t counter = 7) { feed(app.model, now, counter); }
    // Bis zur Schlüsselseite; packet: der SmartShunt war gerade zu hören.
    void key_page(bool packet = true)
    {
        settings_page();
        row(5);
        tap(240, 336);  // SmartShunt
        second();       // suchen
        if (packet) {
            packets(5);
            packets(6);
        } else app.model.receive(kShunt, nullptr, 0, 0, now);
        wait(3);
        if (!packet) {
            packets(5);
            packets(6);
            wait(3);
        }
        tap(240, 294);
    }
};

void test_page_changes()
{
    Rig r;
    // Außen: ohne Sensor -> Suche -> antippen ordnet zu -> Sensorseite.
    CHECK(r.tap(340, 120) == Page::Aussen);
    CHECK(r.back() == Page::Settings && r.back() == Page::Overview);
    r.settings_page();
    CHECK(r.row(1) == Page::Aussen && r.second() == Page::AussenList && r.app.scanning());
    CHECK(r.back() == Page::Aussen && !r.app.scanning());
    r.second();
    r.packets();
    r.wait(3);
    CHECK(r.app.list().rows.size() == 3 && r.app.list().kind == ListKind::Aussen);
    CHECK(r.app.list().rows[2].title == "SensorBlue 2233");
    CHECK(!r.app.list().rows[0].black);
    CHECK(r.second() == Page::AussenList);  // erneut suchen
    r.packets();
    r.wait(3);
    CHECK(r.tap(240, 436) == Page::Aussen && r.app.take_save_request());  // Zeile 2: kälter, schwächer
    CHECK(r.app.model.settings.aussen_mac == kCold);
    CHECK(r.app.thermo_view(kAussen, r.now, 3600).humidity == "81 %");
    CHECK(r.app.thermo_view(kAussen, r.now, 3600).battery == "2,98 V");
    CHECK(r.first() == Page::AussenList);
    r.packets();
    r.wait(3);
    // Frei nach Signal vorn; der zugeordnete ist schwarz.
    CHECK(!r.app.list().rows[0].black && r.app.list().rows[1].black);
    CHECK(r.app.list().rows[1].note == "Gehört zu Außen");
    CHECK(r.back() == Page::Aussen && r.second() == Page::AussenDelete);
    CHECK(r.second() == Page::Aussen && !r.app.take_save_request());
    CHECK(r.second() == Page::AussenDelete && r.back() == Page::Aussen);
    r.second();
    CHECK(r.first() == Page::Aussen && !r.app.model.settings.aussen_used && r.app.take_save_request());

    // Innen: Sticky zuerst, ein Ruuvi vom anderen Platz steht hinten.
    r.app.model.settings.assign_thermo(kAussen, kWarm);
    r.settings_page();
    CHECK(r.row(0) == Page::Innen && r.second() == Page::InnenList && r.app.scanning());
    r.packets();
    r.wait(3);
    const ListView inside = r.app.list();
    CHECK(inside.rows.size() == 4 && inside.rows[0].sticky && inside.rows[1].title == "Ruuvi B72A");
    CHECK(inside.rows[2].title == "SensorBlue 2233" && inside.rows[3].note == "Gehört zu Außen");
    r.wait(config::kSucheS);
    CHECK(list_footer(r.app.list()) == "4 Sensoren gefunden · Seite 1/2");
    r.app.down(r.now);
    r.poll();
    CHECK(r.tap(240, 284) == Page::Innen);  // umhängen
    CHECK(r.app.model.settings.innen == InnenSource::Funk && !r.app.model.settings.aussen_used);
    CHECK(r.second() == Page::InnenDelete && r.first() == Page::Innen);
    CHECK(r.app.model.settings.innen == InnenSource::None);

    // Batterien.
    CHECK((r.home(), r.tap(100, 620)) == Page::Batteries);
    CHECK((r.home(), r.tap(350, 620)) == Page::Batteries);
    CHECK(r.back() == Page::Settings);
    CHECK(r.row(5) == Page::Batteries && r.tap(240, 336) == Page::Shunt);
    CHECK(r.back() == Page::Batteries && r.tap(240, 336) == Page::Shunt);
    CHECK(r.second() == Page::ShuntList && r.app.scanning());
    CHECK(r.back() == Page::Shunt);
    r.key_page();
    CHECK(r.app.page() == Page::ShuntKey && r.app.portal_wanted() && !r.app.scanning() && r.app.busy());
    CHECK(r.second() == Page::Shunt && !r.app.portal_wanted());  // Abbrechen
    r.key_page();
    CHECK(r.back() == Page::Shunt);

    // Gas und Einstellungen bleiben, AI von jeder neuen Seite zur Übersicht.
    r.key_page();
    r.home();
    CHECK(r.app.page() == Page::Overview && !r.app.portal_wanted() && r.app.portal_password().empty());
}

void test_key_flow()
{
    Rig r;
    r.key_page();
    const std::string password = r.app.portal_password();
    CHECK(password.size() == 10 && !r.app.model.settings.shunt_used);
    // Falscher Schlüssel: nichts wird geändert, WLAN und Seite bleiben offen.
    const std::string ssid = r.app.portal_ssid();
    CHECK(r.app.submit_key(victron::Key{1, 2, 3}, r.now) == KeyResult::Rejected);
    r.poll();
    CHECK(r.app.page() == Page::ShuntKey && !r.app.model.settings.shunt_used && !r.app.take_save_request());
    CHECK(!r.app.has_pending_key() && r.app.portal_wanted());
    CHECK(r.app.portal_password() == password && r.app.portal_ssid() == ssid);
    CHECK(r.app.take_rejection() == victron::Verdict::WrongKey);
    CHECK(r.app.take_rejection() == victron::Verdict::Ok);
    CHECK(r.app.submit_key(sim::kPublicTestKey, r.now) == KeyResult::Accepted);
    r.poll();
    CHECK(r.app.page() == Page::Shunt && r.app.take_save_request());
    CHECK(r.app.model.settings.shunt_mac == kShunt && r.app.model.has_key);
    const ShuntView v = r.app.shunt_view(r.now, 3600);
    CHECK(v.aufbau == "87" && v.starter == "12,7" && v.voltage == "13,28 V");
    CHECK(v.current == "−4,2 A" && v.remaining == "41 Std." && v.bars == 4);
    // Falscher neuer Schlüssel lässt die Zuordnung stehen.
    CHECK(r.first() == Page::ShuntKey);
    CHECK(r.app.submit_key(victron::Key{9}, r.now) == KeyResult::Rejected);
    CHECK(r.app.portal_ssid() != ssid);  // neu geöffnet, neuer Name
    CHECK(r.app.model.settings.shunt_used && r.app.model.key == sim::kPublicTestKey);
    r.poll();
    CHECK(r.second() == Page::Shunt);  // Abbrechen
    CHECK(r.app.submit_key(sim::kPublicTestKey, r.now) == KeyResult::Closed);
    CHECK(r.app.page() == Page::Shunt && r.second() == Page::ShuntDelete && r.first() == Page::Shunt);
    CHECK(!r.app.model.settings.shunt_used && !r.app.model.has_key && r.app.model.key == victron::Key{});
}

// Kein Paket: eigene Meldung, erneut prüfen ohne WLAN und ohne neue Eingabe.
void test_no_reception()
{
    const auto to_no_reception = [](Rig &r) {
        r.key_page(false);
        r.wait(config::kPaketFrischS + 5);  // gemerktes Paket ist beim Öffnen ...
        r.app.model = Model{};              // ... nicht vorhanden
        CHECK(r.app.submit_key(sim::kPublicTestKey, r.now) == KeyResult::Pending);
        r.poll();
        CHECK(r.app.page() == Page::ShuntCheck && r.app.has_pending_key() && !r.app.portal_wanted() && r.app.busy());
        r.wait(config::kSchluesselWartenS);
        CHECK(r.app.page() == Page::ShuntNoReception && r.app.has_pending_key());
    };
    {
        Rig r;
        to_no_reception(r);
        CHECK(r.first() == Page::ShuntCheck && !r.app.portal_wanted());
        r.now += 2;
        r.packets(8);
        r.poll();
        CHECK(r.app.page() == Page::ShuntCheck);  // ein Paket genügt nicht
        r.packets(8);
        r.poll();
        CHECK(r.app.page() == Page::ShuntCheck);  // gleicher Zähler zählt nicht
        r.now += 1;
        r.packets(9);
        r.poll();
        CHECK(r.app.page() == Page::Shunt && r.app.model.settings.shunt_used && !r.app.has_pending_key());
        CHECK(r.app.take_save_request());
    }
    {  // Paket schon da: sofort geprüft
        Rig r;
        to_no_reception(r);
        r.packets(9);
        r.packets(10);
        CHECK(r.first() == Page::Shunt && !r.app.has_pending_key());
    }
    for (int way = 0; way < 4; ++way) {  // Zurück, Abbrechen, AI, 60 s
        Rig r;
        to_no_reception(r);
        if (way == 0) r.back();
        if (way == 1) r.second();
        if (way == 2) r.home();
        if (way == 3) r.wait(config::kOhneEingabeS);
        CHECK(!r.app.has_pending_key() && r.app.page() == (way < 2 ? Page::Shunt : Page::Overview));
    }
    Rig r;  // vor dem Schlafen
    to_no_reception(r);
    r.app.forget_key();
    CHECK(!r.app.has_pending_key());
}

void test_timeouts_and_scan_mode()
{
    Rig r;
    r.key_page();
    for (uint32_t t = 0; t < config::kSchluesselSeiteS - 30; t += 30) {
        r.app.tap(5, 500, r.now);  // Berührungen verlängern die Frist nicht
        r.wait(30);
    }
    CHECK(r.app.page() == Page::ShuntKey);
    r.wait(30);
    CHECK(r.app.page() == Page::Overview && !r.app.portal_wanted());

    // Erst passiv; ohne Treffer nach 10 s aktiv.
    r.settings_page();
    r.row(1);
    r.second();
    CHECK(r.app.scanning() && !r.app.scan_active());
    r.wait(config::kAktivNachS);
    CHECK(r.app.scan_active());
    r.second();
    CHECK(!r.app.scan_active());
    r.packets();
    r.wait(config::kAktivNachS);
    CHECK(!r.app.scan_active());
}

void test_temperature_history_fields()
{
    Rig r;
    r.app.model.settings.assign_thermo(kAussen, kCold);
    r.wait(1);
    r.home();
    CHECK(r.tap(340, 120) == Page::History);
    HistoryView v = r.app.history_view(r.now, 3600);
    CHECK(v.series == 1 && v.field[0] == kAussen);
    r.app.model.settings.set_innen(InnenSource::Sticky);
    v = r.app.history_view(r.now, 3600);
    CHECK(v.series == 2 && v.field[0] == kInnen && v.field[1] == kAussen);
}

void test_sim_leaves_nothing()
{
    Rig r;
    r.app.model.settings.assign(kSlot1, kGas, 11);
    r.app.model.settings.set_innen(InnenSource::Sticky);
    uint8_t before[kSettingsBytes], after[kSettingsBytes];
    settings_save(r.app.model.settings, before);
    r.app.sim_start();
    r.poll();
    CHECK(r.app.sim() && r.app.busy() && r.app.overview(r.now, 3600).test);
    r.settings_page();
    r.row(1);
    r.second();
    r.packets();
    r.wait(3);
    r.tap(240, 294);
    r.key_page();
    CHECK(r.app.submit_key(sim::kPublicTestKey, r.now) == KeyResult::Accepted);
    r.settings_page();
    r.tap(400, 224);  // Intervall
    r.home();
    CHECK(r.app.model.settings.aussen_used && r.app.model.settings.shunt_used);
    CHECK(!r.app.take_save_request());
    r.app.sim_stop();
    r.poll();
    settings_save(r.app.model.settings, after);
    CHECK(std::memcmp(before, after, sizeof(before)) == 0);
    CHECK(!r.app.sim() && !r.app.model.has_key && r.app.model.find(kShunt) == nullptr);
    CHECK(!r.app.model.shunt.valid && !r.app.overview(r.now, 3600).test && !r.app.take_save_request());
    // Gespeichertes Gerät und Schlüssel kommen zurück.
    Rig own;
    victron::Key mine{1, 2, 3};
    own.app.model.assign_shunt(kGas, mine);
    own.app.sim_start();
    own.app.model.remove_shunt();
    own.app.sim_stop();
    CHECK(own.app.model.settings.shunt_mac == kGas && own.app.model.has_key && own.app.model.key == mine);
}

std::string form(const std::string &key) { return "key=" + key; }

// Der ganze Weg über den Text der gesendeten Form: falsch, dann richtig.
void test_http_way()
{
    const std::string good = "aff4d0995b7d1e176c0c33ecb9e70dcd";  // öffentlicher Testschlüssel
    Rig r;
    r.key_page();
    const std::string ssid = r.app.portal_ssid();
    std::string page = r.app.handle_key_post(form("abc"), r.now);
    CHECK(page.find("3 statt 32") != std::string::npos && r.app.page() == Page::ShuntKey);
    page = r.app.handle_key_post(form("00" + good.substr(2)), r.now);
    CHECK(page.find("beginnt mit „af“") != std::string::npos && page.find("<textarea") != std::string::npos);
    CHECK(page.find("></textarea>") != std::string::npos);  // leeres Feld
    CHECK(r.app.take_rejection() == victron::Verdict::WrongKey);
    // Letztes Zeichen geändert, wie am Gerät.
    page = r.app.handle_key_post(form(good.substr(0, 31) + "e"), r.now);
    CHECK(page.find("Der Anfang stimmt") != std::string::npos && page.find("<textarea") != std::string::npos);
    CHECK(page.find(good.substr(0, 31)) == std::string::npos);
    CHECK(r.app.take_rejection() == victron::Verdict::Implausible);
    r.poll();
    CHECK(r.app.page() == Page::ShuntKey && r.app.portal_wanted() && r.app.portal_ssid() == ssid);
    CHECK(!r.app.model.settings.shunt_used);
    page = r.app.handle_key_post("key=+AFF4+D099+5B7D+1E17+6C0C+33EC+B9E7+0DCD%0D%0A", r.now);
    CHECK(page.find("Schlüssel passt.") != std::string::npos && page.find("<textarea") == std::string::npos);
    r.poll();
    CHECK(r.app.page() == Page::Shunt && !r.app.portal_wanted() && r.app.model.settings.shunt_used);
}

// Erst nach dem Ausschalten des WLANs prüfbar: dann die Seite am Sticky.
void test_wrong_after_wifi()
{
    Rig r;
    r.key_page(false);
    r.wait(config::kPaketFrischS + 5);
    r.app.model = Model{};
    CHECK(r.app.submit_key(victron::Key{1}, r.now) == KeyResult::Pending);
    r.packets(3);
    r.poll();
    CHECK(r.app.page() == Page::ShuntWrong && !r.app.has_pending_key());
}

// Viele zufällige Schlüssel mit richtigem ersten Byte.
// Der echte SmartShunt ändert seinen Zähler vielleicht selten.
void test_single_packet()
{
    const auto waiting = [](Rig &r) {  // ein Paket gemerkt, Schlüssel gesendet
        r.key_page(false);
        r.app.model = Model{};
        r.packets(5);
        CHECK(r.app.submit_key(sim::kPublicTestKey, r.now) == KeyResult::Pending);
        r.poll();
        CHECK(r.app.page() == Page::ShuntCheck);
    };
    {  // Gleicher Zähler über 30 s: dann genügt das eine.
        Rig r;
        waiting(r);
        for (uint32_t t = 1; t < config::kSchluesselWartenS; ++t) {
            ++r.now;
            r.packets(5);
            r.poll();
            CHECK(r.app.page() == Page::ShuntCheck && !r.app.model.settings.shunt_used);
        }
        r.wait(1);
        CHECK(r.app.page() == Page::Shunt && r.app.model.settings.shunt_used && r.app.take_save_request());
        CHECK(!r.app.has_pending_key() && r.app.shunt_view(r.now, 3600).aufbau == "87");
    }
    {  // Zweites Paket nach 20 s: sofort geprüft.
        Rig r;
        waiting(r);
        r.wait(20);
        CHECK(r.app.page() == Page::ShuntCheck);
        r.packets(6);
        r.poll();
        CHECK(r.app.page() == Page::Shunt && r.app.model.settings.shunt_used);
    }
    {  // Das gemerkte Paket stammt von vor dem WLAN, die Eingabe dauerte lange.
        Rig r;
        r.key_page(false);
        r.app.model = Model{};
        r.packets(5);
        r.wait(200);
        CHECK(r.app.submit_key(sim::kPublicTestKey, r.now) == KeyResult::Pending);
        r.wait(config::kSchluesselWartenS);
        CHECK(r.app.page() == Page::Shunt);
    }
    {  // Gar kein Paket.
        Rig r;
        r.key_page(false);
        r.app.model = Model{};
        CHECK(r.app.submit_key(sim::kPublicTestKey, r.now) == KeyResult::Pending);
        r.wait(config::kSchluesselWartenS - 1);
        CHECK(r.app.page() == Page::ShuntCheck);
        r.wait(1);
        CHECK(r.app.page() == Page::ShuntNoReception && !r.app.model.settings.shunt_used);
    }
    for (int first = 0; first < 2; ++first) {  // Ein Paket, falscher Schlüssel: sofort abgelehnt.
        Rig r;
        r.key_page(false);
        r.app.model = Model{};
        r.packets(5);
        victron::Key wrong = sim::kPublicTestKey;
        wrong[first ? 0 : 15] ^= 1;
        CHECK(r.app.submit_key(wrong, r.now) == KeyResult::Rejected);
        CHECK(r.app.page() == Page::ShuntKey && !r.app.model.settings.shunt_used);
    }
    {  // Falscher Schlüssel, Paket kommt erst nach dem WLAN.
        Rig r;
        r.key_page(false);
        r.app.model = Model{};
        CHECK(r.app.submit_key(victron::Key{1}, r.now) == KeyResult::Pending);
        r.wait(20);
        r.packets(5);
        r.poll();
        CHECK(r.app.page() == Page::ShuntWrong);
    }
}

void test_random_keys()
{
    uint32_t state = 12345;
    const auto next = [&state] {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    };
    const sim::Packet a = sim::packets(100)[2], b = sim::packets(101)[2];
    const Advert packets[] = {parse_advert(b.data.data(), b.data.size()),
                              parse_advert(a.data.data(), a.data.size())};
    constexpr int kKeys = 20000;
    int one = 0, two = 0;
    for (int i = 0; i < kKeys; ++i) {
        victron::Key key = sim::kPublicTestKey;
        for (size_t k = 1; k < key.size(); ++k) key[k] = static_cast<uint8_t>(next());
        victron::Reading reading{};
        uint8_t first = 0;
        const victron::Verdict verdict = victron::judge(packets, 2, key, reading, first);
        two += verdict == victron::Verdict::Ok;
        one += victron::decode(packets[0], key, reading) == victron::Result::Ok;
    }
    std::printf("Zufällige Schlüssel: %d von %d mit einem Paket angenommen, %d mit zwei\n", one, kKeys, two);
    CHECK(one > kKeys / 20);         // ein Paket genügt wirklich nicht
    CHECK(two <= kKeys / 1000);      // zwei Pakete: höchstens 0,1 %
    // Spannungen mehr als 1 V auseinander: abgelehnt, auch mit richtigem Schlüssel.
    const auto advert = [](const char *record, uint16_t) { return shunt_advert(hex(record), sim::kPublicTestKey); };
    const Bytes low = advert("ffffb0040000feff000000000080feac", 1), high = advert("ffff15050000feff000000000080feac", 2),
                close = advert("ffff14050000feff000000000080feac", 3);
    victron::Reading reading{};
    uint8_t first = 0;
    const Advert apart[] = {parse_advert(high.data(), high.size()), parse_advert(low.data(), low.size())};
    CHECK(victron::judge(apart, 2, sim::kPublicTestKey, reading, first) == victron::Verdict::Implausible);
    const Advert near_by[] = {parse_advert(close.data(), close.size()), parse_advert(low.data(), low.size())};
    CHECK(victron::judge(near_by, 2, sim::kPublicTestKey, reading, first) == victron::Verdict::Ok);
    CHECK(victron::judge(near_by, 1, sim::kPublicTestKey, reading, first) == victron::Verdict::NeedMore);
    CHECK(victron::judge(near_by, 0, sim::kPublicTestKey, reading, first) == victron::Verdict::NoPacket);
    bool ok = true;
    const std::string report = selftest_run("Mac", ok);
    CHECK(ok && report.find("FEHLER") == std::string::npos);
}

void test_version_label()
{
    CHECK(version_label("v0.9.0") == "sticky-van v0.9.0");
    for (const char *between : {"v0.8.0-3-g1a2b3c4", "v0.8.0-dirty", "v0.8.0-3-g1a2b3c4-dirty"}) {
        CHECK(version_label(between) == "sticky-van v0.8.0+");
    }
    for (const char *other : {"", "1a2b3c4", "1a2b3c4-dirty", "v0.8", "0.8.0", "v0.8.0-rc1", "v0.8.0-3",
                              "v0.8.0-3-g", "v0.8.0x", "v..0"}) {
        CHECK(version_label(other) == "sticky-van Eigenbau");
    }
    // Alle Zeichen sind in der Schrift, und die längste Zeile passt rechts.
    const Font &font = font_get(500, 26);
    CHECK(font.weight == 500 && font.size == 26);
    for (const char *line : {"sticky-van v10.20.30+", "sticky-van Eigenbau", "sticky-van v456789.0.0"}) {
        const char *at = line;
        while (const uint32_t c = utf8_next(at)) CHECK(font_glyph(font, c).codepoint == c);
        CHECK(116 + text_width(font, line) < 456);
    }
    // Die Einstellungen zeigen die Version der Firmware.
    App app;
    CHECK(app.settings_view().version == "sticky-van Eigenbau");
    app.version = "v0.9.0";
    CHECK(app.settings_view().version == "sticky-van v0.9.0");
}

// Erfundene MAC 02:BB:CC:11:22:33, vollständiges Werbepaket.
const Mac kBlue{0x02, 0xBB, 0xCC, 0x11, 0x22, 0x33};
const std::string kBluePacket = "020106" "0302F0FF" "15FF1100" "0000332211CCBB023C0C8F01A103B9D70300";

// Paket mit anderer Kennung, Temperatur und Feuchte (Rohwerte in 1/16).
Bytes blue_packet(int company, int temperature = 0x018F, int humidity = 0x03A1, bool service = true)
{
    Bytes data = hex(kBluePacket);
    data[9] = uint8_t(company);
    data[10] = uint8_t(company >> 8);
    data[21] = uint8_t(temperature);
    data[22] = uint8_t(temperature >> 8);
    data[23] = uint8_t(humidity);
    data[24] = uint8_t(humidity >> 8);
    if (!service) data[5] = 0xAA;  // anderer Dienst
    return data;
}

sensorblue::Result blue_decode(const Bytes &data, sensorblue::Reading &r, const Mac &mac = kBlue)
{
    return sensorblue::decode(parse_advert(data.data(), data.size()), mac, r);
}

void test_sensorblue_decoder()
{
    sensorblue::Reading r;
    CHECK(blue_decode(hex(kBluePacket), r) == sensorblue::Result::Ok);
    CHECK(r.has_temperature && near(r.temperature_c, 24.9375f) && r.has_humidity && near(r.humidity, 58.0625f));
    CHECK(near(r.battery_volt, 3.132f) && !r.button);
    CHECK(blue_decode(blue_packet(0x11, 0xFFA8), r) == sensorblue::Result::Ok && near(r.temperature_c, -5.5f));
    for (int company : {0x10, 0x11, 0x14, 0x15, 0x18, 0x1B, 0x30}) {
        CHECK(blue_decode(blue_packet(company), r) == sensorblue::Result::Ok);
        CHECK(blue_decode(blue_packet(company, 0x018F, 0x03A1, false), r) == sensorblue::Result::Ok);
    }
    Mac other = kBlue;
    other[5] ^= 1;
    CHECK(blue_decode(hex(kBluePacket), r, other) == sensorblue::Result::NotSensorBlue);
    // Kleinste und größte Werte: 20 Byte nach der Kennung; und zu kurz.
    const Bytes twenty = advertisement(0x11, hex("0000332211CCBB028F01A0000000A8FF01000000"));
    CHECK(parse_advert(twenty.data(), twenty.size()).length == 20);
    CHECK(blue_decode(twenty, r) == sensorblue::Result::NotSensorBlue);
    CHECK(blue_decode(advertisement(0x11, hex("0000332211CCBB023C0C8F01A103B9D703")), r) ==
          sensorblue::Result::NotSensorBlue);
    CHECK(blue_decode(blue_packet(0x12), r) == sensorblue::Result::UnknownId);
    CHECK(blue_decode(blue_packet(0x12, 0x018F, 0x03A1, false), r) == sensorblue::Result::NotSensorBlue);
    // Unplausibel: -40 bis 100 Grad und höchstens 100 % gelten noch.
    CHECK(blue_decode(blue_packet(0x11, -40 * 16, 100 * 16), r) == sensorblue::Result::Ok);
    CHECK(r.has_temperature && r.has_humidity);
    CHECK(blue_decode(blue_packet(0x11, 100 * 16), r) == sensorblue::Result::Ok && r.has_temperature);
    for (int temperature : {-40 * 16 - 1, 100 * 16 + 1}) {
        CHECK(blue_decode(blue_packet(0x11, temperature, 100 * 16 + 1), r) == sensorblue::Result::Ok);
        CHECK(!r.has_temperature && !r.has_humidity);
    }
    // Im Modell: unplausible Temperatur wird nicht übernommen.
    Model m;
    m.settings.assign_thermo(kAussen, kBlue, ThermoType::SensorBlue);
    const auto feed_one = [&m](const Bytes &data, uint32_t now) {
        return m.receive(kBlue, data.data(), data.size(), -50, now).what;
    };
    CHECK(feed_one(blue_packet(0x11, 101 * 16), 10) == Received::SensorBlue);
    CHECK(!m.field(kAussen, 10).has);
    CHECK(feed_one(hex(kBluePacket), 11) == Received::SensorBlue && near(m.field(kAussen, 11).value, 24.9375f));
    feed_one(blue_packet(0x11, 101 * 16), 12);
    CHECK(near(m.field(kAussen, 12).value, 24.9375f));
    // Unbekannte Kennung: nur einmal je Gerät gemeldet, nicht angezeigt.
    Model unknown;
    const Bytes strange = blue_packet(0x12);
    CHECK(unknown.receive(kBlue, strange.data(), strange.size(), -50, 1).what == Received::UnknownSensorBlue);
    CHECK(unknown.receive(kBlue, strange.data(), strange.size(), -50, 2).what == Received::Ignored);
    CHECK(unknown.find(kBlue) == nullptr);
    // Die übrigen Geräte des Testmodus werden wie bisher erkannt.
    Model all;
    int count[12] = {};
    for (const sim::Packet &p : sim::packets(1)) {
        ++count[all.receive(p.mac, p.data.data(), p.data.size(), p.rssi, 1).what];
    }
    CHECK(count[Received::Ruuvi] == 2 && count[Received::SensorBlue] == 1 && count[Received::Shunt] == 1);
    CHECK(count[Received::Water] == 2 && count[Received::Battery] == 2 && count[Received::Mopeka] == 1);
}

void test_sensorblue_settings()
{
    Settings s;
    s.assign_thermo(kInnen, kWarm);
    s.assign_thermo(kAussen, kBlue, ThermoType::SensorBlue);
    uint8_t blob[kSettingsBytes];
    settings_save(s, blob);
    Settings loaded;
    CHECK(settings_load(blob, sizeof(blob), loaded));
    CHECK(loaded.innen_mac == kWarm && loaded.thermo_type(kInnen) == ThermoType::Ruuvi);
    CHECK(loaded.aussen_mac == kBlue && loaded.thermo_type(kAussen) == ThermoType::SensorBlue);
    CHECK(!settings_load(blob, sizeof(blob) - 1, loaded));
    blob[kSettingsV4Bytes + 1] = 7;  // unbekannte Bauart
    CHECK(settings_load(blob, sizeof(blob), loaded) && loaded.aussen_type == ThermoType::Ruuvi);
    // Umhängen nimmt die Bauart mit, Löschen vergisst sie.
    const uint8_t inside = s.generation[kInnen], outside = s.generation[kAussen];
    s.assign_thermo(kInnen, kBlue, ThermoType::SensorBlue);
    CHECK(s.innen_type == ThermoType::SensorBlue && !s.aussen_used && s.aussen_type == ThermoType::Ruuvi);
    CHECK(s.generation[kInnen] == inside + 1 && s.generation[kAussen] == outside + 1);
    s.remove_thermo(kInnen);
    CHECK(s.innen == InnenSource::None && s.innen_type == ThermoType::Ruuvi);
    s.assign_thermo(kAussen, kBlue, ThermoType::SensorBlue);
    s.remove_thermo(kAussen);
    CHECK(!s.aussen_used && s.aussen_type == ThermoType::Ruuvi);
}

// Nach dem Schlafen ohne Empfang: Name und letzte Werte bleiben.
void test_sensorblue_after_sleep()
{
    Rig r;
    r.app.model.settings.assign_thermo(kInnen, kWarm);
    r.app.model.settings.assign_thermo(kAussen, kBlue, ThermoType::SensorBlue);
    const Bytes data = hex(kBluePacket);
    r.app.model.receive(kBlue, data.data(), data.size(), -50, r.now);
    SensorMemory memory[kRemembered];
    ShuntState shunt{};
    r.app.model.remember(memory, shunt);
    Rig woken;
    woken.app.model.settings = r.app.model.settings;
    woken.app.model.recall(memory, shunt);
    const ThermoView view = woken.app.thermo_view(kAussen, r.now + 60, 3600);
    CHECK(view.sensor == "SensorBlue 2233" && view.value == "24,9" && view.humidity == "58 %");
    CHECK(view.battery == "3,13 V");
    CHECK(woken.app.model.find(kBlue)->type == ThermoType::SensorBlue);
    // Auch ganz ohne gemerkte Werte stimmt der Name.
    Rig cold;
    cold.app.model.settings = r.app.model.settings;
    CHECK(cold.app.thermo_view(kAussen, r.now, 3600).sensor == "SensorBlue 2233");
    CHECK(cold.app.thermo_view(kInnen, r.now, 3600).sensor == "Ruuvi 4C1E");
    // Warteregel wie beim Ruuvi.
    Model m;
    m.settings.assign_thermo(kAussen, kBlue, ThermoType::SensorBlue);
    wait_rule(m, kSrcAussen, kBlue, blue_packet(0x11, 101 * 16), hex(kBluePacket));
}

// Zuordnen über die Liste und löschen.
void test_sensorblue_pages()
{
    Rig r;
    r.settings_page();
    CHECK(r.row(1) == Page::Aussen && r.second() == Page::AussenList);
    const Bytes data = hex(kBluePacket);
    r.app.model.receive(kBlue, data.data(), data.size(), -50, r.now);
    r.wait(3);
    CHECK(r.app.list().rows.size() == 1 && r.app.list().rows[0].title == "SensorBlue 2233");
    CHECK(r.tap(240, 294) == Page::Aussen && r.app.take_save_request());
    CHECK(r.app.model.settings.aussen_mac == kBlue);
    CHECK(r.app.model.settings.aussen_type == ThermoType::SensorBlue);
    CHECK(r.app.settings_view().rows[1].full() == "SensorBlue 2233");
    CHECK(r.second() == Page::AussenDelete && r.first() == Page::Aussen && !r.app.model.settings.aussen_used);

    // Löschseite: ab x = 24, mit Abstand zu "Innen" bzw. "Außen" daneben.
    const Font &font = font_get(600, 30);
    for (const char *name : {"SensorBlue 2233", "SensorBlue AAAA", "SensorBlue DDDD"}) {
        const int width = text_width(font, name);
        const int left = std::max(109, 24 + width / 2) - width / 2;
        CHECK(left >= 24);
        for (const char *target : {"Innen", "Außen"}) CHECK(left + width + 24 < 381 - text_width(font, target) / 2);
    }
}

// Bytes, wie v0.8.0 sie gespeichert hat (mit dem Code vom Tag erzeugt, alle
// Adressen erfunden).
const uint8_t kSaved080[] = {
    0x04, 0x01, 0x02, 0x00, 0x00, 0x00, 0x8f, 0x21, 0x0b, 0x01, 0x02, 0x00, 0x00, 0x00, 0x3c, 0xa7,
    0x05, 0x02, 0x02, 0x00, 0x00, 0x00, 0x4c, 0x1e, 0x2d, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
    0x01, 0x02, 0x00, 0x00, 0x00, 0xb7, 0x2a, 0x01, 0x02, 0x00, 0x00, 0x00, 0x7d, 0x30, 0x01, 0x01,
    0x02, 0x00, 0x00, 0x00, 0x1a, 0x2b, 0x53, 0x53, 0x42, 0x54, 0x31, 0x41, 0x32, 0x42, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x1a, 0x2b, 0x5c, 0x00, 0x03, 0x00,
    0x00, 0x28, 0x00, 0xf4, 0x01, 0xb0, 0x04, 0xe8, 0x03, 0xc4, 0x09, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x02, 0x00, 0x00, 0x00, 0x4e, 0x91, 0x01,
    0x01, 0x02, 0x00, 0x00, 0x00, 0x4f, 0x07,
};

void test_settings_from_v080()
{
    static_assert(sizeof(kSaved080) == kSettingsV4Bytes);
    const auto &v080 = kSaved080;
    Settings s;
    CHECK(settings_load(v080, sizeof(v080), s));
    CHECK(s.used[kSlot1] && s.mac[kSlot1] == kGas && s.size[kSlot1] == 11);
    CHECK(s.used[kSlot2] && s.mac[kSlot2] == (Mac{2, 0, 0, 0, 0x3C, 0xA7}) && s.size[kSlot2] == 5);
    CHECK(s.innen == InnenSource::Funk && s.innen_mac == kWarm && s.innen_type == ThermoType::Ruuvi);
    CHECK(s.aussen_used && s.aussen_mac == kCold && s.aussen_type == ThermoType::Ruuvi);
    CHECK(s.shunt_used && s.shunt_mac == kShunt && s.interval_min == 45);
    const Mac water{2, 0, 0, 0, 0x1A, 0x2B};
    CHECK(s.water_used && s.water_type == 1 && s.water_mac == water && s.calib_mac == water);
    CHECK(std::string(s.water_name.data()) == "SSBT1A2B" && s.tank_l == 92);
    CHECK(s.calibration.count == 3 && s.calibration.point[0].raw == 40 && s.calibration.point[1].promille == 500 &&
          s.calibration.point[1].raw == 1200 && s.calibration.point[2].raw == 2500);
    CHECK(s.battery_used[0] && s.battery_used[1] && s.battery_type[0] == 0 && s.battery_type[1] == 1);
    CHECK(s.battery_mac[0] == (Mac{2, 0, 0, 0, 0x4E, 0x91}) && s.battery_mac[1] == (Mac{2, 0, 0, 0, 0x4F, 0x07}));
    for (int field = 0; field < kFieldCount; ++field) CHECK(s.generation[field] == 1);
    // Neu gespeichert: dieselben Bytes bis auf die Version, dahinter zweimal Ruuvi.
    uint8_t blob[kSettingsBytes];
    settings_save(s, blob);
    CHECK(blob[0] == 5 && std::memcmp(blob + 1, v080 + 1, sizeof(v080) - 1) == 0);
    for (size_t i = kSettingsV4Bytes; i < sizeof(blob); ++i) CHECK(blob[i] == 0);
}

const uint8_t kPro = 0x03, kProPlus = 0x08;

// Ein Mopeka-Pro-Paket mit gültiger Messung.
Bytes mopeka_packet() { return advertisement(0x0059, hex("087043B6C3AABBCCFAE3")); }

// Nach dem Update fehlt die Bauart: beim ersten Empfang lernen, einmal speichern.
void test_mopeka_model_is_learned()
{
    Rig r;
    r.app.model.settings.assign(kSlot1, kGas, 11);
    CHECK(r.app.settings_view().rows[3].full() == "Mopeka 8F21 · 11 kg");
    CHECK(!r.app.take_save_request());
    const Bytes data = mopeka_packet();
    const auto heard = [&](uint32_t now) { r.app.model.receive(kGas, data.data(), data.size(), -50, now); };
    heard(r.now);
    CHECK(r.app.settings_view().rows[3].full() == "Pro Plus 8F21 · 11 kg");
    CHECK(r.app.take_save_request() && !r.app.take_save_request());
    heard(r.now + 1);
    heard(r.now + 2);
    CHECK(!r.app.take_save_request());
    CHECK(r.app.model.settings.gas_model[kSlot1] == kProPlus);

    // Nach dem Neustart ohne Empfang: nur die gespeicherten Einstellungen.
    uint8_t blob[kSettingsBytes];
    settings_save(r.app.model.settings, blob);
    Rig cold;
    CHECK(settings_load(blob, sizeof(blob), cold.app.model.settings));
    CHECK(cold.app.settings_view().rows[3].full() == "Pro Plus 8F21 · 11 kg");
    CHECK(cold.app.sensor_title(kGas) == "Mopeka Pro Plus 8F21");
    // Nach dem Schlafen ohne Empfang.
    SensorMemory memory[kRemembered];
    ShuntState shunt{};
    r.app.model.remember(memory, shunt);
    cold.app.model.recall(memory, shunt);
    CHECK(cold.app.sensor_title(kGas) == "Mopeka Pro Plus 8F21");
    CHECK(cold.app.settings_view().rows[3].full() == "Pro Plus 8F21 · 11 kg");
    CHECK(!cold.app.take_save_request());
}

void test_mopeka_model_follows_sensor()
{
    Settings s;
    s.assign(kSlot1, kGas, 11);
    s.set_gas_model(kSlot1, mopeka::Family::Standard, kPro);
    s.assign(kSlot1, kGas, 5);  // nur die Größe
    CHECK(s.gas_family[kSlot1] == mopeka::Family::Standard && s.gas_model[kSlot1] == kPro);
    s.assign(kSlot2, kGas, 5);  // umziehen
    CHECK(s.gas_model[kSlot1] == 0 && s.gas_model[kSlot2] == kPro);
    CHECK(s.gas_family[kSlot2] == mopeka::Family::Standard);
    s.assign(kSlot2, kWarm, 5);  // anderer Sensor
    CHECK(s.gas_model[kSlot2] == 0 && s.gas_family[kSlot2] == mopeka::Family::Pro);
    s.set_gas_model(kSlot2, mopeka::Family::Pro, kPro);
    s.remove(kSlot2);
    CHECK(s.gas_model[kSlot2] == 0);

    // Beim Zuordnen über die Liste steht die Bauart gleich mit drin.
    Rig r;
    r.settings_page();
    r.row(3);
    r.second();
    const Bytes data = mopeka_packet();
    r.app.model.receive(kGas, data.data(), data.size(), -50, r.now);
    r.wait(3);
    r.tap(240, 280);
    CHECK(r.app.page() == Page::Size);
    CHECK(r.tap(240, 630) == Page::Gas && r.app.take_save_request());
    CHECK(r.app.model.settings.gas_model[kSlot1] == kProPlus);
    r.app.model.receive(kGas, data.data(), data.size(), -50, r.now);
    CHECK(!r.app.take_save_request());

    // Im Testmodus wird nichts gelernt, was bleibt.
    Rig test;
    test.app.model.settings.assign(kSlot1, kGas, 11);
    test.app.sim_start();
    test.app.model.receive(kGas, data.data(), data.size(), -50, test.now);
    CHECK(!test.app.take_save_request());
    test.app.sim_stop();
    CHECK(test.app.model.settings.gas_model[kSlot1] == 0 && !test.app.take_save_request());
}

// Das v0.8.0-Update mit dem echten Datensatz: alles bleibt, die Bauart wird
// gelernt und genau einmal gespeichert.
void test_learning_after_v080()
{
    Rig r;
    CHECK(settings_load(kSaved080, sizeof(kSaved080), r.app.model.settings));
    const Settings &s = r.app.model.settings;
    CHECK(s.used[kSlot1] && s.mac[kSlot1] == kGas && s.gas_model[kSlot1] == 0 && s.gas_model[kSlot2] == 0);
    CHECK(r.app.settings_view().rows[3].full() == "Mopeka 8F21 · 11 kg");
    const Bytes data = mopeka_packet();
    int saves = 0;
    for (int i = 0; i < 5; ++i) {
        r.app.model.receive(kGas, data.data(), data.size(), -50, r.now + i);
        saves += r.app.take_save_request();
    }
    CHECK(saves == 1);
    // Neustart ohne Empfang.
    uint8_t blob[kSettingsBytes];
    settings_save(s, blob);
    CHECK(std::memcmp(blob + 1, kSaved080 + 1, sizeof(kSaved080) - 1) == 0);
    Rig cold;
    CHECK(settings_load(blob, sizeof(blob), cold.app.model.settings));
    CHECK(cold.app.settings_view().rows[3].full() == "Pro Plus 8F21 · 11 kg");
    CHECK(cold.app.sensor_title(kGas) == "Mopeka Pro Plus 8F21");
    // Nach dem Schlafen ohne Empfang.
    SensorMemory memory[kRemembered];
    ShuntState shunt{};
    r.app.model.remember(memory, shunt);
    cold.app.model.recall(memory, shunt);
    CHECK(cold.app.settings_view().rows[3].full() == "Pro Plus 8F21 · 11 kg" && !cold.app.take_save_request());
}

bool has_glyphs(const Font &font, const std::string &value)
{
    const char *at = value.c_str();
    while (const uint32_t c = utf8_next(at)) {
        if (font_glyph(font, c).codepoint != c) return false;
    }
    return true;
}

void test_fit_label()
{
    const Font &font = font_get(600, 30);
    CHECK(font.size == 30 && has_glyphs(font, "…"));
    const auto width = [&font](const std::string &value) { return text_width(font, value.c_str()); };
    const SensorLabel blue{"SensorBlue", "2233"};
    // Passt ganz, auch auf den Pixel.
    CHECK(fit_label(font, blue, "", width("SensorBlue 2233")) == "SensorBlue 2233");
    // Wird gekürzt: der Typ, nie die ID und nie der Anhang.
    const std::string cut = fit_label(font, blue, " · 11 kg", width("Senso… 2233 · 11 kg"));
    CHECK(cut == "Senso… 2233 · 11 kg");
    CHECK(fit_label(font, blue, "", width("SensorBlue 2233") - 1).find("… 2233") != std::string::npos);
    CHECK(fit_label(font, blue, "", width("Sen… 2233")) == "Sen… 2233");
    // Weniger als 3 Buchstaben: nur die ID.
    CHECK(fit_label(font, blue, "", width("Sen… 2233") - 1) == "2233");
    CHECK(fit_label(font, blue, " · 5 kg", 10) == "2233 · 5 kg");
    CHECK(fit_label(font, {"XL", "2233"}, "", width("2233") + 5) == "2233");
    // Ohne ID.
    CHECK(fit_label(font, {"", "Sticky"}, "", 300) == "Sticky");
    CHECK(fit_label(font, {}, "", 300).empty());
    // Der gesendete Name ist die ID: erst entfällt der Typ, dann wird er gekürzt.
    const SensorLabel water = water_label("SSBT1A2B", kWarm);
    CHECK(fit_label(font, water, "", 400) == "SuperSense SSBT1A2B");
    CHECK(fit_label(font, water, "", width("SuperSense SSBT1A2B") - 1) == "SSBT1A2B");
    const std::string name = fit_label(font, water, "", width("SSBT1A2B") - 1);
    CHECK(name.size() > 3 && name.compare(name.size() - 3, 3, "…") == 0 && width(name) < width("SSBT1A2B"));
    CHECK(water_label("", kWarm).full() == "SuperSense 4C1E" && water_sensor_name("", kWarm) == "SuperSense 4C1E");
    CHECK(water_sensor_name("SSBT1A2B", kWarm) == "SSBT1A2B");
    CHECK(battery_name(kWarm) == "SX100 4C1E");

    // Die längsten Bezeichnungen in der schmalsten Zeile ("Batterien").
    int narrowest = 1000;
    for (int row = 0; row < 6; ++row) narrowest = std::min(narrowest, settings_value_width(row));
    CHECK(narrowest == settings_value_width(5));
    const Mac wide{2, 0, 0, 0, 0xAA, 0xAA};
    for (const SensorLabel &label : {thermo_label(ThermoType::SensorBlue, wide), shunt_label(wide),
                                     SensorLabel{"SX100", "AAAA, AAAA"}}) {
        CHECK(fit_label(font, label, "", narrowest) == label.full());
    }
    const SensorLabel tank = mopeka_label(wide, mopeka::Family::Pro, 0x0A);
    CHECK(tank.type == "TD40/200");
    const std::string in_row = fit_label(font, tank, " · 11 kg", narrowest);
    CHECK(in_row == tank.full() + " · 11 kg" && width(in_row) <= narrowest);
    const SensorLabel longest = water_label("WWWWWWWWWWWWWWW", wide);
    const std::string shown = fit_label(font, longest, "", narrowest);
    CHECK(width(shown) <= narrowest && shown.compare(0, 3, "WWW") == 0);
    CHECK(shown.compare(shown.size() - 3, 3, "…") == 0 && has_glyphs(font, shown));
}

void test_settings_names()
{
    Rig r;
    Settings &s = r.app.model.settings;
    const auto row = [&r](int i) { return r.app.settings_view().rows[i].full(); };
    for (int i = 0; i < 6; ++i) CHECK(row(i).empty());
    s.set_innen(InnenSource::Sticky);
    CHECK(row(0) == "Sticky");
    s.assign_thermo(kInnen, kWarm);
    s.assign_thermo(kAussen, kBlue, ThermoType::SensorBlue);
    CHECK(row(0) == "Ruuvi 4C1E" && row(1) == "SensorBlue 2233");
    s.assign_water(kWarm, 0, "SSBT1A2B");
    CHECK(row(2) == "SuperSense SSBT1A2B");
    s.assign_water(kWarm, 0, "");
    CHECK(row(2) == "SuperSense 4C1E");
    s.assign_battery(1, kCold, 0);
    CHECK(row(5) == "SX100 B72A");
    s.assign_battery(0, kWarm, 0);
    CHECK(row(5) == "SX100 4C1E, B72A");
    s.assign_shunt(kShunt);
    CHECK(row(5) == "SmartShunt 7D30");
}

}  // namespace

void test_radio()
{
    test_version_label();
    test_sensorblue_decoder();
    test_sensorblue_settings();
    test_sensorblue_after_sleep();
    test_sensorblue_pages();
    test_settings_from_v080();
    test_mopeka_model_is_learned();
    test_mopeka_model_follows_sensor();
    test_learning_after_v080();
    test_fit_label();
    test_settings_names();
    test_ruuvi_vectors();
    test_victron_vectors();
    test_values_and_aux_modes();
    test_upgrade_settings();
    test_move_ruuvi();
    test_wait_for_missing_sensors();
    test_portal_input();
    test_page_changes();
    test_key_flow();
    test_no_reception();
    test_timeouts_and_scan_mode();
    test_temperature_history_fields();
    test_sim_leaves_nothing();
    test_http_way();
    test_wrong_after_wifi();
    test_random_keys();
    test_single_packet();
}
