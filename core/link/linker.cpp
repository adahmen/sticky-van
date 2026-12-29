#include "linker.h"

#include <algorithm>

namespace conn {
namespace {

uint16_t tag_of(const Mac &mac) { return static_cast<uint16_t>(mac[4] << 8 | mac[5]); }
Device device_of(int target) { return target == kWater ? Device::SuperSense : Device::Sx100; }

}  // namespace

uint8_t Linker::scheduled(const Model &model)
{
    uint8_t mask = model.settings.water_used ? 1u << kWater : 0;
    for (int slot = 0; slot < kBatteries && !model.settings.shunt_used; ++slot) {
        if (model.settings.battery_used[slot]) mask |= static_cast<uint8_t>(1u << battery_target(slot));
    }
    return mask;
}

bool Linker::assigned(const Model &model, int target, Mac &mac, uint8_t &addr_type)
{
    const Settings &s = model.settings;
    if (target == kWater) {
        mac = s.water_mac;
        addr_type = s.water_type;
        return s.water_used;
    }
    const int slot = target - 1;
    mac = s.battery_mac[slot];
    addr_type = s.battery_type[slot];
    return s.battery_used[slot];
}

// "Im selben Scan gehört": seit dem Aufwachen; am Kabel zusätzlich frisch.
bool Linker::heard(const Model &model, const Mac &mac, uint32_t now_s, bool timer) const
{
    const Sensor *s = model.find(mac);
    return s != nullptr && s->seen_s >= wake_s_ && (timer || now_s - s->seen_s < kHeardFreshS);
}

bool Linker::due(const Model &model, int target, uint32_t now_s, bool timer) const
{
    Mac mac;
    uint8_t type = 0;
    if (!(scheduled(model) & (1u << target)) || !assigned(model, target, mac, type)) return false;
    const TargetMemory &m = memory.target[target];
    if (!m.attempted || m.tag != tag_of(mac)) return true;
    const uint32_t age = now_s - m.attempt_s;
    if (age >= (m.failures >= kBackoffAfter ? kBackoffS : kPeriodS)) return true;
    // War es nur nicht zu hören und ist wieder da: sofort.
    return m.last_fail == Fail::NotHeard && age >= kMinGapS && heard(model, mac, now_s, timer);
}

void Linker::note(int target, bool ok, Fail fail, bool counts, uint32_t now_s, const Mac &mac)
{
    TargetMemory &m = memory.target[target];
    if (m.tag != tag_of(mac)) m = TargetMemory{};
    m.tag = tag_of(mac);
    m.attempted = 1;
    m.attempt_s = now_s;
    m.deferred = 0;
    m.last_fail = ok ? Fail::None : fail;
    if (ok) m.failures = 0;
    else if (counts && m.failures < 255) ++m.failures;
}

void Linker::begin_cycle(uint32_t wake_s, uint32_t now_ms)
{
    abort();
    user_wanted_ = false;
    requested_ = 0;
    wake_s_ = wake_s;
    last_ms_ = now_ms;
    settled_ = 0;
    std::fill(std::begin(listened_ms_), std::end(listened_ms_), 0u);
    stats_ = Stats{};
}

void Linker::request_user(int target, const Mac &mac, uint8_t addr_type)
{
    abort();
    user_ = Finished{true, target, mac, addr_type, {}};
    user_wanted_ = true;
}

void Linker::cancel_user()
{
    user_wanted_ = false;
    if (query_.active() && current_.user) query_.abort();
}

void Linker::abort() { query_.abort(); }

void Linker::discard()
{
    abort();
    user_wanted_ = false;
    requested_ = 0;
}

void Linker::start(Transport &transport, const Finished &job, const Tick &tick)
{
    current_ = job;
    const Device device = device_of(job.target);
    query_.start(transport, device, job.mac, job.addr_type, tick.now_ms, limits(device, tick.timer && !job.user));
}

bool Linker::service(const Model &model, Transport &transport, const Tick &tick, Finished &out)
{
    const uint32_t elapsed_ms = tick.now_ms - last_ms_;
    last_ms_ = tick.now_ms;

    if (query_.active()) {
        if (!query_.poll(tick.now_ms, current_.result)) return false;
        out = current_;
        const Outcome outcome = out.result.outcome;
        const bool ok = outcome == Outcome::Ok;
        const bool seen = heard(model, out.mac, tick.now_s, true);
        const Fail fail = outcome == Outcome::ConnectFailed && !seen ? Fail::NotHeard : Fail::Heard;
        if (!out.user) {
            note(out.target, ok, fail, current_scheduled_, tick.now_s, out.mac);
            settled_ |= static_cast<uint8_t>(1u << out.target);
        } else if (ok) {
            note(out.target, true, Fail::None, false, tick.now_s, out.mac);
        }
        const int total = stats_.ds[out.target] + static_cast<int>(out.result.duration_ms / 100);
        stats_.ds[out.target] = static_cast<uint16_t>(std::min(total, 0xffff));
        stats_.outcome[out.target] = static_cast<uint8_t>(outcome);
        return true;
    }
    // Timer-Zyklus ohne Bluetooth: Fällige aufschieben (kein Fehlschlag), statt
    // bis zur Notgrenze zu warten.
    if (tick.timer && !transport.ready() && tick.now_s - wake_s_ >= kNotHeardS) {
        for (int target = 0; target < kTargets; ++target) {
            if (!due(model, target, tick.now_s, true)) continue;
            memory.target[target].deferred = 1;
            settled_ |= static_cast<uint8_t>(1u << target);
        }
        requested_ = 0;
        return false;
    }
    if (tick.blocked || !transport.idle()) return false;

    if (user_wanted_) {
        user_wanted_ = false;
        current_scheduled_ = false;
        start(transport, user_, tick);
        return false;
    }

    // AI und Seitenwechsel: ohne die Stundenregel, aber nicht öfter als alle 60 s.
    for (int target = 0; target < kTargets && requested_ != 0 && tick.adverts_done; ++target) {
        if (!(requested_ & (1u << target))) continue;
        requested_ &= static_cast<uint8_t>(~(1u << target));
        Mac mac;
        uint8_t type = 0;
        if (!assigned(model, target, mac, type)) continue;
        const TargetMemory &m = memory.target[target];
        if (m.attempted && m.tag == tag_of(mac) && tick.now_s - m.attempt_s < kMinGapS) continue;
        current_scheduled_ = false;
        start(transport, {false, target, mac, type, {}}, tick);
        return false;
    }

    const uint32_t cycle_s = tick.now_s - wake_s_;
    int next = -1;
    for (int target = 0; target < kTargets; ++target) {
        const uint8_t bit = static_cast<uint8_t>(1u << target);
        if (!due(model, target, tick.now_s, tick.timer) || (tick.timer && (settled_ & bit))) {
            listened_ms_[target] = 0;
            continue;
        }
        Mac mac;
        uint8_t type = 0;
        assigned(model, target, mac, type);
        const bool audible = heard(model, mac, tick.now_s, tick.timer);
        if (!audible) {
            listened_ms_[target] += elapsed_ms;
            const bool gone = tick.timer
                ? cycle_s >= kNotHeardS && listened_ms_[target] >= kTimerListenMinS * 1000
                : listened_ms_[target] >= kNotHeardS * 1000;
            if (gone) {
                note(target, false, Fail::NotHeard, true, tick.now_s, mac);
                stats_.outcome[target] = static_cast<uint8_t>(Outcome::NotHeard);
                listened_ms_[target] = 0;
                settled_ |= bit;
            } else if (tick.timer && cycle_s >= kNotHeardS) {
                settled_ |= bit;  // zu wenig zugehört, kein Fehlschlag
            }
            continue;
        }
        if (!tick.adverts_done) continue;
        if (tick.timer && cycle_s + kQueryNeedS > kTimerEndS) {
            memory.target[target].deferred = 1;
            settled_ |= bit;
            continue;
        }
        if (next < 0 || (memory.target[target].deferred && !memory.target[next].deferred)) next = target;
    }
    if (next >= 0) {
        Mac mac;
        uint8_t type = 0;
        assigned(model, next, mac, type);
        current_scheduled_ = true;
        start(transport, {false, next, mac, type, {}}, tick);
    }
    return false;
}

bool Linker::pending(const Model &model, uint32_t now_s, bool timer) const
{
    if (query_.active() || user_wanted_ || requested_ != 0) return true;
    if (!timer) return false;
    for (int target = 0; target < kTargets; ++target) {
        if (!(settled_ & (1u << target)) && due(model, target, now_s, true)) return true;
    }
    return false;
}

Stats Linker::take_stats()
{
    const Stats out = stats_;
    stats_ = Stats{};
    return out;
}

}  // namespace conn
