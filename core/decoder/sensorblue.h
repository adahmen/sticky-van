// Thermometer von ORIA und baugleiche (Brifit, ThermoPlus, SensorBlue; App
// "Sensor Blue"), niedrigstes Byte zuerst. Nach den Angaben aus
// github.com/iskalchev/ThermoBeacon und github.com/Bluetooth-Devices/thermobeacon-ble.
#pragma once

#include <array>

#include "advert.h"

namespace sensorblue {

// Messpaket: Bytes nach der Herstellerkennung. Das Paket mit den kleinsten und
// größten Werten hat 20 und wird nicht gelesen.
constexpr size_t kPayloadLength = 18;

// Herstellerkennung je Bauart. Sie gehören eigentlich anderen Firmen.
bool known_company(int company);

struct Reading {
    bool has_temperature = false, has_humidity = false;  // false: unplausibel
    float temperature_c = 0;
    float humidity = 0;  // %
    float battery_volt = 0;
    bool button = false;
};

// UnknownId: sieht aus wie ein Messpaket, aber mit unbekannter Kennung.
enum class Result { Ok, NotSensorBlue, UnknownId };

// mac: Absender in Anzeige-Reihenfolge. Ein Paket gilt nur, wenn die Adresse in
// den Daten dazu passt.
Result decode(const Advert &advert, const std::array<uint8_t, 6> &mac, Reading &out);

}  // namespace sensorblue
