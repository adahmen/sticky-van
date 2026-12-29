// Die echte Verbindung zu SuperSense und Supervolt (NimBLE, ein Gerät).
// Methoden nur aus der Hauptschleife aufrufen.
#pragma once

#include "link/query.h"

conn::Transport &gatt_transport();
// Eine Verbindung läuft oder wird noch abgebaut: der Scan ruht.
bool gatt_busy();
// Vor ble_stop(): trennen und kurz auf den Abbau warten.
void gatt_close();
