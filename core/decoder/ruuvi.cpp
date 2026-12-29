#include "ruuvi.h"

namespace ruuvi {

Result decode(const Advert &advert, Reading &out)
{
    if (advert.company != kCompanyId || advert.length < 1) return Result::NotRuuvi;
    const uint8_t *d = advert.payload;
    if (d[0] != kFormat) return Result::OtherFormat;
    if (advert.length < kPayloadLength) return Result::TooShort;
    const auto word = [d](int at) { return static_cast<uint16_t>(d[at] << 8 | d[at + 1]); };
    out = Reading{};
    const uint16_t temperature = word(1), humidity = word(3), power = word(13);
    if (temperature != 0x8000) {
        out.has_temperature = true;
        out.temperature_c = static_cast<int16_t>(temperature) * 0.005f;
    }
    if (humidity != 0xFFFF) {
        out.has_humidity = true;
        out.humidity = humidity * 0.0025f;
    }
    // Obere 11 Bit: Spannung über 1600 mV, untere 5 Bit: Sendeleistung.
    if ((power >> 5) != 0x7FF) {
        out.has_battery = true;
        out.battery_volt = ((power >> 5) + 1600) / 1000.0f;
    }
    out.tx_power_dbm = (power & 0x1F) * 2 - 40;
    return Result::Ok;
}

}  // namespace ruuvi
