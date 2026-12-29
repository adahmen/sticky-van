#include "chart.h"

#include <algorithm>

namespace {

struct Range {
    uint32_t low, high;
};

void add(ChartColumn &c, float value, uint32_t time)
{
    if (!c.has) {
        c.has = true;
        c.low = c.high = c.first = c.last = value;
        c.first_s = c.last_s = time;
        return;
    }
    c.low = std::min(c.low, value);
    c.high = std::max(c.high, value);
    if (time < c.first_s) c.first_s = time, c.first = value;
    if (time > c.last_s) c.last_s = time, c.last = value;
}

}  // namespace

ChartData chart_build(const History &history, const ChartRequest &q)
{
    ChartData out;
    const uint32_t start = q.now_s >= q.span_s ? q.now_s - q.span_s : 0;
    for (ChartSeries &s : out.series) s.columns.resize(kChartColumns);

    // Neuere Abschnitte mit durchgehend steigender Zeit; sie verdecken ältere Sätze.
    std::vector<Range> covered;
    Range segment{0, 0};
    bool open = false;
    int older = 0;

    // Je Reihe: der zuletzt (also zeitlich danach) eingetragene Wert.
    struct Previous {
        bool valid = false;
        uint32_t time = 0;
    } previous[2];
    uint32_t start_time[2] = {};

    history.walk_back([&](const HistoryRecord &r) {
        const uint32_t interval = std::max<uint32_t>(r.interval_min, 1) * 60;
        const uint32_t reach = interval * 5 / 2;
        if (open && r.time_s <= segment.low && segment.low - r.time_s <= reach) {
            segment.low = r.time_s;
        } else {
            if (open) covered.push_back(segment);
            segment = {r.time_s, r.time_s};
            open = true;
        }
        // Weit vor dem Zeitraum: nach einer Weile ist nichts mehr zu erwarten.
        if (r.time_s < start) return ++older < 512;
        older = 0;

        bool visible = r.time_s <= q.now_s;
        for (const Range &range : covered) {
            if (r.time_s + interval / 2 >= range.low && r.time_s <= range.high) visible = false;
        }
        if (!visible) return true;

        const int column = static_cast<int>(static_cast<uint64_t>(r.time_s - start) *
                                            (kChartColumns - 1) / std::max<uint32_t>(q.span_s, 1));
        for (int i = 0; i < q.series; ++i) {
            const int f = q.field[i];
            Previous &p = previous[i];
            if (!r.has(f) || r.generation[f] != q.generation[i]) {
                p.valid = false;  // fehlender Wert: Lücke
                continue;
            }
            ChartSeries &s = out.series[i];
            const float v = r.value[f];
            ChartColumn &c = s.columns[column];
            add(c, v, r.time_s);
            if (p.valid && p.time >= r.time_s && p.time - r.time_s <= reach) c.link = true;
            p = {true, r.time_s};
            if (s.count == 0) s.low = s.high = v;
            s.low = std::min(s.low, v);
            s.high = std::max(s.high, v);
            ++s.count;
            // Vergleichswert: der früheste Wert nahe am Anfang des Zeitraums.
            const uint32_t near = std::max(2 * interval, q.span_s / 30);
            if (r.time_s - start <= near && (!s.has_start || r.time_s < start_time[i])) {
                s.has_start = true;
                s.start_value = v;
                start_time[i] = r.time_s;
            }
        }
        return true;
    });
    return out;
}
