#include "selftest.h"

#include <cmath>

#include "../decoder/victron.h"
#include "../portal/portal.h"
#include "../sim/sim.h"

namespace {

bool near(float a, float b) { return std::fabs(a - b) < 0.001f; }

// Paket aus tests/test_battery_monitor.py von github.com/keshavdv/victron-ble (gemeinfrei).
constexpr uint8_t kKnown[] = {0x10, 0x02, 0x89, 0xa3, 0x02, 0xb0, 0x40, 0xaf, 0x92, 0x5d, 0x09, 0xa4,
                              0xd8, 0x9a, 0xa0, 0x12, 0x8b, 0xde, 0xf4, 0x8c, 0x62, 0x98, 0xa9};

std::string hex_text(const victron::Key &key)
{
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string out;
    for (uint8_t byte : key) {
        out += kDigits[byte >> 4];
        out += kDigits[byte & 15];
    }
    return out;
}

// HTTP-Text, Schlüssel lesen, Entscheidung: wie bei der Eingabe am Handy.
victron::Verdict submit(const std::string &body, const sim::Packet &newer, const sim::Packet &older,
                        victron::Reading &reading)
{
    std::string text;
    victron::Key key{};
    if (!portal::form_value(body, "key", text) || portal::parse_key(text, key) != portal::KeyError::None) {
        return victron::Verdict::NoPacket;
    }
    const Advert packets[] = {parse_advert(newer.data.data(), newer.data.size()),
                              parse_advert(older.data.data(), older.data.size())};
    uint8_t key_first = 0;
    return victron::judge(packets, 2, key, reading, key_first);
}

}  // namespace

std::string selftest_run(const char *where, bool &ok)
{
    std::string out;
    const auto check = [&](const std::string &what, bool passed) {
        out += std::string("selbsttest ") + where + ": " + what + (passed ? ": ok\n" : ": FEHLER\n");
        ok = ok && passed;
    };

    Advert advert;
    advert.company = victron::kCompanyId;
    advert.payload = kKnown;
    advert.length = sizeof(kKnown);
    victron::Reading r{};
    const victron::Result known = victron::decode(advert, sim::kPublicTestKey, r);
    check("bekanntes Paket (12,53 V, 0 A, 50,0 %, -50 Ah)",
          known == victron::Result::Ok && near(r.voltage, 12.53f) && r.current_a == 0 && near(r.soc, 50.0f) &&
              near(r.consumed_ah, -50.0f));

    // Testmodus-Pakete mit vielen Zählern über den Weg der Handy-Eingabe.
    constexpr int kPairs = 300;
    const std::string body = "key=" + hex_text(sim::kPublicTestKey);
    std::string typo = body;
    typo.back() = typo.back() == '0' ? '1' : '0';
    int accepted = 0, rejected = 0;
    sim::Packet older = sim::packets(0)[2];
    for (int counter = 1; counter <= kPairs; ++counter) {
        const sim::Packet newer = sim::packets(static_cast<uint16_t>(counter))[2];
        accepted += submit(body, newer, older, r) == victron::Verdict::Ok && near(r.voltage, 13.28f) &&
                    near(r.soc, 87.0f) && near(r.current_a, -4.2f);
        rejected += submit(typo, newer, older, r) == victron::Verdict::Implausible;
        older = newer;
    }
    check("richtiger Schlüssel angenommen " + std::to_string(accepted) + "/" + std::to_string(kPairs),
          accepted == kPairs);
    check("Tippfehler abgelehnt " + std::to_string(rejected) + "/" + std::to_string(kPairs), rejected == kPairs);
    return out;
}
