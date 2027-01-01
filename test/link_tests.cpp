// SuperSense, Supervolt: Decoder, Abgleich, Einstellungen, Verbindungsablauf und
// Planer. Namen, Adressen und Rohwerte sind erfunden.
#include <cmath>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

#include "app/app.h"
#include "check.h"
#include "config.h"
#include "history/recorder.h"
#include "link/linker.h"
#include "power/session.h"
#include "power/state.h"
#include "sim/link_sim.h"
#include "sim/sim.h"

namespace {

using Bytes = std::vector<uint8_t>;

Bytes hex(const std::string &text)
{
    Bytes out;
    for (size_t i = 0; i + 1 < text.size(); i += 2) {
        out.push_back(static_cast<uint8_t>(std::stoi(text.substr(i, 2), nullptr, 16)));
    }
    return out;
}

bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }

void test_supersense_decoder()
{
    supersense::Reading r{};
    const Bytes good = hex("0427021599990001");
    CHECK(supersense::decode(good.data(), good.size(), r));
    CHECK(r.value[0] == 427 && r.value[1] == 215 && r.value[2] == 9999 && r.value[3] == 1);
    CHECK(!supersense::decode(good.data(), 7, r));
    const Bytes longer = hex("042702159999000100");
    CHECK(!supersense::decode(longer.data(), longer.size(), r));
    for (const char *bad : {"0A27021599990001", "042F021599990001", "04270215999900A1"}) {
        const Bytes data = hex(bad);
        CHECK(!supersense::decode(data.data(), data.size(), r));
    }
}

// Rahmen aus tests/bms/test_jbd_bms.py von github.com/patman15/aiobmsble (Apache-2.0).
const char *kFrame = "DD03001D0618FEE101F201F4002A2C7C00000000000080640304030B8B0B8A0B84F88477";
const char *kFrameTenths =
    "DD030026" "0530FFC6126F18880025307700000000000062480304030B720B600B6188000019A9126F0000" "F82077";

void test_jbd_decoder()
{
    const Bytes frame = hex(kFrame);
    jbd::Reading r{};
    CHECK(jbd::decode(frame.data(), frame.size(), r));
    CHECK(near(r.voltage, 15.6f) && near(r.current_a, -2.87f) && r.soc == 100 && r.temps == 3);
    CHECK(near(r.temp_c, (22.4f + 22.3f + 21.7f) / 3) && near(r.remaining_ah, 4.98f) && near(r.nominal_ah, 5.0f));

    const Bytes tenths = hex(kFrameTenths);
    CHECK(jbd::decode(tenths.data(), tenths.size(), r));
    CHECK(near(r.current_a, -5.8f) && near(r.remaining_ah, 471.9f) && near(r.nominal_ah, 629.9f - 1.9f));
    CHECK(near(r.voltage, 13.28f) && r.soc == 72 && near(r.temp_c, (19.9f + 18.1f + 18.2f) / 3));

    // In Stücken zu 20 Bytes; Reste davor zählen nicht.
    for (const Bytes &whole : {frame, tenths}) {
        jbd::Assembler a;
        const Bytes noise{0x12, 0x34};
        CHECK(a.add(noise.data(), noise.size()) == jbd::Frame::Incomplete && a.size() == 0);
        jbd::Frame state = jbd::Frame::Incomplete;
        for (size_t i = 0; i < whole.size(); i += 20) {
            CHECK(state == jbd::Frame::Incomplete);
            state = a.add(whole.data() + i, std::min<size_t>(20, whole.size() - i));
        }
        CHECK(state == jbd::Frame::Ok && a.size() == whole.size());
    }
    for (size_t length = 0; length < frame.size(); ++length) CHECK(!jbd::decode(frame.data(), length, r));
    for (size_t i : {size_t{0}, size_t{1}, size_t{2}, size_t{3}, size_t{8}, frame.size() - 2, frame.size() - 1}) {
        Bytes broken = frame;
        broken[i] ^= 0x80;
        CHECK(!jbd::decode(broken.data(), broken.size(), r));
    }
    // Mehr Fühler behauptet, als in den Daten stehen.
    Bytes lying = frame;
    lying[26] = 40;
    uint32_t sum = 0;
    for (size_t i = 2; i < lying.size() - 3; ++i) sum += lying[i];
    lying[lying.size() - 3] = static_cast<uint8_t>((0x10000 - sum) >> 8);
    lying[lying.size() - 2] = static_cast<uint8_t>(0x10000 - sum);
    CHECK(!jbd::decode(lying.data(), lying.size(), r));
    const Bytes simulated = sim::jbd_frame(88, 13.29f, -2.1f, 14.0f);
    CHECK(jbd::decode(simulated.data(), simulated.size(), r) && r.soc == 88 && near(r.temp_c, 14.0f));
}

tank::Calibration invented()
{
    tank::Calibration c;
    c.count = 6;
    const tank::Point points[] = {{0, 0}, {200, 1400}, {400, 1760}, {600, 2040}, {800, 2300}, {1000, 2480}};
    std::copy(points, points + 6, c.point);
    return c;
}

void test_calibration()
{
    const tank::Calibration c = invented();
    CHECK(tank::check(c) == tank::Error::None);
    CHECK(near(tank::promille(c, 700), 100) && near(tank::promille(c, 1802), 430));
    CHECK(near(tank::promille(c, 2399), 910) && tank::promille(c, 2600) == 1000 && tank::promille(c, 0) == 0);
    CHECK(near(tank::promille(tank::Calibration{}, 2475), 1000) && tank::litres(430, 100) == 43);

    tank::Calibration bad = c;
    bad.point[2].raw = 1400;
    CHECK(tank::check(bad) == tank::Error::Raw);
    bad = c;
    bad.point[2].promille = 200;
    CHECK(tank::check(bad) == tank::Error::Percent);
    bad = c;
    bad.point[5].raw = 9999;
    CHECK(tank::check(bad) == tank::Error::Raw);
    bad = c;
    bad.point[0].promille = 10;
    CHECK(tank::check(bad) == tank::Error::Ends);
    bad.count = 1;
    CHECK(tank::check(bad) == tank::Error::Count);

    tank::Calibration m;  // Vorgabe: 0 und 2475
    CHECK(tank::remember(m, 0, 100, 40) && m.count == 2 && m.point[0].raw == 40);
    CHECK(tank::remember(m, 100, 100, 2500) && m.count == 2 && m.point[1].raw == 2500);
    CHECK(tank::remember(m, 50, 100, 1200) && m.count == 3 && m.point[1].promille == 500);
    CHECK(tank::remember(m, 55, 100, 1300) && m.count == 3 && m.point[1].promille == 550);  // 5 Punkte nah
    CHECK(tank::remember(m, 40, 100, 1000) && m.count == 4);                                // 15 entfernt
    CHECK(tank::remember(m, 45, 100, 1100) && m.count == 4);
    CHECK(m.point[1].promille == 450 && m.point[2].promille == 550);  // Gleichstand: der untere
    const tank::Calibration before = m;
    CHECK(!tank::remember(m, 70, 100, 900));   // Rohwert passt nicht zwischen die Nachbarn
    CHECK(!tank::remember(m, 0, 100, 1100));
    CHECK(std::memcmp(&before, &m, sizeof(m)) == 0);
    tank::Calibration full = invented();
    CHECK(tank::remember(full, 5, 100, 300) && full.count == 6 && full.point[1].promille == 50);
    CHECK(tank::step(100, 1, 5, 500) == 105 && tank::step(92, 1, 5, 500) == 95 && tank::step(92, -1, 5, 500) == 90);
    CHECK(tank::step(5, -1, 5, 500) == 5 && tank::step(500, 1, 5, 500) == 500);
}

