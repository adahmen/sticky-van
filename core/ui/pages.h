// Die Seiten nach dem Entwurf (alle Koordinaten von dort).
#pragma once

#include <string>
#include <vector>

#include "../history/chart.h"
#include "../settings/settings.h"
#include "../settings/zone.h"
#include "../decoder/mopeka.h"
#include "canvas.h"

enum class Action {
    Back, OpenSettings, OpenSensor, OpenHistory,  // arg: Feld
    Less, More, ChooseSensor, Select, Rescan, Size, Assign, Cancel, AskDelete, Delete, PickSticky,
    Range,     // arg: 0..2
    EnterKey,  // Schlüsselseite öffnen
    Retry,     // Schlüssel noch einmal prüfen bzw. erneut verbinden
    OpenBatteryRow,  // arg: 0 SmartShunt, 1 und 2 Supervolt
    Calibrate, TankLess, TankMore, AmountLess, AmountMore, AmountEmpty, AmountFull, RememberAmount,
    PhoneLoad,  // Werte per Handy laden
    OpenClock, SetClock,
};

struct Hit {
    int x, y, w, h;
    Action action;
    int arg;
    Mac mac;
};
using Hits = std::vector<Hit>;

struct BottleView {
    bool assigned = false;
    int percent = -1;  // -1: keine Daten
    int size = 11;
    std::string label;
};

struct OverviewView {
    std::string innen = "--", aussen = "--", wasser = "--", aufbau = "--", starter = "--";  // ohne Einheit
    float wasser_fill = -1, aufbau_fill = -1;  // 0..1
    BottleView gas[2];
    uint8_t configured = 0;  // Bit je Feld mit Sensor (Gas: BottleView::assigned)
    std::string stand;
    bool test = false;  // "Testmodus" statt "Stand"
    // Kopfzeile
    bool asleep = false;    // Mond
    bool external = false;  // Blitz: externe Versorgung, nicht "lädt gerade"
    int battery = -1;       // Akku des Sticky in Prozent, -1: nicht lesbar
};

struct SettingsView {
    std::string version;  // "sticky-van v0.9.0", zweite Zeile der Kopfzeile
    int interval_min = kIntervalDefault;
    std::string rows[6];  // Zuordnung, leer: nicht konfiguriert
    std::string clock;    // "14:32", leer: nicht gestellt
};

// Seite "Uhr".
struct ClockView {
    bool valid = false;  // false: noch nicht gestellt
    std::string time, date;  // "14:32", "Montag, 28. Dezember 2026"
    std::string zone;        // "Mitteleuropa"
    bool automatic = true;   // Sommerzeit
    std::string set = "--";  // "28.12.2026"
};

struct DetailView {
    std::string title;
    int size = 11;
    int percent = -1;
    std::string height_cm, sensor, battery, received;  // "--" ohne Daten
    int bars = 0;                                      // 0: keine Daten
};

struct ListRow {
    Mac mac;
    bool black;  // Mopeka: Knopf gedrückt, sonst: hier zugeordnet
    std::string title, note, value;
    int bars;  // 0: ohne Signalsymbol (eingebauter Sensor)
    bool sticky = false;
    ThermoType type = ThermoType::Ruuvi;  // Listen Innen und Außen
};

enum class ListKind { Gas, Innen, Aussen, Shunt, Water, Supervolt };

struct ListView {
    int slot = 0;  // Gasflasche bzw. Supervolt-Platz
    std::vector<ListRow> rows;  // sortiert, alle Seiten
    int page = 0;
    bool scanning = false;
    ListKind kind = ListKind::Gas;
};

// Sensorseite eines Funkthermometers (Innen oder Außen).
struct ThermoView {
    std::string title;          // "Außen"
    std::string value = "--";  // ohne "°"
    std::string sensor = "--", humidity = "--", battery = "--", received = "--";
    int bars = 0;
};

// Geräteseite des SmartShunt.
struct ShuntView {
    std::string aufbau = "--", starter = "--";  // ohne Einheit
    bool starter_connected = true;
    std::string voltage = "--", current = "--", remaining = "--", received = "--";  // mit Einheit
    int bars = 0;
};

// Seite "Batterien" mit den drei Geräten.
struct BatteriesView {
    std::string value = "--";  // Feld Aufbau, ohne "%"
    float fill = -1;           // 0..1
    bool configured = false;
    struct Row {
        std::string note = "nicht konfiguriert", value;  // value leer: kein Gerät
    } rows[3];
};

struct BatteryDetailView {
    int slot = 0;
    std::string percent = "--";  // ohne "%"
    float fill = -1;
    std::string name = "--", voltage = "--", current = "--", temperature = "--", queried = "--";
};

struct WaterView {
    std::string litres = "--";  // ohne "L"
    float fill = -1;
    int tank_l = 100;
    std::string sensor = "--", raw = "--", received = "--";
    bool read_only = false;  // Wert nur gelesen: "Gelesen" statt "Empfangen"
};

struct CalibView {
    int tank_l = 100;
    int amount = 0;  // Liter im Tank laut Eingabe
    std::string message;  // statt der Frage: Abfrage läuft oder Fehler
    tank::Calibration calibration;
};

// Flaschengröße und Löschen.
struct ConfirmView {
    Mac mac{};
    std::string title;  // "Gas 1"
    std::string sensor;  // "Mopeka Pro 8F21"
    int size = 11;      // gewählt
    int percent = -1;   // bei der gewählten Größe
    int percent5 = -1, percent11 = -1;
    std::string height_cm = "--";
};

struct InnenView {
    std::string value = "--", time = "--";  // Zahl ohne "°"
    bool assigned = false;
};

