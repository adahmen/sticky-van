#include "sensor_name.h"

#include <cstdio>

namespace {

bool fits(const Font &font, const std::string &value, int max_width)
{
    return text_width(font, value.c_str()) <= max_width;
}

// Byteposition hinter jedem Zeichen (UTF-8).
size_t previous(const std::string &value, size_t end)
{
    do --end;
    while (end > 0 && (static_cast<unsigned char>(value[end]) & 0xC0) == 0x80);
    return end;
}

std::string trimmed(std::string value)
{
    while (!value.empty() && value.back() == ' ') value.pop_back();
    return value;
}

int characters(const std::string &value)
{
    int count = 0;
    for (unsigned char c : value) count += (c & 0xC0) != 0x80;
    return count;
}

}  // namespace

std::string fit_text(const Font &font, const std::string &value, int max_width)
{
    if (fits(font, value, max_width)) return value;
    for (size_t end = value.size(); end > 0;) {
        end = previous(value, end);
        const std::string cut = trimmed(value.substr(0, end)) + "…";
        if (fits(font, cut, max_width)) return cut;
    }
    return "…";
}

std::string fit_label(const Font &font, const SensorLabel &label, const std::string &suffix, int max_width)
{
    const std::string full = label.full() + suffix;
    if (fits(font, full, max_width)) return full;
    if (label.named) return fit_text(font, label.id, max_width - text_width(font, suffix.c_str())) + suffix;
    for (size_t end = label.type.size(); end > 0;) {
        end = previous(label.type, end);
        const std::string type = trimmed(label.type.substr(0, end));
        if (characters(type) < 3) break;
        const std::string cut = type + "… " + label.id + suffix;
        if (fits(font, cut, max_width)) return cut;
    }
    return label.id + suffix;
}

std::string short_id(const Mac &mac)
{
    char name[8];
    std::snprintf(name, sizeof(name), "%02X%02X", mac[4], mac[5]);
    return name;
}

SensorLabel mopeka_label(const Mac &mac, mopeka::Family family, uint8_t model)
{
    const std::string kind = mopeka::model_name(family, model);
    return {kind.empty() ? "Mopeka" : kind, short_id(mac)};
}

SensorLabel thermo_label(ThermoType type, const Mac &mac)
{
    // Die Marke lässt sich beim SensorBlue aus dem Funk nicht erkennen.
    return {type == ThermoType::SensorBlue ? "SensorBlue" : "Ruuvi", short_id(mac)};
}

SensorLabel shunt_label(const Mac &mac) { return {"SmartShunt", short_id(mac)}; }

SensorLabel battery_label(const Mac &mac) { return {"SX100", short_id(mac)}; }

SensorLabel water_label(const std::string &name, const Mac &mac)
{
    return {"SuperSense", name.empty() ? short_id(mac) : name, !name.empty()};
}

std::string sensor_name(const Mac &mac, mopeka::Family family, uint8_t model)
{
    const std::string kind = mopeka::model_name(family, model);
    return "Mopeka " + (kind.empty() ? "" : kind + " ") + short_id(mac);
}

std::string sensor_label(const Mac &mac, mopeka::Family family, uint8_t model)
{
    return mopeka_label(mac, family, model).full();
}

std::string ruuvi_name(const Mac &mac) { return thermo_name(ThermoType::Ruuvi, mac); }
std::string thermo_name(ThermoType type, const Mac &mac) { return thermo_label(type, mac).full(); }
std::string shunt_name(const Mac &mac) { return shunt_label(mac).full(); }
std::string battery_name(const Mac &mac) { return battery_label(mac).full(); }

std::string water_sensor_name(const std::string &name, const Mac &mac)
{
    const SensorLabel label = water_label(name, mac);
    return label.named ? label.id : label.full();
}