void test_settings_migration()
{
    Settings old;
    old.assign(kSlot1, sim::kBatteryMacA, 11);
    old.set_innen(InnenSource::Sticky);
    old.assign_shunt(sim::kWaterMac);
    old.change_interval(2);
    uint8_t blob[kSettingsBytes];
    settings_save(old, blob);
    // v0.5.0: dieselben ersten 46 Bytes mit Version 3.
    uint8_t v3[kSettingsV3Bytes];
    std::memcpy(v3, blob, sizeof(v3));
    v3[0] = 3;
    Settings got;
    CHECK(settings_load(v3, sizeof(v3), got));
    CHECK(got.used[kSlot1] && got.size[kSlot1] == 11 && got.innen == InnenSource::Sticky && got.shunt_used);
    CHECK(got.interval_min == 40 && std::memcmp(got.generation, old.generation, sizeof(got.generation)) == 0);
    CHECK(!got.water_used && got.tank_l == 100 && got.calibration.count == 2 && got.battery_count() == 0);
    CHECK(!settings_load(v3, sizeof(v3) - 1, got) && !settings_load(blob, sizeof(v3), got));

    Settings s = old;
    s.assign_water(sim::kWaterMac, 1, "SSBT1A2B");
    s.tank_l = 92;
    s.calibration = invented();
    s.assign_battery(0, sim::kBatteryMacA, 0);
    s.assign_battery(1, sim::kBatteryMacB, 1);
    settings_save(s, blob);
    Settings back;
    CHECK(settings_load(blob, sizeof(blob), back));
    uint8_t again[kSettingsBytes];
    settings_save(back, again);
    CHECK(std::memcmp(blob, again, sizeof(blob)) == 0);
    CHECK(back.water_used && back.water_type == 1 && std::string(back.water_name.data()) == "SSBT1A2B");
    CHECK(back.tank_l == 92 && back.calibration.count == 6 && back.battery_count() == 2);

    // Beschädigt: nur die betroffenen Felder fallen auf die Vorgabe zurück.
    constexpr size_t kName = 46 + 8, kTank = 46 + 30, kCal = 46 + 32, kSecond = 46 + 57 + 8;
    uint8_t broken[kSettingsBytes];
    std::memcpy(broken, blob, sizeof(blob));
    broken[kName] = 0x01;
    std::memset(broken + kName + 1, 'x', kDeviceName - 1);
    broken[kTank] = 0xff;
    broken[kTank + 1] = 0xff;
    broken[kCal] = 200;
    std::memcpy(broken + kSecond, broken + kSecond - 8, 8);  // zweimal dieselbe Batterie
    CHECK(settings_load(broken, sizeof(broken), back));
    CHECK(back.water_used && back.water_name[0] == '?' && back.water_name[kDeviceName - 1] == 0);
    CHECK(back.tank_l == 100 && tank::check(back.calibration) == tank::Error::None && back.calibration.count == 2);
    CHECK(back.battery_used[0] && !back.battery_used[1] && back.used[kSlot1] && back.shunt_used);
    uint32_t state = 7;
    for (int round = 0; round < 2000; ++round) {
        for (size_t i = 1; i < sizeof(broken); ++i) {
            state = state * 1103515245 + 12345;
            broken[i] = static_cast<uint8_t>(state >> 16);
        }
        CHECK(settings_load(broken, sizeof(broken), back) && tank::check(back.calibration) == tank::Error::None &&
              back.tank_l >= 5 && back.tank_l <= 500);
    }
}

void test_assignment_rules()
{
    Settings s;
    s.assign_water(sim::kWaterMac, 0, "SSBT1A2B");
    s.calibration = invented();
    s.tank_l = 80;
    s.remove_water();
    s.assign_water(sim::kWaterMac, 0, "SSBT1A2B");  // derselbe: Abgleich bleibt
    CHECK(s.calibration.count == 6 && s.tank_l == 80);
    s.remove_water();
    s.assign_water(sim::kBatteryMacA, 0, "SSBT0000");  // ein anderer
    CHECK(s.calibration.count == 2 && s.tank_l == 80);

    const uint8_t before = s.generation[kAufbau];
    s.assign_battery(0, sim::kBatteryMacA, 0);
    CHECK(s.generation[kAufbau] != before);
    s.assign_battery(1, sim::kBatteryMacA, 0);  // wandert
    CHECK(!s.battery_used[0] && s.battery_used[1] && s.battery_count() == 1);
    s.assign_shunt(sim::kBatteryMacB);
    const uint8_t with_shunt = s.generation[kAufbau];
    s.assign_battery(0, sim::kWaterMac, 0);
    s.remove_battery(0);
    CHECK(s.generation[kAufbau] == with_shunt);
}

void feed(Model &m, uint32_t now, bool water = true, bool batteries = true)
{
    for (const sim::Packet &p : sim::packets(1)) {
        const bool is_water = p.mac == sim::kWaterMac;
        const bool is_battery = p.mac == sim::kBatteryMacA || p.mac == sim::kBatteryMacB;
        if ((is_water && water) || (is_battery && batteries)) {
            m.receive(p.mac, p.data.data(), p.data.size(), p.rssi, now, 1);
        }
    }
}

void test_model_values()
{
    Model m;
    feed(m, 10);
    const Sensor *w = m.find(sim::kWaterMac);
    CHECK(w && w->kind == Kind::Water && std::string(w->name.data()) == "SSBT1A2B" && w->addr_type == 1);
    CHECK(m.find(sim::kBatteryMacA) && m.find(sim::kBatteryMacA)->kind == Kind::Battery);

    CHECK(!m.configured(kWasser) && !m.configured(kAufbau));
    m.assign_water(sim::kWaterMac, 1, "SSBT1A2B");
    m.apply_water(990, 100);
    CHECK(m.field(kWasser, 100).has && near(m.field(kWasser, 100).value, 40.0f));
    CHECK(m.field(kWasser, 100 + 135 * 60 - 1).has && !m.field(kWasser, 100 + 135 * 60).has);
    m.settings.interval_min = 120;  // 2,5 Intervalle sind länger als 2 Std. 15
    CHECK(m.field(kWasser, 100 + 135 * 60).has && !m.field(kWasser, 100 + 300 * 60).has);
    m.settings.interval_min = 30;

    m.assign_battery(0, sim::kBatteryMacA, 0);
    m.assign_battery(1, sim::kBatteryMacB, 0);
    jbd::Reading a{}, b{};
    a.soc = 88;
    b.soc = 76;
    CHECK(m.configured(kAufbau) && !m.configured(kStarter) && !m.field(kAufbau, 100).has);
    m.apply_battery(0, a, 100);
    CHECK(near(m.field(kAufbau, 100).value, 88));
    m.apply_battery(1, b, 200);
    CHECK(near(m.field(kAufbau, 200).value, 82) && near(m.field(kAufbau, 100 + 135 * 60).value, 76));
    // Mit SmartShunt gilt immer nur er, auch ohne Empfang.
    m.assign_shunt(sim::kWaterMac, sim::kPublicTestKey);
    CHECK(m.configured(kAufbau) && !m.field(kAufbau, 200).has && !m.house_from_batteries());
    m.remove_shunt();
    CHECK(near(m.field(kAufbau, 200).value, 82));
    m.remove_battery(0);
    CHECK(near(m.field(kAufbau, 200).value, 76));
    m.remove_water();
    CHECK(!m.field(kWasser, 100).has && !m.link.water.valid);
}

