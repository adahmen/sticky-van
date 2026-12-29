#include "mopeka.h"

#include <algorithm>
#include <cmath>

namespace mopeka {

bool known_model(uint8_t model)
{
    switch (model) {
    case 0x03: case 0x04: case 0x05: case 0x06: case 0x08:
    case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x12:
        return true;
    default:
        return false;
    }
}

const char *model_name(Family family, uint8_t model)
{
    if (family == Family::Standard) {
        return model == 0x02 || model == 0x44 ? "Standard" : model == 0x03 ? "XL" : model == 0x46 ? "eTrailer" : "";
    }
    switch (model) {
    case 0x03: case 0x0C: return "Pro";
    case 0x04: case 0x12: return "Pro 200";
    case 0x05: return "Pro H2O";
    case 0x06: return "Lippert";
    case 0x08: case 0x09: return "Pro Plus";
    case 0x0A: case 0x0B: return "TD40/200";
    default: return "";
    }
}

float standard_level_mm(float t, int time)
{
    const float c = 1040.71f - 4.87f * t - 137.5f - 0.0107f * t * t - 1.63f * t;
    return c * time / 100.0f;
}

bool standard_data(const Advert &advert)
{
    return advert.company == kStandardCompanyId && advert.length == kStandardLength;
}

namespace {

// Drei Gruppen zu 5 Byte, jede eine 40-Bit-Zahl (niedrigstes Byte zuerst) mit
// vier Paaren ab dem niedrigsten Bit: 5 Bit Zeit, 5 Bit Stärke. Die Zeiten
// addieren sich (je +1) bis zum nächsten Paar mit Stärke: das ist ein Echo.
void strongest_echo(const uint8_t *groups, int &time, int &strength)
{
    time = strength = 0;
    int sum = 0;
    for (int group = 0; group < 3; ++group) {
        uint64_t bits = 0;
        for (int i = 4; i >= 0; --i) bits = bits << 8 | groups[group * 5 + i];
        for (int pair = 0; pair < 4; ++pair, bits >>= 10) {
            sum += static_cast<int>(bits & 31) + 1;
            const int s = static_cast<int>(bits >> 5 & 31);
            if (s == 0) continue;
            if (s > strength) {  // bei Gleichstand das frühere
                strength = s;
                time = sum;
            }
            sum = 0;
        }
    }
}

Result decode_standard(const Advert &advert, Reading &out)
{
    const uint8_t *d = advert.payload;
    out = Reading{};
    out.family = Family::Standard;
    out.model = d[1] & 0xCF;
    if (!*model_name(out.family, out.model)) return Result::UnknownModel;
    out.battery_volt = d[2] / 256.0f * 2.0f + 1.5f;
    const float percent = (out.battery_volt - 2.2f) / 0.65f * 100.0f;
    out.battery_percent = static_cast<int>(std::lround(std::clamp(percent, 0.0f, 100.0f)));
    const int raw = d[3] & 0x3F;
    const float t = raw == 0 ? -40.0f : (raw - 25) * 1.776964f;
    out.temperature_c = static_cast<int>(std::lround(t));
    out.button = (d[3] & 0x80) != 0;
    int time = 0, strength = 0;
    strongest_echo(d + 4, time, strength);
    out.strength = static_cast<uint8_t>(strength);
    if (strength >= 2 && time >= 2) {
        out.quality = 1;
        out.level_mm = standard_level_mm(t, time);
    }
    return Result::Ok;
}

}  // namespace

Result decode(const Advert &advert, Reading &out, bool known)
{
    if (standard_data(advert) && (advert.mopeka_std_uuid || known)) return decode_standard(advert, out);
    if (advert.company != kCompanyId || advert.length != kPayloadLength) return Result::NotMopeka;
    const uint8_t *d = advert.payload;
    if (!known_model(d[0])) {
        return advert.mopeka_uuid ? Result::UnknownModel : Result::NotMopeka;
    }
    out = Reading{};
    out.model = d[0];
    out.battery_volt = d[1] / 32.0f;
    const float percent = (out.battery_volt - 2.2f) / 0.65f * 100.0f;
    out.battery_percent = static_cast<int>(std::lround(std::clamp(percent, 0.0f, 100.0f)));
    out.button = (d[2] & 0x80) != 0;
    const int t = d[2] & 0x7F;  // Rohwert, geht in die Füllhöhen-Formel ein
    out.temperature_c = t - 40;
    const int raw = ((d[4] << 8) | d[3]) & 0x3FFF;
    out.quality = d[4] >> 6;
    out.level_mm = raw * (0.573045f - 0.002822f * t - 0.00000535f * t * t);
    return Result::Ok;
}

}  // namespace mopeka
