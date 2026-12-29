// Zeitzone und Sommerzeit. Echtzeituhr und Verlauf laufen ganzjährig in der
// Grundzeit UTC+1; umgerechnet wird nur für Anzeige und Konsole. Alle Zeiten
// in Sekunden seit dem 1.1.2000.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "clock.h"

constexpr int kBaseOffsetMin = 60;
constexpr int kZoneMin = -720, kZoneMax = 840;
constexpr int kClockYearMin = 2025, kClockYearMax = 2099;  // beim Stellen per Handy

enum class ZoneRule : uint8_t { Eu = 0, Fixed = 1 };

struct Zone {
    int16_t offset_min = 60;  // zu UTC, ohne Sommerzeit
    ZoneRule rule = ZoneRule::Eu;
};

// Was im eigenen NVS-Eintrag "uhr" steht.
struct ClockInfo {
    Zone zone;
    uint16_t set_year = 0;  // Ortsdatum des letzten Stellens, 0: nie
    uint8_t set_month = 0, set_day = 0;
};

// EU-Regel nur bei 0, 60 und 120 Minuten.
bool zone_valid(int offset_min, ZoneRule rule);
bool zone_summer(const Zone &zone, uint32_t base_s);
uint32_t zone_local(const Zone &zone, uint32_t base_s);
// In der doppelten Stunde die Sommerzeit, in der fehlenden die Winterzeit.
uint32_t zone_base(const Zone &zone, uint32_t local_s);
// "Mitteleuropa" bzw. "UTC+5:30".
std::string zone_name(const Zone &zone);

constexpr size_t kClockInfoBytes = 8;
void clock_info_save(const ClockInfo &info, uint8_t (&out)[kClockInfoBytes]);
bool clock_info_load(const uint8_t *data, size_t length, ClockInfo &out);
