#include "advert.h"

#include <cstring>

#include "../link/uuids.h"

Advert parse_advert(const uint8_t *data, size_t length)
{
    Advert advert;
    size_t i = 0;
    while (i < length) {
        const size_t field = data[i];
        if (field == 0 || i + 1 + field > length) break;
        const uint8_t type = data[i + 1];
        const uint8_t *value = data + i + 2;
        const size_t size = field - 1;
        if (type == 0x02 || type == 0x03) {  // 16-Bit-UUIDs
            for (size_t k = 0; k + 1 < size; k += 2) {
                const int uuid = value[k] | (value[k + 1] << 8);
                if (uuid == 0xFEE5) advert.mopeka_uuid = true;
                if (uuid == 0xADA0) advert.mopeka_std_uuid = true;
                if (uuid == 0xFFF0) advert.thermo_uuid = true;
            }
        } else if (type == 0x06 || type == 0x07) {  // 128-Bit-UUIDs, niedrigstes Byte zuerst
            for (size_t k = 0; k + 16 <= size; k += 16) {
                if (std::memcmp(value + k, conn::kSuperSenseService.bytes, 16) == 0) advert.supersense_uuid = true;
            }
        } else if (type == 0x08 || type == 0x09) {
            advert.name = value;
            advert.name_length = size;
        } else if (type == 0xFF && size >= 2) {
            advert.company = value[0] | (value[1] << 8);
            advert.payload = value + 2;
            advert.length = size - 2;
        }
        i += 1 + field;
    }
    return advert;
}
