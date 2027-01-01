#pragma once

#include <cstdint>

#include "../decoder/advert.h"
#include "../decoder/jbd.h"
#include "../decoder/mopeka.h"
#include "../decoder/ruuvi.h"
#include "../decoder/sensorblue.h"
#include "../decoder/victron.h"
#include "../settings/settings.h"

struct Value {
    bool has = false;  // false = "keine Daten"
    float value = 0;
    uint32_t time_s = 0;  // Zeitpunkt der Messung (monoton)
};

enum class Kind : uint8_t { Mopeka, Thermo, Shunt, Water, Battery };

// Die zugeordneten Sensoren, auf deren Messwerte das Gerät wartet.
enum Source { kSrcGas1, kSrcGas2, kSrcInnen, kSrcAussen, kSrcShunt, kSources };
// Davon die mit einem Platz im Sensorgedächtnis (ohne SmartShunt).
constexpr int kRemembered = kSrcShunt;

struct Sensor {
    bool used = false;
    Kind kind = Kind::Mopeka;
    Mac mac{};
    uint32_t seen_s = 0;
    int rssi = 0;
    bool found = false;  // während der letzten Suche gehört
    // SuperSense und Supervolt: für die Verbindung.
    uint8_t addr_type = 0;
    DeviceName name{};
    // Mopeka
    mopeka::Family family = mopeka::Family::Pro;
    uint8_t model = 0;  // 0: noch nicht gehört
    int battery_percent = 0;
    bool button_latched = false;  // Knopf während der Suche gedrückt
    bool has_level = false;
    float level_mm = 0;  // letzter gültiger Messwert
    uint32_t level_s = 0;
    // Funkthermometer (Ruuvi, SensorBlue)
    ThermoType type = ThermoType::Ruuvi;
    bool has_temp = false, has_humidity = false, has_volt = false;
    float temp_c = 0, humidity = 0, volt = 0;
    uint32_t temp_s = 0;
    // SmartShunt: die letzten Pakete (verschlüsselt) mit verschiedenem Zähler,
    // das neueste zuerst, für die Schlüsselprüfung.
    uint8_t raw[victron::kCheckPackets][victron::kPayloadMax] = {};
    uint8_t raw_length[victron::kCheckPackets] = {};
    uint32_t raw_s[victron::kCheckPackets] = {};
};

// Letzte Werte eines zugeordneten Sensors, übersteht den Schlaf.
struct SensorMemory {
    uint8_t mac[6];
    uint8_t valid, flags;  // flags: kMemValue ...
    uint32_t value_s, seen_s;
    float value;  // Füllhöhe in mm bzw. Temperatur
    float humidity, volt;
    int16_t rssi;
    uint8_t model, battery_percent, family;
};
constexpr uint8_t kMemValue = 1, kMemHumidity = 2, kMemVolt = 4;

// Werte des zugeordneten SmartShunt. Ohne Initialwerte (RTC-Speicher).
struct ShuntState {
    bool valid;      // mindestens ein gültiges Paket
    uint32_t time_s;  // jüngstes gültiges Paket
    int16_t rssi;
    victron::Reading last;
    // Ein einzelner ungültiger Wert lässt den letzten gültigen stehen.
    bool has_soc, has_voltage, has_starter;
    float soc, voltage, starter;
    uint32_t soc_s, voltage_s, starter_s;
};

// Zuletzt abgefragte Werte der GATT-Geräte. Ohne Initialwerte (RTC-Speicher).
struct WaterState {
    bool valid;
    uint32_t time_s;
    uint16_t raw;
    bool stored;  // nur gelesen, nicht gemeldet: kann alt sein
};
struct BatteryValue {
    bool valid;
    uint32_t time_s;
    jbd::Reading reading;
};
struct LinkValues {
    WaterState water;
    BatteryValue battery[kBatteries];
};
// So lange gilt ein abgefragter Wert mindestens (2 Std. 15 Min.).
constexpr uint32_t kLinkValidMinS = 135 * 60;

// Was ein Werbepaket war (für das Log).
struct Received {
    enum What { Ignored, Mopeka, UnknownMopeka, Ruuvi, OtherRuuviFormat, SensorBlue, UnknownSensorBlue, Shunt, Water, Battery } what = Ignored;
    mopeka::Reading mopeka{};
    Advert advert{};
};

constexpr int kMaxSensors = 24;

class Model {
public:
    Settings settings;
    Sensor sensors[kMaxSensors];
    // Schlüssel des zugeordneten SmartShunt. Nie ausgeben oder ins RTC legen.
    bool has_key = false;
    victron::Key key{};
    ShuntState shunt{};
    LinkValues link{};
    // Die Einstellungen haben etwas gelernt und müssen gespeichert werden.
    bool learned = false;

