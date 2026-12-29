// Ablauf im Akkubetrieb: wann gezeichnet und wann geschlafen wird.
#pragma once

#include <cstdint>

#include "state.h"

enum class Step {
    None,
    DrawAwake,      // Übersicht ohne Mond
    DrawIfChanged,  // Übersicht nur, wenn sich Werte oder "Stand" geändert haben
    DrawAsleep,     // Übersicht mit Mond; danach asleep_drawn() aufrufen
    Sleep,
};

struct SessionInput {
    uint32_t now_s;
    bool external;          // Kabel (beim nachgespielten Akkubetrieb false)
    uint32_t last_input_s;  // letzte Bedienung
    bool scanning;          // Suche läuft
    bool complete;          // alle zugeordneten Sensoren haben neu gemessen
    bool frost;             // unter 0 Grad
    uint32_t min_scan_s = 0;  // so lange hört ein Timer-Zyklus mindestens zu
    bool pending = false;     // eine Verbindung läuft oder steht noch an
};

class Session {
public:
    void start(Wake wake, uint32_t now_s);
    Step step(const SessionInput &in);
    // AI während eines Timer-Zyklus: gilt wie ein Aufwecken per AI.
    Step ai_during_background(uint32_t now_s);
    // input_pending: während des Bildaufbaus kam eine Eingabe.
    Step asleep_drawn(uint32_t now_s, bool ok, bool input_pending, bool external);

    bool background() const { return phase_ == Phase::Timer || phase_ == Phase::TimerDraw; }
    // Nach AI: kein automatisches Neuzeichnen, bis das zweite Bild dran war.
    // Das Bild vor dem Schlaf ist dran: keine neue Abfrage mehr beginnen.
    bool sleeping() const { return phase_ == Phase::FinalDraw; }
    // true genau einmal: die offene Abfrage hielt den Schlaf zu lange auf.
    bool take_abandon()
    {
        const bool abandon = abandon_;
        abandon_ = false;
        return abandon;
    }
    bool holding() const { return phase_ == Phase::AiFirst || phase_ == Phase::AiWait; }

private:
    enum class Phase { Timer, TimerDraw, AiFirst, AiWait, Awake, FinalDraw };
    Phase phase_ = Phase::Awake;
    uint32_t start_s_ = 0;
    uint32_t rest_since_s_ = 0;  // Aufwachen bzw. Abziehen des Kabels
    bool was_external_ = false;
    int attempts_ = 0;
    bool abandon_ = false;
};
