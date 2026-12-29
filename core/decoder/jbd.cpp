#include "jbd.h"

#include <cstring>

namespace jbd {
namespace {

constexpr uint8_t kStart = 0xDD, kEnd = 0x77, kBasicInfo = 0x03;
constexpr size_t kOverhead = 7;
constexpr size_t kTempsAt = 27;  // Anzahl davor, Index 26

uint16_t word(const uint8_t *p) { return static_cast<uint16_t>(p[0] << 8 | p[1]); }

}  // namespace

Frame Assembler::add(const uint8_t *data, size_t length)
{
    if (size_ == 0 && (length == 0 || data[0] != kStart)) return Frame::Incomplete;
    if (length > kFrameMax - size_) return Frame::Invalid;
    std::memcpy(buffer_ + size_, data, length);
    size_ += length;
    if (size_ >= 2 && buffer_[1] != kBasicInfo) return Frame::Invalid;
    if (size_ < 4 || size_ < buffer_[3] + kOverhead) return Frame::Incomplete;
    Reading unused{};
    return decode(buffer_, size_, unused) ? Frame::Ok : Frame::Invalid;
}

bool decode(const uint8_t *frame, size_t length, Reading &out)
{
    if (length < kOverhead || frame[0] != kStart || frame[1] != kBasicInfo || frame[2] != 0x00) return false;
    const size_t data = frame[3];
    if (length != data + kOverhead || frame[length - 1] != kEnd) return false;
    uint32_t sum = 0;
    for (size_t i = 2; i < length - 3; ++i) sum += frame[i];
    if (word(frame + length - 3) != static_cast<uint16_t>(0x10000 - sum)) return false;

    const size_t end = 4 + data;  // erstes Byte nach den Daten
    if (end < kTempsAt) return false;
    const size_t temps = frame[kTempsAt - 1];
    if (kTempsAt + 2 * temps > end) return false;
    const size_t control = kTempsAt + 2 * temps;
    // Bit 0x80: Strom und Kapazitäten in Zehnteln statt Hundertsteln.
    const float unit = control < end && (frame[control] & 0x80) ? 10.0f : 100.0f;

    Reading r{};
    r.voltage = word(frame + 4) / 100.0f;
    r.current_a = static_cast<int16_t>(word(frame + 6)) / unit;
    r.remaining_ah = word(frame + 8) / unit;
    r.nominal_ah = word(frame + 10) / unit;
    r.soc = frame[23];
    if (r.soc > 100) return false;
    r.temps = static_cast<uint8_t>(temps);
    float total = 0;
    for (size_t i = 0; i < temps; ++i) total += (word(frame + kTempsAt + 2 * i) - 2731) / 10.0f;
    r.temp_c = temps ? total / temps : 0;
    out = r;
    return true;
}

}  // namespace jbd
