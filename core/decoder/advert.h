// Zerlegt die AD-Strukturen eines BLE-Werbepakets.
#pragma once

#include <cstddef>
#include <cstdint>

struct Advert {
    int company = -1;                  // Herstellerkennung, -1: keine Herstellerdaten
    const uint8_t *payload = nullptr;  // Herstellerdaten NACH der Kennung
    size_t length = 0;
    bool mopeka_uuid = false;  // 16-Bit-UUID 0xFEE5
    bool mopeka_std_uuid = false;  // 16-Bit-UUID 0xADA0
    bool supersense_uuid = false;  // 128-Bit-Service des SuperSense
    bool thermo_uuid = false;  // 16-Bit-UUID 0xFFF0 (ORIA und baugleiche)
    const uint8_t *name = nullptr;  // Gerätename, oft nur in der Scan-Antwort
    size_t name_length = 0;
};

Advert parse_advert(const uint8_t *data, size_t length);
