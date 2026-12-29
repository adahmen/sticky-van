#include "sleep_mode.h"

#include <cstdio>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "pin_config.h"
#include "soc/esp32s3/rtc.h"  // esp_rtc_get_time_us

namespace {

RTC_NOINIT_ATTR PersistState s_state;

constexpr gpio_num_t pin(int number) { return static_cast<gpio_num_t>(number); }

void hold_output(int number, int level)
{
    gpio_hold_dis(pin(number));
    gpio_set_direction(pin(number), GPIO_MODE_OUTPUT);
    gpio_set_level(pin(number), level);
    ESP_ERROR_CHECK(gpio_hold_en(pin(number)));
}

}  // namespace

Wake sleep_wake_cause()
{
    switch (esp_sleep_get_wakeup_cause()) {
    case ESP_SLEEP_WAKEUP_TIMER: return Wake::Timer;
    case ESP_SLEEP_WAKEUP_EXT1: return Wake::Button;
    default: return Wake::Cold;
    }
}

PersistState &sleep_state() { return s_state; }

uint32_t sleep_now_s() { return static_cast<uint32_t>(esp_rtc_get_time_us() / 1000000); }

void sleep_wait_ai_release()
{
    while (gpio_get_level(pin(PIN_POWER_BTN)) == 0) {
        if (esp_task_wdt_status(nullptr) == ESP_OK) esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    vTaskDelay(pdMS_TO_TICKS(60));
}

void sleep_enter(uint32_t seconds)
{
    sleep_wait_ai_release();
    hold_output(PIN_POWER_HOLD, 1);
    hold_output(PIN_POWER_LOCK, 1);
    hold_output(PIN_EPD_EN, 1);  // Panel bleibt versorgt, im eigenen Deep Sleep
    hold_output(PIN_TOUCH_EN, 0);
    hold_output(PIN_TOUCH_RST, 0);
    hold_output(PIN_MIC_EN, 0);
    hold_output(PIN_SD_EN, 0);
    hold_output(PIN_BUZZER, 0);
    hold_output(PIN_BAT_CHG_EN, 0);  // low = Laden frei, auch im Schlaf

    gpio_hold_dis(pin(PIN_POWER_BTN));
    gpio_set_direction(pin(PIN_POWER_BTN), GPIO_MODE_INPUT);
    gpio_pullup_en(pin(PIN_POWER_BTN));
    gpio_pulldown_dis(pin(PIN_POWER_BTN));
    gpio_hold_en(pin(PIN_POWER_BTN));

    ESP_ERROR_CHECK(esp_sleep_enable_ext1_wakeup_io(1ULL << PIN_POWER_BTN, ESP_EXT1_WAKEUP_ANY_LOW));
    ESP_ERROR_CHECK(esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(seconds) * 1000000));
    gpio_deep_sleep_hold_en();

    ESP_LOGI("sleep", "Tiefschlaf für %u s", static_cast<unsigned>(seconds));
    std::fflush(stdout);
    uart_wait_tx_idle_polling(UART_NUM_0);
    esp_deep_sleep_start();
}
