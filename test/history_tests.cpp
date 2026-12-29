// Verlauf: Ringpuffer und Aufbereitung für die Kurve.
#include <cstring>
#include <vector>

#include "check.h"
#include "history/chart.h"
#include "history/history.h"

namespace {

// Verhält sich wie NOR-Flash: Schreiben löscht nur Bits.
struct FakeFlash : HistoryFlash {
    std::vector<uint8_t> data;
    int write_budget = -1;  // Bytes, die noch geschrieben werden; -1: unbegrenzt
    bool dead = false;      // Strom weg
    int erases = 0;

    explicit FakeFlash(size_t sectors, uint8_t fill = 0xFF) : data(sectors * kSectorBytes, fill) {}
    size_t size() const override { return data.size(); }
    bool read(size_t offset, void *out, size_t length) override
    {
        std::memcpy(out, data.data() + offset, length);
        return true;
    }
    bool write(size_t offset, const void *in, size_t length) override
    {
        if (dead) return false;
        for (size_t i = 0; i < length; ++i) {
            if (write_budget == 0) {
                dead = true;
                return false;
            }
            if (write_budget > 0) --write_budget;
            data[offset + i] &= static_cast<const uint8_t *>(in)[i];
        }
        return true;
    }
    bool erase(size_t offset) override
    {
        if (dead) return false;
        ++erases;
        std::fill_n(data.begin() + offset, kSectorBytes, 0xFF);
        return true;
    }
    void power_on() { dead = false, write_budget = -1; }
};

HistoryRecord at(uint32_t time, float gas, uint8_t interval = 30)
{
    HistoryRecord r;
    r.time_s = time;
    r.interval_min = interval;
    r.set(kGas1, gas);
    return r;
}

std::vector<uint32_t> times(const History &h)
{
    std::vector<uint32_t> out;
    h.walk_back([&](const HistoryRecord &r) {
        out.insert(out.begin(), r.time_s);
        return true;
    });
    return out;
}

void test_record()
{
    HistoryRecord r;
    r.seq = 7;
    r.time_s = 123456;
    r.set(kInnen, -12.3f);
    r.set(kStarter, 12.71f);
    r.set(kGas2, 100);
    r.set(kWasser, 64);
    r.generation[kGas2] = 3;
    uint8_t raw[kRecordBytes];
    record_encode(r, raw);
    HistoryRecord back;
    CHECK(record_decode(raw, back));
    CHECK(back.seq == 7 && back.time_s == 123456 && back.present == r.present && back.generation[kGas2] == 3);
    CHECK(std::abs(back.value[kInnen] + 12.3f) < 0.01f && std::abs(back.value[kStarter] - 12.71f) < 0.001f);
    CHECK(back.value[kGas2] == 100 && back.value[kWasser] == 64 && !back.has(kGas1));
    raw[5] ^= 1;
    CHECK(!record_decode(raw, back));
    std::memset(raw, 0xFF, sizeof(raw));
    CHECK(!record_decode(raw, back));
    std::memset(raw, 0, sizeof(raw));
    CHECK(!record_decode(raw, back));

    const DateTime t{2026, 12, 26, 14, 32, 5};
    const DateTime u = local_datetime(local_seconds(t));
    CHECK(u.year == 2026 && u.month == 12 && u.day == 26 && u.hour == 14 && u.minute == 32 && u.second == 5);
    CHECK(local_seconds({2000, 1, 1, 0, 0, 0}) == 0);
    CHECK(local_seconds({2028, 3, 1, 0, 0, 0}) - local_seconds({2028, 2, 28, 0, 0, 0}) == 2 * 86400);
}

void test_due()
{
    const HistoryRecord last = at(10000, 1);
    CHECK(history_due(nullptr, 5, 1800));
    CHECK(!history_due(&last, 10000, 1800) && !history_due(&last, 11739, 1800));
    CHECK(history_due(&last, 11740, 1800));  // Toleranz 60 s
    CHECK(history_due(&last, 9000, 1800));   // Uhr zurückgestellt
}

void test_ring()
{
    FakeFlash flash(3, 0x5A);  // Reste der Werksfirmware
    History h;
    CHECK(h.begin(flash));
    HistoryRecord r;
    CHECK(!h.last(r) && times(h).empty());
    const int total = 3 * kRecordsPerSector + 10;  // Überlauf
    for (int i = 0; i < total; ++i) CHECK(h.append(at(1000 + i, i % 100)));
    History again;
    CHECK(again.begin(flash));
    std::vector<uint32_t> t = times(again);
    CHECK(t.size() == 2 * kRecordsPerSector + 10);  // ältester Sektor überschrieben
    CHECK(t.front() == 1000 + kRecordsPerSector && t.back() == 1000u + total - 1);
    CHECK(again.last(r) && r.seq == static_cast<uint32_t>(total));

    // Defekter Satz: wird übergangen, geschrieben wird dahinter.
    flash.data[5 * kRecordBytes] ^= 0xFF;
    History broken;
    CHECK(broken.begin(flash));
    CHECK(times(broken).size() == t.size() - 1);
    CHECK(broken.append(at(9000, 1)) && times(broken).back() == 9000);
}

// Abbruch beim Schreiben, auch beim ersten Satz eines Sektors.
void test_interrupted()
{
    for (int already : {0, 3, static_cast<int>(kRecordsPerSector), 2 * static_cast<int>(kRecordsPerSector)}) {
        // 0 Byte: direkt nach dem Löschen; 11 Byte: mitten im Satz.
        for (int budget : {0, 11}) {
            FakeFlash flash(2, 0x00);
            History h;
            CHECK(h.begin(flash));
            for (int i = 0; i < already; ++i) CHECK(h.append(at(100 + i, 1)));
            flash.write_budget = budget;
            CHECK(!h.append(at(5000, 2)));
            flash.power_on();

            History after;
            CHECK(after.begin(flash));
            for (int i = 0; i < 5; ++i) CHECK(after.append(at(6000 + i, 3)));
            History again;
            CHECK(again.begin(flash));
            const std::vector<uint32_t> t = times(again);
            CHECK(t.size() >= 5);
            for (int i = 0; i < 5; ++i) CHECK(t[t.size() - 5 + i] == 6000u + i);
        }
    }
    // Ohne Neustart: nach dem Fehlschlag beim ersten Satz geht es im selben Sektor weiter.
    FakeFlash flash(2);
    History h;
    h.begin(flash);
    flash.write_budget = 4;
    CHECK(!h.append(at(1, 1)));
    flash.power_on();
    CHECK(h.append(at(2, 1)) && times(h).size() == 1);
}

ChartData build(const History &h, uint32_t now, uint32_t span, uint8_t generation = 0)
{
    ChartRequest q;
    q.now_s = now;
    q.span_s = span;
    q.field[0] = kGas1;
    q.generation[0] = generation;
    return chart_build(h, q);
}

// Belegte Spalten in Zeitrichtung; die Zeiten dürfen nie rückwärts laufen.
int filled(const ChartSeries &s, bool *monotonic = nullptr)
{
    int n = 0;
    uint32_t before = 0;
    if (monotonic) *monotonic = true;
    for (const ChartColumn &c : s.columns) {
        if (!c.has) continue;
        ++n;
        if (monotonic && c.first_s < before) *monotonic = false;
        before = c.last_s;
    }
    return n;
}

int links(const ChartSeries &s)
{
    int n = 0;
    for (const ChartColumn &c : s.columns) n += c.link;
    return n;
}

constexpr uint32_t kBase = 800000000;

void test_gaps_and_summary()
{
    FakeFlash flash(8);
    History h;
    h.begin(flash);
    // 10 Sätze, 4 Stunden Pause, 10 Sätze
    for (int i = 0; i < 10; ++i) h.append(at(kBase + i * 1800, 50));
    for (int i = 0; i < 10; ++i) h.append(at(kBase + 9 * 1800 + 4 * 3600 + i * 1800, 40));
    const uint32_t now = kBase + 9 * 1800 + 4 * 3600 + 9 * 1800;
    ChartData d = build(h, now, 86400);
    CHECK(d.series[0].count == 20 && filled(d.series[0]) == 20 && links(d.series[0]) == 18);
    CHECK(d.series[0].low == 40 && d.series[0].high == 50);

    // Fehlender Wert unterbricht die Linie.
    HistoryRecord empty;
    empty.time_s = now + 1800;
    h.append(empty);
    h.append(at(now + 3600, 30));
    d = build(h, now + 3600, 86400);
    CHECK(d.series[0].count == 21 && links(d.series[0]) == 18);
    // Neubeginn des Felds: ältere Werte zählen nicht.
    CHECK(build(h, now + 3600, 86400, 1).series[0].count == 0);

    // 30 Tage bei 5 Minuten: Spitzen bleiben sichtbar.
    FakeFlash big(80);
    History m;
    m.begin(big);
    for (int i = 0; i < 8640; ++i) m.append(at(kBase + i * 300, i == 4000 ? 99 : i == 4001 ? 1 : 50, 5));
    d = build(m, kBase + 8639 * 300, 30 * 86400);
    CHECK(d.series[0].count == 8640 && filled(d.series[0]) == kChartColumns);
    CHECK(links(d.series[0]) == kChartColumns - 1);
    float high = 0, low = 100;
    for (const ChartColumn &c : d.series[0].columns) high = std::max(high, c.high), low = std::min(low, c.low);
    CHECK(high == 99 && low == 1);
    CHECK(d.series[0].has_start && d.series[0].start_value == 50);
    CHECK(!build(m, kBase + 8639 * 300, 60 * 86400).series[0].has_start);  // Anfang fehlt
}

// Uhr eine Stunde zurück (Ende der Sommerzeit) und eine Stunde vor.
void test_clock_changes()
{
    FakeFlash flash(4);
    History h;
    h.begin(flash);
    for (int i = 0; i <= 8; ++i) h.append(at(kBase + i * 1800, 10));  // bis kBase + 4 h
    // Eine Stunde zurück: weiter ab kBase + 3 h 30.
    h.append(at(kBase + 7 * 1800, 20));
    bool monotonic = false;
    ChartData d = build(h, kBase + 7 * 1800, 86400);
    CHECK(filled(d.series[0], &monotonic) == 8 && monotonic);
    CHECK(d.series[0].low == 10 && d.series[0].high == 20 && d.series[0].count == 8);
    // Später: der neue Abschnitt verdeckt die alten überlappenden Sätze.
    for (int i = 8; i <= 12; ++i) h.append(at(kBase + i * 1800, 20));
    d = build(h, kBase + 12 * 1800, 86400);
    CHECK(filled(d.series[0], &monotonic) == 13 && monotonic && d.series[0].count == 13);
    int old_values = 0;
    for (const ChartColumn &c : d.series[0].columns) old_values += c.has && c.high == 10;
    CHECK(old_values == 7);
    CHECK(links(d.series[0]) == 12);

    FakeFlash other(4);
    History f;
    f.begin(other);
    for (int i = 0; i < 5; ++i) f.append(at(kBase + i * 1800, 10));
    for (int i = 0; i < 5; ++i) f.append(at(kBase + 3600 + (5 + i) * 1800, 20));  // eine Stunde vor
    d = build(f, kBase + 3600 + 9 * 1800, 86400);
    CHECK(filled(d.series[0], &monotonic) == 10 && monotonic && d.series[0].count == 10);
    CHECK(links(d.series[0]) >= 8);  // höchstens eine Lücke
}

}  // namespace

void test_history()
{
    test_record();
    test_due();
    test_ring();
    test_interrupted();
    test_gaps_and_summary();
    test_clock_changes();
}
