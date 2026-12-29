// Eine GATT-Verbindung, echt (main/hw/gatt.cpp) oder vorgespielt (sim/).
// Es gibt absichtlich kein allgemeines Schreiben: nur die zwei Befehle unten.
#pragma once

#include <cstddef>
#include <cstdint>

#include "../decoder/jbd.h"
#include "../settings/settings.h"
#include "uuids.h"

namespace conn {

enum class Device : uint8_t { SuperSense, Sx100 };

enum class Command : uint8_t { SuperSenseWake, JbdReadBasicInfo };

// Wohin ein Befehl geschrieben wird. Der Füllstand des SuperSense ist kein Ziel.
enum class Target : uint8_t { SuperSenseCommand, JbdWrite };

struct CommandBytes {
    Target target;
    const uint8_t *data;
    size_t length;
};

constexpr uint8_t kSuperSenseWakeBytes[] = {0x0E, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06};

inline CommandBytes command_bytes(Command command)
{
    if (command == Command::SuperSenseWake) {
        return {Target::SuperSenseCommand, kSuperSenseWakeBytes, sizeof(kSuperSenseWakeBytes)};
    }
    return {Target::JbdWrite, jbd::kReadBasicInfo, sizeof(jbd::kReadBasicInfo)};
}

constexpr size_t kEventBytes = 256;

struct Event {
    // Connected: Merkmale gefunden und Meldungen abonniert.
    // Rejected: das Schreiben des SuperSense-Befehls ist gescheitert.
    enum Type : uint8_t { Connected, Failed, Data, Disconnected, Rejected } type;
    bool from_read;  // Data: gelesen statt gemeldet
    uint16_t length;
    uint8_t data[kEventBytes];
};

class Transport {
public:
    virtual ~Transport() = default;
    // connect_ms: so lange darf der Verbindungsaufbau dauern.
    virtual bool connect(Device device, const Mac &mac, uint8_t addr_type, uint32_t connect_ms,
                         uint32_t now_ms) = 0;
    virtual bool read_level(uint32_t now_ms) = 0;  // SuperSense: Füllstand lesen
    virtual bool send(Command command, uint32_t now_ms) = 0;
    virtual void disconnect() = 0;  // jederzeit erlaubt
    virtual bool ready() const = 0;  // Bluetooth läuft
    virtual bool idle() const = 0;   // bereit, getrennt, nichts läuft
    virtual bool poll(Event &event, uint32_t now_ms) = 0;
};

}  // namespace conn
