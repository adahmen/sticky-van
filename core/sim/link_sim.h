// Testmodus: vorgespielte GATT-Verbindungen. Ersetzt nur den Funk; die Rohdaten
// laufen durch denselben Ablauf und dieselben Decoder wie bei echten Geräten.
#pragma once

#include <deque>
#include <vector>

#include "../link/transport.h"

namespace sim {

// Second: die Supervolt antwortet erst auf den zweiten Lesebefehl.
// Nur SuperSense: ReadOnly: keine Meldung; Early: Meldung mit anderem Wert vor
// dem Weckbefehl, danach keine; Rejected: Weckbefehl abgelehnt.
enum class Fault : uint8_t { Ok, SecondValue, ConnectFail, NoData, Invalid, Slow, Drop, Second, ReadOnly, Early, Rejected };

// Erfundene Geräte (lokal verwaltete Adressen).
extern const Mac kWaterMac, kBatteryMacA, kBatteryMacB;

// Antwortrahmen der Grunddaten, wie ihn eine SX100 senden würde.
std::vector<uint8_t> jbd_frame(int soc, float volt, float current_a, float temp_c);

class LinkSim : public conn::Transport {
public:
    Fault water = Fault::Ok, battery = Fault::Ok;
    uint16_t raw = 1802;
    std::vector<conn::Command> sent;  // für die Tests
    int connects = 0;

    bool connect(conn::Device device, const Mac &mac, uint8_t addr_type, uint32_t connect_ms,
                 uint32_t now_ms) override;
    bool read_level(uint32_t now_ms) override;
    bool send(conn::Command command, uint32_t now_ms) override;
    void disconnect() override { queue_.clear(); }
    bool ready() const override { return true; }
    bool idle() const override { return true; }
    bool poll(conn::Event &event, uint32_t now_ms) override;

private:
    struct Pending {
        uint32_t at_ms;
        conn::Event event;
    };
    void push(uint32_t at_ms, conn::Event::Type type, const std::vector<uint8_t> &data = {},
              bool from_read = false);
    std::vector<uint8_t> level_bytes(uint16_t value) const;
    Fault fault() const { return device_ == conn::Device::SuperSense ? water : battery; }

    std::deque<Pending> queue_;
    conn::Device device_ = conn::Device::SuperSense;
    Mac mac_{};
    int sends_ = 0;  // Befehle in dieser Verbindung
};

}  // namespace sim
