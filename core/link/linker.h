// Wann welches GATT-Gerät abgefragt wird. Immer nur eine Verbindung.
// Ziele: 0 Wasser, 1 Supervolt 1, 2 Supervolt 2.
#pragma once

#include "../model/model.h"
#include "query.h"

namespace conn {

constexpr int kTargets = 1 + kBatteries;
constexpr int kWater = 0;
constexpr int battery_target(int slot) { return 1 + slot; }

// Fällig nach 1 bzw. 4 Stunden, mit Spielraum für die Schlafuhr.
constexpr uint32_t kPeriodS = 3600 - 90, kBackoffS = 4 * 3600 - 90;
constexpr int kBackoffAfter = 3;
constexpr uint32_t kMinGapS = 60;        // zwischen Abfragen durch AI oder Seitenwechsel
constexpr uint32_t kNotHeardS = 40;      // so lange wird auf ein fälliges Gerät gewartet
constexpr uint32_t kTimerListenMinS = 10;  // weniger zugehört: aufgeschoben statt "nicht gehört"
constexpr uint32_t kHeardFreshS = 60;
constexpr uint32_t kTimerEndS = 80;      // bis dahin muss eine Abfrage fertig sein
constexpr uint32_t kQueryNeedS = 25;     // 5 s Verbindung, 20 s Daten

enum class Fail : uint8_t { None, NotHeard, Heard };

// Ohne Initialwerte: liegt im RTC-Speicher.
struct TargetMemory {
    uint32_t attempt_s;  // letzte Abfrage bzw. vergebliches Warten
    uint16_t tag;        // Adressende, für das gezählt wird
    uint8_t attempted, failures;
    Fail last_fail;
    uint8_t deferred;    // passte nicht mehr in den Zyklus: nächstes Mal zuerst
};
struct Memory {
    TargetMemory target[kTargets];
};

// Für das Zyklusprotokoll: Dauer in Zehntelsekunden und letztes Ergebnis.
struct Stats {
    uint16_t ds[kTargets];
    uint8_t outcome[kTargets];  // Outcome
};

struct Tick {
    uint32_t now_ms, now_s;
    bool timer;         // Timer-Zyklus im Akkubetrieb
    bool adverts_done;  // die Werbepaket-Sensoren sind da oder die Frist ist um
    bool blocked;       // Suche, eigenes WLAN oder Schlüsselprüfung: nicht verbinden
};

struct Finished {
    bool user;  // Zuordnung oder "Menge merken"
    int target;
    Mac mac;
    uint8_t addr_type;
    Result result;
};

class Linker {
public:
    Memory memory{};

    void begin_cycle(uint32_t wake_s, uint32_t now_ms);
    // AI oder Seitenwechsel: Bit je Ziel.
    void request(uint8_t mask) { requested_ |= mask; }
    // Zuordnung oder "Menge merken": sofort, mit den Grenzen im Wachbetrieb.
    void request_user(int target, const Mac &mac, uint8_t addr_type);
    void cancel_user();
    bool user_pending() const { return user_wanted_ || (query_.active() && current_.user); }
    // Laufende Abfrage verwerfen (zählt nicht).
    void abort();
    // Laufende Abfrage, Anforderungen und Nutzerwunsch verwerfen (zählt nicht).
    void discard();
    // true: eine Abfrage ist fertig.
    bool service(const Model &model, Transport &transport, const Tick &tick, Finished &out);
    bool active() const { return query_.active(); }
    // Noch nicht schlafen; im Timer-Zyklus auch: noch nicht zeichnen.
    bool pending(const Model &model, uint32_t now_s, bool timer) const;
    Stats take_stats();

    // Ziele, die regelmäßig abgefragt werden.
    static uint8_t scheduled(const Model &model);

private:
    static bool assigned(const Model &model, int target, Mac &mac, uint8_t &addr_type);
    bool heard(const Model &model, const Mac &mac, uint32_t now_s, bool timer) const;
    bool due(const Model &model, int target, uint32_t now_s, bool timer) const;
    void note(int target, bool ok, Fail fail, bool counts, uint32_t now_s, const Mac &mac);
    void start(Transport &transport, const Finished &job, const Tick &tick);

    Query query_;
    Finished current_{};
    bool current_scheduled_ = false;
    bool user_wanted_ = false;
    Finished user_{};
    uint8_t requested_ = 0;
    uint32_t wake_s_ = 0;
    uint32_t last_ms_ = 0;
    uint32_t listened_ms_[kTargets] = {};  // Suchzeit, in der ein fälliges Gerät fehlte
    uint8_t settled_ = 0;                  // Timer-Zyklus: für diese Ziele erledigt
    Stats stats_{};
};

}  // namespace conn
