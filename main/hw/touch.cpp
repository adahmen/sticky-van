// Angepasst aus sticky_touch.cpp (Seeed, MIT): Antippen statt Wischen, Hochformat.
#include "touch.h"

#include <algorithm>
#include <cstdlib>

#include "config.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "events.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gt911.h"
#include "pin_config.h"
#include "ui/orientation.h"

namespace {

constexpr char kTag[] = "touch";
constexpr uint16_t kSensorWidth = 800, kSensorHeight = 480;
constexpr int kTapTolerance = 30;

i2c_master_bus_handle_t s_bus = nullptr;
GT911 s_controller;

int scale(int value, int source_max, int target_max)
{
    return (std::min(value, source_max) * target_max + source_max / 2) / source_max;
}

// Rohwerte -> Seeeds Hochformat -> Panel -> unser Hochformat (mit Drehung).
void transform(uint16_t raw_x, uint16_t raw_y, int &px, int &py)
{
    const int natural_x = scale(raw_x, kSensorWidth, orientation::kWidth - 1);
    const int natural_y = scale(kSensorHeight - std::min<int>(raw_y, kSensorHeight),
                                kSensorHeight, orientation::kHeight - 1);
    int x, y;
    orientation::to_panel(natural_x, natural_y, false, x, y);
    orientation::to_portrait(x, y, config::kDrehen180, px, py);
}

void touch_task(void *)
{
    bool touching = false, moved = false;
    int start_x = 0, start_y = 0;
    int64_t start_us = 0;
    TickType_t next = xTaskGetTickCount();
    while (true) {
        GTPoint point = {};
        const int8_t count = s_controller.read_points(&point, 1);
        if (count > 0) {
            int x, y;
            transform(point.x, point.y, x, y);
            if (!touching) {
                touching = true;
                moved = false;
                start_x = x;
                start_y = y;
                start_us = esp_timer_get_time();
            } else if (std::abs(x - start_x) > kTapTolerance || std::abs(y - start_y) > kTapTolerance) {
                moved = true;
            }
        } else if (count == 0 && touching) {
            touching = false;
            if (!moved) {
                ESP_LOGI(kTag, "Antippen bei %d,%d", start_x, start_y);
                post_event(EventType::Tap, start_x, start_y, start_us);
            }
        } else if (count != GT911::kNoUpdate && count < 0) {
            ESP_LOGW(kTag, "GT911 Lesefehler");
            touching = false;
        }
        vTaskDelayUntil(&next, pdMS_TO_TICKS(30));
    }
}

}  // namespace

esp_err_t touch_init()
{
    gpio_config_t power = {};
    power.pin_bit_mask = 1ULL << PIN_TOUCH_EN;
    power.mode = GPIO_MODE_OUTPUT;
    esp_err_t result = gpio_config(&power);
    if (result != ESP_OK) return result;
    gpio_set_level(static_cast<gpio_num_t>(PIN_TOUCH_EN), 1);
    vTaskDelay(pdMS_TO_TICKS(250));

    i2c_master_bus_config_t bus = {};
    bus.i2c_port = I2C_NUM_0;
    bus.sda_io_num = static_cast<gpio_num_t>(PIN_TOUCH_SDA);
    bus.scl_io_num = static_cast<gpio_num_t>(PIN_TOUCH_SCL);
    bus.clk_source = I2C_CLK_SRC_DEFAULT;
    bus.glitch_ignore_cnt = 7;
    bus.flags.enable_internal_pullup = 1;
    result = i2c_new_master_bus(&bus, &s_bus);
    if (result != ESP_OK) return result;

    if (!s_controller.begin(PIN_TOUCH_INT, PIN_TOUCH_RST, kSensorWidth, kSensorHeight, s_bus)) {
        ESP_LOGE(kTag, "GT911 Start fehlgeschlagen");
        s_controller.deinit();
        return ESP_FAIL;
    }
    return xTaskCreate(touch_task, "touch", 4096, nullptr, 5, nullptr) == pdPASS
        ? ESP_OK : ESP_ERR_NO_MEM;
}
