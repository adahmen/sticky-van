#pragma once

#include "esp_err.h"

// GT911 starten; ein kurzes Antippen erzeugt EventType::Tap in Hochformat-Koordinaten.
esp_err_t touch_init();
