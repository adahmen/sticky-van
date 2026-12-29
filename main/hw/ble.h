// BLE-Stack und Mithören der Werbepakete; Verbindungen: gatt.h.
#pragma once

#include <cstddef>

#include "settings/settings.h"

using AdvertHandler = void (*)(const Mac &mac, const uint8_t *data, size_t length, int rssi,
                               uint8_t addr_type);

void ble_start(AdvertHandler handler);
// Passiv scannen; aktiv nur, wenn die Suche sonst nichts findet. Startet auch
// einen beendeten Scan neu.
void ble_set_active(bool active);
// Vor dem Tiefschlaf und vor dem eigenen WLAN; trennt auch eine Verbindung.
void ble_stop();
// Für gatt.cpp: Stack bereit (own: eigener Adresstyp) und Scan anhalten.
bool ble_ready(uint8_t &own);
void ble_scan_cancel();
