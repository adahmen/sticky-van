// Rendert die Seiten mit dem echten Renderer als PNG 480x800.
#include <zlib.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "app/app.h"
#include "config.h"
#include "portal/portal.h"
#include "ui/orientation.h"
#include "ui/version_label.h"

namespace {

void chunk(FILE *file, const char *type, const std::vector<uint8_t> &data)
{
    const auto word = [&](uint32_t v) {
        const uint8_t b[] = {uint8_t(v >> 24), uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)};
        std::fwrite(b, 1, 4, file);
    };
    word(data.size());
    std::vector<uint8_t> body(type, type + 4);
    body.insert(body.end(), data.begin(), data.end());
    std::fwrite(body.data(), 1, body.size(), file);
    word(crc32(0, body.data(), body.size()));
}

void save(const std::string &path, const Canvas &canvas)
{
    static constexpr uint8_t kLevels[] = {0x00, 0x55, 0xAA, 0xFF};
    std::vector<uint8_t> raw;
    for (int y = 0; y < orientation::kHeight; ++y) {
        raw.push_back(0);
        for (int x = 0; x < orientation::kWidth; ++x) raw.push_back(kLevels[canvas.get(x, y)]);
    }
    uLongf size = compressBound(raw.size());
    std::vector<uint8_t> packed(size);
    compress(packed.data(), &size, raw.data(), raw.size());
    packed.resize(size);
    FILE *file = std::fopen(path.c_str(), "wb");
    std::fwrite("\x89PNG\r\n\x1a\n", 1, 8, file);
    chunk(file, "IHDR", {0, 0, 1, 0xE0, 0, 0, 3, 0x20, 8, 0, 0, 0, 0});
    chunk(file, "IDAT", packed);
    chunk(file, "IEND", {});
    std::fclose(file);
}

struct MemoryFlash : HistoryFlash {
    std::vector<uint8_t> data = std::vector<uint8_t>(96 * kSectorBytes, 0xFF);
    size_t size() const override { return data.size(); }
    bool read(size_t o, void *p, size_t n) override { std::memcpy(p, data.data() + o, n); return true; }
    bool write(size_t o, const void *p, size_t n) override { std::memcpy(data.data() + o, p, n); return true; }
    bool erase(size_t o) override { std::fill_n(data.begin() + o, kSectorBytes, 0xFF); return true; }
};

// Verlaufsseite mit erzeugten Messwerten; value(Reihe, Anteil 0..1), NAN fehlt.
uint32_t g_now = local_seconds({2026, 12, 26, 14, 32, 0});

template <class F>
HistoryView history_page(int field, int series, int range, int interval, F value)
{
    const uint32_t now = g_now;
    MemoryFlash flash;
    History history;
    history.begin(flash);
    const uint32_t span = kRangeS[range], step = interval * 60;
    HistoryView v;
    v.series = series;
    v.field[0] = field;
    v.field[1] = kAussen;
    for (uint32_t t = now - span / step * step; t <= now; t += step) {
        HistoryRecord r;
        r.time_s = t;
        r.interval_min = static_cast<uint8_t>(interval);
        bool any = false;
        for (int i = 0; i < series; ++i) {
            const float x = value(i, 1.0f - static_cast<float>(now - t) / span);
            if (std::isnan(x)) continue;
            r.set(v.field[i], x);
            any = true;
        }
        if (any) history.append(r);
    }
    ChartRequest q;
    q.now_s = now;
    q.span_s = span;
    q.series = series;
    q.field[0] = field;
    q.field[1] = kAussen;
    v.data = chart_build(history, q);
    v.stand = "14:32";
    v.range = range;
    v.interval_min = interval;
    v.now_s = now;
    return v;
}

// Stückweise linear durch gleich verteilte Stützstellen.
float through(std::initializer_list<float> points, float x)
{
    const float *p = points.begin();
    const float at = x * (points.size() - 1);
    const int i = std::min(static_cast<int>(at), static_cast<int>(points.size()) - 2);
    return p[i] + (p[i + 1] - p[i]) * (at - i);
}

}  // namespace

