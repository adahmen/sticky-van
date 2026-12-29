// Fuel Gauge BQ27220: nur lesen. Das Profil des Gauge wird nie geschrieben.
#pragma once

#include "driver/i2c_master.h"
#include "esp_err.h"

struct BatteryState {
    int percent = -1;   // Anzeigewert, -1: nicht lesbar
    int mah_x10 = -1;   // Restladung in Zehntel-mAh, -1: unbekannt
};

esp_err_t battery_init(i2c_master_bus_handle_t bus);
BatteryState battery_read();
