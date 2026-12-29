// Ablauf einer Abfrage: verbinden, Werte holen, trennen. Zeiten in ms.
#pragma once

#include "../decoder/supersense.h"
#include "transport.h"

namespace conn {

enum class Outcome : uint8_t { None, Ok, NotHeard, ConnectFailed, NoData, Invalid, NoValue, Rejected };
const char *outcome_name(Outcome outcome);

// Beide Grenzen zählen ab dem Start der Abfrage. connect_ms: bis "Connected",
// also mit Dienstsuche und Abonnieren; total_ms: die ganze Abfrage.
struct Limits {
    uint32_t connect_ms, total_ms;
};
constexpr uint32_t kTimerConnectMs = 10000, kAwakeConnectMs = 15000;
constexpr uint32_t kTimerTotalMs = 25000, kAwakeTotalMs = 75000;
// Supervolt bekommen auch wach nur die kurze Gesamtzeit.
constexpr Limits limits(Device device, bool timer)
{
    return {timer ? kTimerConnectMs : kAwakeConnectMs,
            timer || device == Device::Sx100 ? kTimerTotalMs : kAwakeTotalMs};
}
constexpr uint32_t kResendMs = 3000;   // Supervolt: Lesebefehl wiederholen
constexpr uint32_t kStaleMs = 1000;    // so lange kein Stück: angefangenen Rahmen verwerfen
constexpr uint32_t kWakeAfterMs = 1000;  // SuperSense: Befehl nach dem Verbinden

struct Result {
    Device device = Device::SuperSense;
    Outcome outcome = Outcome::None;
    bool notified = false;            // SuperSense: gemeldet statt gelesen
    supersense::Reading level{};      // Wert 2 bis 4 nur fürs Log
    // SuperSense, nur fürs Log: der gelesene Wert, Sekunden zwischen Weckbefehl und
    // Meldung und die letzte Meldung von vor dem Weckbefehl.
    bool has_read = false, early = false, early_valid = false;
    supersense::Reading read{}, early_level{};
    uint32_t after_wake_ms = 0;
    jbd::Reading battery{};
    uint32_t duration_ms = 0;
};

class Query {
public:
    void start(Transport &transport, Device device, const Mac &mac, uint8_t addr_type, uint32_t now_ms,
               Limits limits);
    bool active() const { return transport_ != nullptr; }
    // true genau einmal, wenn die Abfrage fertig ist; dann ist getrennt worden.
    bool poll(uint32_t now_ms, Result &out);
    void abort();

private:
    void on_data(const Event &event, uint32_t now_ms);
    void on_frame_data(const Event &event, uint32_t now_ms, bool &complete);
    void send_read(uint32_t now_ms);
    bool finish(Outcome outcome, uint32_t now_ms, Result &out);
    bool give_up(uint32_t now_ms, Result &out);

    Transport *transport_ = nullptr;
    Result result_{};
    jbd::Assembler frame_;
    bool connected_ = false, sent_ = false;
    bool has_notify_ = false, invalid_ = false;
    supersense::Reading notify_{};
    Limits limits_{};  // total_ms 0: der Aufbau ließ sich nicht starten
    uint32_t start_ms_ = 0, connected_ms_ = 0, sent_ms_ = 0, chunk_ms_ = 0;
};

}  // namespace conn