// Steuerbare Verbindung: Ereignisse von Hand.
struct FakeTransport : conn::Transport {
    std::deque<conn::Event> events;
    std::vector<conn::Command> sent;
    int reads = 0, disconnects = 0;
    bool send_ok = true;
    uint32_t connect_ms = 0;
    bool connect(conn::Device, const Mac &, uint8_t, uint32_t limit, uint32_t) override { connect_ms = limit; return true; }
    bool ready() const override { return true; }
    bool read_level(uint32_t) override { return ++reads; }
    bool send(conn::Command c, uint32_t) override { sent.push_back(c); return send_ok; }
    void disconnect() override { ++disconnects; events.clear(); }
    bool idle() const override { return true; }
    bool poll(conn::Event &e, uint32_t) override
    {
        if (events.empty()) return false;
        e = events.front();
        events.pop_front();
        return true;
    }
    void push(conn::Event::Type type, const Bytes &data = {}, bool from_read = false)
    {
        conn::Event e{};
        e.type = type;
        e.from_read = from_read;
        e.length = static_cast<uint16_t>(data.size());
        std::copy(data.begin(), data.end(), e.data);
        events.push_back(e);
    }
};

void test_query_supersense()
{
    FakeTransport t;
    conn::Query q;
    conn::Result r;
    const auto begin = [&](bool timer) {
        t.sent.clear();
        q.start(t, conn::Device::SuperSense, sim::kWaterMac, 0, 0, conn::limits(conn::Device::SuperSense, timer));
        t.push(conn::Event::Connected);
        CHECK(!q.poll(100, r) && t.reads > 0 && t.sent.empty());
    };
    begin(true);
    CHECK(!q.poll(1000, r) && t.sent.empty());
    CHECK(!q.poll(1100, r) && t.sent.size() == 1 && t.sent[0] == conn::Command::SuperSenseWake);
    t.push(conn::Event::Data, hex("1802999999999999"));
    CHECK(q.poll(1500, r) && r.outcome == conn::Outcome::Ok && r.notified && r.level.value[0] == 1802);
    CHECK(!q.active() && t.disconnects > 0);

    // Keine Meldung: der gelesene Wert gilt.
    begin(true);
    t.push(conn::Event::Data, hex("1500999999999999"), true);
    CHECK(!q.poll(5000, r) && !q.poll(24999, r));
    CHECK(q.poll(25000, r) && r.outcome == conn::Outcome::Ok && !r.notified && r.level.value[0] == 1500);
    // Abbruch vor dem Weckbefehl: der gelesene Wert gilt nicht.
    begin(false);
    t.push(conn::Event::Data, hex("1500999999999999"), true);
    t.push(conn::Event::Disconnected);
    CHECK(q.poll(200, r) && r.outcome == conn::Outcome::Rejected);
    begin(true);
    CHECK(!q.poll(1100, r));
    t.push(conn::Event::Data, hex("9999999999999999"));
    CHECK(q.poll(1500, r) && r.outcome == conn::Outcome::NoValue);
    begin(true);
    CHECK(!q.poll(1100, r));
    t.push(conn::Event::Data, hex("18A2999999999999"));
    CHECK(!q.poll(1500, r) && q.poll(25000, r) && r.outcome == conn::Outcome::Invalid);
    begin(true);
    CHECK(!q.poll(1100, r) && q.poll(25000, r) && r.outcome == conn::Outcome::NoData);
    // Bis "Connected" höchstens 10 s im Timer-Zyklus, 15 s wach.
    for (bool timer : {true, false}) {
        const uint32_t limit = timer ? 10000 : 15000;
        q.start(t, conn::Device::SuperSense, sim::kWaterMac, 0, 0, conn::limits(conn::Device::SuperSense, timer));
        CHECK(t.connect_ms == limit);
        CHECK(!q.poll(limit - 1, r) && q.poll(limit, r) && r.outcome == conn::Outcome::ConnectFailed);
    }
    // Spät verbunden: die Gesamtgrenze zählt trotzdem ab dem Start.
    for (bool timer : {true, false}) {
        const uint32_t total = timer ? 25000 : 75000;
        q.start(t, conn::Device::SuperSense, sim::kWaterMac, 0, 0, conn::limits(conn::Device::SuperSense, timer));
        CHECK(!q.poll(9000, r));
        t.push(conn::Event::Connected);
        CHECK(!q.poll(9900, r) && !q.poll(total - 1, r) && q.poll(total, r) && r.duration_ms == total);
    }

    // Auf den Füllstand wird nie geschrieben: kein Befehl führt dorthin.
    for (conn::Command c : {conn::Command::SuperSenseWake, conn::Command::JbdReadBasicInfo}) {
        const conn::CommandBytes bytes = conn::command_bytes(c);
        CHECK(bytes.target == conn::Target::SuperSenseCommand || bytes.target == conn::Target::JbdWrite);
    }
    CHECK(std::memcmp(conn::kSuperSenseCommand.bytes, conn::kSuperSenseLevel.bytes, 16) != 0);
    CHECK(conn::command_bytes(conn::Command::SuperSenseWake).length == 7);
    const conn::CommandBytes read = conn::command_bytes(conn::Command::JbdReadBasicInfo);
    CHECK(Bytes(read.data, read.data + read.length) == hex("DDA50300FFFD77"));
}

conn::Result run_query(sim::LinkSim &s, conn::Device device, const Mac &mac, bool timer)
{
    conn::Query q;
    conn::Result r;
    q.start(s, device, mac, 0, 0, conn::limits(device, timer));
    for (uint32_t t = 0; t <= 80000; t += 100) {
        if (q.poll(t, r)) return r;
    }
    CHECK(false);
    return r;
}

// Als neue Messung zählt nur eine Meldung nach dem Weckbefehl.
void test_query_early_notification()
{
    FakeTransport t;
    conn::Query q;
    conn::Result r;
    const auto begin = [&] {
        q.start(t, conn::Device::SuperSense, sim::kWaterMac, 0, 0, conn::limits(conn::Device::SuperSense, true));
        t.push(conn::Event::Connected);
        CHECK(!q.poll(100, r));
    };
    begin();
    t.push(conn::Event::Data, hex("1500999999999999"), true);
    t.push(conn::Event::Data, hex("1700999999999999"));
    CHECK(!q.poll(500, r) && !q.poll(1100, r) && !q.poll(1500, r));
    CHECK(q.poll(25000, r) && r.outcome == conn::Outcome::Ok && !r.notified && r.level.value[0] == 1500);
    CHECK(r.early && r.early_valid && r.early_level.value[0] == 1700);
    // Die spätere Meldung zählt; gelesener Wert und Zeit stehen fürs Log dabei.
    begin();
    t.push(conn::Event::Data, hex("1500999999999999"), true);
    t.push(conn::Event::Data, hex("1700999999999999"));
    CHECK(!q.poll(500, r) && !q.poll(1100, r));
    t.push(conn::Event::Data, hex("1802999999999999"));
    CHECK(q.poll(3400, r) && r.notified && r.level.value[0] == 1802 && r.after_wake_ms == 2300);
    CHECK(r.has_read && r.read.value[0] == 1500 && r.early);
    // Eine frühe ungültige Meldung ändert das Ergebnis nicht.
    begin();
    t.push(conn::Event::Data, hex("18A2999999999999"));
    CHECK(!q.poll(500, r) && !q.poll(1100, r) && q.poll(25000, r));
    CHECK(r.outcome == conn::Outcome::NoData && r.early && !r.early_valid);
}

