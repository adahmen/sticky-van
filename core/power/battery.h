// Anzeigewert des Akkus.
#pragma once

#include <algorithm>

// Übernommen aus Seeed-Projects/OSHW-reTerminal-Sticky (MIT, components/LICENSE-Seeed),
// sticky_battery_display.h, nur für die Anzeige. soc in Prozent, design und
// remaining als Rohwerte des BQ27220 (beim eingebauten Profil Zehntel-mAh),
// -1 für nicht gelesen. Ergebnis -1: nicht anzeigbar.
inline int battery_shown_percent(int soc, int design_raw, int remaining_raw)
{
    if (soc < 0 || soc > 100) return -1;
    if (soc >= 20 || design_raw != 7500 || remaining_raw < 0 || remaining_raw == 0xffff) return soc;
    // Unter 20 %: 50..150 mAh entsprechen 0..20 %.
    return std::clamp((remaining_raw - 500) * 20 / 1000, 0, 20);
}
