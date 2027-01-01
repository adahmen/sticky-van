#include "sensorblue.h"

namespace sensorblue {

bool known_company(int company)
{
    for (int id : {0x0010, 0x0011, 0x0014, 0x0015, 0x0018, 0x001B, 0x0030}) {
        if (company == id) return true;
    }
    return false;
}

Result decode(const Advert &advert, const std::array<uint8_t, 6> &mac, Reading &out)
{
    if (advert.company == -1 || advert.length != kPayloadLength) return Result::NotSensorBlue;
    const uint8_t *d = advert.payload;
    for (int i = 0; i < 6; ++i) {
        if (d[2 + i] != mac[5 - i]) return Result::NotSensorBlue;
    }
    if (!known_company(advert.company)) {
        return advert.thermo_uuid ? Result::UnknownId : Result::NotSensorBlue;
    }
    if (d[0] != 0) return Result::NotSensorBlue;
    const auto word = [d](int at) { return static_cast<uint16_t>(d[at] | d[at + 1] << 8); };
    out = Reading{};
    out.button = d[1] == 0x80;
    out.battery_volt = word(8) / 1000.0f;
    const float temperature = static_cast<int16_t>(word(10)) / 16.0f;
    if (temperature >= -40 && temperature <= 100) {
        out.has_temperature = true;
        out.temperature_c = temperature;
    }
    const float humidity = word(12) / 16.0f;
    if (humidity <= 100) {
        out.has_humidity = true;
        out.humidity = humidity;
    }
    return Result::Ok;
}

}  // namespace sensorblue
