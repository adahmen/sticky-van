#include "sim.h"

#include <cmath>
#include <cstring>

#include "../decoder/ruuvi.h"
#include "../decoder/sensorblue.h"
#include "../link/uuids.h"
#include "link_sim.h"

namespace sim {

const victron::Key kPublicTestKey = {0xaf, 0xf4, 0xd0, 0x99, 0x5b, 0x7d, 0x1e, 0x17,
                                     0x6c, 0x0c, 0x33, 0xec, 0xb9, 0xe7, 0x0d, 0xcd};

namespace {

// Flags und ein Feld mit Herstellerdaten.
std::vector<uint8_t> advertisement(uint16_t company, const std::vector<uint8_t> &payload)
{
    std::vector<uint8_t> data{2, 0x01, 0x06, static_cast<uint8_t>(payload.size() + 3), 0xFF,
                              static_cast<uint8_t>(company), static_cast<uint8_t>(company >> 8)};
    data.insert(data.end(), payload.begin(), payload.end());
    return data;
}

std::vector<uint8_t> ruuvi_payload(const Mac &mac, float celsius, float humidity, int millivolt,
                                   uint16_t sequence)
{
    std::vector<uint8_t> p(ruuvi::kPayloadLength, 0);
    const auto word = [&p](int at, long value) {
        p[at] = static_cast<uint8_t>(value >> 8);
        p[at + 1] = static_cast<uint8_t>(value);
    };
    p[0] = ruuvi::kFormat;
    word(1, std::lround(celsius / 0.005f));
    word(3, std::lround(humidity / 0.0025f));
    word(5, 50000);  // Luftdruck
    word(13, (millivolt - 1600) << 5 | 22);
    word(16, sequence);
    for (int i = 0; i < 6; ++i) p[18 + i] = mac[i];
    return p;
}

// ORIA und baugleiche: Dienst 0xFFF0 und 18 Byte, Werte in 1/16.
std::vector<uint8_t> sensorblue_advert(const Mac &mac, float celsius, float humidity, int millivolt,
                                       uint32_t seconds)
{
    std::vector<uint8_t> data{2, 0x01, 0x06, 3, 0x02, 0xF0, 0xFF, sensorblue::kPayloadLength + 3, 0xFF,
                              0x11, 0x00, 0, 0};
    for (int i = 0; i < 6; ++i) data.push_back(mac[5 - i]);
    const auto word = [&data](long value) {
        data.push_back(static_cast<uint8_t>(value));
        data.push_back(static_cast<uint8_t>(value >> 8));
    };
    word(millivolt);
    word(std::lround(celsius * 16));
    word(std::lround(humidity * 16));
    word(seconds & 0xFFFF);
    word(seconds >> 16);
    return data;
}

// Batteriemonitor: 87 %, 13,28 V, -4,2 A, Starter 12,7 V, 41 Std.
std::vector<uint8_t> shunt_payload(uint16_t counter)
{
    uint8_t record[victron::kCipherMin] = {};
    size_t at = 0;
    const auto put = [&](uint32_t value, int bits) {
        for (int i = 0; i < bits; ++i, ++at) {
            if (value >> i & 1) record[at / 8] |= static_cast<uint8_t>(1u << (at % 8));
        }
    };
    put(41 * 60, 16);
    put(1328, 16);
    put(0, 16);    // kein Alarm
    put(1270, 16); // Starterspannung
    put(0, 2);     // Aux-Art: Starter
    put(static_cast<uint32_t>(-4200) & 0x3FFFFF, 22);
    put(130, 20);  // 13,0 Ah verbraucht
    put(870, 10);
    victron::crypt(kPublicTestKey, counter, record, sizeof(record));
    std::vector<uint8_t> p{0x10, 0x02, 0x89, 0xa3, victron::kBatteryMonitor,
                           static_cast<uint8_t>(counter), static_cast<uint8_t>(counter >> 8),
                           kPublicTestKey[0]};
    p.insert(p.end(), record, record + sizeof(record));
    return p;
}

// SuperSense: im Werbepaket nur der Service, der Name erst in der Scan-Antwort.
std::vector<uint8_t> service_advert()
{
    std::vector<uint8_t> data{2, 0x01, 0x06, 17, 0x07};
    data.insert(data.end(), conn::kSuperSenseService.bytes, conn::kSuperSenseService.bytes + 16);
    return data;
}

std::vector<uint8_t> name_field(const char *name)
{
    std::vector<uint8_t> data{static_cast<uint8_t>(std::strlen(name) + 1), 0x09};
    data.insert(data.end(), name, name + std::strlen(name));
    return data;
}

const Mac kGasMac{0x02, 0, 0, 0, 0xD0, 0x5E};

// Mopeka Standard: ganzes Paket wie vom Sensor (31 Byte). Ein Echo nach 22
// Zeitschritten (rund 18 cm), 91 % Sensorbatterie, etwa 11 Grad.
std::vector<uint8_t> mopeka_standard()
{
    std::vector<uint8_t> data{26, 0xFF, 0x0D, 0x00, 0x00, 0x02, 165, 31};
    const uint16_t echo = 21 | 25 << 5;  // Zeit 21 (+1), Stärke 25
    data.insert(data.end(), {uint8_t(echo & 0xFF), uint8_t(echo >> 8)});
    data.resize(4 + 23, 0);
    data.insert(data.end(), {3, 0x02, 0xA0, 0xAD});
    return data;
}

}  // namespace

std::vector<Packet> packets(uint16_t counter)
{
    const Mac warm{0x02, 0, 0, 0, 0x4C, 0x1E}, cold{0x02, 0, 0, 0, 0xB7, 0x2A},
        shunt{0x02, 0, 0, 0, 0x7D, 0x30}, blue{0x02, 0, 0, 0, 0x22, 0x33};
    return {
        {warm, advertisement(ruuvi::kCompanyId, ruuvi_payload(warm, 21.0f, 45, 2980, counter)), -55},
        {cold, advertisement(ruuvi::kCompanyId, ruuvi_payload(cold, 3.0f, 81, 2977, counter)), -67},
        {shunt, advertisement(victron::kCompanyId, shunt_payload(counter)), -58},
        {blue, sensorblue_advert(blue, 12.5f, 60, 3010, counter), -73},
        {kWaterMac, service_advert(), -57},
        {kWaterMac, name_field("SSBT1A2B"), -57},
        {kBatteryMacA, name_field("SX100-A"), -56},
        {kBatteryMacB, name_field("SX100-B"), -59},
        {kGasMac, mopeka_standard(), -61},  // am Ende: Tests zählen die Plätze
    };
}

}  // namespace sim
