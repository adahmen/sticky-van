// JBD-Protokoll der Supervolt SX100: nur die Grunddaten (Befehl 0x03).
// Referenz: github.com/patman15/aiobmsble, aiobmsble/bms/jbd_bms.py (Apache-2.0).
#pragma once

#include <cstddef>
#include <cstdint>

namespace jbd {

// Der einzige Befehl, den der Sticky sendet.
constexpr uint8_t kReadBasicInfo[] = {0xDD, 0xA5, 0x03, 0x00, 0xFF, 0xFD, 0x77};
constexpr size_t kFrameMax = 7 + 255;

// Ohne Initialwerte: liegt auch im uninitialisierten RTC-Speicher.
struct Reading {
    float voltage;       // V
    float current_a;     // negativ: Entladen
    float remaining_ah;
    float nominal_ah;
    uint8_t soc;         // %
    uint8_t temps;       // Anzahl der Fühler
    float temp_c;        // Mittelwert, nur bei temps > 0
};

enum class Frame { Incomplete, Ok, Invalid };

// Setzt die Stücke zu einem Rahmen zusammen. Stücke vor dem Anfang (0xDD)
// werden verworfen.
class Assembler {
public:
    void reset() { size_ = 0; }
    Frame add(const uint8_t *data, size_t length);
    const uint8_t *data() const { return buffer_; }
    size_t size() const { return size_; }

private:
    uint8_t buffer_[kFrameMax];
    size_t size_ = 0;
};

// Prüft Rahmen, Status und Prüfsumme und liest die Felder.
bool decode(const uint8_t *frame, size_t length, Reading &out);

}  // namespace jbd