// Weckbefehl nicht angenommen: Fehlschlag, der gelesene Wert gilt nicht.
void test_query_wake_rejected()
{
    FakeTransport t;
    conn::Query q;
    conn::Result r;
    const auto begin = [&](conn::Device device) {
        q.start(t, device, sim::kWaterMac, 0, 0, conn::limits(device, true));
        t.push(conn::Event::Connected);
        CHECK(!q.poll(100, r));
    };
    const auto read = [&] { t.push(conn::Event::Data, hex("1500999999999999"), true); };
    t.send_ok = false;
    begin(conn::Device::SuperSense);
    read();
    CHECK(q.poll(1100, r) && r.outcome == conn::Outcome::Rejected && !q.active());
    t.send_ok = true;
    begin(conn::Device::SuperSense);
    read();
    CHECK(!q.poll(1100, r));
    t.push(conn::Event::Rejected);
    CHECK(q.poll(1200, r) && r.outcome == conn::Outcome::Rejected);
    // Abbruch vor dem Weckbefehl, mit und ohne gelesenen Wert.
    for (bool with_read : {true, false}) {
        for (conn::Event::Type end : {conn::Event::Disconnected, conn::Event::Failed}) {
            begin(conn::Device::SuperSense);
            if (with_read) read();
            t.push(end);
            CHECK(q.poll(500, r) && r.outcome == conn::Outcome::Rejected);
        }
    }
    // Angenommen, dann Abbruch: der gelesene Wert darf angezeigt werden.
    begin(conn::Device::SuperSense);
    read();
    CHECK(!q.poll(1100, r));
    t.push(conn::Event::Disconnected);
    CHECK(q.poll(1500, r) && r.outcome == conn::Outcome::Ok && !r.notified);
    // Supervolt wie bisher.
    t.send_ok = false;
    begin(conn::Device::Sx100);
    t.push(conn::Event::Rejected);
    CHECK(!q.poll(200, r) && q.active());
    q.abort();
    CHECK(std::string(conn::outcome_name(conn::Outcome::Rejected)) == "Befehl nicht angenommen");
}

void test_query_faults()
{
    using conn::Device;
    using conn::Outcome;
    const auto water = [](sim::Fault f, bool timer = true) {
        sim::LinkSim s;
        s.water = f;
        return run_query(s, Device::SuperSense, sim::kWaterMac, timer);
    };
    const auto battery = [](sim::Fault f, bool timer = true) {
        sim::LinkSim s;
        s.battery = f;
        return run_query(s, Device::Sx100, sim::kBatteryMacA, timer);
    };
    CHECK(water(sim::Fault::Ok).outcome == Outcome::Ok && water(sim::Fault::Ok).level.value[0] == 1802);
    CHECK(water(sim::Fault::SecondValue).level.value[1] == 215 && water(sim::Fault::SecondValue).level.value[0] == 1802);
    CHECK(water(sim::Fault::ConnectFail).outcome == Outcome::ConnectFailed);
    CHECK(water(sim::Fault::NoData).outcome == Outcome::NoData);
    CHECK(water(sim::Fault::Invalid).outcome == Outcome::Invalid);
    CHECK(water(sim::Fault::Slow).outcome == Outcome::NoData);
    CHECK(water(sim::Fault::Slow, false).outcome == Outcome::Ok);
    CHECK(water(sim::Fault::Drop).outcome == Outcome::Invalid);
    CHECK(battery(sim::Fault::Ok).outcome == Outcome::Ok && battery(sim::Fault::Ok).battery.soc == 88);
    CHECK(battery(sim::Fault::ConnectFail).outcome == Outcome::ConnectFailed);
    CHECK(battery(sim::Fault::NoData).outcome == Outcome::NoData);
    CHECK(battery(sim::Fault::Invalid).outcome == Outcome::Invalid);
    CHECK(battery(sim::Fault::Slow).outcome == Outcome::NoData);
    CHECK(battery(sim::Fault::Slow, false).outcome == Outcome::NoData);  // auch wach nur 25 s
    CHECK(battery(sim::Fault::Second).outcome == Outcome::Ok && battery(sim::Fault::Second).duration_ms < 5000);
    CHECK(battery(sim::Fault::Drop).outcome == Outcome::NoData);

    sim::LinkSim s;  // 50 Verbindungen nacheinander
    for (int i = 0; i < 50; ++i) {
        const bool w = i % 2 == 0;
        CHECK(run_query(s, w ? Device::SuperSense : Device::Sx100, w ? sim::kWaterMac : sim::kBatteryMacB,
                        true).outcome == Outcome::Ok);
    }
    CHECK(s.connects == 50);
}

// Nachgespielte Zyklen: der Planer mit Modell und vorgespielter Verbindung.
struct Plan {
    Model model;
    conn::Linker linker;
    sim::LinkSim sim;
    uint32_t now_ms = 0;
    bool water_heard = true, batteries_heard = true;
    std::vector<conn::Finished> done;

    uint32_t now() const { return now_ms / 1000; }
    void step(bool timer, bool adverts_done = true)
    {
        now_ms += 200;
        if (now_ms % 1000 == 0) feed(model, now(), water_heard, batteries_heard);
        conn::Finished f;
        if (linker.service(model, sim, {now_ms, now(), timer, adverts_done, false}, f)) {
            if (f.result.outcome == conn::Outcome::Ok && f.target == conn::kWater) {
                model.apply_water(f.result.level.value[0], now());
            }
            done.push_back(f);
        }
    }
    void wake()
    {
        for (Sensor &s : model.sensors) s = Sensor{};  // übersteht den Schlaf nicht
        linker.begin_cycle(now(), now_ms);
    }
    // Ein Timer-Zyklus: wach, solange etwas offen ist; liefert die Wachzeit.
    uint32_t cycle(uint32_t at_s)
    {
        now_ms = at_s * 1000;
        wake();
        const uint32_t start = now();
        step(true);
        while (now() - start < 90 && linker.pending(model, now(), true)) step(true);
        return now() - start;
    }
};

void assign_all(Plan &p)
{
    p.model.settings.assign_water(sim::kWaterMac, 0, "SSBT1A2B");
    p.model.settings.assign_battery(0, sim::kBatteryMacA, 0);
    p.model.settings.assign_battery(1, sim::kBatteryMacB, 0);
}

void test_plan_hourly_and_shunt()
{
    Plan p;
    assign_all(p);
    CHECK(p.cycle(1000) < 15 && p.done.size() == 3);
    CHECK(p.done[0].target == 0 && p.done[1].target == 1 && p.done[2].target == 2);
    CHECK(p.cycle(1000 + 1800) <= 1 && p.done.size() == 3);  // erst nach einer Stunde wieder
    p.cycle(1000 + 3564);  // die Schlafuhr läuft etwas zu schnell
    CHECK(p.done.size() == 6);
    p.model.settings.assign_shunt(sim::kBatteryMacA);
    CHECK(conn::Linker::scheduled(p.model) == 1);
    p.cycle(1000 + 7200);
    CHECK(p.done.size() == 7 && p.done.back().target == 0);
}

