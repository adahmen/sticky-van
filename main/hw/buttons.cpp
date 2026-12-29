// Angepasst aus sticky_buttons.cpp (Seeed, MIT).
#include "buttons.h"

#include <atomic>

#include "button_gpio.h"
#include "driver/gpio.h"
#include "events.h"
#include "iot_button.h"
#include "pin_config.h"

namespace {

constexpr uint16_t kLongPressMs = 3000;
constexpr uint16_t kShortPressMs = 180;

// Der Druck, mit dem eingeschaltet wurde, zählt nicht.
std::atomic<bool> s_ai_armed{false};
std::atomic<bool> s_ai_press_allowed{false};
std::atomic<bool> s_ai_long{false};
std::atomic<bool> s_background{false};

void ai_press(void *, void *)
{
    s_ai_press_allowed.store(s_ai_armed.load());
    s_ai_long.store(false);
    if (s_background.exchange(false)) {
        s_ai_press_allowed.store(false);
        post_event(EventType::Wake);
    }
}

// Kurz gedrückt zählt beim Loslassen. SINGLE_CLICK bliebe bei zwei schnellen
// Drücken aus, weil die Bibliothek daraus einen Doppelklick macht.
void ai_release(void *, void *)
{
    s_ai_armed.store(true);
    if (s_ai_press_allowed.load() && !s_ai_long.load()) post_event(EventType::Home);
}

void on_up(void *, void *) { if (!s_background.load()) post_event(EventType::Up); }
void on_down(void *, void *) { if (!s_background.load()) post_event(EventType::Down); }
void on_ai_long(void *, void *)
{
    s_ai_long.store(true);
    if (s_ai_press_allowed.load()) post_event(EventType::PowerOff);
}

esp_err_t create(int gpio, button_handle_t *handle)
{
    button_config_t config = {};
    config.long_press_time = kLongPressMs;
    config.short_press_time = kShortPressMs;
    button_gpio_config_t pin = {};
    pin.gpio_num = gpio;
    pin.active_level = 0;
    return iot_button_new_gpio_device(&config, &pin, handle);
}

esp_err_t on(button_handle_t handle, button_event_t event, button_cb_t callback)
{
    return iot_button_register_cb(handle, event, nullptr, callback, nullptr);
}

}  // namespace

void buttons_set_background(bool background) { s_background.store(background); }

esp_err_t buttons_init()
{
    button_handle_t up = nullptr, down = nullptr, ai = nullptr;
    esp_err_t result = create(PIN_BTN_UP, &up);
    if (result == ESP_OK) result = create(PIN_BTN_DOWN, &down);
    if (result == ESP_OK) result = create(PIN_BTN_OK, &ai);
    if (result != ESP_OK) return result;
    const bool released = gpio_get_level(static_cast<gpio_num_t>(PIN_BTN_OK)) != 0;
    s_ai_armed.store(released);
    s_ai_press_allowed.store(released);
    // Schon während des Starts gedrückt: zählt im Timer-Zyklus als Aufwecken.
    if (!released && s_background.exchange(false)) post_event(EventType::Wake);
    if ((result = on(up, BUTTON_SINGLE_CLICK, on_up)) != ESP_OK) return result;
    if ((result = on(down, BUTTON_SINGLE_CLICK, on_down)) != ESP_OK) return result;
    if ((result = on(ai, BUTTON_PRESS_DOWN, ai_press)) != ESP_OK) return result;
    if ((result = on(ai, BUTTON_PRESS_UP, ai_release)) != ESP_OK) return result;
    return on(ai, BUTTON_LONG_PRESS_START, on_ai_long);
}
