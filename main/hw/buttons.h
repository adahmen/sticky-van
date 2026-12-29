#pragma once

#include "esp_err.h"

// UP/DOWN blättern, AI kurz aktualisiert, AI 3 s halten schaltet aus.
esp_err_t buttons_init();

// Timer-Zyklus: nur die Taste AI zählt und meldet sofort EventType::Wake; der
// Druck löst sonst nichts aus. Vor buttons_init() setzen.
void buttons_set_background(bool background);
