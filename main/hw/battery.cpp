#include "battery.h"

#include <cstdint>

#include "pin_config.h"
#include "power/battery.h"

namespace {

constexpr int kTimeoutMs = 100;
constexpr uint8_t kRemainingCapacity = 0x10, kStateOfCharge = 0x2C, kDesignCapacity = 0x3C;

i2c_master_dev_handle_t s_device = nullptr;

int read_word(uint8_t reg)
{
    uint8_t raw[2] = {};
    if (s_device == nullptr ||
        i2c_master_transmit_receive(s_device, &reg, 1, raw, sizeof(raw), kTimeoutMs) != ESP_OK) {
        return -1;
    }
    return raw[0] | raw[1] << 8;
}

}  // namespace

esp_err_t battery_init(i2c_master_bus_handle_t bus)
{
    i2c_device_config_t config = {};
    config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    config.device_address = BQ27220_I2C_ADDR;
    config.scl_speed_hz = 400000;
    return i2c_master_bus_add_device(bus, &config, &s_device);
}

BatteryState battery_read()
{
    BatteryState state;
    const int soc = read_word(kStateOfCharge);
    const int design = read_word(kDesignCapacity);
    const int remaining = read_word(kRemainingCapacity);
    state.percent = battery_shown_percent(soc, design, remaining);
    // Beim Profil mit 7500 ist der Rohwert bereits in Zehntel-mAh.
    if (remaining >= 0 && remaining != 0xffff) state.mah_x10 = design == 7500 ? remaining : remaining * 10;
    return state;
}