void test_plan_twelve_volt_off()
{
    Plan p;
    p.model.settings.assign_water(sim::kWaterMac, 0, "SSBT1A2B");
    p.water_heard = false;
    uint32_t at = 1000;
    int waited = 0;
    for (int i = 0; i < 12; ++i, at += 1800) waited += p.cycle(at) >= 40;
    CHECK(p.sim.connects == 0 && p.linker.memory.target[0].failures >= 3);
    CHECK(p.linker.memory.target[0].last_fail == conn::Fail::NotHeard);
    // Gewartet wird nur, wenn regulär fällig: dreimal stündlich, dann alle 4 Stunden.
    CHECK(waited >= 3 && waited <= 5);
    // Wieder an: im nächsten Zyklus sofort, lange vor Ablauf der 4 Stunden.
    p.water_heard = true;
    CHECK(p.cycle(at) < 15 && p.sim.connects == 1);
    CHECK(p.done.back().result.outcome == conn::Outcome::Ok && p.linker.memory.target[0].failures == 0);
}

void test_plan_audible_without_data()
{
    Plan p;
    p.model.settings.assign_water(sim::kWaterMac, 0, "SSBT1A2B");
    p.sim.water = sim::Fault::NoData;
    for (uint32_t i = 0; i < 24; ++i) CHECK(p.cycle(1000 + i * 1800) <= 30);  // 12 Stunden
    // 3 stündlich, danach alle 4 Stunden; nicht in jedem Zyklus.
    CHECK(p.sim.connects >= 4 && p.sim.connects <= 6);
    CHECK(p.linker.memory.target[0].last_fail == conn::Fail::Heard);
    p.sim.water = sim::Fault::Ok;
    for (uint32_t i = 24; i < 32; ++i) p.cycle(1000 + i * 1800);
    CHECK(p.linker.memory.target[0].failures == 0);
}

void test_plan_budget()
{
    Plan p;
    assign_all(p);
    p.sim.water = p.sim.battery = sim::Fault::NoData;  // je 20 s
    CHECK(p.cycle(1000) <= 80);
    CHECK(p.done.size() == 3 || p.done.size() == 2);
    // Langsame Werbepaket-Sensoren: erst ab Sekunde 40, dann reicht es für eine.
    Plan late;
    assign_all(late);
    late.sim.water = late.sim.battery = sim::Fault::NoData;
    late.now_ms = 1000000;
    late.wake();
    while (late.now() - 1000 < 40) late.step(true, false);
    CHECK(late.sim.connects == 0);
    while (late.now() - 1000 < 90 && late.linker.pending(late.model, late.now(), true)) late.step(true);
    CHECK(late.now() - 1000 <= 80 && late.sim.connects == 1);
    CHECK(late.linker.memory.target[1].deferred && late.linker.memory.target[2].deferred);
    CHECK(late.linker.memory.target[1].failures == 0 && !late.linker.memory.target[1].attempted);
    // Aufgeschobene kommen im nächsten Zyklus zuerst.
    late.sim.water = late.sim.battery = sim::Fault::Ok;
    late.done.clear();
    late.cycle(1000 + 3600);
    CHECK(late.done.size() == 3 && late.done[0].target == 1 && late.done[1].target == 2);
}

void test_plan_triggers()
{
    Plan p;
    p.model.settings.assign_water(sim::kWaterMac, 0, "SSBT1A2B");
    p.now_ms = 100000;
    p.wake();
    const auto run = [&p](int seconds) {
        for (int i = 0; i < seconds * 5; ++i) p.step(false);
    };
    run(10);  // am Kabel: stündlich
    CHECK(p.sim.connects == 1);
    p.linker.request(1);
    run(5);
    CHECK(p.sim.connects == 1);  // unter 60 s
    run(60);
    p.linker.request(1);
    run(5);
    CHECK(p.sim.connects == 2);
    run(3600);
    CHECK(p.sim.connects == 3);
    // Zuordnung: sofort, auch ohne 60 s.
    p.linker.request_user(conn::battery_target(0), sim::kBatteryMacA, 0);
    run(10);
    CHECK(p.done.back().user && p.done.back().result.outcome == conn::Outcome::Ok);
    p.linker.request_user(0, sim::kWaterMac, 0);
    p.step(false);
    CHECK(p.linker.active() && p.linker.user_pending());
    p.linker.cancel_user();
    CHECK(!p.linker.active() && !p.linker.user_pending());
    // Während Suche oder WLAN wird nicht verbunden.
    conn::Finished f;
    p.linker.request_user(0, sim::kWaterMac, 0);
    p.now_ms += 200;
    CHECK(!p.linker.service(p.model, p.sim, {p.now_ms, p.now(), false, true, true}, f) && !p.linker.active());
}

// Bedienung im Testmodus: echte App, vorgespielte Verbindungen.
struct Ui {
    std::vector<uint8_t> buffer = std::vector<uint8_t>(kFrameBytes);
    Canvas canvas{buffer.data(), false};
    App app;
    uint32_t ms = 100000;
    DrawMode drawn = DrawMode::None;
    std::vector<conn::Finished> log;

    Ui()
    {
        app.begin(now());
        app.sim_start();
        step();
    }
    uint32_t now() const { return ms / 1000; }
    bool pending() const { return app.linker.pending(app.model, now(), false); }
    void step()
    {
        ms += 200;
        if (ms % 1000 == 0) {
            for (const sim::Packet &p : sim::packets(1)) {
                app.model.receive(p.mac, p.data.data(), p.data.size(), p.rssi, now());
            }
        }
        const auto done = app.service_link(ms, now(), false, true);
        if (done) log.push_back(*done);
        const DrawMode mode = app.poll(canvas, now(), 3600);
        if (mode != DrawMode::None) drawn = mode;
    }
    void run(int seconds)
    {
        for (int i = 0; i < seconds * 5; ++i) step();
    }
    Page tap(int x, int y)
    {
        step();
        app.tap(x, y, now());
        step();
        return app.page();
    }
    Page back() { return tap(60, 60); }
    Page settings_row(int row)
    {
        app.home(now());
        step();
        tap(340, 760);
        return tap(240, 363 + row * 60 + 30);
    }
};

