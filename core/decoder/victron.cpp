#include "victron.h"

#include <algorithm>
#include <cstring>

#include "mbedtls/aes.h"

namespace victron {
namespace {

// Liest Bitfelder ab dem niedrigsten Bit.
struct Bits {
    const uint8_t *data;
    size_t length, at = 0;

    uint32_t take(int count)
    {
        uint32_t value = 0;
        for (int i = 0; i < count; ++i, ++at) {
            if (at / 8 < length && (data[at / 8] >> (at % 8) & 1)) value |= 1u << i;
        }
        return value;
    }
};

int32_t with_sign(uint32_t value, int bits)
{
    return static_cast<int32_t>(value << (32 - bits)) >> (32 - bits);
}

}  // namespace

bool parse_header(const Advert &advert, Header &out)
{
    if (advert.company != kCompanyId || advert.length < kHeaderBytes || advert.payload[0] != 0x10) {
        return false;
    }
    const uint8_t *d = advert.payload;
    out.model = static_cast<uint16_t>(d[2] | d[3] << 8);
    out.record = d[4];
    out.counter = static_cast<uint16_t>(d[5] | d[6] << 8);
    out.key_first = d[7];
    return true;
}

void crypt(const Key &key, uint16_t counter, uint8_t *data, size_t length)
{
    mbedtls_aes_context aes;
    mbedtls_aes_init(&aes);
    mbedtls_aes_setkey_enc(&aes, key.data(), 128);
    uint8_t nonce[16] = {static_cast<uint8_t>(counter), static_cast<uint8_t>(counter >> 8)};
    uint8_t stream[16] = {};
    size_t offset = 0;
    mbedtls_aes_crypt_ctr(&aes, length, &offset, nonce, stream, data, data);
    mbedtls_aes_free(&aes);
}

Reading parse_record(const uint8_t *data, size_t length)
{
    Bits bits{data, length};
    Reading r{};
    const uint32_t ttg = bits.take(16);
    const uint32_t voltage = bits.take(16);
    r.alarm = static_cast<uint16_t>(bits.take(16));
    const uint32_t aux = bits.take(16);
    r.aux = static_cast<Aux>(bits.take(2));
    const uint32_t current = bits.take(22);
    const uint32_t consumed = bits.take(20);
    const uint32_t soc = bits.take(10);

    r.has_ttg = ttg != 0xFFFF;
    r.ttg_min = static_cast<uint16_t>(ttg);
    r.has_voltage = voltage != 0x7FFF;
    r.voltage = with_sign(voltage, 16) / 100.0f;
    r.has_starter = r.aux == Aux::Starter && aux != 0x7FFF;
    r.starter = r.has_starter ? with_sign(aux, 16) / 100.0f : 0;
    r.has_current = current != 0x3FFFFF;
    r.current_a = with_sign(current, 22) / 1000.0f;
    r.consumed_ah = consumed == 0xFFFFF ? 0 : -(consumed / 10.0f);
    r.has_soc = soc != 0x3FF;
    r.soc = soc / 10.0f;
    return r;
}

// Ein falscher Schlüssel, dessen erstes Byte zufällig passt, ergibt Unsinn.
bool plausible(const Reading &r)
{
    return r.has_voltage && r.voltage >= 5.0f && r.voltage <= 70.0f && (!r.has_soc || r.soc <= 100.0f);
}

Result decode(const Advert &advert, const Key &key, Reading &out)
{
    Header header{};
    if (!parse_header(advert, header)) return Result::NotVictron;
    if (header.record != kBatteryMonitor) return Result::OtherRecord;
    if (advert.length < kHeaderBytes + kCipherMin) return Result::TooShort;
    if (header.key_first != key[0]) return Result::WrongKey;
    uint8_t data[kCipherMax] = {};
    const size_t length = std::min(advert.length - kHeaderBytes, kCipherMax);
    std::memcpy(data, advert.payload + kHeaderBytes, length);
    crypt(key, header.counter, data, length);
    const Reading reading = parse_record(data, length);
    if (!plausible(reading)) return Result::Implausible;
    out = reading;
    return Result::Ok;
}

Verdict judge(const Advert *packets, int count, const Key &key, Reading &newest, uint8_t &key_first,
              bool single)
{
    float low = 0, high = 0;
    int good = 0;
    Reading first{};
    for (int i = 0; i < count && i < kCheckPackets; ++i) {
        Header header{};
        if (parse_header(packets[i], header)) key_first = header.key_first;
        Reading reading{};
        switch (decode(packets[i], key, reading)) {
        case Result::Ok: break;
        case Result::WrongKey: return Verdict::WrongKey;
        case Result::TooShort: return Verdict::TooShort;
        default: return Verdict::Implausible;
        }
        low = good ? std::min(low, reading.voltage) : reading.voltage;
        high = good ? std::max(high, reading.voltage) : reading.voltage;
        if (good++ == 0) first = reading;
    }
    if (good == 0) return Verdict::NoPacket;
    if (high - low > kCheckVoltSpread) return Verdict::Implausible;
    if (good < kCheckPackets && !single) return Verdict::NeedMore;
    newest = first;
    return Verdict::Ok;
}

}  // namespace victron
