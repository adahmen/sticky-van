// SuperSense-Füllstandsensor: 8 Bytes, vier Werte zu je vier BCD-Ziffern.
// Nur der erste Wert ist der Füllstand; die übrigen dienen allein dem Log.
// Eigener Code nach Angaben zum Protokoll aus anderen Projekten (NOTICE.md).
#pragma once

#include <cstddef>
#include <cstdint>

namespace supersense {

constexpr size_t kBytes = 8;
constexpr uint16_t kNoValue = 9999;

struct Reading {
    uint16_t value[4];
};

// false: falsche Länge oder eine Ziffer über 9.
bool decode(const uint8_t *data, size_t length, Reading &out);

}  // namespace supersense
