#include "model.h"

#include <algorithm>
#include <cstring>

#include "../config.h"

Sensor *Model::slot_for(const Mac &mac, Kind kind)
{
    for (Sensor &s : sensors) {
        if (s.used && s.mac == mac && s.kind == kind) return &s;
    }
    // Freien Platz suchen, sonst den ältesten nicht zugeordneten ersetzen.
    Sensor *target = nullptr;
    for (Sensor &s : sensors) {
        if (!s.used) { target = &s; break; }
        if (settings.uses(s.mac)) continue;
        if (target == nullptr || s.seen_s < target->seen_s) target = &s;
    }
    if (target == nullptr) return nullptr;
    *target = Sensor{};
    target->used = true;
    target->kind = kind;
    target->mac = mac;
    return target;
}

Sensor &Model::heard(Sensor &s, int rssi, uint32_t now_s)
{
    s.seen_s = now_s;
    s.rssi = rssi;
    if (scanning && s.kind == scan_kind) s.found = true;
    return s;
}

void Model::on_reading(const Mac &mac, const mopeka::Reading &r, int rssi, uint32_t now_s)
{
    Sensor *slot = slot_for(mac, Kind::Mopeka);
    if (slot == nullptr) return;
    Sensor &target = heard(*slot, rssi, now_s);
    target.family = r.family;
    target.model = r.model;
    // Die Bauart eines zugeordneten Sensors, einmal: für den Namen ohne Empfang.
    const int assigned = settings.slot_of(mac);
    if (assigned != kNoSlot && settings.gas_model[assigned] == 0) {
        settings.set_gas_model(assigned, r.family, r.model);
        learned = true;
    }
    target.battery_percent = r.battery_percent;
    if (scanning && scan_kind == Kind::Mopeka) target.button_latched |= r.button;
    // Eine einzelne schlechte Messung lässt den letzten gültigen Wert stehen.
    if (r.quality > 0) {
        target.has_level = true;
        target.level_mm = r.level_mm;
        target.level_s = now_s;
    }
}

Model::Half &Model::half(const Mac &mac)
{
    for (Half &h : halves_) {
        if (h.used && h.mac == mac) return h;
    }
    Half &h = halves_[half_next_++ % kHalves];
    h = Half{};
    h.used = true;
    h.mac = mac;
    return h;
}

bool Model::first_other_format(const Mac &mac)
{
    const int kept = std::min(other_count_, 8);
    for (int i = 0; i < kept; ++i) {
        if (other_[i] == mac) return false;
    }
    other_[other_count_++ % 8] = mac;
    return true;
}

// SuperSense am Service oder an "SSBT...", Supervolt an "SX1...". Der Name steht
// oft nur in der Scan-Antwort, deshalb zählt auch jedes weitere Paket eines
// bekannten oder zugeordneten Geräts.
bool Model::receive_link(const Mac &mac, const Advert &advert, int rssi, uint32_t now_s, uint8_t addr_type,
                         Received &out)
{
    const auto starts = [&advert](const char *prefix) {
        const size_t n = std::strlen(prefix);
        return advert.name != nullptr && advert.name_length >= n && std::memcmp(advert.name, prefix, n) == 0;
    };
    const Sensor *known = find(mac);
    Kind kind;
    if (advert.supersense_uuid || starts("SSBT") || (settings.water_used && settings.water_mac == mac) ||
        (known != nullptr && known->kind == Kind::Water)) {
        kind = Kind::Water;
    } else if (starts("SX1") || settings.battery_slot(mac) != -1 ||
               (known != nullptr && known->kind == Kind::Battery)) {
        kind = Kind::Battery;
    } else {
        return false;
    }
    Sensor *slot = slot_for(mac, kind);
    if (slot == nullptr) return true;
    Sensor &s = heard(*slot, rssi, now_s);
    s.addr_type = addr_type;
    if (advert.name_length > 0) {
        s.name = {};
        for (size_t i = 0; i + 1 < kDeviceName && i < advert.name_length; ++i) {
            s.name[i] = advert.name[i] >= 32 && advert.name[i] < 127 ? static_cast<char>(advert.name[i]) : '?';
        }
    }
    out.what = kind == Kind::Water ? Received::Water : Received::Battery;
    return true;
}

void Model::assign_water(const Mac &mac, uint8_t addr_type, const char *name)
{
    if (!(settings.water_used && settings.water_mac == mac)) link.water = WaterState{};
    settings.assign_water(mac, addr_type, name);
}

