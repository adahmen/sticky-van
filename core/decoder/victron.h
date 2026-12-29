// Victron "Instant Readout" eines Batteriemonitors (SmartShunt), AES-128-CTR.
// Referenz: github.com/keshavdv/victron-ble
#pragma once

#include <array>

#include "advert.h"

namespace victron {

constexpr uint16_t kCompanyId = 0x02E1;
constexpr uint8_t kBatteryMonitor = 0x02;  // Datensatztyp
constexpr size_t kHeaderBytes = 8;
constexpr size_t kCipherMin = 15, kCipherMax = 16;
constexpr size_t kPayloadMax = kHeaderBytes + kCipherMax;

using Key = std::array<uint8_t, 16>;

struct Header {
    uint16_t model;
    uint8_t record;
    uint16_t counter;
    uint8_t key_first;
};

enum class Aux : uint8_t { Starter = 0, Midpoint = 1, Temperature = 2, Off = 3, Unknown = 0xFF };

// Ohne Initialwerte: liegt auch im uninitialisierten RTC-Speicher.
struct Reading {
    bool has_ttg, has_voltage, has_starter, has_current, has_soc;
    Aux aux;
    uint16_t ttg_min;
    uint16_t alarm;
    float voltage;
    float starter;  // nur bei Aux::Starter
    float current_a;
    float consumed_ah;  // nicht angezeigt
    float soc;          // %
};

enum class Result { Ok, NotVictron, OtherRecord, TooShort, WrongKey, Implausible };

// Kopf eines Instant-Readout-Pakets; false bei anderen Paketen.
bool parse_header(const Advert &advert, Header &out);
// Ver- und Entschlüsseln (CTR ist symmetrisch); Zähler mit dem niedrigsten Byte zuerst.
void crypt(const Key &key, uint16_t counter, uint8_t *data, size_t length);
// Entschlüsselte Bytes eines Batteriemonitors (mindestens kCipherMin).
Reading parse_record(const uint8_t *data, size_t length);
bool plausible(const Reading &reading);
Result decode(const Advert &advert, const Key &key, Reading &out);

// Pakete mit verschiedenem Zähler, die für die Schlüsselprüfung nötig sind.
constexpr int kCheckPackets = 2;
constexpr float kCheckVoltSpread = 1.0f;

// NeedMore: bisher passt alles, aber es fehlt ein zweites Paket.
// single: kein zweites mehr abwarten, ein passendes Paket genügt. Manche
// Geräte ändern den Zähler selten.
enum class Verdict { Ok, NeedMore, NoPacket, WrongKey, Implausible, TooShort };
// Prüft einen neu eingegebenen Schlüssel. packets: verschiedene Zähler, das
// neueste zuerst. key_first: erstes Byte laut Paket (offen lesbar).
// newest: Werte des neuesten Pakets, nur bei Ok.
Verdict judge(const Advert *packets, int count, const Key &key, Reading &newest, uint8_t &key_first,
              bool single = false);

}  // namespace victron
