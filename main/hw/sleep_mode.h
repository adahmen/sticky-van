// Tiefschlaf nach Seeeds sticky_power.cpp (MIT), ergänzt um Timer und Ladefreigabe.
#pragma once

#include <cstdint>

#include "power/state.h"

Wake sleep_wake_cause();
// Liegt im RTC-Speicher; vor dem Lesen mit state_valid() prüfen.
PersistState &sleep_state();
// Sekunden seit dem Einschalten, läuft im Tiefschlaf weiter.
uint32_t sleep_now_s();
void sleep_wait_ai_release();
// Hält Versorgung, Panel und Ladefreigabe und schläft bis Timer oder Taste AI.
[[noreturn]] void sleep_enter(uint32_t seconds);
