#include "settings.h"

#include <algorithm>
#include <cstring>

#include "../config.h"

namespace {
constexpr uint8_t kVersion = 5;
constexpr uint8_t kVersion4 = 4;
constexpr uint8_t kVersion3 = 3;
constexpr uint8_t kVersion2 = 2;
}

int Settings::slot_of(const Mac &address) const
{
    for (int i = 0; i < kSlotCount; ++i) {
        if (used[i] && mac[i] == address) return i;
    }
    return kNoSlot;
}

void Settings::assign(int slot, const Mac &address, int size_kg)
{
    const int old = slot_of(address);
    // Derselbe Sensor behält seine Bauart.
    const mopeka::Family family = old != kNoSlot ? gas_family[old] : mopeka::Family::Pro;
    const uint8_t model = old != kNoSlot ? gas_model[old] : 0;
    if (old != kNoSlot && old != slot) {
        set_gas_model(old, mopeka::Family::Pro, 0);
        used[old] = false;
        ++generation[gas_field(old)];
    }
    if (!(used[slot] && mac[slot] == address && size[slot] == size_kg)) ++generation[gas_field(slot)];
    used[slot] = true;
    mac[slot] = address;
    size[slot] = static_cast<uint8_t>(size_kg);
    set_gas_model(slot, family, model);
}

void Settings::remove(int slot)
{
    if (used[slot]) ++generation[gas_field(slot)];
    used[slot] = false;
    mac[slot] = {};
    set_gas_model(slot, mopeka::Family::Pro, 0);
}

void Settings::set_innen(InnenSource source)
{
    if (source != innen) ++generation[kInnen];
    innen = source;
    innen_mac = {};
    innen_type = ThermoType::Ruuvi;
}

bool Settings::uses_thermo(int field) const
{
    return field == kInnen ? innen == InnenSource::Funk : field == kAussen && aussen_used;
}

int Settings::thermo_field(const Mac &address) const
{
    for (int field : {kInnen, kAussen}) {
        if (uses_thermo(field) && thermo_mac(field) == address) return field;
    }
    return -1;
}

void Settings::assign_thermo(int field, const Mac &address, ThermoType type)
{
    if (uses_thermo(field) && thermo_mac(field) == address) {
        (field == kInnen ? innen_type : aussen_type) = type;
        return;
    }
    const int old = thermo_field(address);
    if (old != -1) remove_thermo(old);
    ++generation[field];
    if (field == kInnen) {
        innen = InnenSource::Funk;
        innen_mac = address;
        innen_type = type;
    } else {
        aussen_used = true;
        aussen_mac = address;
        aussen_type = type;
    }
}

void Settings::remove_thermo(int field)
{
    if (field == kInnen) {
        set_innen(InnenSource::None);
    } else if (aussen_used) {
        ++generation[kAussen];
        aussen_used = false;
        aussen_mac = {};
        aussen_type = ThermoType::Ruuvi;
    }
}

void Settings::assign_shunt(const Mac &address)
{
    if (shunt_used && shunt_mac == address) return;  // nur ein neuer Schlüssel
    ++generation[kAufbau];
    ++generation[kStarter];
    shunt_used = true;
    shunt_mac = address;
}

void Settings::remove_shunt()
{
    if (!shunt_used) return;
    ++generation[kAufbau];
    ++generation[kStarter];
    shunt_used = false;
    shunt_mac = {};
}

void Settings::assign_water(const Mac &address, uint8_t type, const char *name)
{
    if (!(water_used && water_mac == address)) ++generation[kWasser];
    if (calib_mac != Mac{} && calib_mac != address) calibration = tank::Calibration{};
    water_used = true;
    water_type = type;
    water_mac = calib_mac = address;
    water_name = {};
    for (size_t i = 0; i + 1 < kDeviceName && name[i] != 0; ++i) {
        water_name[i] = name[i] >= 32 && name[i] < 127 ? name[i] : '?';
    }
}

void Settings::remove_water()
{
    if (!water_used) return;
    ++generation[kWasser];
    water_used = false;
    water_mac = {};
    water_type = 0;
    water_name = {};
}

// Ohne SmartShunt liefern die Supervolt die Aufbaubatterien: jede Änderung
// beginnt dort den Verlauf neu.
void Settings::assign_battery(int slot, const Mac &address, uint8_t type)
{
    const int old = battery_slot(address);
    if (old == slot) {
        battery_type[slot] = type;
        return;
    }
    if (old != -1) remove_battery(old);
    if (!shunt_used) ++generation[kAufbau];
    battery_used[slot] = true;
    battery_type[slot] = type;
    battery_mac[slot] = address;
}

