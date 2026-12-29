// Bereitet den Verlauf für eine Kurve auf: je Bildspalte Kleinst- und Größtwert.
#pragma once

#include <cstdint>
#include <vector>

#include "history.h"

constexpr int kChartColumns = 365;

struct ChartColumn {
    bool has = false;
    bool link = false;  // Linie zur nächsten belegten Spalte
    float low = 0, high = 0, first = 0, last = 0;
    uint32_t first_s = 0, last_s = 0;
};

struct ChartSeries {
    std::vector<ChartColumn> columns;
    int count = 0;               // Messwerte im Zeitraum
    bool has_start = false;      // Wert vom Anfang des Zeitraums
    float start_value = 0;
    float low = 0, high = 0;
};

struct ChartRequest {
    uint32_t now_s = 0;   // Ortszeit, Ende der Kurve
    uint32_t span_s = 0;  // Länge des Zeitraums
    int series = 1;
    int field[2] = {};
    uint8_t generation[2] = {};  // ältere Werte eines Felds gelten nicht
};

struct ChartData {
    ChartSeries series[2];
};

// Überlappen sich Zeiten (zurückgestellte Uhr), gilt der neuere Satz; Sätze in
// der Zukunft entfallen.
ChartData chart_build(const History &history, const ChartRequest &request);
