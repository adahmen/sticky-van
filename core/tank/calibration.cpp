#include "calibration.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace tank {
namespace {
constexpr int kNear = 100;  // Promille: ein so naher Punkt wird ersetzt
}

Error check(const Calibration &c)
{
    if (c.count < kPointsMin || c.count > kPointsMax) return Error::Count;
    if (c.point[0].promille != 0 || c.point[c.count - 1].promille != 1000) return Error::Ends;
    for (int i = 0; i < c.count; ++i) {
        if (c.point[i].raw > kRawMax) return Error::Raw;
        if (i > 0 && c.point[i].promille <= c.point[i - 1].promille) return Error::Percent;
        if (i > 0 && c.point[i].raw <= c.point[i - 1].raw) return Error::Raw;
    }
    return Error::None;
}

const char *error_text(Error error)
{
    switch (error) {
    case Error::Count: return "Es braucht 2 bis 6 Werte.";
    case Error::Ends: return "Die Werte für 0 % und 100 % fehlen.";
    case Error::Percent: return "Die Füllstände müssen von Zeile zu Zeile steigen.";
    case Error::Raw: return "Die Rohwerte müssen steigen und zwischen 0 und 9998 liegen.";
    case Error::None: break;
    }
    return "";
}

float promille(const Calibration &c, uint16_t raw)
{
    if (raw <= c.point[0].raw) return c.point[0].promille;
    for (int i = 1; i < c.count; ++i) {
        const Point &a = c.point[i - 1], &b = c.point[i];
        if (raw <= b.raw) {
            return a.promille + static_cast<float>(raw - a.raw) * (b.promille - a.promille) / (b.raw - a.raw);
        }
    }
    return c.point[c.count - 1].promille;
}

bool remember(Calibration &calibration, int litres_now, int size_l, uint16_t raw)
{
    if (size_l <= 0 || litres_now < 0 || litres_now > size_l || raw > kRawMax) return false;
    Calibration next = calibration;
    const int at = (litres_now * 1000 + size_l / 2) / size_l;
    const Point point{static_cast<uint16_t>(at), raw};
    if (at == 0) {
        next.point[0] = point;
    } else if (at == 1000) {
        next.point[next.count - 1] = point;
    } else {
        int nearest = -1;
        for (int i = 1; i < next.count - 1; ++i) {  // bei Gleichstand der untere
            if (nearest < 0 || std::abs(next.point[i].promille - at) < std::abs(next.point[nearest].promille - at)) {
                nearest = i;
            }
        }
        if (nearest >= 0 && (std::abs(next.point[nearest].promille - at) <= kNear || next.count == kPointsMax)) {
            next.point[nearest] = point;
        } else {
            int i = next.count;
            while (i > 0 && next.point[i - 1].promille > at) {
                next.point[i] = next.point[i - 1];
                --i;
            }
            next.point[i] = point;
            ++next.count;
        }
    }
    if (check(next) != Error::None) return false;
    calibration = next;
    return true;
}

int litres(float value, int size_l)
{
    return static_cast<int>(std::lround(value * size_l / 1000.0f));
}

int step(int value, int direction, int low, int high)
{
    const int next = direction > 0 ? (value / kSizeStep + 1) * kSizeStep
                                   : ((value + kSizeStep - 1) / kSizeStep - 1) * kSizeStep;
    return std::clamp(next, low, high);
}

}  // namespace tank