void Settings::remove_battery(int slot)
{
    if (!battery_used[slot]) return;
    if (!shunt_used) ++generation[kAufbau];
    battery_used[slot] = false;
    battery_type[slot] = 0;
    battery_mac[slot] = {};
}

int Settings::battery_slot(const Mac &address) const
{
    for (int i = 0; i < kBatteries; ++i) {
        if (battery_used[i] && battery_mac[i] == address) return i;
    }
    return -1;
}

int Settings::battery_count() const { return battery_used[0] + battery_used[1]; }

bool Settings::uses(const Mac &address) const
{
    return slot_of(address) != kNoSlot || thermo_field(address) != -1 || (shunt_used && shunt_mac == address) ||
           (water_used && water_mac == address) || battery_slot(address) != -1;
}

bool Settings::change_interval(int steps)
{
    const int next = std::clamp(interval_min + steps * kIntervalStep, kIntervalMin, kIntervalMax);
    const bool changed = next != interval_min;
    interval_min = static_cast<uint8_t>(next);
    return changed;
}

uint32_t Settings::stale_s() const
{
    return std::max<uint32_t>(config::kKeinEmpfangMinS, interval_s() * 5 / 2);
}

std::string gas_name(int slot) { return slot == kSlot1 ? "Gas 1" : "Gas 2"; }

std::string Settings::gas_label(int slot) const
{
    const int other = 1 - slot;
    if (!used[slot] || (used[other] && size[other] == size[slot])) return gas_name(slot);
    return "Gas " + std::to_string(size[slot]) + " kg";
}

// Aufbau: Version, je Platz (belegt, MAC, Größe), Innen, MAC, Intervall, Zähler;
// ab Version 3 dahinter Außen und SmartShunt (je belegt, MAC); ab Version 4
// Wasser (belegt, Adresstyp, MAC, Name), MAC des Abgleichs, Tankgröße, Punkte
// (Anzahl, 6 x Promille und Rohwert) und je Supervolt (belegt, Adresstyp, MAC);
// ab Version 5 die Bauart der Thermometer innen und außen und je Gasplatz
// Familie und Modell des Mopeka.
void settings_save(const Settings &s, uint8_t (&out)[kSettingsBytes])
{
    out[0] = kVersion;
    uint8_t *p = out + 1;
    const auto entry = [&p](bool used, const Mac &mac) {
        *p++ = used ? 1 : 0;
        std::memcpy(p, mac.data(), 6);
        p += 6;
    };
    for (int i = 0; i < kSlotCount; ++i) {
        entry(s.used[i], s.mac[i]);
        *p++ = s.size[i];
    }
    *p++ = static_cast<uint8_t>(s.innen);
    std::memcpy(p, s.innen_mac.data(), 6);
    p += 6;
    *p++ = s.interval_min;
    std::memcpy(p, s.generation, kFieldCount);
    p += kFieldCount;
    entry(s.aussen_used, s.aussen_mac);
    entry(s.shunt_used, s.shunt_mac);
    const auto bytes = [&p](const void *data, size_t length) {
        std::memcpy(p, data, length);
        p += length;
    };
    const auto word = [&p](uint16_t value) {
        *p++ = static_cast<uint8_t>(value);
        *p++ = static_cast<uint8_t>(value >> 8);
    };
    *p++ = s.water_used;
    *p++ = s.water_type;
    bytes(s.water_mac.data(), 6);
    bytes(s.water_name.data(), kDeviceName);
    bytes(s.calib_mac.data(), 6);
    word(s.tank_l);
    *p++ = s.calibration.count;
    for (const tank::Point &point : s.calibration.point) {
        word(point.promille);
        word(point.raw);
    }
    for (int i = 0; i < kBatteries; ++i) {
        *p++ = s.battery_used[i];
        *p++ = s.battery_type[i];
        bytes(s.battery_mac[i].data(), 6);
    }
    *p++ = static_cast<uint8_t>(s.innen_type);
    *p++ = static_cast<uint8_t>(s.aussen_type);
    for (int i = 0; i < kSlotCount; ++i) {
        *p++ = static_cast<uint8_t>(s.gas_family[i]);
        *p++ = s.gas_model[i];
    }
}

