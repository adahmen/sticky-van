#include "state.h"

#include <cstddef>
#include <cstdio>
#include <cstring>

#include "../history/history.h"

namespace {

constexpr uint32_t kMagic = 0x53564E31;  // "SVN1"
constexpr uint16_t kVersion = 6;

uint32_t crc32(const uint8_t *data, size_t length)
{
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320 & (0 - (crc & 1)));
    }
    return ~crc;
}

uint32_t checksum(const PersistState &state)
{
    return crc32(reinterpret_cast<const uint8_t *>(&state), offsetof(PersistState, crc));
}

const char *reason_name(uint8_t reason)
{
    switch (static_cast<Wake>(reason & ~kTestBit)) {
    case Wake::Timer: return "Timer";
    case Wake::Button: return "AI";
    default: return "Start";
    }
}

}  // namespace

void CycleLog::add(const CycleRecord &record)
{
    records[head] = record;
    head = static_cast<uint16_t>((head + 1) % kCycles);
    if (count < kCycles) ++count;
    ++total;
}

const CycleRecord &CycleLog::at(int index) const
{
    return records[(head + kCycles - count + index) % kCycles];
}

void TestRun::begin(uint32_t seconds, uint16_t cycles, bool button)
{
    active = 1;
    as_button = button;
    remaining = cycles;
    sleep_s = seconds;
}

Wake TestRun::on_wake(Wake real)
{
    if (!active) return real;
    if (real != Wake::Timer || remaining == 0) {
        abort();
        return real;
    }
    --remaining;
    return as_button ? Wake::Button : Wake::Timer;
}

void state_reset(PersistState &state)
{
    std::memset(&state, 0, sizeof(state));
    state.magic = kMagic;
    state.version = kVersion;
    state.size = sizeof(state);
}

void state_seal(PersistState &state, uint32_t now_s)
{
    state.saved_s = now_s;
    state.crc = checksum(state);
}

bool state_valid(const PersistState &state, uint32_t now_s)
{
    return state.magic == kMagic && state.version == kVersion && state.size == sizeof(state) &&
           state.crc == checksum(state) && state.saved_s <= now_s && state.log.count <= kCycles &&
           state.log.head < kCycles;
}

bool state_note_power(PersistState &state, bool external)
{
    if (!external) {
        state.battery_phase = 1;
        return false;
    }
    if (!state.battery_phase) return false;
    state.battery_phase = 0;
    return state.log.count > 0;
}

namespace {
uint16_t tag_of(const Mac &mac) { return static_cast<uint16_t>(mac[4] << 8 | mac[5]); }
}

void state_count_misses(PersistState &state, const Model &model, uint32_t since_s, bool timer_cycle)
{
    for (int source = 0; source < kSources; ++source) {
        uint8_t &misses = state.misses[source];
        if (!model.source_assigned(source)) {
            misses = 0;
            continue;
        }
        const uint16_t tag = tag_of(model.source_mac(source));
        if (state.miss_tag[source] != tag) {
            state.miss_tag[source] = tag;
            misses = 0;
        }
        uint32_t at = 0;
        if (model.source_time(source, at) && at >= since_s) misses = 0;
        else if (timer_cycle && misses < 255) ++misses;
    }
}

uint8_t state_missing(const PersistState &state, const Model &model)
{
    uint8_t mask = 0;
    for (int source = 0; source < kSources; ++source) {
        if (model.source_assigned(source) && state.misses[source] >= kMissLimit &&
            state.miss_tag[source] == tag_of(model.source_mac(source))) {
            mask |= static_cast<uint8_t>(1u << source);
        }
    }
    return mask;
}

std::string format_log(const CycleLog &log, const Zone &zone)
{
    char line[192];
    std::string out = "Nr    Datum  Uhrzeit   Grund    wach s  Sens.  Akku %     mAh  Fehler  Verbindungen\n";
    unsigned awake = 0, errors = 0;
    unsigned kind_count[3] = {}, kind_awake[3] = {};
    const CycleRecord *first = nullptr, *last = nullptr;
    for (int i = 0; i < log.count; ++i) {
        const CycleRecord &r = log.at(i);
        char when[24] = "--.--. --:--:--";
        if (r.month) {
            const DateTime t = local_datetime(zone_local(
                zone, local_seconds({2000 + r.year, r.month, r.day, r.hour, r.minute, r.second})));
            std::snprintf(when, sizeof(when), "%02d.%02d. %02d:%02d:%02d", t.day, t.month, t.hour,
                          t.minute, t.second);
        }
        char percent[8] = "--", mah[12] = "--";
        if (r.percent >= 0) std::snprintf(percent, sizeof(percent), "%d", r.percent);
        if (r.mah_x10 != 0xffff) std::snprintf(mah, sizeof(mah), "%u.%u", r.mah_x10 / 10, r.mah_x10 % 10);
        std::snprintf(line, sizeof(line), "%2d  %s  %-5s%s  %7.1f  %2u/%u  %6s  %6s  %6u", i + 1, when,
                      reason_name(r.reason), r.reason & kTestBit ? "*" : " ", r.awake_ds / 10.0,
                      r.found, r.expected, percent, mah, r.errors);
        out += line;
        const char *names[] = {"W", "SV1", "SV2"};
        for (int t = 0; t < conn::kTargets; ++t) {
            if (r.link_outcome[t] == 0) continue;
            std::snprintf(line, sizeof(line), "  %s %.1f s %s", names[t], r.link_ds[t] / 10.0,
                          conn::outcome_name(static_cast<conn::Outcome>(r.link_outcome[t])));
            out += line;
        }
        out += '\n';
        awake += r.awake_ds;
        errors += r.errors;
        const unsigned kind = (r.reason & ~kTestBit) % 3;
        ++kind_count[kind];
        kind_awake[kind] += r.awake_ds;
        if (r.mah_x10 != 0xffff) {
            if (!first) first = &r;
            last = &r;
        }
    }
    std::snprintf(line, sizeof(line), "Summe: %u Zyklen (%u seit Kaltstart), %.1f s wach, %u Fehler\n",
                  log.count, static_cast<unsigned>(log.total), awake / 10.0, errors);
    out += line;
    for (unsigned kind = 0; kind < 3; ++kind) {
        if (!kind_count[kind]) continue;
        std::snprintf(line, sizeof(line), "Mittel %s: %.1f s wach (%u Zyklen)\n",
                      reason_name(static_cast<uint8_t>(kind)),
                      kind_awake[kind] / 10.0 / kind_count[kind], kind_count[kind]);
        out += line;
    }
    if (first && first != last) {
        std::snprintf(line, sizeof(line), "Akku: %.1f -> %.1f mAh\n", first->mah_x10 / 10.0,
                      last->mah_x10 / 10.0);
        out += line;
    }
    out += "* nachgespielter Akkubetrieb (schlaf test)\n";
    return out;
}
