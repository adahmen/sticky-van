#include "redraw.h"

bool RedrawPolicy::due(uint32_t now_s, uint32_t interval_s, uint32_t present, uint8_t urgent) const
{
    if (!drawn_ || urgent != urgent_) return true;
    if (present & ~seen_) return true;  // erster echter Wert eines Feldes
    return now_s - last_s_ >= interval_s;
}

void RedrawPolicy::drawn(uint32_t now_s, uint32_t present, uint8_t urgent)
{
    urgent_ = urgent;
    drawn_ = true;
    last_s_ = now_s;
    seen_ |= present;
}
