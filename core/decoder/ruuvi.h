// RuuviTag, Datenformat 5 (RAWv2), höchstes Byte zuerst.
// Referenz: github.com/ruuvi/ruuvi-sensor-protocols, dataformat_05.md
#pragma once

#include "advert.h"

namespace ruuvi {

constexpr uint16_t kCompanyId = 0x0499;
constexpr uint8_t kFormat = 5;
constexpr size_t kPayloadLength = 24;

struct Reading {
    bool has_temperature = false, has_humidity = false, has_battery = false;
    float temperature_c = 0;
    float humidity = 0;  // %
    float battery_volt = 0;
    int tx_power_dbm = 0;
};

enum class Result { Ok, NotRuuvi, OtherFormat, TooShort };

Result decode(const Advert &advert, Reading &out);

}  // namespace ruuvi
