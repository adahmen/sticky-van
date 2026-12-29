#include "history.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

// Nachkommastellen je Feld, gespeichert als ganze Zahl.
constexpr float kScale[kFieldCount] = {10, 10, 10, 1, 1, 1, 100};

bool small(int field) { return field == kGas1 || field == kGas2 || field == kAufbau; }

uint32_t crc32(const uint8_t *data, size_t length)
{
    static constexpr uint32_t kTable[16] = {
        0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4,
        0x4DB26158, 0x5005713C, 0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C,
        0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C};
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < length; ++i) {
        crc = kTable[(crc ^ data[i]) & 15] ^ (crc >> 4);
        crc = kTable[(crc ^ (data[i] >> 4)) & 15] ^ (crc >> 4);
    }
    return ~crc;
}

void put32(uint8_t *out, uint32_t v)
{
    for (int i = 0; i < 4; ++i) out[i] = static_cast<uint8_t>(v >> (8 * i));
}

uint32_t get32(const uint8_t *in)
{
    return in[0] | in[1] << 8 | in[2] << 16 | static_cast<uint32_t>(in[3]) << 24;
}

bool erased(const uint8_t *data)
{
    return std::all_of(data, data + kRecordBytes, [](uint8_t b) { return b == 0xFF; });
}

// Tage seit dem 1.1.2000 (Verfahren nach Howard Hinnant).
int days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    const int era = y / 400;
    const int yoe = y - era * 400;
    const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 730425;
}

}  // namespace

// Aufbau: seq 4, Zeit 4, Intervall 1, vorhanden 1, Werte 11, Generationen 7, CRC 4.
void record_encode(const HistoryRecord &r, uint8_t (&out)[kRecordBytes])
{
    put32(out, r.seq);
    put32(out + 4, r.time_s);
    out[8] = r.interval_min;
    out[9] = r.present;
    uint8_t *p = out + 10;
    for (int f = 0; f < kFieldCount; ++f) {
        const long v = r.has(f) ? std::lround(r.value[f] * kScale[f]) : 0;
        *p++ = static_cast<uint8_t>(v);
        if (!small(f)) *p++ = static_cast<uint8_t>(v >> 8);
    }
    std::memcpy(p, r.generation, kFieldCount);
    put32(out + 28, crc32(out, 28));
}

bool record_decode(const uint8_t *data, HistoryRecord &out)
{
    if (get32(data + 28) != crc32(data, 28)) return false;
    out = HistoryRecord{};
    out.seq = get32(data);
    out.time_s = get32(data + 4);
    out.interval_min = data[8];
    out.present = data[9];
    const uint8_t *p = data + 10;
    for (int f = 0; f < kFieldCount; ++f) {
        int v = *p++;
        if (!small(f)) v = static_cast<int16_t>(v | *p++ << 8);
        out.value[f] = static_cast<float>(v) / kScale[f];
    }
    std::memcpy(out.generation, p, kFieldCount);
    return true;
}

uint32_t local_seconds(const DateTime &v)
{
    return static_cast<uint32_t>(days_from_civil(v.year, v.month, v.day)) * 86400u +
           v.hour * 3600 + v.minute * 60 + v.second;
}

DateTime local_datetime(uint32_t seconds)
{
    const int z = static_cast<int>(seconds / 86400) + 730425;
    const int era = z / 146097;
    const int doe = z - era * 146097;
    const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int mp = (5 * doy + 2) / 153;
    const int month = mp + (mp < 10 ? 3 : -9);
    const int rest = static_cast<int>(seconds % 86400);
    return {yoe + era * 400 + (month <= 2), month, doy - (153 * mp + 2) / 5 + 1,
            rest / 3600, rest / 60 % 60, rest % 60};
}

bool history_due(const HistoryRecord *last, uint32_t time_s, uint32_t interval_s)
{
    if (last == nullptr) return true;
    if (time_s < last->time_s) return last->time_s - time_s > kClockSlackS;
    return time_s - last->time_s + 60 >= interval_s;
}

