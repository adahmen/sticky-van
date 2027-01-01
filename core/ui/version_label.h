// Anzeigetext zur Firmware-Version aus der App-Beschreibung (git describe).
#pragma once

#include <string>

// "v0.9.0" -> "sticky-van v0.9.0"; ein Zwischenstand danach ("-3-g1a2b3c4",
// "-dirty") bekommt ein Plus; ohne vX.Y.Z "sticky-van Eigenbau".
std::string version_label(const std::string &version);