void Model::remove_water()
{
    settings.remove_water();
    link.water = WaterState{};
}

void Model::assign_battery(int slot, const Mac &mac, uint8_t addr_type)
{
    const int old = settings.battery_slot(mac);
    if (old != slot) {
        link.battery[slot] = BatteryValue{};
        if (old != -1) {  // dieselbe Batterie wandert mit ihren Werten
            link.battery[slot] = link.battery[old];
            link.battery[old] = BatteryValue{};
        }
    }
    settings.assign_battery(slot, mac, addr_type);
}

void Model::remove_battery(int slot)
{
    settings.remove_battery(slot);
    link.battery[slot] = BatteryValue{};
}

void Model::apply_water(uint16_t raw, uint32_t time_s, bool stored) { link.water = {true, time_s, raw, stored}; }

void Model::apply_battery(int slot, const jbd::Reading &reading, uint32_t time_s)
{
    link.battery[slot] = {true, time_s, reading};
}

uint32_t Model::link_valid_s() const { return std::max(kLinkValidMinS, settings.stale_s()); }

bool Model::water_raw(uint32_t now_s, uint16_t &raw) const
{
    if (!settings.water_used || !link.water.valid || now_s - link.water.time_s >= link_valid_s()) return false;
    raw = link.water.raw;
    return true;
}

const jbd::Reading *Model::battery_value(int slot, uint32_t now_s) const
{
    const BatteryValue &b = link.battery[slot];
    if (!settings.battery_used[slot] || !b.valid || now_s - b.time_s >= link_valid_s()) return nullptr;
    return &b.reading;
}

Received Model::receive(const Mac &mac, const uint8_t *data, size_t length, int rssi, uint32_t now_s,
                        uint8_t addr_type)
{
    Received out;
    const Advert advert = parse_advert(data, length);
    out.advert = advert;
    if (receive_link(mac, advert, rssi, now_s, addr_type, out)) return out;

    Advert seen = advert;
    bool known = false;
    if (mopeka::standard_data(advert)) {
        const Sensor *s = find(mac);
        known = settings.slot_of(mac) != kNoSlot ||
                (s != nullptr && s->kind == Kind::Mopeka && s->family == mopeka::Family::Standard);
        if (!known && !advert.mopeka_std_uuid) {
            Half &h = half(mac);
            known = h.service;
            if (!known) {  // vielleicht folgt der Dienst in der Scan-Antwort
                std::memcpy(h.data, advert.payload, sizeof(h.data));
                h.pending = true;
                return out;
            }
        }
    } else if (advert.mopeka_std_uuid && advert.company == -1) {
        Half &h = half(mac);
        h.service = true;
        if (h.pending) {
            h.pending = false;
            seen.company = mopeka::kStandardCompanyId;
            seen.payload = h.data;
            seen.length = sizeof(h.data);
            seen.mopeka_std_uuid = true;
            out.advert = seen;
        }
    }
    const mopeka::Result gas = mopeka::decode(seen, out.mopeka, known);
    if (gas == mopeka::Result::Ok) {
        on_reading(mac, out.mopeka, rssi, now_s);
        out.what = Received::Mopeka;
        return out;
    }
    if (gas == mopeka::Result::UnknownModel) {
        if (out.mopeka.family == mopeka::Family::Standard && !first_other_format(mac)) return out;
        out.what = Received::UnknownMopeka;
        return out;
    }

    ruuvi::Reading air;
    const ruuvi::Result ruuvi_result = ruuvi::decode(advert, air);
    if (ruuvi_result == ruuvi::Result::OtherFormat) {
        if (first_other_format(mac)) out.what = Received::OtherRuuviFormat;
        return out;
    }
    if (ruuvi_result == ruuvi::Result::Ok) {
        Sensor *slot = slot_for(mac, Kind::Thermo);
        if (slot == nullptr) return out;
        Sensor &s = heard(*slot, rssi, now_s);
        if (air.has_temperature) {
            s.has_temp = true;
            s.temp_c = air.temperature_c;
            s.temp_s = now_s;
        }
        s.has_humidity = air.has_humidity;
        s.humidity = air.humidity;
        s.has_volt = air.has_battery;
        s.volt = air.battery_volt;
        out.what = Received::Ruuvi;
        return out;
    }

    sensorblue::Reading blue;
    const sensorblue::Result blue_result = sensorblue::decode(advert, mac, blue);
    if (blue_result == sensorblue::Result::UnknownId) {
        if (first_other_format(mac)) out.what = Received::UnknownSensorBlue;
        return out;
    }
    if (blue_result == sensorblue::Result::Ok) {
        Sensor *slot = slot_for(mac, Kind::Thermo);
        if (slot == nullptr) return out;
        Sensor &s = heard(*slot, rssi, now_s);
        s.type = ThermoType::SensorBlue;
        if (blue.has_temperature) {
            s.has_temp = true;
            s.temp_c = blue.temperature_c;
            s.temp_s = now_s;
        }
        s.has_humidity = blue.has_humidity;
        s.humidity = blue.humidity;
        s.has_volt = true;
        s.volt = blue.battery_volt;
        out.what = Received::SensorBlue;
        return out;
    }

    victron::Header header{};
    if (victron::parse_header(advert, header) && header.record == victron::kBatteryMonitor &&
        advert.length >= victron::kHeaderBytes + victron::kCipherMin) {
        Sensor *slot = slot_for(mac, Kind::Shunt);
        if (slot == nullptr) return out;
        Sensor &s = heard(*slot, rssi, now_s);
        // Gleicher Zähler: nur erneuern, sonst rückt das ältere nach hinten.
        victron::Header previous{};
        Advert last;
        last.company = victron::kCompanyId;
        last.payload = s.raw[0];
        last.length = s.raw_length[0];
        if (victron::parse_header(last, previous) && previous.counter != header.counter) {
            for (int i = victron::kCheckPackets - 1; i > 0; --i) {
                std::memcpy(s.raw[i], s.raw[i - 1], victron::kPayloadMax);
                s.raw_length[i] = s.raw_length[i - 1];
                s.raw_s[i] = s.raw_s[i - 1];
            }
        }
        s.raw_length[0] = static_cast<uint8_t>(std::min(advert.length, victron::kPayloadMax));
        std::memcpy(s.raw[0], advert.payload, s.raw_length[0]);
        s.raw_s[0] = now_s;
        out.what = Received::Shunt;
        victron::Reading reading{};
        if (settings.shunt_used && settings.shunt_mac == mac && has_key &&
            victron::decode(advert, key, reading) == victron::Result::Ok) {
            apply_shunt(reading, rssi, now_s);
        }
    }
    return out;
}

