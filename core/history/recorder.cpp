#include "recorder.h"

#include <algorithm>
#include <cstdio>
#include <vector>

#include "../config.h"

namespace {

std::string time_text(const Zone &zone, uint32_t base_s)
{
    const DateTime t = local_datetime(zone_local(zone, base_s));
    char out[24];
    std::snprintf(out, sizeof(out), "%04d-%02d-%02d %02d:%02d", t.year, t.month, t.day, t.hour, t.minute);
    return out;
}

}  // namespace

std::string format_history(const History &history, int last, const Zone &zone)
{
    int count = 0;
    uint32_t first_s = 0, last_s = 0;
    std::vector<HistoryRecord> newest;
    history.walk_back([&](const HistoryRecord &r) {
        if (count++ == 0) last_s = r.time_s;
        first_s = r.time_s;
        if (static_cast<int>(newest.size()) < last) newest.push_back(r);
        return true;
    });
    if (count == 0) return "Verlauf: keine Sätze\n";
    std::string out = "Verlauf: " + std::to_string(count) + " Sätze, " + time_text(zone, first_s) + " bis " +
                      time_text(zone, last_s) + "\n";
    out += "Zeit              Innen Außen Wasser  Gas1  Gas2 Aufbau Starter\n";
    constexpr int kDecimals[kFieldCount] = {1, 1, 0, 0, 0, 0, 2};
    for (auto it = newest.rbegin(); it != newest.rend(); ++it) {
        out += time_text(zone, it->time_s);
        for (int f = 0; f < kFieldCount; ++f) {
            char cell[16] = "    --";
            if (it->has(f)) std::snprintf(cell, sizeof(cell), "%6.*f", kDecimals[f], static_cast<double>(it->value[f]));
            out += std::string(" ") + cell;
        }
        out += '\n';
    }
    return out;
}

uint32_t sleep_until_record(const HistoryRecord *last, uint32_t local_s, uint32_t interval_s)
{
    if (last == nullptr || local_s == 0 || history_due(last, local_s, interval_s)) return interval_s;
    uint32_t rest = last->time_s + interval_s - local_s;
    // Die Schlafuhr läuft bis zu 1 % zu schnell; sonst käme das Gerät zu früh.
    rest += rest / 100;
    return std::clamp<uint32_t>(rest, 60, interval_s);
}

uint32_t Recorder::before_sleep(History &history, const Model &model, uint32_t now_s, uint32_t local_s)
{
    poll(history, model, now_s, local_s, false, true);
    HistoryRecord last;
    return sleep_until_record(history.last(last) ? &last : nullptr, local_s, model.settings.interval_s());
}

void Recorder::start(uint32_t wake_s, uint32_t record_s)
{
    wake_s_ = wake_s;
    record_s_ = record_s;
    waiting_ = false;
    retry_s_ = 0;
}

bool Recorder::poll(History &history, const Model &model, uint32_t now_s, uint32_t local_s, bool test,
                    bool flush, bool hold)
{
    if (test || local_s == 0 || !history.ready() || now_s < retry_s_) return false;
    const uint32_t interval = model.settings.interval_s();
    HistoryRecord last;
    if (!history_due(history.last(last) ? &last : nullptr, local_s, interval)) {
        waiting_ = false;
        return false;
    }
    if (!waiting_) {
        waiting_ = true;
        due_since_ = now_s;
    }
    if (hold && !flush) return false;
    // Neu ist, was in diesem Wachzyklus, nach dem letzten Satz und innerhalb
    // eines Intervalls gemessen wurde. Alte Werte sind keine neue Messung.
    const uint32_t since = std::max({wake_s_, record_s_ ? record_s_ + 1 : 0,
                                     now_s > interval ? now_s - interval : 0});
    if (!flush && !model.measured_since(since) && now_s - due_since_ < config::kTimerScanS) return false;

    HistoryRecord r;
    r.time_s = local_s;
    r.interval_min = model.settings.interval_min;
    for (int f = 0; f < kFieldCount; ++f) {
        r.generation[f] = model.settings.generation[f];
        const Value v = model.field(static_cast<FieldId>(f), now_s);
        // Abgefragt wird seltener als aufgezeichnet: hier zählt, ob der Wert noch gilt.
        const bool queried = f == kWasser || (f == kAufbau && model.house_from_batteries());
        if (v.has && (queried || v.time_s >= since)) r.set(f, v.value);
    }
    if (!history.append(r)) {
        retry_s_ = now_s + 60;
        return false;
    }
    record_s_ = now_s;
    waiting_ = false;
    return true;
}