bool History::first_valid(size_t sector, HistoryRecord &out) const
{
    uint8_t data[kRecordBytes];
    return flash_->read(sector * kSectorBytes, data, sizeof(data)) && record_decode(data, out);
}

bool History::begin(HistoryFlash &flash)
{
    flash_ = nullptr;
    if (flash.size() < 2 * kSectorBytes) return false;
    flash_ = &flash;
    sector_ = slot_ = 0;
    next_seq_ = 1;
    has_last_ = false;

    bool found = false;
    uint32_t newest = 0;
    for (size_t s = 0; s < sectors(); ++s) {
        HistoryRecord r;
        if (first_valid(s, r) && (!found || r.seq > newest)) {
            found = true;
            newest = r.seq;
            sector_ = s;
        }
    }
    if (!found) return true;  // leer: Sektor 0, wird vor dem ersten Satz gelöscht

    std::vector<uint8_t> data(kSectorBytes);
    if (!flash_->read(sector_ * kSectorBytes, data.data(), data.size())) {
        flash_ = nullptr;
        return false;
    }
    for (size_t i = 0; i < kRecordsPerSector; ++i) {
        const uint8_t *raw = data.data() + i * kRecordBytes;
        if (erased(raw)) continue;
        slot_ = i + 1;  // hinter den letzten belegten Platz, auch wenn er defekt ist
        HistoryRecord r;
        if (record_decode(raw, r) && r.seq >= next_seq_) {
            next_seq_ = r.seq + 1;
            last_ = r;
            has_last_ = true;
        }
    }
    return true;
}

bool History::append(HistoryRecord record)
{
    if (flash_ == nullptr) return false;
    record.seq = next_seq_;
    uint8_t data[kRecordBytes], check[kRecordBytes];
    record_encode(record, data);

    // Ein paar Versuche: belegte oder defekte Plätze werden übersprungen.
    for (int attempt = 0; attempt < 4; ++attempt) {
        if (slot_ >= kRecordsPerSector) {
            sector_ = (sector_ + 1) % sectors();
            slot_ = 0;
        }
        const size_t offset = sector_ * kSectorBytes + slot_ * kRecordBytes;
        if (slot_ == 0) {
            if (!flash_->erase(offset)) return false;
        } else if (!flash_->read(offset, check, sizeof(check)) || !erased(check)) {
            ++slot_;
            continue;
        }
        const bool ok = flash_->write(offset, data, sizeof(data)) &&
                        flash_->read(offset, check, sizeof(check)) &&
                        std::memcmp(data, check, sizeof(data)) == 0;
        if (ok) {
            ++slot_;
            ++next_seq_;
            last_ = record;
            has_last_ = true;
            return true;
        }
        // Ein defekter erster Satz: denselben Sektor neu löschen, nie ausweichen.
        if (slot_ > 0) ++slot_;
    }
    return false;
}

bool History::last(HistoryRecord &out) const
{
    if (has_last_) out = last_;
    return has_last_;
}

void History::walk_back(const std::function<bool(const HistoryRecord &)> &visit) const
{
    if (flash_ == nullptr || !has_last_) return;
    std::vector<uint8_t> data(kSectorBytes);
    uint32_t previous = 0xFFFFFFFF;
    for (size_t n = 0; n < sectors(); ++n) {
        const size_t s = (sector_ + sectors() - n) % sectors();
        HistoryRecord r;
        // Nur Sektoren mit gültigem ersten Satz; ältere haben kleinere Nummern.
        // Der Kopfsektor kann gerade gelöscht und noch leer sein.
        if (!first_valid(s, r)) {
            if (n == 0) continue;
            return;
        }
        if (r.seq >= previous || !flash_->read(s * kSectorBytes, data.data(), data.size())) return;
        for (size_t i = kRecordsPerSector; i-- > 0;) {
            HistoryRecord record;
            if (record_decode(data.data() + i * kRecordBytes, record) && !visit(record)) return;
        }
        previous = r.seq;
    }
}