namespace {

// Jedes Feld einzeln prüfen: ein beschädigter Eintrag kostet nur sich selbst.
void load_v4(const uint8_t *p, Settings &out)
{
    const auto bytes = [&p](void *data, size_t length) {
        std::memcpy(data, p, length);
        p += length;
    };
    const auto word = [&p]() {
        const uint16_t value = static_cast<uint16_t>(p[0] | p[1] << 8);
        p += 2;
        return value;
    };
    const uint8_t used = *p++, type = *p++;
    Mac mac;
    bytes(mac.data(), 6);
    DeviceName name{};
    bytes(name.data(), kDeviceName);
    if (used == 1 && type <= 3 && mac != Mac{}) {
        out.water_used = true;
        out.water_type = type;
        out.water_mac = mac;
        for (size_t i = 0; i + 1 < kDeviceName && name[i] != 0; ++i) {
            out.water_name[i] = name[i] >= 32 && name[i] < 127 ? name[i] : '?';
        }
    }
    bytes(out.calib_mac.data(), 6);
    const uint16_t size = word();
    if (size >= tank::kSizeMin && size <= tank::kSizeMax) out.tank_l = size;
    tank::Calibration calibration;
    calibration.count = *p++;
    for (tank::Point &point : calibration.point) {
        point.promille = word();
        point.raw = word();
    }
    if (tank::check(calibration) == tank::Error::None) out.calibration = calibration;
    for (int i = 0; i < kBatteries; ++i) {
        const uint8_t battery = *p++, address_type = *p++;
        Mac address;
        bytes(address.data(), 6);
        if (battery == 1 && address_type <= 3 && address != Mac{} && out.battery_slot(address) == -1) {
            out.battery_used[i] = true;
            out.battery_type[i] = address_type;
            out.battery_mac[i] = address;
        }
    }
}

}  // namespace

bool settings_load(const uint8_t *data, size_t length, Settings &out)
{
    if (length == kSettingsV1Bytes && data[0] == 1) {
        out = Settings{};
        for (int i = 0; i < kSlotCount; ++i) {
            const uint8_t *entry = data + 1 + i * 7;
            out.used[i] = entry[0] == 1;
            std::memcpy(out.mac[i].data(), entry + 1, 6);
        }
        return true;
    }
    const bool v5 = length == kSettingsBytes && data[0] == kVersion;
    const bool v4 = v5 || (length == kSettingsV4Bytes && data[0] == kVersion4);
    const bool current = v4 || (length == kSettingsV3Bytes && data[0] == kVersion3);
    if (!current && !(length == kSettingsV2Bytes && data[0] == kVersion2)) return false;
    out = Settings{};
    const uint8_t *p = data + 1;
    const auto entry = [&p](bool &used, Mac &mac) {
        used = *p++ == 1;
        std::memcpy(mac.data(), p, 6);
        p += 6;
    };
    for (int i = 0; i < kSlotCount; ++i) {
        entry(out.used[i], out.mac[i]);
        const uint8_t size = *p++;
        if (size == 5 || size == 11) out.size[i] = size;
    }
    const uint8_t innen = *p++;
    if (innen == static_cast<uint8_t>(InnenSource::Sticky)) out.innen = InnenSource::Sticky;
    if (current && innen == static_cast<uint8_t>(InnenSource::Funk)) out.innen = InnenSource::Funk;
    std::memcpy(out.innen_mac.data(), p, 6);
    p += 6;
    const uint8_t interval = *p++;
    if (interval >= kIntervalMin && interval <= kIntervalMax && interval % kIntervalStep == 0) {
        out.interval_min = interval;
    }
    std::memcpy(out.generation, p, kFieldCount);
    p += kFieldCount;
    if (current) {
        entry(out.aussen_used, out.aussen_mac);
        entry(out.shunt_used, out.shunt_mac);
    }
    if (v4) load_v4(p, out);
    if (v5) {
        const auto type = [](uint8_t value) {
            return value == static_cast<uint8_t>(ThermoType::SensorBlue) ? ThermoType::SensorBlue : ThermoType::Ruuvi;
        };
        if (out.uses_thermo(kInnen)) out.innen_type = type(data[kSettingsV4Bytes]);
        if (out.uses_thermo(kAussen)) out.aussen_type = type(data[kSettingsV4Bytes + 1]);
        for (int i = 0; i < kSlotCount; ++i) {
            const uint8_t *gas = data + kSettingsV4Bytes + 2 + 2 * i;
            if (!out.used[i] || gas[0] > static_cast<uint8_t>(mopeka::Family::Standard)) continue;
            out.set_gas_model(i, static_cast<mopeka::Family>(gas[0]), gas[1]);
        }
    }
    return true;
}
