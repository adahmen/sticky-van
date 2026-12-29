#include "supersense.h"

namespace supersense {

bool decode(const uint8_t *data, size_t length, Reading &out)
{
    if (length != kBytes) return false;
    Reading reading{};
    for (size_t i = 0; i < kBytes; ++i) {
        const int high = data[i] >> 4, low = data[i] & 15;
        if (high > 9 || low > 9) return false;
        reading.value[i / 2] = static_cast<uint16_t>(reading.value[i / 2] * 100 + high * 10 + low);
    }
    out = reading;
    return true;
}

}  // namespace supersense