struct HistoryView {
    std::string title;
    int series = 1;
    int field[2] = {kGas1, 0};
    int tank_l = 100;  // Achse des Wasserverlaufs
    std::string value[2];  // Zahl ohne Einheit
    std::string stand, compare;
    int range = 0;  // 0: 24 Std., 1: 7 Tage, 2: 30 Tage
    int interval_min = kIntervalDefault;
    uint32_t now_s = 0;  // Grundzeit, 0: Uhr ungültig
    Zone zone;           // für die Beschriftung der Zeitachse
    ChartData data;
};

constexpr int kRowsPerPage = 3;
constexpr uint32_t kRangeS[] = {86400, 7 * 86400, 30 * 86400};

std::string short_id(const Mac &mac);     // "8F21"
// Mit Bauart "Mopeka Pro 8F21", solange sie unbekannt ist "Mopeka 8F21".
std::string sensor_name(const Mac &mac, mopeka::Family family = mopeka::Family::Pro, uint8_t model = 0);
// In der Liste ohne "Mopeka": "Pro 8F21".
std::string sensor_label(const Mac &mac, mopeka::Family family, uint8_t model);
std::string ruuvi_name(const Mac &mac);   // "Ruuvi 4C1E"
// "Ruuvi 4C1E" bzw. "SensorBlue 2233".
std::string thermo_name(ThermoType type, const Mac &mac);
std::string shunt_name(const Mac &mac);   // "SmartShunt 7D30"
std::string battery_name(const Mac &mac);    // "SX100 …4E91"
std::string supervolt_title(int slot);       // "Supervolt 1"
std::string list_footer(const ListView &view);
const char *signal_word(int bars);  // "gut", "mittel", "schwach"
std::string decimal_text(float value, int decimals);  // mit Komma

// Logo, Titel, Statussymbol und Akkusymbol (auch für Tests).
void draw_header_bar(Canvas &canvas, const OverviewView &view);
void draw_overview(Canvas &canvas, const OverviewView &view, Hits &hits);
void draw_settings(Canvas &canvas, const SettingsView &view, Hits &hits);
void draw_detail(Canvas &canvas, const DetailView &view, Hits &hits);
// Flasche ohne Zuordnung; ersetzt die Detailseite.
void draw_empty(Canvas &canvas, int slot, Hits &hits);
void draw_delete(Canvas &canvas, const ConfirmView &view, Hits &hits);
void draw_list(Canvas &canvas, const ListView &view, Hits &hits);
void draw_size(Canvas &canvas, const ConfirmView &view, Hits &hits);
// Innen ohne Zuordnung, Auswahl, Sensorseite und Löschen.
void draw_innen_empty(Canvas &canvas, Hits &hits);
void draw_innen(Canvas &canvas, const InnenView &view, Hits &hits);
void draw_innen_delete(Canvas &canvas, Hits &hits);
void draw_aussen_empty(Canvas &canvas, Hits &hits);
void draw_thermo(Canvas &canvas, const ThermoView &view, Hits &hits);
void draw_thermo_delete(Canvas &canvas, int field, const std::string &sensor, Hits &hits);
void draw_shunt_empty(Canvas &canvas, Hits &hits);
void draw_shunt(Canvas &canvas, const ShuntView &view, Hits &hits);
void draw_shunt_key(Canvas &canvas, const std::string &ssid, const std::string &password, Hits &hits);
void draw_shunt_check(Canvas &canvas, Hits &hits);
void draw_shunt_wrong(Canvas &canvas, Hits &hits);
void draw_shunt_no_reception(Canvas &canvas, Hits &hits);
// with_batteries: Supervolt liefern danach die Aufbaubatterien.
void draw_shunt_delete(Canvas &canvas, const Mac &mac, bool with_batteries, Hits &hits);
void draw_batteries(Canvas &canvas, const BatteriesView &view, Hits &hits);
void draw_supervolt_empty(Canvas &canvas, int slot, Hits &hits);
void draw_supervolt(Canvas &canvas, const BatteryDetailView &view, Hits &hits);
void draw_supervolt_connect(Canvas &canvas, int slot, const std::string &name, Hits &hits);
void draw_supervolt_fail(Canvas &canvas, int slot, bool no_value, Hits &hits);
void draw_supervolt_delete(Canvas &canvas, int slot, const Mac &mac, bool with_shunt, Hits &hits);
void draw_water_empty(Canvas &canvas, Hits &hits);
void draw_water(Canvas &canvas, const WaterView &view, Hits &hits);
void draw_water_connect(Canvas &canvas, const std::string &name, Hits &hits);
void draw_water_fail(Canvas &canvas, bool no_value, Hits &hits);
void draw_water_delete(Canvas &canvas, const std::string &name, Hits &hits);
void draw_calibration(Canvas &canvas, const CalibView &view, Hits &hits);
void draw_tank_portal(Canvas &canvas, const std::string &ssid, const std::string &password, Hits &hits);
// Markierungen der Zeitachse bei echten Zeitpunkten; label leer: nur der Strich.
struct TimeTick {
    int x;
    std::string label;
};
// now_s in der Grundzeit; volle Stunden und Mitternacht gelten in der Ortszeit.
std::vector<TimeTick> time_ticks(uint32_t now_s, uint32_t span_s, const Zone &zone = {});
void draw_history(Canvas &canvas, const HistoryView &view, Hits &hits);
void draw_clock(Canvas &canvas, const ClockView &view, Hits &hits);
void draw_clock_portal(Canvas &canvas, const std::string &ssid, const std::string &password, Hits &hits);
// "Montag, 28. Dezember 2026"
std::string long_date(const DateTime &value);
void draw_off(Canvas &canvas);
