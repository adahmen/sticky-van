// Verlauf als Ringpuffer in einer eigenen Flash-Partition: Sätze fester Länge mit
// Prüfsumme. Ein Sektor wird vor seinem ersten Satz gelöscht und zählt nur, wenn
// dieser erste Satz gültig ist. So gelten weder Reste der Werksfirmware noch ein
// abgebrochener Schreibvorgang als Daten.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

#include "../settings/clock.h"
#include "../settings/fields.h"

class HistoryFlash {
public:
    virtual ~HistoryFlash() = default;
    virtual size_t size() const = 0;
    virtual bool read(size_t offset, void *data, size_t length) = 0;
    virtual bool write(size_t offset, const void *data, size_t length) = 0;
    virtual bool erase(size_t offset) = 0;  // ein Sektor
};

constexpr size_t kSectorBytes = 4096;
constexpr size_t kRecordBytes = 32;
constexpr size_t kRecordsPerSector = kSectorBytes / kRecordBytes;

struct HistoryRecord {
    uint32_t seq = 0;
    uint32_t time_s = 0;  // Ortszeit in Sekunden seit dem 1.1.2000
    uint8_t interval_min = 30;
    uint8_t present = 0;  // Bit je Feld
    float value[kFieldCount] = {};
    uint8_t generation[kFieldCount] = {};

    bool has(int field) const { return present & (1u << field); }
    void set(int field, float v)
    {
        present |= static_cast<uint8_t>(1u << field);
        value[field] = v;
    }
};

void record_encode(const HistoryRecord &record, uint8_t (&out)[kRecordBytes]);
bool record_decode(const uint8_t *data, HistoryRecord &out);

// Bis so weit hinter dem letzten Satz gilt die Uhr nicht als zurückgestellt
// (Stellen per Handy trifft selten auf die Sekunde).
constexpr uint32_t kClockSlackS = 120;
uint32_t local_seconds(const DateTime &value);
DateTime local_datetime(uint32_t seconds);
// Ein neuer Satz ist fällig: ein Intervall (minus 60 s) ist um oder die Uhr
// wurde zurückgestellt.
bool history_due(const HistoryRecord *last, uint32_t time_s, uint32_t interval_s);

class History {
public:
    // Sucht den Kopf; false ohne nutzbaren Speicher.
    bool begin(HistoryFlash &flash);
    bool ready() const { return flash_ != nullptr; }
    // Vergibt die Folgenummer und schreibt. false: nicht gespeichert.
    bool append(HistoryRecord record);
    // Jüngster Satz, false ohne.
    bool last(HistoryRecord &out) const;
    // Vom neuesten zum ältesten Satz, bis visit false liefert.
    void walk_back(const std::function<bool(const HistoryRecord &)> &visit) const;

private:
    size_t sectors() const { return flash_->size() / kSectorBytes; }
    bool first_valid(size_t sector, HistoryRecord &out) const;

    HistoryFlash *flash_ = nullptr;
    size_t sector_ = 0, slot_ = 0;  // nächster Schreibplatz
    uint32_t next_seq_ = 1;
    bool has_last_ = false;
    HistoryRecord last_;
};
