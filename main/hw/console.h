#pragma once

#include "esp_err.h"

#include <string>

#include "settings/clock.h"

// Serielle Konsole mit den Befehlen "zeit", "schlaf" und "verlauf". report und
// history liefern die Ausgaben von "schlaf" und "verlauf", time die von "zeit".
// set_time bekommt die Ortszeit; false: nicht gestellt.
esp_err_t console_start(std::string (*report)(), std::string (*history)(), std::string (*time)(),
                        bool (*set_time)(const DateTime &local));
