// Testmodus: vollständige Werbepakete erfundener Geräte.
#pragma once

#include <vector>

#include "../decoder/victron.h"
#include "../settings/settings.h"

namespace sim {

// ÖFFENTLICHER TESTSCHLÜSSEL aus tests/test_battery_monitor.py von
// github.com/keshavdv/victron-ble (gemeinfrei). Kein Schlüssel eines echten Geräts.
extern const victron::Key kPublicTestKey;

struct Packet {
    Mac mac;  // erfunden (lokal verwaltet)
    std::vector<uint8_t> data;
    int rssi;
};

// Ein Mopeka Standard, zwei Ruuvis (21 und 3 Grad), ein SensorBlue (12,5
// Grad), ein SmartShunt, ein SuperSense und zwei SX100; counter wie beim Gerät.
std::vector<Packet> packets(uint16_t counter);

}  // namespace sim