void Model::apply_shunt(const victron::Reading &r, int rssi, uint32_t time_s)
{
    shunt.valid = true;
    shunt.time_s = time_s;
    shunt.rssi = static_cast<int16_t>(rssi);
    shunt.last = r;
    if (r.has_soc) {
        shunt.has_soc = true;
        shunt.soc = r.soc;
        shunt.soc_s = time_s;
    }
    if (r.has_voltage) {
        shunt.has_voltage = true;
        shunt.voltage = r.voltage;
        shunt.voltage_s = time_s;
    }
    if (r.has_starter) {
        shunt.has_starter = true;
        shunt.starter = r.starter;
        shunt.starter_s = time_s;
    }
}

void Model::assign_shunt(const Mac &mac, const victron::Key &new_key)
{
    if (!(settings.shunt_used && settings.shunt_mac == mac)) shunt = ShuntState{};
    settings.assign_shunt(mac);
    has_key = true;
    key = new_key;
}

void Model::remove_shunt()
{
    settings.remove_shunt();
    shunt = ShuntState{};
    has_key = false;
    key = {};
}

const Sensor *Model::find(const Mac &mac) const
{
    for (const Sensor &s : sensors) {
        if (s.used && s.mac == mac) return &s;
    }
    return nullptr;
}

bool Model::level(const Mac &mac, uint32_t now_s, float &mm, uint32_t &time_s) const
{
    const Sensor *s = find(mac);
    if (s == nullptr || !s->has_level || now_s - s->level_s >= settings.stale_s()) return false;
    mm = s->level_mm;
    time_s = s->level_s;
    return true;
}

bool Model::temperature(const Mac &mac, uint32_t now_s, float &celsius, uint32_t &time_s) const
{
    const Sensor *s = find(mac);
    if (s == nullptr || !s->has_temp || now_s - s->temp_s >= settings.stale_s()) return false;
    celsius = s->temp_c;
    time_s = s->temp_s;
    return true;
}