int main(int argc, char **argv)
{
    const std::string out = argc > 1 ? argv[1] : ".";
    static uint8_t buffer[kFrameBytes];
    Canvas canvas(buffer, config::kDrehen180);
    Hits hits;
    const Mac a{0, 0, 0, 0, 0x8F, 0x21}, b{0, 0, 0, 0, 0x3C, 0xA7}, d{0, 0, 0, 0, 0xD0, 0x5E};
    // Jede Seite auf frischem Puffer, Dateiname wie der Abschnitt der Vorlage.
    const auto page = [&](const char *name, auto draw) {
        canvas.antialias = true;
        draw();
        save(out + "/" + name + ".png", canvas);
    };

    OverviewView overview{"21,5", "3,0", "64", "87", "12,7", 0.64f, 0.87f,
                          {{true, 82, 11, "Gas 11 kg"}, {true, 35, 5, "Gas 5 kg"}},
                          (1u << kFieldCount) - 1, "14:32"};
    overview.battery = 87;
    const auto draw = [&](const char *name, const OverviewView &v) {
        page(name, [&] { draw_overview(canvas, v, hits); });
    };
    draw("uebersicht", overview);
    OverviewView v = overview;
    v.asleep = true;
    draw("uebersicht-schlaf", v);
    v = overview;
    v.external = true;
    draw("uebersicht-kabel", v);
    v = overview;
    v.battery = 15;
    draw("uebersicht-akku-leer", v);
    v = overview;
    v.configured = 0;
    v.gas[0].percent = 33;
    v.gas[1].percent = 92;
    draw("uebersicht-nicht-konfiguriert", v);
    v = overview;
    v.gas[0] = {true, 82, 11, "Gas 1"};
    v.gas[1] = {true, 35, 11, "Gas 2"};
    draw("uebersicht-zwei-gleiche", v);

    // Feste Beispielversion, damit die Bilder nicht vom Build abhängen.
    const std::string version = version_label("v0.9.0");
    SettingsView settings;
    settings.version = version;
    // Alle IDs sind erfunden.
    const Mac gas_one{2, 0, 0, 0, 0x8F, 0x21}, gas_two{2, 0, 0, 0, 0x3C, 0xA7}, inside{2, 0, 0, 0, 0x4C, 0x1E},
        outside{2, 0, 0, 0, 0x22, 0x33}, shunt_mac{2, 0, 0, 0, 0x7D, 0x30}, water_mac{2, 0, 0, 0, 0x1A, 0x2B};
    const auto gas = [](const Mac &mac, mopeka::Family family, uint8_t model, int kg) {
        return SettingsView::Row{mopeka_label(mac, family, model), " · " + std::to_string(kg) + " kg"};
    };
    settings.rows[0].label = {"", "Sticky"};
    settings.rows[3] = gas(gas_one, mopeka::Family::Pro, 0x03, 11);
    settings.rows[4] = gas(gas_two, mopeka::Family::Pro, 0x08, 5);
    settings.clock = "14:32";
    page("einstellungen", [&] { draw_settings(canvas, settings, hits); });
    for (int minutes : {5, 120}) {
        settings.interval_min = minutes;
        page(minutes == 5 ? "sonder-intervall-5" : "sonder-intervall-120",
             [&] { draw_settings(canvas, settings, hits); });
    }

    const ClockView clock{true, "14:32", long_date({2026, 12, 28, 0, 0, 0}), "Mitteleuropa", true, "28.12.2026"};
    page("uhr", [&] { draw_clock(canvas, clock, hits); });
    page("uhr-leer", [&] { draw_clock(canvas, ClockView{}, hits); });
    page("uhr-handy", [&] { draw_clock_portal(canvas, "Sticky-Van-7K3M", "BEISPJEK42", hits); });
    // Feste Zone und längstes Datum.
    const ClockView fixed{true, "00:00", long_date({2026, 9, 30, 0, 0, 0}), "UTC−9:30", false, "--"};
    page("sonder-uhr-fest", [&] { draw_clock(canvas, fixed, hits); });
    SettingsView unset;
    unset.version = version;
    page("sonder-einstellungen-ohne-uhr", [&] { draw_settings(canvas, unset, hits); });
    for (const bool sent : {true, false}) {
        // Antwort vortäuschen bzw. ausbleiben lassen.
        std::string html = portal::clock_page();
        const std::string fake = std::string("<script>window.XMLHttpRequest=function(){var r=this;") +
            "r.open=r.setRequestHeader=function(){};r.send=function(){" +
            (sent ? "r.status=200;r.responseText='ok\\n14:32\\nMontag, 28. Dezember 2026\\nEU';r.onload()"
                  : "r.ontimeout()") +
            "}};</script>";
        html.insert(html.find("<script>"), fake);
        FILE *file = std::fopen((out + (sent ? "/handy-uhr.html" : "/handy-uhr-knopf.html")).c_str(), "wb");
        std::fwrite(html.data(), 1, html.size(), file);
        std::fclose(file);
    }

    HistoryView h = history_page(kGas1, 1, 2, 30, [](int, float x) {
        return through({100, 100, 94, 93, 85, 85, 82}, x);
    });
    h.title = "Gas 11 kg";
    h.value[0] = "82";
    h.compare = "vor 30 Tagen: 100 %";
    page("verlauf-gas", [&] { draw_history(canvas, h, hits); });

    h = history_page(kWasser, 1, 1, 30, [](int, float x) {
        return through({46, 40, 33, 90, 82, 70, 64}, x);
    });
    h.title = "Wasser";
    h.value[0] = "64";
    h.compare = "vor 7 Tagen: 46 L";
    page("verlauf-wasser", [&] { draw_history(canvas, h, hits); });

    const auto temperatures = [](int series, float x) {
        return series == 0 ? through({21.5f, 22, 21, 21.6f, 18, 21.2f, 21.5f}, x)
                           : through({5.7f, 3, -1, -3, -1.5f, 3.2f, 3}, x);
    };
    h = history_page(kInnen, 2, 0, 30, temperatures);
    h.title = "Temperatur";
    h.value[0] = "21,5";
    h.value[1] = "3,0";
    page("verlauf-temperatur", [&] { draw_history(canvas, h, hits); });

    h = history_page(kInnen, 1, 0, 30, temperatures);
    h.title = "Temperatur";
    h.value[0] = "21,5";
    page("sonder-verlauf-nur-innen", [&] { draw_history(canvas, h, hits); });
    h = history_page(kGas1, 1, 0, 30, [](int, float x) {
        return x > 0.3f && x < 0.55f ? NAN : x > 0.7f && x < 0.76f ? NAN : 60 - 20 * x;
    });
    h.title = "Gas 1";
    h.value[0] = "40";
    page("sonder-verlauf-luecke", [&] { draw_history(canvas, h, hits); });
    h = history_page(kGas1, 1, 2, 5, [](int, float x) {
        return x > 0.5f && x < 0.5005f ? 100.0f : 80 - 60 * x + 3 * std::sin(x * 900);
    });
    h.title = "Gas 1";
    h.value[0] = "20";
    h.compare = "vor 30 Tagen: 80 %";
    page("sonder-verlauf-30-tage-5-min", [&] { draw_history(canvas, h, hits); });
    h = history_page(kStarter, 1, 0, 30, [](int, float x) { return 12.6f + 0.1f * x; });
    h.title = "Starterbatterie";
    h.value[0] = "12,7";
    page("sonder-verlauf-starter", [&] { draw_history(canvas, h, hits); });
    // Zeitachse um 11:35.
    g_now = local_seconds({2026, 12, 27, 11, 35, 0});
    const char *axis[] = {"sonder-achse-1135-24h", "sonder-achse-1135-7d", "sonder-achse-1135-30d"};
    for (int range = 0; range < 3; ++range) {
        h = history_page(kGas1, 1, range, 30, [](int, float x) { return 80.0f - 40 * x; });
        h.stand = "11:35";
        h.title = "Gas 1";
        h.value[0] = "40";
        page(axis[range], [&] { draw_history(canvas, h, hits); });
    }
    g_now = local_seconds({2026, 12, 26, 14, 32, 0});
    h = history_page(kGas1, 1, 0, 30, [](int, float) { return NAN; });
    h.title = "Gas 1";
    h.value[0] = "--";
    page("sonder-verlauf-leer", [&] { draw_history(canvas, h, hits); });

    page("gas-detail", [&] {
        draw_detail(canvas, {"Gas 1", 11, 43, "18", sensor_name(d, mopeka::Family::Standard, 0x02), "91 %", "14:32", 3}, hits);
    });
    const auto list_page = [&](const char *name, ListView view) {
        page(name, [&] {
            canvas.antialias = false;
            draw_list(canvas, view, hits);
        });
    };
    list_page("gas-liste", {kSlot1, {{d, true, "Standard D05E", "Knopf gedrückt", "18 cm", 3},
                                     {a, false, "Pro 8F21", "Gehört zu Gas 1", "31 cm", 4},
                                     {b, false, "Pro Plus 3CA7", "Gehört zu Gas 2", "12 cm", 2}}});
    page("gas-groesse", [&] { draw_size(canvas, {a, "Gas 1", "Mopeka Pro 8F21", 11, 82, 100, 82, "31"}, hits); });
    page("sonder-groesse-lang",
         [&] { draw_size(canvas, {d, "Gas 1", "Mopeka Standard D05E", 5, 100, 100, 43, "18"}, hits); });
    page("sonder-loeschen-lang",
         [&] { draw_delete(canvas, {d, "Gas 1", "Mopeka Standard D05E", 11, 43, -1, -1, "18"}, hits); });
    list_page("sonder-liste-gemischt",
              {kSlot2, {{a, false, "TD40/200 8F21", "Nicht zugeordnet", "31 cm", 4},
                        {d, false, "Mopeka D05E", "Gehört zu Gas 1", "--", 1}}});
    page("gas-loeschen", [&] { draw_delete(canvas, {a, "Gas 1", "Mopeka Pro 8F21", 11, 82, -1, -1, "31"}, hits); });
    page("gas-leer", [&] { draw_empty(canvas, kSlot1, hits); });
    page("innen-detail", [&] { draw_innen(canvas, {"21,5", "14:32", true}, hits); });
    page("ausgeschaltet", [&] { draw_off(canvas); });
    page("sonder-innen-leer", [&] { draw_innen_empty(canvas, hits); });
    page("sonder-innen-loeschen", [&] { draw_innen_delete(canvas, hits); });

    // Ruuvi und SmartShunt
    const Mac warm{0, 0, 0, 0, 0x4C, 0x1E}, cold{0, 0, 0, 0, 0xB7, 0x2A}, shunt{0, 0, 0, 0, 0x7D, 0x30};
    const auto ruuvi_row = [](const Mac &mac, bool black, const char *note, const char *value, int bars) {
        return ListRow{mac, black, ruuvi_name(mac), note, value, bars};
    };
    const ListRow sticky{Mac{}, true, "Sticky", "Eingebauter Sensor", "21,5°", 0, true};
    list_page("innen-liste", {0, {sticky, ruuvi_row(warm, false, "Nicht zugeordnet", "20,9°", 4),
                                  ruuvi_row(cold, false, "Nicht zugeordnet", "3,0°", 2)},
                              0, false, ListKind::Innen});
    const Mac blue{2, 0xBB, 0xCC, 0x11, 0x22, 0x33};
    const std::string blue_name = thermo_name(ThermoType::SensorBlue, blue);
    list_page("aussen-liste", {0, {ruuvi_row(cold, true, "Nicht zugeordnet", "3,0°", 3),
                                   ruuvi_row(warm, false, "Gehört zu Innen", "20,9°", 4),
                                   {blue, false, blue_name, "Nicht zugeordnet", "24,9°", 2, false,
                                    ThermoType::SensorBlue}},
                               0, false, ListKind::Aussen});
    page("aussen-detail", [&] {
        draw_thermo(canvas, {"Außen", "3,0", "Ruuvi B72A", "81 %", "2,98 V", "14:32", 3}, hits);
    });
    page("sensorblue-detail", [&] {
        draw_thermo(canvas, {"Außen", "24,9", blue_name, "58 %", "3,13 V", "14:32", 2}, hits);
    });
    page("sensorblue-loeschen", [&] { draw_thermo_delete(canvas, kAussen, blue_name, hits); });
    // Breiteste Buchstaben.
    const std::string wide = thermo_name(ThermoType::SensorBlue, {2, 0, 0, 0, 0xAA, 0xAA});
    page("sonder-sensorblue-loeschen-breit", [&] { draw_thermo_delete(canvas, kInnen, wide, hits); });
    page("sonder-sensorblue-detail-breit", [&] {
        draw_thermo(canvas, {"Innen", "-12,5", wide, "100 %", "3,13 V", "14:32", 2}, hits);
    });
    list_page("sonder-sensorblue-liste-breit", {0, {{blue, true, wide, "Gehört zu Innen", "-12,5°", 2, false,
                                                     ThermoType::SensorBlue}},
                                                0, false, ListKind::Innen});
    page("shunt-leer", [&] { draw_shunt_empty(canvas, hits); });
    list_page("shunt-liste", {0, {{shunt, true, shunt_name(shunt), "Nicht zugeordnet", "gut", 4}},
                              0, false, ListKind::Shunt});
    page("shunt-schluessel", [&] { draw_shunt_key(canvas, "Sticky-Van-7K3M", "BEISPJEK42", hits); });
    page("shunt-fehler", [&] { draw_shunt_wrong(canvas, hits); });
    ShuntView detail{"87", "12,7", true, "13,28 V", "−4,2 A", "41 Std.", "14:32", 4};
    page("shunt-detail", [&] { draw_shunt(canvas, detail, hits); });

    // Sonderfälle der neuen Seiten
    for (ListKind kind : {ListKind::Gas, ListKind::Innen, ListKind::Aussen, ListKind::Shunt}) {
        const char *names[] = {"gas", "innen", "aussen", "shunt"};
        const std::string name = std::string("sonder-liste-leer-") + names[static_cast<int>(kind)];
        ListView view{0, {}, 0, false, kind};
        if (kind == ListKind::Innen) view.rows.push_back(sticky);
        list_page(name.c_str(), view);
    }
    ListView five{0, {}, 0, false, ListKind::Aussen};
    for (uint8_t i = 0; i < 5; ++i) {
        five.rows.push_back(ruuvi_row({0, 0, 0, 0, 0x4C, i}, false, "Nicht zugeordnet", i ? "-12,5°" : "--", 4 - i % 4));
    }
    list_page("sonder-5-ruuvis-1", five);
    five.page = 1;
    list_page("sonder-5-ruuvis-2", five);
    five.scanning = true;
    five.rows.clear();
    five.page = 0;
    list_page("sonder-suche-laeuft", five);
    detail.starter_connected = false;
    detail.starter = "--";
    page("sonder-shunt-ohne-starter", [&] { draw_shunt(canvas, detail, hits); });
    page("sonder-shunt-leer-werte", [&] { draw_shunt(canvas, ShuntView{}, hits); });
    page("sonder-shunt-strom-negativ", [&] {
        draw_shunt(canvas, {"100", "-0,1", true, "14,40 V", "−123,4 A", "45 Min.", "23:59", 1}, hits);
    });
    page("sonder-shunt-strom-dreistellig", [&] {
        draw_shunt(canvas, {"5", "14,4", true, "10,50 V", "123,4 A", "1092 Std.", "00:00", 2}, hits);
    });
    page("sonder-ruuvi-leer", [&] { draw_thermo(canvas, {"Innen", "--", "Ruuvi 4C1E"}, hits); });
    page("sonder-ruuvi-kalt", [&] {
        draw_thermo(canvas, {"Außen", "-12,5", "Ruuvi B72A", "100 %", "1,60 V", "14:32", 1}, hits);
    });
    page("sonder-aussen-leer", [&] { draw_aussen_empty(canvas, hits); });
    page("sonder-aussen-loeschen", [&] { draw_thermo_delete(canvas, kAussen, ruuvi_name(cold), hits); });
    page("sonder-innen-ruuvi-loeschen", [&] { draw_thermo_delete(canvas, kInnen, ruuvi_name(warm), hits); });
    page("sonder-shunt-loeschen", [&] { draw_shunt_delete(canvas, shunt, false, hits); });
    page("sonder-shunt-loeschen-supervolt", [&] { draw_shunt_delete(canvas, shunt, true, hits); });
    page("sonder-shunt-pruefen", [&] { draw_shunt_check(canvas, hits); });
    page("sonder-shunt-kein-empfang", [&] { draw_shunt_no_reception(canvas, hits); });
    // Wasser und Supervolt
    const Mac one{2, 0, 0, 0, 0x4E, 0x91}, two{2, 0, 0, 0, 0x4F, 0x07};
    BatteriesView batteries{"87", 0.87f, true, {{"Aufbau und Starter", "87 %"}, {"SX100", "88 %"}, {}}};
    page("batterien", [&] { draw_batteries(canvas, batteries, hits); });
    page("sonder-batterien-leer", [&] { draw_batteries(canvas, BatteriesView{}, hits); });
    page("sonder-batterien-ohne-werte", [&] {
        draw_batteries(canvas, {"--", -1, true, {{}, {"SX100", "--"}, {"SX100", "--"}}}, hits);
    });
    page("sonder-batterien-voll", [&] {
        draw_batteries(canvas, {"100", 1, true, {{"Aufbau und Starter", "100 %"}, {"SX100", "100 %"}, {"SX100", "100 %"}}}, hits);
    });
    list_page("supervolt-liste", {1, {{two, false, battery_name(two), "Nicht zugeordnet", "gut", 4},
                                      {one, false, battery_name(one), "Supervolt 1", "gut", 3}},
                                  0, false, ListKind::Supervolt});
    list_page("wasser-liste", {0, {{one, false, "SSBT1A2B", "Nicht zugeordnet", "gut", 4}}, 0, false, ListKind::Water});
    list_page("sonder-wasser-liste-leer", {0, {}, 0, false, ListKind::Water});
    list_page("sonder-supervolt-liste-leer", {0, {}, 0, false, ListKind::Supervolt});
    page("supervolt-detail", [&] {
        draw_supervolt(canvas, {0, "88", 0.88f, battery_name(one), "13,29 V", "−2,1 A", "14°", "14:32"}, hits);
    });
    page("sonder-supervolt-maximal", [&] {
        draw_supervolt(canvas, {1, "100", 1, battery_name(one), "14,60 V", "−123,4 A", "−20°", "23:59"}, hits);
    });
    page("sonder-supervolt-ohne-werte", [&] {
        draw_supervolt(canvas, {0, "--", -1, battery_name(one)}, hits);
    });
    page("sonder-supervolt-leer", [&] { draw_supervolt_empty(canvas, 1, hits); });
    page("sonder-supervolt-verbinden", [&] { draw_supervolt_connect(canvas, 1, battery_name(one), hits); });
    page("sonder-supervolt-fehler", [&] { draw_supervolt_fail(canvas, 1, false, hits); });
    page("sonder-supervolt-loeschen", [&] { draw_supervolt_delete(canvas, 0, one, false, hits); });
    page("sonder-supervolt-loeschen-shunt", [&] { draw_supervolt_delete(canvas, 1, two, true, hits); });
    page("wasser-leer", [&] { draw_water_empty(canvas, hits); });
    page("wasser-verbinden", [&] { draw_water_connect(canvas, "SSBT1A2B", hits); });
    page("sonder-wasser-fehler", [&] { draw_water_fail(canvas, false, hits); });
    page("sonder-wasser-kein-messwert", [&] { draw_water_fail(canvas, true, hits); });
    page("sonder-wasser-loeschen", [&] { draw_water_delete(canvas, "SSBT1A2B", hits); });
    page("wasser-detail", [&] { draw_water(canvas, {"43", 0.43f, 100, "SSBT1A2B", "1802", "14:32"}, hits); });
    page("sonder-wasser-maximal", [&] { draw_water(canvas, {"500", 1, 500, "SSBT1A2B-LANG-X", "9998", "23:59"}, hits); });
    page("sonder-wasser-gelesen",
         [&] { draw_water(canvas, {"43", 0.43f, 100, "SSBT1A2B", "1802", "14:32", true}, hits); });
    page("sonder-wasser-ohne-werte", [&] { draw_water(canvas, {"--", -1, 100, "SSBT1A2B"}, hits); });
    CalibView calib;
    calib.amount = 100;
    calib.calibration = {6, {{0, 0}, {200, 1400}, {400, 1760}, {600, 2040}, {800, 2300}, {1000, 2480}}};
    page("wasser-abgleich", [&] { draw_calibration(canvas, calib, hits); });
    calib.tank_l = 500;
    calib.amount = 0;
    calib.message = "Passt nicht zu den anderen Werten";
    page("sonder-abgleich-fehler", [&] { draw_calibration(canvas, calib, hits); });
    calib.message = "Keine neue Messung";
    page("sonder-abgleich-keine-messung", [&] { draw_calibration(canvas, calib, hits); });
    calib.message.clear();
    calib.calibration = {};
    page("sonder-abgleich-vorgabe", [&] { draw_calibration(canvas, calib, hits); });
    page("wasser-laden", [&] { draw_tank_portal(canvas, "Sticky-Van-7K3M", "BEISPJEK42", hits); });
    SettingsView with_water;
    with_water.version = version;
    with_water.rows[2].label = water_label("SSBT1A2B", water_mac);
    with_water.rows[3] = gas(gas_one, mopeka::Family::Standard, 0x02, 11);
    with_water.rows[4] = gas(gas_two, mopeka::Family::Pro, 0x03, 5);
    page("einstellungen-supersense", [&] { draw_settings(canvas, with_water, hits); });
    SettingsView supervolt = with_water;
    supervolt.rows[5].label = {"SX100", "4E91, 4F07"};
    page("einstellungen-supervolt", [&] { draw_settings(canvas, supervolt, hits); });
    SettingsView with_shunt = with_water;
    with_shunt.rows[0].label = thermo_label(ThermoType::Ruuvi, inside);
    with_shunt.rows[1].label = thermo_label(ThermoType::SensorBlue, outside);
    with_shunt.rows[5].label = shunt_label(shunt_mac);
    page("einstellungen-smartshunt", [&] { draw_settings(canvas, with_shunt, hits); });
    SettingsView longest = with_shunt;
    longest.rows[2].label = water_label("WWWWWWWWWWWWWWW", water_mac);
    longest.rows[3] = gas(gas_one, mopeka::Family::Pro, 0x0A, 11);
    page("sonder-einstellungen-gekuerzt", [&] { draw_settings(canvas, longest, hits); });
    page("supersense-ohne-name-loeschen",
         [&] { draw_water_delete(canvas, water_sensor_name("", water_mac), hits); });
    page("supersense-ohne-name-verbinden",
         [&] { draw_water_connect(canvas, water_sensor_name("", water_mac), hits); });
    OverviewView testing = overview;
    testing.test = true;
    draw("sonder-testmodus", testing);
    OverviewView no_starter = overview;
    no_starter.configured &= ~(1u << kStarter);
    draw("sonder-starter-nicht-konfiguriert", no_starter);
    SettingsView all;
    all.version = version_label("v10.20.30-dirty");
    all.rows[0].label = thermo_label(ThermoType::Ruuvi, inside);
    all.rows[1].label = thermo_label(ThermoType::Ruuvi, {2, 0, 0, 0, 0xB7, 0x2A});
    all.rows[3] = gas(gas_one, mopeka::Family::Standard, 0x46, 11);
    all.rows[4] = gas(gas_two, mopeka::Family::Pro, 0x03, 5);
    all.rows[5].label = shunt_label(shunt_mac);
    page("sonder-einstellungen-voll", [&] { draw_settings(canvas, all, hits); });

    // Sonderfälle
    OverviewView extreme{"-12,5", "-12,5", "100", "100", "14,4", 1.0f, 1.0f,
                         {{true, 100, 5, "Gas 1"}, {true, 100, 5, "Gas 2"}},
                         (1u << kFieldCount) - 1, "23:59"};
    draw("sonder-maximal", extreme);
    OverviewView empty;
    empty.configured = (1u << kFieldCount) - 1;
    empty.gas[0] = {true, -1, 11, "Gas 11 kg"};
    empty.gas[1] = {true, -1, 5, "Gas 5 kg"};
    empty.stand = "--:--";
    draw("sonder-leer", empty);
    OverviewView none;
    none.gas[0].label = "Gas 1";
    none.gas[1].label = "Gas 2";
    none.stand = "14:32";
    draw("sonder-ohne-sensoren", none);

    // Kopfzeile in allen Zuständen: Spalten Mond, Blitz, ohne.
    canvas.clear();
    const int percents[] = {100, 87, 50, 20, 19, 5, -1};
    for (int state = 0; state < 3; ++state) {
        static uint8_t part[kFrameBytes];
        Canvas one(part, config::kDrehen180);
        one.clear();
        for (int i = 0; i < 7; ++i) {
            OverviewView header;
            header.asleep = state == 0;
            header.external = state == 1;
            header.battery = percents[i];
            static uint8_t row[kFrameBytes];
            Canvas line(row, config::kDrehen180);
            line.clear();
            draw_header_bar(line, header);
            for (int y = 0; y < 56; ++y) {
                for (int x = 0; x < 480; ++x) one.pixel(x, i * 64 + y, line.get(x, y));
            }
        }
        const char *names[] = {"mond", "blitz", "ohne"};
        save(out + "/kopf-" + names[state] + ".png", one);
    }
}
