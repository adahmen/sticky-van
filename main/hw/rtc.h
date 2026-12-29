#pragma once

#include "driver/i2c_master.h"
#include "esp_err.h"
#include "settings/clock.h"

esp_err_t rtc_init(i2c_master_bus_handle_t bus);
// Fehler, wenn die Zeit ungültig ist (z. B. nach leerem Akku).
esp_err_t rtc_read(DateTime &out);
esp_err_t rtc_write(const DateTime &value);