void Model::remember(SensorMemory (&out)[kRemembered], ShuntState &shunt_out) const
{
    for (int source = 0; source < kRemembered; ++source) {
        SensorMemory &m = out[source];
        m = {};
        if (!source_assigned(source)) continue;
        const Sensor *s = find(source_mac(source));
        if (s == nullptr) continue;
        std::copy(s->mac.begin(), s->mac.end(), m.mac);
        m.valid = 1;
        const bool gas = s->kind == Kind::Mopeka;
        m.flags = static_cast<uint8_t>((gas ? s->has_level : s->has_temp) ? kMemValue : 0);
        if (s->has_humidity) m.flags |= kMemHumidity;
        if (s->has_volt) m.flags |= kMemVolt;
        m.value = gas ? s->level_mm : s->temp_c;
        m.value_s = gas ? s->level_s : s->temp_s;
        m.humidity = s->humidity;
        m.volt = s->volt;
        m.seen_s = s->seen_s;
        m.rssi = static_cast<int16_t>(s->rssi);
        m.model = s->model;
        m.family = static_cast<uint8_t>(s->family);
        m.battery_percent = static_cast<uint8_t>(s->battery_percent);
    }
    shunt_out = settings.shunt_used ? shunt : ShuntState{};
}

void Model::recall(const SensorMemory (&in)[kRemembered], const ShuntState &shunt_in)
{
    int next = 0;
    for (const SensorMemory &m : in) {
        if (!m.valid) continue;
        Mac mac;
        std::copy(m.mac, m.mac + 6, mac.begin());
        const bool gas = settings.slot_of(mac) != kNoSlot;
        if ((!gas && settings.thermo_field(mac) == -1) || find(mac) != nullptr) continue;
        Sensor &s = sensors[next++];
        s = Sensor{};
        s.used = true;
        s.kind = gas ? Kind::Mopeka : Kind::Thermo;
        s.mac = mac;
        if (gas) {
            s.has_level = m.flags & kMemValue;
            s.level_mm = m.value;
            s.level_s = m.value_s;
        } else {
            s.type = settings.thermo_type(settings.thermo_field(mac));
            s.has_temp = m.flags & kMemValue;
            s.temp_c = m.value;
            s.temp_s = m.value_s;
            s.has_humidity = m.flags & kMemHumidity;
            s.humidity = m.humidity;
            s.has_volt = m.flags & kMemVolt;
            s.volt = m.volt;
        }
        s.seen_s = m.seen_s;
        s.rssi = m.rssi;
        s.model = m.model;
        s.family = static_cast<mopeka::Family>(m.family);
        s.battery_percent = m.battery_percent;
    }
    if (settings.shunt_used) shunt = shunt_in;
}

bool Model::source_assigned(int source) const
{
    switch (source) {
    case kSrcGas1: return settings.used[kSlot1];
    case kSrcGas2: return settings.used[kSlot2];
    case kSrcInnen: return settings.uses_thermo(kInnen);
    case kSrcAussen: return settings.uses_thermo(kAussen);
    case kSrcShunt: return settings.shunt_used;
    default: return false;
    }
}

Mac Model::source_mac(int source) const
{
    switch (source) {
    case kSrcGas1: return settings.mac[kSlot1];
    case kSrcGas2: return settings.mac[kSlot2];
    case kSrcInnen: return settings.innen_mac;
    case kSrcAussen: return settings.aussen_mac;
    default: return settings.shunt_mac;
    }
}

bool Model::source_time(int source, uint32_t &time_s) const
{
    if (!source_assigned(source)) return false;
    if (source == kSrcShunt) {
        time_s = shunt.time_s;
        return shunt.valid;
    }
    const Sensor *s = find(source_mac(source));
    if (s == nullptr) return false;
    const bool gas = source == kSrcGas1 || source == kSrcGas2;
    time_s = gas ? s->level_s : s->temp_s;
    return gas ? s->has_level : s->has_temp;
}

int Model::assigned_count() const
{
    int count = 0;
    for (int source = 0; source < kSources; ++source) count += source_assigned(source);
    return count;
}

int Model::measured_count(uint32_t since_s) const
{
    int count = 0;
    for (int source = 0; source < kSources; ++source) {
        uint32_t at = 0;
        count += source_time(source, at) && at >= since_s;
    }
    return count;
}