// "Menge merken" nimmt nur eine neue Meldung an; die Seite zeigt "Gelesen".
void test_app_water_stored()
{
    Ui u;
    u.settings_row(2);
    u.tap(240, 730);
    u.run(4);
    u.app.sim_link.water = sim::Fault::Rejected;
    CHECK(u.tap(240, 290) == Page::WaterConnect);
    u.run(5);
    CHECK(u.app.page() == Page::WaterFail && !u.app.model.settings.water_used);
    // Zuordnen mit nur gelesenem Wert: angezeigt, als gelesen gekennzeichnet.
    u.app.sim_link.water = sim::Fault::ReadOnly;
    u.tap(240, 634);
    u.run(80);
    CHECK(u.app.page() == Page::Water);
    WaterView v = u.app.water_view(u.now(), 3600);
    CHECK(v.raw == "1802" && v.read_only);
    for (sim::Fault fault : {sim::Fault::ReadOnly, sim::Fault::Early}) {
        u.app.sim_link.water = fault;
        u.app.sim_link.raw = 1600;
        CHECK(u.tap(240, 634) == Page::Calib);
        for (int i = 0; i < 20; ++i) u.tap(80, 238);
        u.tap(240, 434);
        u.run(80);
        CHECK(u.app.page() == Page::Calib && u.app.calibration_view().message == "Keine neue Messung");
        CHECK(u.app.model.settings.calibration.count == 2);
        u.back();
        v = u.app.water_view(u.now(), 3600);
        CHECK(v.raw == "1600" && v.read_only);
    }
    u.app.sim_link.water = sim::Fault::Rejected;
    u.app.sim_link.raw = 1500;
    u.tap(240, 634);
    u.tap(240, 434);
    u.run(5);
    CHECK(u.app.calibration_view().message == "Keine Verbindung");
    CHECK(u.app.model.settings.calibration.count == 2);
    u.back();
    CHECK(u.app.water_view(u.now(), 3600).raw == "1600");
    // Mit Meldung: übernommen und wieder "Empfangen".
    u.app.sim_link.water = sim::Fault::Ok;
    u.app.sim_link.raw = 1200;
    u.tap(240, 634);
    u.tap(240, 434);
    u.run(5);
    CHECK(u.app.page() == Page::Water && u.app.model.settings.calibration.count == 3);
    v = u.app.water_view(u.now(), 3600);
    CHECK(v.raw == "1200" && !v.read_only);
}

// Der Planer zählt einen abgelehnten Befehl als "gehört, aber erfolglos".
void test_plan_wake_rejected()
{
    Plan p;
    p.model.settings.assign_water(sim::kWaterMac, 0, "SSBT1A2B");
    p.sim.water = sim::Fault::Rejected;
    p.cycle(1800);
    CHECK(p.done.size() == 1 && p.done[0].result.outcome == conn::Outcome::Rejected);
    CHECK(p.linker.memory.target[conn::kWater].failures == 1);
    CHECK(p.linker.memory.target[conn::kWater].last_fail == conn::Fail::Heard);
    CHECK(!p.model.link.water.valid);
}

void test_app_water()
{
    Ui u;
    CHECK(u.settings_row(2) == Page::Water);
    CHECK(u.tap(240, 730) == Page::WaterList && u.app.scanning() && u.app.scan_active());
    u.run(4);
    const ListView list = u.app.list();
    CHECK(list.rows.size() == 1 && list.rows[0].title == "SSBT1A2B" && !list.rows[0].black);
    CHECK(u.tap(240, 290) == Page::WaterConnect && u.pending() && !u.app.scanning());
    u.run(5);
    CHECK(u.app.page() == Page::Water && u.app.model.settings.water_used);
    WaterView v = u.app.water_view(u.now(), 3600);
    CHECK(v.sensor == "SSBT1A2B" && v.raw == "1802" && v.litres == "73" && v.tank_l == 100);
    CHECK(!u.app.take_save_request());  // Testmodus

    // Tankgröße: nur die Liter ändern sich.
    CHECK(u.tap(400, 336) == Page::Water && u.app.model.settings.tank_l == 105);
    CHECK(u.app.water_view(u.now(), 3600).litres == "76");
    u.tap(80, 336);

    // Menge merken: fragt neu ab; 1802 bei 50 L ersetzt nichts, kommt dazu.
    CHECK(u.tap(240, 634) == Page::Calib && u.app.calibration_view().amount == 75);
    for (int i = 0; i < 5; ++i) u.tap(80, 238);
    CHECK(u.app.calibration_view().amount == 50);
    const int connects = u.app.sim_link.connects;
    CHECK(u.tap(240, 434) == Page::Calib && u.pending());
    u.run(5);
    CHECK(u.app.page() == Page::Water && u.app.sim_link.connects == connects + 1);
    CHECK(u.app.model.settings.calibration.count == 3 && u.app.water_view(u.now(), 3600).litres == "50");
    // Passt nicht: bei 25 L derselbe Rohwert.
    u.tap(240, 634);
    while (u.app.calibration_view().amount > 25) u.tap(80, 238);
    u.app.sim_link.raw = 2400;
    u.tap(240, 434);
    u.run(5);
    CHECK(u.app.page() == Page::Calib && u.app.calibration_view().message == "Passt nicht zu den anderen Werten");
    CHECK(u.app.model.settings.calibration.count == 3);
    u.app.sim_link.water = sim::Fault::ConnectFail;
    u.tap(240, 434);
    u.run(5);
    CHECK(u.app.calibration_view().message == "Keine Verbindung");

    // Fehlschlag beim Zuordnen, erneut versuchen, abbrechen.
    CHECK(u.back() == Page::Water);
    CHECK(u.tap(240, 730) == Page::WaterDelete && u.tap(240, 634) == Page::Water);
    CHECK(!u.app.model.settings.water_used && u.app.model.settings.tank_l == 100);
    u.tap(240, 730);
    u.run(4);
    CHECK(u.tap(240, 290) == Page::WaterConnect);
    u.run(5);
    CHECK(u.app.page() == Page::WaterFail && !u.app.model.settings.water_used);
    u.app.sim_link.water = sim::Fault::Slow;
    CHECK(u.tap(240, 634) == Page::WaterConnect);
    u.run(2);
    CHECK(u.app.linker.active() && u.tap(240, 730) == Page::Water && !u.app.linker.active());
    // Wartezeit über 60 s ohne Eingabe: die Seite bleibt bis zum Ergebnis.
    u.tap(240, 730);
    u.run(4);
    u.tap(240, 290);
    u.app.sim_link.water = sim::Fault::NoData;
    u.run(65);
    CHECK(u.app.page() == Page::WaterConnect);
    u.run(10);
    CHECK(u.app.page() == Page::WaterFail);
    u.app.home(u.now());
    CHECK(u.app.page() == Page::Overview);
    u.app.sim_stop();
    CHECK(!u.app.model.settings.water_used && !u.app.linker.active());
}

void test_app_batteries()
{
    Ui u;
    CHECK(u.settings_row(5) == Page::Batteries);
    CHECK(u.tap(240, 430) == Page::Sv);  // Supervolt 1
    CHECK(u.tap(240, 730) == Page::SvList && u.app.scanning() && u.app.scan_active());
    u.run(4);
    CHECK(u.app.list().rows.size() == 2);
    CHECK(u.tap(240, 290) == Page::SvConnect);
    u.run(5);
    CHECK(u.app.page() == Page::Sv && u.app.model.settings.battery_used[0]);
    const BatteryDetailView one = u.app.battery_view(u.now(), 3600);
    CHECK(one.percent == "88" && one.voltage == "13,29 V" && one.current == "−2,1 A" && one.temperature == "14°");
    CHECK(u.back() == Page::Batteries && u.tap(240, 536) == Page::Sv);
    u.tap(240, 730);
    u.run(4);
    // Die freie Batterie ist nicht schwarz; die belegte wandert beim Antippen.
    const ListView list = u.app.list();
    CHECK(!list.rows[0].black && !list.rows[1].black);
    const int other = list.rows[0].note == "Supervolt 1" ? 1 : 0;
    CHECK(u.tap(240, 290 + 142 * other) == Page::SvConnect);
    u.run(5);
    CHECK(u.app.model.settings.battery_count() == 2);
    const BatteriesView both = u.app.batteries_view(u.now());
    CHECK(both.value == "82" && both.rows[1].value == "88 %" && both.rows[2].value == "76 %");
    CHECK(u.app.overview(u.now(), 3600).aufbau == "82" && u.app.settings_view().rows[5].label.type == "SX100");

    // Übersicht: AI zeigt sie sofort, neue Werte erscheinen nachträglich.
    u.run(70);
    u.app.sim_link.battery = sim::Fault::Second;
    u.app.model.link.battery[0].reading.soc = 10;
    u.app.ai_pressed(u.now());
    u.step();
    CHECK(u.app.page() == Page::Overview && u.drawn == DrawMode::Gray);
    u.drawn = DrawMode::None;
    u.run(2);
    CHECK(u.drawn == DrawMode::None);
    u.run(8);
    CHECK(u.drawn == DrawMode::Gray && u.app.overview(u.now(), 3600).aufbau == "82");

    u.settings_row(5);
    u.tap(240, 430);
    CHECK(u.tap(240, 730) == Page::SvDelete && u.tap(240, 634) == Page::Sv);
    CHECK(u.app.model.settings.battery_count() == 1);
}

