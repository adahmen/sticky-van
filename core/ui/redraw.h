// Wann die Übersicht automatisch neu gezeichnet wird.
#pragma once

#include <cstdint>

class RedrawPolicy {
public:
    // Automatisch nur im Intervall; sofort beim ersten Wert eines Felds.
    // present: Bit je Feld mit Wert. urgent: Zustände, deren Wechsel sofort gezeichnet wird (Kabel, Akku niedrig).
    bool due(uint32_t now_s, uint32_t interval_s, uint32_t present, uint8_t urgent = 0) const;
    void drawn(uint32_t now_s, uint32_t present, uint8_t urgent = 0);
    // Nach Neuzuordnung darf das Feld die Sperre wieder einmal umgehen.
    void reset_field(int bit) { seen_ &= ~(1u << bit); }

private:
    bool drawn_ = false;
    uint32_t last_s_ = 0;
    uint32_t seen_ = 0;
    uint8_t urgent_ = 0;
};