bool Model::measured_since(uint32_t since_s, uint8_t skip) const
{
    for (int source = 0; source < kSources; ++source) {
        if (!source_assigned(source) || (skip & (1u << source))) continue;
        uint32_t at = 0;
        if (!source_time(source, at) || at < since_s) return false;
    }
    return true;
}

bool Model::latest_time(uint32_t &time_s) const
{
    bool found = false;
    for (int source = 0; source < kSources; ++source) {
        uint32_t at = 0;
        if (!source_time(source, at)) continue;
        time_s = found ? std::max(time_s, at) : at;
        found = true;
    }
    const auto take = [&](bool used, bool valid, uint32_t at) {
        if (!used || !valid) return;
        time_s = found ? std::max(time_s, at) : at;
        found = true;
    };
    take(settings.water_used, link.water.valid, link.water.time_s);
    for (int slot = 0; slot < kBatteries; ++slot) {
        take(settings.battery_used[slot], link.battery[slot].valid, link.battery[slot].time_s);
    }
    return found;
}

float gas_percent(float level_mm, int size_kg)
{
    const float full = size_kg == 11 ? config::kVoll11kgMm : config::kVoll5kgMm;
    return std::clamp((level_mm - config::kLeerMm) / (full - config::kLeerMm) * 100.0f, 0.0f, 100.0f);
}

int signal_bars(int rssi)
{
    return rssi >= config::kRssi4 ? 4 : rssi >= config::kRssi3 ? 3 : rssi >= config::kRssi2 ? 2 : 1;
}

void Model::on_innen(float celsius, uint32_t now_s)
{
    has_innen = true;
    innen_c = celsius + config::kInnenKorrekturC;
    innen_s = now_s;
}

bool Model::innen_value(uint32_t now_s, float &celsius) const
{
    if (!has_innen || now_s - innen_s >= settings.stale_s()) return false;
    celsius = innen_c;
    return true;
}

bool Model::configured(FieldId id) const
{
    switch (id) {
    case kInnen: return settings.innen != InnenSource::None;
    case kAussen: return settings.aussen_used;
    case kGas1: return settings.used[kSlot1];
    case kGas2: return settings.used[kSlot2];
    case kWasser: return settings.water_used;
    case kAufbau: return settings.shunt_used || settings.battery_count() > 0;
    case kStarter:
        return settings.shunt_used && (!shunt.valid || shunt.last.aux == victron::Aux::Starter);
    default: return false;
    }
}

Value Model::field(FieldId id, uint32_t now_s) const
{
    Value v;
    if (!configured(id)) return v;
    const auto fresh = [&](bool has, float value, uint32_t at) {
        if (has && now_s - at < settings.stale_s()) v = {true, value, at};
    };
    if (id == kInnen && settings.innen == InnenSource::Sticky) {
        if (innen_value(now_s, v.value)) {
            v.has = true;
            v.time_s = innen_s;
        }
    } else if (id == kInnen || id == kAussen) {
        v.has = temperature(settings.thermo_mac(id), now_s, v.value, v.time_s);
    } else if (id == kGas1 || id == kGas2) {
        const int slot = id == kGas1 ? kSlot1 : kSlot2;
        float mm = 0;
        if (level(settings.mac[slot], now_s, mm, v.time_s)) {
            v.has = true;
            v.value = gas_percent(mm, settings.size[slot]);
        }
    } else if (id == kWasser) {
        uint16_t raw = 0;
        if (water_raw(now_s, raw)) v = {true, tank::promille(settings.calibration, raw) / 10.0f, link.water.time_s};
    } else if (id == kAufbau && settings.shunt_used) {
        fresh(shunt.has_soc, shunt.soc, shunt.soc_s);
    } else if (id == kAufbau) {  // Mittelwert der gültigen Supervolt
        float sum = 0;
        int count = 0;
        for (int slot = 0; slot < kBatteries; ++slot) {
            const jbd::Reading *reading = battery_value(slot, now_s);
            if (reading == nullptr) continue;
            sum += reading->soc;
            v.time_s = count ? std::max(v.time_s, link.battery[slot].time_s) : link.battery[slot].time_s;
            ++count;
        }
        if (count) {
            v.has = true;
            v.value = sum / count;
        }
    } else if (id == kStarter) {
        fresh(shunt.has_starter, shunt.starter, shunt.starter_s);
    }
    return v;
}

void Model::start_scan(Kind kind)
{
    scanning = true;
    scan_kind = kind;
    for (Sensor &s : sensors) s.found = s.button_latched = false;
}
