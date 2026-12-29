// Wann ein Verlaufssatz geschrieben wird und was darin steht.
#pragma once

#include <string>

#include "../model/model.h"
#include "../settings/zone.h"
#include "history.h"

// Ausgabe des Befehls "verlauf": Anzahl, Zeitraum und die letzten Sätze.
std::string format_history(const History &history, int last, const Zone &zone = {});

// Schlafdauer bis zum nächsten fälligen Satz, 60 s bis ein Intervall. Ohne
// letzten Satz, bei ungültiger Uhr (local_s 0) oder wenn der Satz schon fällig
// ist, aber nicht geschrieben werden konnte: ein volles Intervall.
uint32_t sleep_until_record(const HistoryRecord *last, uint32_t local_s, uint32_t interval_s);

class Recorder {
public:
    // wake_s: Beginn des Wachzyklus; record_s: letzter Satz (beide monoton).
    void start(uint32_t wake_s, uint32_t record_s);
    // Schreibt, wenn fällig und alle zugeordneten Sensoren neu gemessen haben,
    // spätestens nach 40 s oder mit flush (vor dem Schlafen). test: "schlaf
    // test", dann nie. local_s 0: Uhr ungültig. hold: eine Verbindung läuft noch
    // (flush geht vor). true: geschrieben.
    bool poll(History &history, const Model &model, uint32_t now_s, uint32_t local_s, bool test,
              bool flush, bool hold = false);
    // Vor dem Schlafen: schreibt einen inzwischen fälligen Satz und liefert die
    // Schlafdauer. Nicht für "schlaf test".
    uint32_t before_sleep(History &history, const Model &model, uint32_t now_s, uint32_t local_s);
    uint32_t record_s() const { return record_s_; }

private:
    uint32_t wake_s_ = 0, record_s_ = 0, due_since_ = 0, retry_s_ = 0;
    bool waiting_ = false;
};
