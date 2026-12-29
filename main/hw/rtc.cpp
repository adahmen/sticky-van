// Angepasst aus sticky_rtc.cpp (Seeed, MIT), ohne Setzen einer Demo-Zeit.
#include "rtc.h"

#include <cstdint>

#include "history/history.h"
#include "pin_config.h"

namespace {

constexpr int kTimeoutMs = 100;
constexpr uint8_t kTimeRegister = 0x02;
constexpr uint8_t kLowVoltageFlag = 0x80;

i2c_master_dev_handle_t s_device = nullptr;

bool valid_bcd(uint8_t v) { return (v & 0x0F) <= 9 && (v >> 4) <= 9; }
int from_bcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
uint8_t to_bcd(int v) { return static_cast<uint8_t>((v / 10) << 4 | (v % 10)); }

}  // namespace

esp_err_t rtc_init(i2c_master_bus_handle_t bus)
{
    i2c_device_config_t config = {};
    config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    config.device_address = PCF8563_I2C_ADDR;
    config.scl_speed_hz = 400000;
    return i2c_master_bus_add_device(bus, &config, &s_device);
}

esp_err_t rtc_read(DateTime &out)
{
    if (s_device == nullptr) return ESP_ERR_INVALID_STATE;
    uint8_t raw[7] = {};
    const esp_err_t result =
        i2c_master_transmit_receive(s_device, &kTimeRegister, 1, raw, sizeof(raw), kTimeoutMs);
    if (result != ESP_OK) return result;
    if (raw[0] & kLowVoltageFlag) return ESP_ERR_INVALID_STATE;

    const uint8_t fields[] = {uint8_t(raw[0] & 0x7F), uint8_t(raw[1] & 0x7F), uint8_t(raw[2] & 0x3F),
                              uint8_t(raw[3] & 0x3F), uint8_t(raw[5] & 0x1F), raw[6]};
    for (uint8_t field : fields) {
        if (!valid_bcd(field)) return ESP_ERR_INVALID_RESPONSE;
    }
    const DateTime value{2000 + from_bcd(fields[5]), from_bcd(fields[4]), from_bcd(fields[3]),
                         from_bcd(fields[2]), from_bcd(fields[1]), from_bcd(fields[0])};
    if ((raw[5] & 0x80) || !datetime_valid(value)) return ESP_ERR_INVALID_RESPONSE;
    out = value;
    return ESP_OK;
}

esp_err_t rtc_write(const DateTime &v)
{
    if (s_device == nullptr) return ESP_ERR_INVALID_STATE;
    // Sekunden mit Bit 7 = 0 löschen das Unterspannungs-Flag.
    const uint8_t payload[] = {kTimeRegister, to_bcd(v.second), to_bcd(v.minute), to_bcd(v.hour),
                               to_bcd(v.day), uint8_t(weekday(v)), to_bcd(v.month),
                               to_bcd(v.year - 2000)};
    const esp_err_t result = i2c_master_transmit(s_device, payload, sizeof(payload), kTimeoutMs);
    if (result != ESP_OK) return result;
    DateTime check{};
    const esp_err_t read = rtc_read(check);
    if (read != ESP_OK) return read;
    const long long off = static_cast<long long>(local_seconds(check)) - static_cast<long long>(local_seconds(v));
    return off >= -2 && off <= 2 ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}
