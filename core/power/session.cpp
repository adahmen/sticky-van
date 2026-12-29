#include "session.h"

#include <algorithm>

#include "../config.h"

void Session::start(Wake wake, uint32_t now_s)
{
    phase_ = wake == Wake::Timer ? Phase::Timer : wake == Wake::Button ? Phase::AiFirst : Phase::Awake;
    start_s_ = rest_since_s_ = now_s;
    was_external_ = false;
    attempts_ = 0;
    abandon_ = false;
}

Step Session::step(const SessionInput &in)
{
    if (was_external_ && !in.external) rest_since_s_ = in.now_s;
    was_external_ = in.external;
    if (background() && !in.external && in.now_s - start_s_ >= config::kTimerMaxS) return Step::Sleep;

    switch (phase_) {
    case Phase::Timer:
        if (in.now_s - start_s_ < in.min_scan_s) return Step::None;
        if (!in.complete && in.now_s - start_s_ < config::kTimerScanS) return Step::None;
        if (in.pending) return Step::None;  // der Planer hält die 90 s selbst ein
        if (in.external) {
            phase_ = Phase::Awake;
            rest_since_s_ = in.now_s;
            return Step::DrawAwake;
        }
        if (in.frost) return Step::Sleep;  // altes Bild stehen lassen
        phase_ = Phase::TimerDraw;
        return Step::DrawAsleep;
    case Phase::TimerDraw:
    case Phase::FinalDraw:
        return Step::DrawAsleep;
    case Phase::AiFirst:
        phase_ = Phase::AiWait;
        return Step::DrawAwake;
    case Phase::AiWait:
        if (!in.complete && in.now_s - start_s_ < config::kAiScanS) return Step::None;
        phase_ = Phase::Awake;
        return Step::DrawIfChanged;
    case Phase::Awake:
        break;
    }
    const uint32_t since = std::max(in.last_input_s, rest_since_s_);
    if (in.external || in.scanning || in.now_s - since < config::kOhneEingabeS) return Step::None;
    if (in.pending) {
        if (in.now_s - since < config::kAbfrageMaxS) return Step::None;
        abandon_ = true;
    }
    phase_ = Phase::FinalDraw;
    attempts_ = 0;
    return Step::DrawAsleep;
}

Step Session::ai_during_background(uint32_t now_s)
{
    if (!background()) return Step::None;
    phase_ = Phase::AiWait;
    start_s_ = rest_since_s_ = now_s;
    return Step::DrawAwake;
}

Step Session::asleep_drawn(uint32_t now_s, bool ok, bool input_pending, bool external)
{
    if (input_pending || external) {  // doch wach bleiben, Mond muss wieder weg
        phase_ = Phase::Awake;
        rest_since_s_ = now_s;
        return Step::DrawAwake;
    }
    if (!ok && ++attempts_ < config::kZeichenVersuche) return Step::DrawAsleep;
    return Step::Sleep;
}
