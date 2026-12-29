// Angepasst aus peripherals/main/demo_power.cpp (Seeed, MIT), Modus "Off".
#include "power.h"

#include <initializer_list>

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "pin_config.h"

namespace {

constexpr gpio_num_t pin(int number) { return static_cast<gpio_num_t>(number); }

void wait_for_button_release()
{
    int released = 0;
    while (released < 3) {
        released = gpio_get_level(pin(PIN_BTN_OK)) != 0 && gpio_get_level(pin(PIN_BTN_UP)) != 0 &&
                   gpio_get_level(pin(PIN_BTN_DOWN)) != 0 ? released + 1 : 0;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

}  // namespace

void power_off()
{
    for (int output : {PIN_TOUCH_RST, PIN_TOUCH_EN, PIN_MIC_EN, PIN_SD_EN, PIN_EPD_EN}) {
        gpio_set_level(pin(output), 0);
        gpio_set_direction(pin(output), GPIO_MODE_OUTPUT);
    }
    wait_for_button_release();

    // Haltepegel wegnehmen und den Latch takten.
    gpio_hold_dis(pin(PIN_POWER_HOLD));
    gpio_hold_dis(pin(PIN_POWER_LOCK));
    gpio_set_level(pin(PIN_POWER_HOLD), 0);
    gpio_set_level(pin(PIN_POWER_LOCK), 0);
    esp_rom_delay_us(10);
    gpio_set_level(pin(PIN_POWER_LOCK), 1);
    esp_rom_delay_us(10);
    gpio_set_level(pin(PIN_POWER_LOCK), 0);
    vTaskDelay(pdMS_TO_TICKS(500));

    ESP_LOGW("power", "Noch versorgt (USB?), Neustart");
    wait_for_button_release();
    esp_restart();
}
