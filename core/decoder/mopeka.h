// Mopeka-Werbepakete.
// Pro-Familie: Referenz github.com/Bluetooth-Devices/mopeka-iot-ble
// Standard-Familie: Paketaufbau und Formeln nach ESPHome mopeka_std_check
// (nur Fakten, kein Code übernommen; siehe NOTICE.md). Der Sensor sendet rohe
// Echos, die Füllhöhe rechnen wir selbst.
#pragma once

#include <cstddef>
#include <cstdint>

#include "advert.h"

namespace mopeka {

constexpr uint16_t kCompanyId = 0x0059;
constexpr size_t kPayloadLength = 10;
constexpr uint16_t kStandardCompanyId = 0x000D;
constexpr size_t kStandardLength = 23;  // nach der Herstellerkennung

// Typ 0x03 gibt es in beiden Familien, deshalb getrennt vom Modell.
enum class Family : uint8_t { Pro, Standard };

struct Reading {
    uint8_t model;
    float battery_volt;
    int battery_percent;
    bool button;
    int temperature_c;
    uint8_t quality;  // 0 = keine gültige Messung
    float level_mm;   // nur gültig, wenn quality > 0
    Family family;    // Standard: model ist der Typ, quality nur 0 oder 1
    uint8_t strength;  // Stärke des Echos, nur Standard
};

enum class Result { Ok, NotMopeka, UnknownModel };

bool known_model(uint8_t model);
// "Pro Plus", "Standard" ...; leer: unbekannt.
const char *model_name(Family family, uint8_t model);
// Füllhöhe eines Standard-Sensors aus Temperatur (Grad) und Echozeit.
float standard_level_mm(float celsius, int time);
// Die Herstellerdaten haben die Form eines Standard-Pakets (0x000D kennen auch
// andere Geräte).
bool standard_data(const Advert &advert);
// UnknownModel wird nur gemeldet, wenn die Service-UUID vorhanden ist.
// known: ein Standard-Sensor, dessen Dienst 0xADA0 schon bekannt ist oder der
// zugeordnet ist; dann genügen die Herstellerdaten.
Result decode(const Advert &advert, Reading &out, bool known = false);

}  // namespace mopeka
