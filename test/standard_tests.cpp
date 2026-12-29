// Mopeka Standard. Alle Pakete sind erfunden.
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "app/app.h"
#include "check.h"
#include "config.h"
#include "power/state.h"
#include "sim/sim.h"

namespace {

using Data = std::vector<uint8_t>;
using Pairs = std::vector<std::pair<int, int>>;  // Zeitfeld, Stärke

const Mac kStd{0x02, 0, 0, 0, 0xD0, 0x5E}, kOther{0x02, 0, 0, 0, 0x3C, 0xA7};

// 23 Byte nach der Herstellerkennung; Temperaturfeld 31 sind etwa 11 Grad.
Data payload(const Pairs &pairs, uint8_t type = 0x02, uint8_t temperature = 31, uint8_t volt = 165)
{
    Data d(23, 0);
    d[1] = type;
    d[2] = volt;
    d[3] = temperature;
    for (size_t i = 0; i < pairs.size(); ++i) {
        const int bit = static_cast<int>(i % 4) * 10;
        const uint64_t value = static_cast<uint64_t>((pairs[i].first & 31) | (pairs[i].second & 31) << 5) << bit;
        for (int k = 0; k < 5; ++k) d[4 + (i / 4) * 5 + k] |= static_cast<uint8_t>(value >> (8 * k));
    }
    return d;
}

Data packet(const Data &data, bool service = true)
{
    Data out{static_cast<uint8_t>(data.size() + 3), 0xFF, 0x0D, 0x00};
    out.insert(out.end(), data.begin(), data.end());
    if (service) out.insert(out.end(), {3, 0x02, 0xA0, 0xAD});
    return out;
}

const Data kServiceOnly{3, 0x02, 0xA0, 0xAD};

mopeka::Result decode(const Data &data, mopeka::Reading &out, bool known = false)
{
    return mopeka::decode(parse_advert(data.data(), data.size()), out, known);
}

Received receive(Model &m, const Mac &mac, const Data &data, uint32_t now)
{
    return m.receive(mac, data.data(), data.size(), -60, now);
}

void test_values()
{
    CHECK(std::lround(mopeka::standard_level_mm(10, 30)) == 251);  // Prüfwert: c = 837,1
    mopeka::Reading r{};
    CHECK(decode(packet(payload({{21, 25}})), r) == mopeka::Result::Ok);
    CHECK(r.family == mopeka::Family::Standard && r.model == 0x02 && r.quality == 1 && r.strength == 25);
    CHECK(std::fabs(r.battery_volt - 2.789f) < 0.001f && r.battery_percent == 91 && !r.button);
    CHECK(r.temperature_c == 11 && std::lround(r.level_mm) == 183);
    CHECK(decode(packet(payload({{21, 25}}, 0x02, 0, 0)), r) == mopeka::Result::Ok);
    CHECK(r.temperature_c == -40 && r.battery_percent == 0);
    CHECK(decode(packet(payload({{21, 25}}, 0x02, 0x80 | 0x40 | 31, 255)), r) == mopeka::Result::Ok);
    CHECK(r.button && r.temperature_c == 11 && r.battery_percent == 100);
}

int time_of(const Pairs &pairs)
{
    mopeka::Reading r{};
    decode(packet(payload(pairs)), r);
    return r.quality ? static_cast<int>(std::lround(r.level_mm / mopeka::standard_level_mm((31 - 25) * 1.776964f, 1)))
                     : 0;
}

void test_echoes()
{
    CHECK(time_of({{9, 5}, {4, 9}}) == 5);      // stärkstes; die Summe beginnt danach neu
    CHECK(time_of({{9, 9}, {4, 9}}) == 10);     // Gleichstand: das frühere
    CHECK(time_of({{3, 0}, {4, 0}, {5, 7}}) == 15);  // ohne Stärke weiterzählen
    CHECK(time_of({{3, 0}, {3, 0}, {3, 0}, {3, 0}, {3, 4}}) == 20);  // über die Gruppengrenze
    CHECK(time_of({{0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
                   {7, 12}}) == 19);                // letztes Paar
    CHECK(time_of({{9, 1}}) == 0);               // Stärke 1
    CHECK(time_of({{9, 2}}) == 10);
    CHECK(time_of({{0, 9}}) == 0);               // Zeit 1
    CHECK(time_of({{1, 9}}) == 2);
    CHECK(time_of({}) == 0);
}

void test_types_and_foreign()
{
    mopeka::Reading r{};
    for (const auto &[byte, name] : {std::pair<int, const char *>{0x02, "Standard"}, {0x44, "Standard"},
                                     {0x32, "Standard"}, {0x03, "XL"}, {0x46, "eTrailer"}}) {
        CHECK(decode(packet(payload({{21, 25}}, byte)), r) == mopeka::Result::Ok);
        CHECK(std::string(mopeka::model_name(r.family, r.model)) == name);
    }
    CHECK(std::string(mopeka::model_name(mopeka::Family::Pro, 0x03)) == "Pro");
    CHECK(sensor_name(kStd, mopeka::Family::Standard, 0x03) == "Mopeka XL D05E");
    CHECK(sensor_name(kStd, mopeka::Family::Pro, 0x03) == "Mopeka Pro D05E");
    CHECK(sensor_name(kStd) == "Mopeka D05E" && sensor_label(kStd, mopeka::Family::Pro, 0) == "Mopeka D05E");
    for (const auto &[model, name] : {std::pair<int, const char *>{0x0C, "Pro"}, {0x12, "Pro 200"},
                                      {0x04, "Pro 200"}, {0x05, "Pro H2O"}, {0x06, "Lippert"}, {0x09, "Pro Plus"},
                                      {0x0B, "TD40/200"}}) {
        CHECK(std::string(mopeka::model_name(mopeka::Family::Pro, model)) == name);
    }

    // 0x000D allein genügt nicht, der Dienst allein auch nicht.
    CHECK(decode(packet(payload({{21, 25}}), false), r) == mopeka::Result::NotMopeka);
    CHECK(decode(packet(Data(22, 0x02)), r) == mopeka::Result::NotMopeka);
    CHECK(decode(packet(Data(24, 0x02)), r, true) == mopeka::Result::NotMopeka);
    Model m;
    m.start_scan(Kind::Mopeka);
    CHECK(receive(m, kOther, packet(payload({{21, 25}}), false), 10).what == Received::Ignored);
    CHECK(receive(m, kOther, packet(payload({{21, 25}}), false), 20).what == Received::Ignored);
    CHECK(m.find(kOther) == nullptr);
    CHECK(receive(m, kStd, kServiceOnly, 30).what == Received::Ignored && m.find(kStd) == nullptr);
    // Unbekannter Typ: nur einmal fürs Log.
    CHECK(receive(m, kOther, packet(payload({{21, 25}}, 0x07)), 40).what == Received::UnknownMopeka);
    CHECK(receive(m, kOther, packet(payload({{21, 25}}, 0x07)), 50).what == Received::Ignored);
    CHECK(m.find(kOther) == nullptr);
}

void test_split_packets()
{
    const Data data = packet(payload({{21, 25}}), false);
    for (const bool data_first : {true, false}) {
        Model m;
        m.start_scan(Kind::Mopeka);
        const Received first = receive(m, kStd, data_first ? data : kServiceOnly, 10);
        CHECK(first.what == Received::Ignored);
        // Ein anderes Gerät dazwischen ändert nichts.
        receive(m, kOther, data, 11);
        CHECK(receive(m, kStd, data_first ? kServiceOnly : data, 12).what == Received::Mopeka);
        const Sensor *s = m.find(kStd);
        CHECK(s != nullptr && s->found && s->has_level && std::lround(s->level_mm) == 183);
        CHECK(m.find(kOther) == nullptr);
        // Danach genügt jedes Datenpaket.
        CHECK(receive(m, kStd, data, 20).what == Received::Mopeka);
    }
}

void test_assigned()
{
    Model m;
    m.settings.assign(kSlot1, kStd, 11);
    const Data data = packet(payload({{21, 25}}), false);
    // Zugeordnet, auch direkt nach dem Kaltstart: kein Dienst nötig.
    CHECK(receive(m, kStd, data, 100).what == Received::Mopeka);
    float mm = 0;
    uint32_t at = 0;
    CHECK(m.level(kStd, 100, mm, at) && std::lround(mm) == 183);
    // Ohne gültiges Echo bleibt der letzte Wert bis zum Ablauf; nie 0 %.
    CHECK(receive(m, kStd, packet(payload({{9, 1}})), 200).what == Received::Mopeka);
    CHECK(m.level(kStd, 200, mm, at) && at == 100 && m.find(kStd)->seen_s == 200);
    CHECK(!m.level(kStd, 100 + m.settings.stale_s(), mm, at) && !m.field(kGas1, 100 + m.settings.stale_s()).has);
    Model fresh;
    fresh.settings.assign(kSlot1, kStd, 11);
    receive(fresh, kStd, packet(payload({})), 100);
    CHECK(!fresh.field(kGas1, 100).has && !fresh.measured_since(100));

    // Familie und Typ überstehen den Schlaf getrennt.
    receive(m, kStd, packet(payload({{21, 25}}, 0x03)), 300);
    PersistState state;
    state_reset(state);
    m.remember(state.sensors, state.shunt);
    state_seal(state, 300);
    CHECK(state_valid(state, 400));
    Model woke;
    woke.settings = m.settings;
    woke.recall(state.sensors, state.shunt);
    const Sensor *s = woke.find(kStd);
    CHECK(s != nullptr && s->family == mopeka::Family::Standard && s->model == 0x03);
    CHECK(sensor_name(s->mac, s->family, s->model) == "Mopeka XL D05E");
}

void test_sim_and_list()
{
    App app;
    std::vector<uint8_t> buffer(kFrameBytes);
    Canvas canvas{buffer.data(), false};
    app.begin(100);
    app.poll(canvas, 100, -1);
    app.tap(100, 400, 100);  // Gas 1
    app.poll(canvas, 100, -1);
    app.tap(240, 730, 100);  // "Sensor zuordnen"
    app.poll(canvas, 100, -1);
    CHECK(app.page() == Page::List && app.scanning() && app.scan_active());
    bool seen = false;
    for (const sim::Packet &p : sim::packets(1)) {
        const Received got = app.model.receive(p.mac, p.data.data(), p.data.size(), p.rssi, 101);
        if (got.what != Received::Mopeka) continue;
        seen = p.data.size() == 31 && std::lround(got.mopeka.level_mm / 10) == 18 && got.mopeka.battery_percent == 91;
    }
    CHECK(seen);
    app.poll(canvas, 100 + config::kSucheS, -1);
    const ListView list = app.list();
    CHECK(list.rows.size() == 1 && list.rows[0].title == "Standard D05E" && list.rows[0].value == "18 cm");
    CHECK(list_footer(list) == "1 Mopeka-Sensor gefunden");
    if (list.rows.empty()) return;
    ListView three = list;
    three.rows.resize(3, three.rows[0]);
    CHECK(list_footer(three) == "3 Mopeka-Sensoren gefunden");
}

}  // namespace

void test_standard()
{
    test_values();
    test_echoes();
    test_types_and_foreign();
    test_split_packets();
    test_assigned();
    test_sim_and_list();
}