void test_app_tank_form()
{
    Ui u;
    u.app.model.assign_water(sim::kWaterMac, 0, "SSBT1A2B");
    u.settings_row(2);
    u.tap(240, 634);
    CHECK(u.tap(240, 742) == Page::TankPortal && u.app.portal_wanted() && !u.app.portal_password().empty());
    CHECK(u.app.portal_page().find("data-sensor=\"SSBT1A2B\"") != std::string::npos);
    const auto post = [&u](const std::string &body) { return u.app.handle_post(body, u.now()); };
    for (const char *bad : {"", "t=4", "t=501", "t=1e2", "t=100&p0=5", "t=100&p0=5&p100=5", "t=100&p0=1&p20=9999&p100=20",
                            "t=100&p0=0&p20=900&p40=800&p100=2000"}) {
        post(bad);
        CHECK(u.app.page() == Page::TankPortal && u.app.model.settings.tank_l == 100 &&
              u.app.model.settings.calibration.count == 2);
    }
    CHECK(post("t=92&p0=&p20=&p40=&p60=&p80=&p100=").find("Gespeichert") != std::string::npos);
    CHECK(u.app.page() == Page::Water && u.app.model.settings.tank_l == 92 &&
          u.app.model.settings.calibration.count == 2 && !u.app.portal_wanted());
    u.tap(240, 634);
    u.tap(240, 742);
    post("t=100&p0=0&p20=1400&p40=&p60=2040&p80=2300&p100=2480");
    CHECK(u.app.model.settings.calibration.count == 5 && u.app.model.settings.calibration.point[2].promille == 600);
    u.tap(240, 634);
    u.tap(240, 742);
    u.run(config::kSchluesselSeiteS);
    CHECK(u.app.page() == Page::Overview && !u.app.portal_wanted());
}

// Supervolt: Antworten von Hand.
void test_query_resend()
{
    FakeTransport t;
    conn::Query q;
    conn::Result r;
    const Bytes good = sim::jbd_frame(88, 13.29f, -2.1f, 14.0f);
    Bytes bad = good;
    bad[bad.size() - 2] ^= 1;
    const auto chunk = [&](const Bytes &frame, size_t from, size_t to) {
        t.push(conn::Event::Data, Bytes(frame.begin() + from, frame.begin() + std::min(to, frame.size())));
    };
    const auto whole = [&](const Bytes &frame) {
        for (size_t i = 0; i < frame.size(); i += 20) chunk(frame, i, i + 20);
    };
    const auto begin = [&](bool timer) {
        t.sent.clear();
        q.start(t, conn::Device::Sx100, sim::kBatteryMacA, 0, 0, conn::limits(conn::Device::Sx100, timer));
        t.push(conn::Event::Connected);
        CHECK(!q.poll(400, r) && t.sent.size() == 1);
    };

    // Erste Anfrage ohne Antwort, die zweite nach 3 s mit.
    begin(true);
    CHECK(!q.poll(3399, r) && t.sent.size() == 1 && !q.poll(3400, r) && t.sent.size() == 2);
    whole(good);
    CHECK(q.poll(3600, r) && r.outcome == conn::Outcome::Ok && r.battery.soc == 88);
    // Erster Rahmen beschädigt, zweiter gut: kein neuer Befehl vor dem Takt.
    begin(true);
    whole(bad);
    CHECK(!q.poll(600, r) && q.active() && !q.poll(3000, r) && t.sent.size() == 1);
    CHECK(!q.poll(3400, r) && t.sent.size() == 2);
    whole(good);
    CHECK(q.poll(3600, r) && r.outcome == conn::Outcome::Ok);
    // Liegen gebliebener Anfang eines alten Rahmens.
    begin(true);
    chunk(good, 0, 20);
    CHECK(!q.poll(600, r) && !q.poll(3400, r) && t.sent.size() == 2);
    whole(good);
    CHECK(q.poll(3600, r) && r.outcome == conn::Outcome::Ok && r.battery.soc == 88);
    // Rest eines alten Rahmens (ohne Anfang) vor dem neuen.
    begin(true);
    chunk(good, 20, good.size());
    whole(good);
    CHECK(q.poll(600, r) && r.outcome == conn::Outcome::Ok && r.battery.soc == 88);
    // Kommt der Anfang kurz vor dem Takt, bleibt er liegen.
    begin(true);
    CHECK(!q.poll(3000, r));
    chunk(good, 0, 20);
    CHECK(!q.poll(3200, r) && !q.poll(3400, r) && t.sent.size() == 2);
    chunk(good, 20, good.size());
    CHECK(q.poll(3600, r) && r.outcome == conn::Outcome::Ok);
    // Nie eine Antwort: alle 3 s ein Befehl, nach 25 s Schluss, auch wach.
    for (bool timer : {true, false}) {
        begin(timer);
        for (uint32_t ms = 600; ms < 25000; ms += 200) CHECK(!q.poll(ms, r));
        CHECK(q.poll(25000, r) && r.outcome == conn::Outcome::NoData && t.sent.size() == 9);
        for (conn::Command c : t.sent) CHECK(c == conn::Command::JbdReadBasicInfo);
    }
    // Zuletzt ein ungültiger Rahmen.
    begin(false);
    whole(bad);
    CHECK(!q.poll(600, r) && q.poll(25000, r) && r.outcome == conn::Outcome::Invalid);
}

// Bluetooth wird nie bereit.
struct DeadTransport : FakeTransport {
    bool ready() const override { return false; }
    bool idle() const override { return false; }
    bool connect(conn::Device, const Mac &, uint8_t, uint32_t, uint32_t) override { return false; }
};

