#include "zone.h"

#include <cstdio>

#include "../history/history.h"

namespace {

// Letzter Sonntag des Monats (März und Oktober haben 31 Tage), 01:00 UTC.
uint32_t change_utc(int year, int month)
{
    const int day = 31 - weekday({year, month, 31, 0, 0, 0});
    return local_seconds({year, month, day, 1, 0, 0});
}

uint32_t shifted(uint32_t seconds, int minutes)
{
    const int64_t result = static_cast<int64_t>(seconds) + minutes * 60;
    return result < 0 ? 0 : static_cast<uint32_t>(result);
}

}  // namespace

bool zone_valid(int offset_min, ZoneRule rule)
{
    if (rule == ZoneRule::Eu) return offset_min == 0 || offset_min == 60 || offset_min == 120;
    return rule == ZoneRule::Fixed && offset_min >= kZoneMin && offset_min <= kZoneMax;
}

bool zone_summer(const Zone &zone, uint32_t base_s)
{
    if (zone.rule != ZoneRule::Eu) return false;
    const uint32_t utc = shifted(base_s, -kBaseOffsetMin);
    const int year = local_datetime(utc).year;
    return utc >= change_utc(year, 3) && utc < change_utc(year, 10);
}

uint32_t zone_local(const Zone &zone, uint32_t base_s)
{
    return shifted(base_s, zone.offset_min - kBaseOffsetMin + (zone_summer(zone, base_s) ? 60 : 0));
}

uint32_t zone_base(const Zone &zone, uint32_t local_s)
{
    const uint32_t winter = shifted(local_s, kBaseOffsetMin - zone.offset_min);
    const uint32_t summer = shifted(winter, -60);
    return zone_summer(zone, summer) ? summer : winter;
}

std::string zone_name(const Zone &zone)
{
    if (zone.rule == ZoneRule::Eu) {
        return zone.offset_min == 0 ? "Westeuropa" : zone.offset_min == 120 ? "Osteuropa" : "Mitteleuropa";
    }
    const int minutes = zone.offset_min < 0 ? -zone.offset_min : zone.offset_min;
    std::string out = std::string("UTC") + (zone.offset_min < 0 ? "−" : "+") + std::to_string(minutes / 60);
    if (minutes % 60) {
        char rest[8];
        std::snprintf(rest, sizeof(rest), ":%02d", minutes % 60);
        out += rest;
    }
    return out;
}

void clock_info_save(const ClockInfo &info, uint8_t (&out)[kClockInfoBytes])
{
    const uint16_t offset = static_cast<uint16_t>(info.zone.offset_min);
    out[0] = 1;  // Version
    out[1] = static_cast<uint8_t>(offset);
    out[2] = static_cast<uint8_t>(offset >> 8);
    out[3] = static_cast<uint8_t>(info.zone.rule);
    out[4] = static_cast<uint8_t>(info.set_year);
    out[5] = static_cast<uint8_t>(info.set_year >> 8);
    out[6] = info.set_month;
    out[7] = info.set_day;
}

bool clock_info_load(const uint8_t *data, size_t length, ClockInfo &out)
{
    if (length != kClockInfoBytes || data[0] != 1 || data[3] > 1) return false;
    ClockInfo info;
    info.zone.offset_min = static_cast<int16_t>(data[1] | data[2] << 8);
    info.zone.rule = static_cast<ZoneRule>(data[3]);
    if (!zone_valid(info.zone.offset_min, info.zone.rule)) return false;
    info.set_year = static_cast<uint16_t>(data[4] | data[5] << 8);
    info.set_month = data[6];
    info.set_day = data[7];
    out = info;
    return true;
}
