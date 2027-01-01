// Wie Sensoren heißen: Typ und ID. Listen, Seiten und die Übersicht der
// Einstellungen holen die Namen von hier.
#pragma once

#include <string>

#include "../decoder/mopeka.h"
#include "../settings/settings.h"
#include "font.h"

struct SensorLabel {
    std::string type, id;  // type leer: nur die Bezeichnung in id
    bool named = false;    // id ist der Name, den der Sensor sendet
    std::string full() const { return type.empty() || id.empty() ? type + id : type + " " + id; }
};

// Passt "Typ ID" samt suffix (etwa " · 11 kg") nicht in max_width, wird der Typ
// gekürzt und endet mit "…"; bei weniger als 3 Zeichen entfällt er. ID und
// suffix bleiben vollständig. Bei einem gesendeten Namen entfällt zuerst der
// Typ, erst dann wird der Name gekürzt.
std::string fit_label(const Font &font, const SensorLabel &label, const std::string &suffix, int max_width);
// value samt "…", wenn es sonst nicht in max_width passt.
std::string fit_text(const Font &font, const std::string &value, int max_width);

std::string short_id(const Mac &mac);     // "8F21"

// Typ ist die Bauart ("Pro", "Standard" ...), solange sie unbekannt ist "Mopeka".
SensorLabel mopeka_label(const Mac &mac, mopeka::Family family, uint8_t model);
SensorLabel thermo_label(ThermoType type, const Mac &mac);
SensorLabel shunt_label(const Mac &mac);
SensorLabel battery_label(const Mac &mac);
SensorLabel water_label(const std::string &name, const Mac &mac);

// Mit Bauart "Mopeka Pro 8F21", solange sie unbekannt ist "Mopeka 8F21".
std::string sensor_name(const Mac &mac, mopeka::Family family = mopeka::Family::Pro, uint8_t model = 0);
// In der Liste ohne "Mopeka": "Pro 8F21".
std::string sensor_label(const Mac &mac, mopeka::Family family, uint8_t model);
std::string ruuvi_name(const Mac &mac);   // "Ruuvi 4C1E"
// "Ruuvi 4C1E" bzw. "SensorBlue 2233".
std::string thermo_name(ThermoType type, const Mac &mac);
std::string shunt_name(const Mac &mac);   // "SmartShunt 7D30"
std::string battery_name(const Mac &mac);    // "SX100 4E91"
// SuperSense in Liste und Seiten: der gesendete Name, sonst "SuperSense 1A2B".
std::string water_sensor_name(const std::string &name, const Mac &mac);
