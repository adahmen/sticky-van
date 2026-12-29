#pragma once

#include <cstdint>

// Home: Taste AI kurz. Refresh: nur neu zeichnen (Befehl "zeit").
// Wake: Taste AI während eines Timer-Zyklus. SleepCommand: x = Sekunden,
// y = 0 ("schlaf jetzt") oder 2 * Zyklen + 1 bei "ai" ("schlaf test").
// Sim: x = 1 ("sim an"), 2 ("sim an fest") oder 0 ("sim aus").
// SimFault: x = 0 (SuperSense) oder 1 (Supervolt), y = sim::Fault.
enum class EventType { Tap, Up, Down, Home, Refresh, PowerOff, Wake, SleepCommand, Sim, SimFault, Selftest };

struct Event {
    EventType type;
    int x, y;
    int64_t time_us;
};

// Reiht ein Ereignis für die Hauptschleife ein.
void post_event(EventType type, int x = 0, int y = 0, int64_t time_us = 0);