void test_sleep_without_bluetooth_awake()
{
    for (int way = 0; way < 2; ++way) {  // Zuordnung bzw. AI
        Model m;
        m.settings.assign_water(sim::kWaterMac, 0, "SSBT1A2B");
        conn::Linker linker;
        DeadTransport dead;
        Session session;
        session.start(Wake::Cold, 1000);
        linker.begin_cycle(1000, 1000000);
        const uint32_t input = 1020;
        if (way == 0) linker.request_user(conn::kWater, sim::kWaterMac, 0);
        else linker.request(1);
        uint32_t slept = 0;
        for (uint32_t ms = 1000000; ms < 1400000 && slept == 0; ms += 200) {
            conn::Finished f;
            linker.service(m, dead, {ms, ms / 1000, false, true, false}, f);
            const bool pending = linker.pending(m, ms / 1000, false);
            const uint32_t last = ms / 1000 < input ? 1000 : input;  // eine Berührung bei 1020
            const Step step = session.step({ms / 1000, false, last, false, true, false, 0, pending});
            if (session.take_abandon()) linker.discard();
            if (step == Step::DrawAsleep) slept = ms / 1000;
        }
        CHECK(slept == input + config::kAbfrageMaxS && session.sleeping() && !session.take_abandon());
        CHECK(!linker.pending(m, slept, false) && linker.memory.target[0].failures == 0);
        CHECK(session.asleep_drawn(slept, true, false, false) == Step::Sleep);
    }
    // Ohne offene Abfrage wie bisher nach 60 s, ohne Warnung.
    Session session;
    session.start(Wake::Cold, 0);
    CHECK(session.step({60, false, 0, false, true, false}) == Step::DrawAsleep && !session.take_abandon());
}

void test_sleep_without_bluetooth_timer()
{
    Model m;
    m.settings.assign_water(sim::kWaterMac, 0, "SSBT1A2B");
    m.settings.assign_battery(0, sim::kBatteryMacA, 0);
    conn::Linker linker;
    DeadTransport dead;
    Session session;
    session.start(Wake::Timer, 1000);
    linker.begin_cycle(1000, 1000000);
    uint32_t drawn = 0;
    for (uint32_t ms = 1000200; ms < 1100000 && drawn == 0; ms += 200) {
        conn::Finished f;
        CHECK(!linker.service(m, dead, {ms, ms / 1000, true, true, false}, f));
        const bool pending = linker.pending(m, ms / 1000, true);
        if (session.step({ms / 1000, false, 0, false, true, false, 0, pending}) == Step::DrawAsleep) {
            drawn = ms / 1000;
        }
    }
    CHECK(drawn == 1000 + conn::kNotHeardS);
    for (int t : {conn::kWater, conn::battery_target(0)}) {
        CHECK(linker.memory.target[t].deferred && !linker.memory.target[t].attempted &&
              linker.memory.target[t].failures == 0);
    }
    CHECK(linker.take_stats().outcome[0] == 0);
}

// Schritt 3 passt in eine Zeile; über dem QR-Code bleibt Rand frei.
void test_tank_portal_layout()
{
    CHECK(82 + text_width(font_get(500, 28), "Datei wählen oder eintippen") <= 456);
    std::vector<uint8_t> buffer(kFrameBytes);
    Canvas canvas(buffer.data(), false);
    Hits hits;
    draw_tank_portal(canvas, "Sticky-Van-7K3M", "BEISPJEK42", hits);
    bool blank = true;
    for (int y = 330; y < 350; ++y) {
        for (int x = 0; x < 480; ++x) blank &= canvas.get(x, y) == kWhite;
    }
    CHECK(blank);
}

struct MemoryFlash : HistoryFlash {
    std::vector<uint8_t> data = std::vector<uint8_t>(8 * kSectorBytes, 0xFF);
    size_t size() const override { return data.size(); }
    bool read(size_t o, void *p, size_t n) override { std::memcpy(p, data.data() + o, n); return true; }
    bool write(size_t o, const void *p, size_t n) override { std::memcpy(data.data() + o, p, n); return true; }
    bool erase(size_t o) override { std::fill_n(data.begin() + o, kSectorBytes, 0xFF); return true; }
};

void test_recorder_queried_values()
{
    MemoryFlash flash;
    History history;
    history.begin(flash);
    Recorder recorder;
    Model m;
    m.assign_water(sim::kWaterMac, 0, "SSBT1A2B");
    m.assign_battery(0, sim::kBatteryMacA, 0);
    jbd::Reading battery{};
    battery.soc = 80;
    m.apply_water(990, 100);
    m.apply_battery(0, battery, 100);
    HistoryRecord r;
    const auto poll = [&](uint32_t now, bool flush, bool hold) {
        recorder.start(now - 5, 0);
        return recorder.poll(history, m, now, 1000000 + now, false, flush, hold);
    };
    CHECK(!poll(200, false, true));
    // Gültige Werte werden mehrfach geschrieben, auch wenn sie nicht neu sind.
    CHECK(poll(2000, false, false) && history.last(r) && r.has(kWasser) && near(r.value[kWasser], 40));
    CHECK(r.has(kAufbau) && near(r.value[kAufbau], 80));
    CHECK(poll(4000, true, true) && history.last(r) && r.has(kWasser) && r.has(kAufbau));
    // Abgelaufene nicht.
    CHECK(poll(100 + 135 * 60 + 1, false, false) && history.last(r) && !r.has(kWasser) && !r.has(kAufbau));
}

void test_session_pending()
{
    Session s;
    s.start(Wake::Timer, 100);
    SessionInput in{110, false, 0, false, true, false};
    in.pending = true;
    CHECK(s.step(in) == Step::None);
    in.now_s = 100 + 79;
    CHECK(s.step(in) == Step::None);
    in.pending = false;
    CHECK(s.step(in) == Step::DrawAsleep);
    Session awake;
    awake.start(Wake::Cold, 0);
    SessionInput w{100, false, 0, false, true, false};
    w.pending = true;
    CHECK(awake.step(w) == Step::None);
    w.pending = false;
    CHECK(awake.step(w) == Step::DrawAsleep);
}

void test_rtc_state()
{
    static PersistState state;
    state_reset(state);
    state.link.target[0].failures = 2;
    state.values.water = {true, 50, 1802, true};
    CycleRecord r = {};
    r.link_ds[0] = 123;
    r.link_outcome[0] = static_cast<uint8_t>(conn::Outcome::Ok);
    r.link_outcome[2] = static_cast<uint8_t>(conn::Outcome::NotHeard);
    state.log.add(r);
    state_seal(state, 100);
    CHECK(state_valid(state, 100) && state.values.water.stored);
    const std::string log = format_log(state.log);
    CHECK(log.find("W 12.3 s ok") != std::string::npos && log.find("SV2 0.0 s nicht gehört") != std::string::npos);
    state.version = 5;  // Zustand aus v0.7.0: verwerfen
    CHECK(!state_valid(state, 100));
    state.version = 3;  // Zustand aus v0.5.0: verwerfen
    CHECK(!state_valid(state, 100));
}

}  // namespace

void test_links()
{
    test_supersense_decoder();
    test_jbd_decoder();
    test_calibration();
    test_settings_migration();
    test_assignment_rules();
    test_model_values();
    test_query_supersense();
    test_query_faults();
    test_query_resend();
    test_sleep_without_bluetooth_awake();
    test_sleep_without_bluetooth_timer();
    test_tank_portal_layout();
    test_plan_hourly_and_shunt();
    test_plan_twelve_volt_off();
    test_plan_audible_without_data();
    test_plan_budget();
    test_plan_triggers();
    test_app_water();
    test_query_early_notification();
    test_query_wake_rejected();
    test_app_water_stored();
    test_plan_wake_rejected();
    test_app_batteries();
    test_app_tank_form();
    test_recorder_queried_values();
    test_session_pending();
    test_rtc_state();
}
