// Was dauerhaft gespeichert wird: Zuordnungen, Flaschengrößen, Intervall.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "../decoder/mopeka.h"
#include "../tank/calibration.h"
#include "fields.h"

using Mac = std::array<uint8_t, 6>;  // in Anzeige-Reihenfolge

// Gasplätze: 0 = "Gas 1" (links), 1 = "Gas 2" (rechts).
enum Slot { kSlot1 = 0, kSlot2 = 1, kSlotCount = 2, kNoSlot = -1 };

constexpr int gas_field(int slot) { return slot == kSlot1 ? kGas1 : kGas2; }

enum class InnenSource : uint8_t { None = 0, Sticky = 1, Funk = 2 };
// Bauart eines Funkthermometers; bestimmt den Namen.
enum class ThermoType : uint8_t { Ruuvi = 0, SensorBlue = 1 };

constexpr int kIntervalMin = 5, kIntervalMax = 120, kIntervalStep = 5, kIntervalDefault = 30;

constexpr int kBatteries = 2;          // Plätze Supervolt 1 und 2
constexpr size_t kDeviceName = 16;     // mit Nullbyte
using DeviceName = std::array<char, kDeviceName>;

struct Settings {
    bool used[kSlotCount] = {};
    Mac mac[kSlotCount] = {};
    uint8_t size[kSlotCount] = {11, 5};  // kg; bleibt beim Löschen erhalten
    // Bauart des Mopeka je Platz, Modell 0: noch unbekannt.
    mopeka::Family gas_family[kSlotCount] = {};
    uint8_t gas_model[kSlotCount] = {};
    InnenSource innen = InnenSource::None;
    Mac innen_mac{};  // bei InnenSource::Funk
    ThermoType innen_type = ThermoType::Ruuvi;
    bool aussen_used = false;
    Mac aussen_mac{};
    ThermoType aussen_type = ThermoType::Ruuvi;
    bool shunt_used = false;  // SmartShunt; der Schlüssel liegt nicht hier
    Mac shunt_mac{};
    uint8_t interval_min = kIntervalDefault;
    // SuperSense: Adresse samt Adresstyp und Name.
    bool water_used = false;
    uint8_t water_type = 0;
    Mac water_mac{};
    DeviceName water_name{};
    // Sensor, zu dem der Abgleich gehört (alles null: keiner). Bleibt beim Löschen.
    Mac calib_mac{};
    uint16_t tank_l = tank::kSizeDefault;
    tank::Calibration calibration{};
    bool battery_used[kBatteries] = {};
    uint8_t battery_type[kBatteries] = {};
    Mac battery_mac[kBatteries] = {};
    // Je Feld: steigt, wenn der Verlauf neu beginnt.
    uint8_t generation[kFieldCount] = {};

    int slot_of(const Mac &address) const;
    // Ordnet zu; eine frühere Zuordnung desselben Sensors entfällt.
    void assign(int slot, const Mac &address, int size_kg);
    void set_gas_model(int slot, mopeka::Family family, uint8_t model)
    {
        gas_family[slot] = family;
        gas_model[slot] = model;
    }
    // Löscht die Zuordnung dieses Platzes; der andere bleibt.
    void remove(int slot);
    // Sticky oder keine Zuordnung; Funksensoren über assign_thermo().
    void set_innen(InnenSource source);
    // field: kInnen oder kAussen. Ein Thermometer gehört nur zu einem Platz; beim
    // Umhängen beginnt der Verlauf beider Felder neu.
    void assign_thermo(int field, const Mac &address, ThermoType type = ThermoType::Ruuvi);
    void remove_thermo(int field);
    bool uses_thermo(int field) const;
    const Mac &thermo_mac(int field) const { return field == kInnen ? innen_mac : aussen_mac; }
    ThermoType thermo_type(int field) const { return field == kInnen ? innen_type : aussen_type; }
    // Feld, dem dieses Thermometer gehört, sonst -1.
    int thermo_field(const Mac &address) const;
    void assign_shunt(const Mac &address);
    void remove_shunt();
    // Ein anderer Sensor als beim letzten Abgleich: wieder der Vorgabeabgleich.
    void assign_water(const Mac &address, uint8_t type, const char *name);
    void remove_water();
    // Dieselbe Batterie liegt nie auf beiden Plätzen.
    void assign_battery(int slot, const Mac &address, uint8_t type);
    void remove_battery(int slot);
    int battery_slot(const Mac &address) const;  // -1: keiner
    int battery_count() const;
    // Dieser Sensor ist irgendwo zugeordnet.
    bool uses(const Mac &address) const;
    // false an den Grenzen.
    bool change_interval(int steps);

    uint32_t interval_s() const { return interval_min * 60u; }
    // Ab diesem Alter zeigt ein Wert "--".
    uint32_t stale_s() const;
    // "Gas 11 kg", bei zwei gleichen Flaschen und ohne Sensor "Gas 1".
    std::string gas_label(int slot) const;
};

std::string gas_name(int slot);  // "Gas 1"

constexpr size_t kSettingsBytes = 125;
constexpr size_t kSettingsV4Bytes = 119;  // v0.6.0 bis v0.8.0
constexpr size_t kSettingsV3Bytes = 46;  // v0.5.0
constexpr size_t kSettingsV2Bytes = 32;  // v0.4.0
constexpr size_t kSettingsV1Bytes = 1 + 2 * 7;
void settings_save(const Settings &settings, uint8_t (&out)[kSettingsBytes]);
// Liest auch die Einstellungen aus v0.6.0 bis v0.8.0, v0.5.0, v0.4.0 und die
// Zuordnung aus v0.3.1 (11 kg -> Gas 1, 5 kg -> Gas 2). Thermometer von damals
// sind Ruuvi.
bool settings_load(const uint8_t *data, size_t length, Settings &out);
