// Tankgröße und Abgleich: Stützpunkte (Füllstand in Promille, Rohwert),
// dazwischen stückweise linear.
#pragma once

#include <cstdint>

namespace tank {

constexpr int kSizeMin = 5, kSizeMax = 500, kSizeStep = 5, kSizeDefault = 100;
constexpr int kPointsMin = 2, kPointsMax = 6;
constexpr uint16_t kRawMax = 9998;

struct Point {
    uint16_t promille;
    uint16_t raw;
};

struct Calibration {
    uint8_t count = 2;
    Point point[kPointsMax] = {{0, 0}, {1000, 2475}};
};

enum class Error { None, Count, Ends, Percent, Raw };

Error check(const Calibration &calibration);
const char *error_text(Error error);
// 0..1000; außerhalb der Stützpunkte begrenzt.
float promille(const Calibration &calibration, uint16_t raw);
// "Menge merken". false: passt nicht zu den anderen Werten, nichts geändert.
bool remember(Calibration &calibration, int litres, int size_l, uint16_t raw);
int litres(float promille, int size_l);

// Nächstes Vielfaches von 5 in Richtung direction, begrenzt auf low..high.
int step(int value, int direction, int low, int high);

}  // namespace tank
