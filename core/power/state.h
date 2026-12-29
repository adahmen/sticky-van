// Was den Tiefschlaf übersteht (RTC-Speicher) und das Zyklusprotokoll.
#pragma once

#include <cstdint>
#include <string>

#include "../link/linker.h"
#include "../model/model.h"
#include "../settings/zone.h"

enum class Wake : uint8_t { Cold, Timer, Button };

// Ein Wachzyklus, 26 Byte.
struct CycleRecord {
    uint8_t year, month, day, hour, minute, second;  // Jahr ab 2000; Monat 0: Uhr ungültig
    uint8_t reason;  // Wake, mit kTestBit bei nachgespieltem Akkubetrieb
    uint8_t errors;  // fehlgeschlagene Anzeigevorgänge
    uint16_t awake_ds;  // Wachdauer in Zehntelsekunden
    uint8_t found, expected;  // Sensoren mit neuem Messwert / zugeordnet
    int16_t percent;          // -1: nicht lesbar
    uint16_t mah_x10;         // 0xffff: unbekannt
    // Verbindungen (Wasser, Supervolt 1 und 2): Dauer und letztes Ergebnis.
    uint16_t link_ds[conn::kTargets];
    uint8_t link_outcome[conn::kTargets];  // conn::Outcome
};
constexpr uint8_t kTestBit = 0x80;
constexpr int kCycles = 50;

struct CycleLog {
    uint16_t count, head;
    uint32_t total;  // alle Zyklen seit dem Kaltstart
    CycleRecord records[kCycles];

    void add(const CycleRecord &record);
    const CycleRecord &at(int index) const;  // 0: ältester
};

// "schlaf test": Akkubetrieb trotz Kabel.
struct TestRun {
    uint8_t active, as_button;
    uint16_t remaining;
    uint32_t sleep_s;

    void begin(uint32_t seconds, uint16_t cycles, bool button);
    // Beim Aufwachen: als was der Zyklus behandelt wird. Die Taste bricht ab.
    Wake on_wake(Wake real);
    void abort() { active = 0; remaining = 0; }
};

// Ohne Initialwerte, damit die Struktur im uninitialisierten RTC-Speicher liegen kann.
struct PersistState {
    uint32_t magic;
    uint16_t version, size;
    uint32_t saved_s;
    SensorMemory sensors[kRemembered];
    ShuntState shunt;
    // Abgefragte Werte und was der Planer über die GATT-Geräte weiß.
    LinkValues values;
    conn::Memory link;
    // Timer-Zyklen in Folge ohne gültigen Wert, je Source; tag: Adressende des
    // Sensors, für den gezählt wird.
    uint8_t misses[kSources];
    uint16_t miss_tag[kSources];
    // Eingebauter Sensor und Verlauf.
    float innen_c;
    uint32_t innen_s;
    uint32_t record_s;  // Zeit (monoton) des letzten Verlaufssatzes
    uint8_t innen_has;
    uint8_t reserved2[3];
    CycleLog log;
    TestRun test;
    uint8_t battery_phase;  // seit der letzten Sicherung ohne Kabel gelaufen
    uint8_t background;     // gerade in einem Timer-Zyklus
    uint8_t lost;  // RTC-Speicher ging verloren; "schlaf" zeigt die NVS-Fassung
    uint8_t reserved;
    uint32_t crc;
};

void state_reset(PersistState &state);
void state_seal(PersistState &state, uint32_t now_s);
// false: Kaltstart (Kennung, Prüfsumme falsch oder die Zeit lief rückwärts).
bool state_valid(const PersistState &state, uint32_t now_s);
// Meldet das Kabel. true genau einmal je Akkuphase: jetzt das Protokoll sichern.
bool state_note_power(PersistState &state, bool external);

// Ab so vielen Timer-Zyklen ohne gültigen Wert wird nicht mehr gewartet.
constexpr int kMissLimit = 3;
// Am Ende eines Wachzyklus, der bei since_s begann: ein gültiger Wert setzt den
// Zähler zurück, ohne ihn zählt nur ein Timer-Zyklus hoch.
void state_count_misses(PersistState &state, const Model &model, uint32_t since_s, bool timer_cycle);
// Bit je Source, auf die nicht mehr gewartet wird.
uint8_t state_missing(const PersistState &state, const Model &model);

// Tabelle mit Summen und Mittelwerten für den Befehl "schlaf".
std::string format_log(const CycleLog &log, const Zone &zone = {});
