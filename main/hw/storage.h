#pragma once

#include "power/state.h"
#include "decoder/victron.h"
#include "settings/settings.h"
#include "settings/zone.h"

// has_key und key: Schlüssel des zugeordneten SmartShunt.
void storage_init(Settings &out, bool &has_key, victron::Key &key);
// Ohne zugeordneten SmartShunt wird der Schlüssel gelöscht.
void storage_save(const Settings &settings, bool has_key, const victron::Key &key);
// Zeitzone und Datum des Stellens; ohne Eintrag bleibt out unverändert.
void storage_load_clock(ClockInfo &out);
bool storage_save_clock(const ClockInfo &info);
// Gesicherte Fassung des Zyklusprotokolls.
void storage_save_log(const CycleLog &log);
bool storage_load_log(CycleLog &log);