    // Der eine Eingang für echte und vorgespielte Werbepakete.
    Received receive(const Mac &mac, const uint8_t *data, size_t length, int rssi, uint32_t now_s,
                     uint8_t addr_type = 0);
    void on_reading(const Mac &mac, const mopeka::Reading &reading, int rssi, uint32_t now_s);
    const Sensor *find(const Mac &mac) const;
    // Gültige Füllhöhe (jünger als settings.stale_s()) eines Sensors.
    bool level(const Mac &mac, uint32_t now_s, float &mm, uint32_t &time_s) const;
    // Gültige Temperatur eines Funkthermometers.
    bool temperature(const Mac &mac, uint32_t now_s, float &celsius, uint32_t &time_s) const;
    Value field(FieldId id, uint32_t now_s) const;
    // Das Feld hat einen Sensor (Starter: und dieser misst die Starterbatterie).
    bool configured(FieldId id) const;
    // Messwert des eingebauten Sensors (schon korrigiert).
    bool has_innen = false;
    float innen_c = 0;
    uint32_t innen_s = 0;
    void on_innen(float celsius, uint32_t now_s);
    // Eingebauter Sensor, auch ohne Zuordnung (für die Auswahl).
    bool innen_value(uint32_t now_s, float &celsius) const;

    // Zuordnung und Schlüssel des SmartShunt. Werte eines anderen Geräts entfallen.
    void assign_shunt(const Mac &mac, const victron::Key &new_key);
    void remove_shunt();
    // Entschlüsselter Wert vom Zeitpunkt time_s.
    void apply_shunt(const victron::Reading &reading, int rssi, uint32_t time_s);

    // Zuordnung der GATT-Geräte; Werte eines anderen Geräts entfallen.
    void assign_water(const Mac &mac, uint8_t addr_type, const char *name);
    void remove_water();
    void assign_battery(int slot, const Mac &mac, uint8_t addr_type);
    void remove_battery(int slot);
    void apply_water(uint16_t raw, uint32_t time_s, bool stored = false);
    void apply_battery(int slot, const jbd::Reading &reading, uint32_t time_s);
    uint32_t link_valid_s() const;
    // Gültiger Rohwert des Wassertanks bzw. gültige Werte einer Batterie.
    bool water_raw(uint32_t now_s, uint16_t &raw) const;
    const jbd::Reading *battery_value(int slot, uint32_t now_s) const;
    // Das Feld Aufbau kommt von den Supervolt (kein SmartShunt zugeordnet).
    bool house_from_batteries() const { return !settings.shunt_used && settings.battery_count() > 0; }

    bool scanning = false;
    Kind scan_kind = Kind::Mopeka;
    void start_scan(Kind kind);

    void remember(SensorMemory (&out)[kRemembered], ShuntState &shunt_out) const;
    void recall(const SensorMemory (&in)[kRemembered], const ShuntState &shunt_in);

    bool source_assigned(int source) const;
    Mac source_mac(int source) const;
    // Zeitpunkt des letzten gültigen Messwerts, false ohne.
    bool source_time(int source, uint32_t &time_s) const;
    // Jeder zugeordnete Sensor hat seit since_s gültig gemessen (auch ohne
    // Zuordnung wahr). skip: Bit je Source, auf die nicht gewartet wird.
    bool measured_since(uint32_t since_s, uint8_t skip = 0) const;
    int measured_count(uint32_t since_s) const;
    int assigned_count() const;
    // Jüngste Messung eines zugeordneten Sensors, false ohne.
    bool latest_time(uint32_t &time_s) const;

private:
    Sensor *slot_for(const Mac &mac, Kind kind);
    bool receive_link(const Mac &mac, const Advert &advert, int rssi, uint32_t now_s, uint8_t addr_type,
                      Received &out);
    Sensor &heard(Sensor &sensor, int rssi, uint32_t now_s);
    bool first_other_format(const Mac &mac);
    Mac other_[8] = {};
    int other_count_ = 0;
    // Standard-Sensoren: Dienst 0xADA0 und Daten dürfen getrennt kommen
    // (Werbepaket und Scan-Antwort derselben Adresse, in beiden Reihenfolgen).
    struct Half {
        Mac mac{};
        bool used = false, service = false, pending = false;
        uint8_t data[mopeka::kStandardLength] = {};
    };
    static constexpr int kHalves = 8;
    Half halves_[kHalves] = {};
    int half_next_ = 0;
    Half &half(const Mac &mac);
};

float gas_percent(float level_mm, int size_kg);
int signal_bars(int rssi);
