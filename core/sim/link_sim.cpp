#include "link_sim.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sim {

const Mac kWaterMac{0x02, 0, 0, 0, 0x1A, 0x2B}, kBatteryMacA{0x02, 0, 0, 0, 0x4E, 0x91},
    kBatteryMacB{0x02, 0, 0, 0, 0x4F, 0x07};

std::vector<uint8_t> jbd_frame(int soc, float volt, float current_a, float temp_c)
{
    std::vector<uint8_t> data(27, 0);
    const auto word = [&data](size_t at, long value) {
        data[at] = static_cast<uint8_t>(value >> 8);
        data[at + 1] = static_cast<uint8_t>(value);
    };
    word(0, std::lround(volt * 100));
    word(2, std::lround(current_a * 100));
    word(4, soc * 100);  // 100 Ah Nennkapazität
    word(6, 10000);
    data[19] = static_cast<uint8_t>(soc);
    data[20] = 3;  // beide MOSFETs an
    data[21] = 4;  // Zellen
    data[22] = 2;  // Fühler
    word(23, std::lround(temp_c * 10) + 2731);
    word(25, std::lround(temp_c * 10) + 2731);
    std::vector<uint8_t> frame{0xDD, 0x03, 0x00, static_cast<uint8_t>(data.size())};
    frame.insert(frame.end(), data.begin(), data.end());
    uint32_t sum = 0;
    for (size_t i = 2; i < frame.size(); ++i) sum += frame[i];
    const uint16_t check = static_cast<uint16_t>(0x10000 - sum);
    frame.insert(frame.end(), {static_cast<uint8_t>(check >> 8), static_cast<uint8_t>(check), 0x77});
    return frame;
}

void LinkSim::push(uint32_t at_ms, conn::Event::Type type, const std::vector<uint8_t> &data, bool from_read)
{
    Pending p{at_ms, {}};
    p.event.type = type;
    p.event.from_read = from_read;
    p.event.length = static_cast<uint16_t>(std::min(data.size(), conn::kEventBytes));
    if (p.event.length > 0) std::memcpy(p.event.data, data.data(), p.event.length);
    auto at = queue_.begin();
    while (at != queue_.end() && at->at_ms <= at_ms) ++at;
    queue_.insert(at, p);
}

std::vector<uint8_t> LinkSim::level_bytes(uint16_t value) const
{
    const auto bcd = [](uint16_t v, std::vector<uint8_t> &out) {
        out.push_back(static_cast<uint8_t>((v / 1000) << 4 | v / 100 % 10));
        out.push_back(static_cast<uint8_t>((v / 10 % 10) << 4 | v % 10));
    };
    const bool second = water == Fault::SecondValue;
    std::vector<uint8_t> out;
    bcd(value, out);
    for (uint16_t other : {second ? 215 : 9999, second ? 500 : 9999, second ? 1234 : 9999}) {
        bcd(static_cast<uint16_t>(other), out);
    }
    if (water == Fault::Invalid) out[1] = 0xAF;
    return out;
}

bool LinkSim::connect(conn::Device device, const Mac &mac, uint8_t, uint32_t, uint32_t now_ms)
{
    queue_.clear();
    device_ = device;
    mac_ = mac;
    sends_ = 0;
    ++connects;
    const bool known = device == conn::Device::SuperSense ? mac == kWaterMac
                                                          : mac == kBatteryMacA || mac == kBatteryMacB;
    if (!known || fault() == Fault::ConnectFail) push(now_ms + 1000, conn::Event::Failed);
    else push(now_ms + 400, conn::Event::Connected);
    return true;
}

bool LinkSim::read_level(uint32_t now_ms)
{
    if (water == Fault::NoData || water == Fault::Slow || water == Fault::Drop) return true;
    push(now_ms + 100, conn::Event::Data, level_bytes(raw), true);
    // Meldung vor dem Weckbefehl, mit abweichendem Wert.
    if (water == Fault::Early) push(now_ms + 300, conn::Event::Data, level_bytes(static_cast<uint16_t>(raw + 100)));
    return true;
}

bool LinkSim::send(conn::Command command, uint32_t now_ms)
{
    sent.push_back(command);
    const Fault f = fault();
    if (f == Fault::NoData || f == Fault::ReadOnly || f == Fault::Early) return true;
    if (f == Fault::Rejected) {
        push(now_ms + 100, conn::Event::Rejected);
        return true;
    }
    if (f == Fault::Second && command == conn::Command::JbdReadBasicInfo && ++sends_ == 1) return true;
    const uint32_t first = now_ms + (f == Fault::Slow ? 30000 : 300);
    if (command == conn::Command::SuperSenseWake) {
        std::vector<uint8_t> data = level_bytes(raw);
        if (f == Fault::Drop) {
            data.resize(4);
            push(first, conn::Event::Data, data);
            push(first + 100, conn::Event::Disconnected);
        } else {
            push(first, conn::Event::Data, data);
        }
        return true;
    }
    std::vector<uint8_t> frame = mac_ == kBatteryMacA ? jbd_frame(88, 13.29f, -2.1f, 14.0f)
                                                      : jbd_frame(76, 13.21f, -1.4f, 13.0f);
    if (f == Fault::Invalid) frame[frame.size() - 2] ^= 1;
    uint32_t at = first;
    for (size_t i = 0; i < frame.size(); i += 20, at += 50) {
        push(at, conn::Event::Data,
             std::vector<uint8_t>(frame.begin() + i, frame.begin() + std::min(i + 20, frame.size())));
        if (f == Fault::Drop) {
            push(at + 100, conn::Event::Disconnected);
            break;
        }
    }
    return true;
}

bool LinkSim::poll(conn::Event &event, uint32_t now_ms)
{
    if (queue_.empty() || queue_.front().at_ms > now_ms) return false;
    event = queue_.front().event;
    queue_.pop_front();
    return true;
}

}  // namespace sim
