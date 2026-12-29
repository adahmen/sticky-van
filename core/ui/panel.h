// Regeln für das Panel: wann Standby erlaubt ist und wann nach Fehlern neu gezeichnet wird.
#pragma once

#include <cstdint>

#include "../app/app.h"

// Kein Standby nach einem Teil-Refresh: Der nächste Teil-Refresh würde aus dem
// Standby aufwecken und im Treiber 0xFF statt 0xFC verwenden
// (ssd1677_refresh, partial_after_standby). 0xFF schaltet Analogteil und Takt
// bereits ab (untere Bits 0x03), der folgende Standby (ebenfalls 0x03) läuft
// dann in den BUSY-Timeout. Seeed beschreibt dasselbe für Graustufen (0xD7).
// Die nächste Graustufen-Seite schaltet selbst ab, spätestens die Übersicht
// nach 60 s ohne Eingabe.
inline bool may_standby(DrawMode last, bool scanning, uint32_t idle_ms)
{
    return last != DrawMode::Partial && !scanning && idle_ms >= 1000;
}

// Nach einem Fehler muss das Panel vor dem nächsten Aufbau zurückgesetzt werden.
class PanelRetry {
public:
    static constexpr int kImmediateAttempts = 3;
    static constexpr uint32_t kLaterS = 30;

    bool needs_reset() const { return failures_ > 0; }
    void succeeded()
    {
        failures_ = 0;
        pending_ = false;
    }
    void failed(uint32_t now_s)
    {
        if (failures_ < kImmediateAttempts) ++failures_;
        pending_ = true;
        due_s_ = failures_ < kImmediateAttempts ? now_s : now_s + kLaterS;
    }
    // true genau einmal, wenn neu gezeichnet werden soll.
    bool take_due(uint32_t now_s)
    {
        if (!pending_ || now_s < due_s_) return false;
        pending_ = false;
        return true;
    }

private:
    int failures_ = 0;
    bool pending_ = false;
    uint32_t due_s_ = 0;
};
