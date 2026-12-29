// Alle einstellbaren Konstanten an einer Stelle.
#pragma once

#include <cstdint>

namespace config {

// Füllhöhe in mm bei leerer und voller Flasche, wie in der Mopeka-App. 11 kg nach
// der ESPHome-Tanktabelle (EUROPE_11KG), 5 kg aus einem Messpunkt der App abgeleitet.
constexpr float kLeerMm = 38.0f;
constexpr float kVoll11kgMm = 366.0f;
constexpr float kVoll5kgMm = 280.0f;
// Frischwassertank (bestimmt nur die Füllgrafik).
// Korrektur für den eingebauten Temperatursensor in Grad.
constexpr float kInnenKorrekturC = 0.0f;
// Im Wachbetrieb höchstens so oft messen.
constexpr uint32_t kInnenAbstandS = 60;

// Bild und Touch um 180 Grad drehen.
constexpr bool kDrehen180 = false;

// Signalstufen (dBm) für 4, 3 und 2 Balken.
constexpr int kRssi4 = -60;
constexpr int kRssi3 = -70;
constexpr int kRssi2 = -80;

// Zeiten in Sekunden.
// "--" nach dem 2,5-fachen Intervall, mindestens nach dieser Zeit.
constexpr uint32_t kKeinEmpfangMinS = 75 * 60;
// Länger hält eine offene Abfrage den Schlaf nicht auf.
constexpr uint32_t kAbfrageMaxS = 180;
constexpr uint32_t kOhneEingabeS = 60;         // zurück zur Übersicht
constexpr uint32_t kSucheS = 30;
constexpr uint32_t kListeAbstandS = 3;         // Live-Aktualisierung der Geräteliste
constexpr uint32_t kStartWartenS = 10;
constexpr uint32_t kAktivNachS = 10;           // Suche ohne Treffer: aktiv scannen
constexpr uint32_t kSchluesselSeiteS = 5 * 60; // so lange höchstens eigenes WLAN
constexpr uint32_t kSchluesselWartenS = 30;    // auf ein Paket zum Prüfen
constexpr uint32_t kPaketFrischS = 60;         // gemerktes Paket zählt als Empfang

// Schlafen im Akkubetrieb.
constexpr uint32_t kTimerScanS = 40;   // Scan nach Timer-Aufwachen
constexpr uint32_t kAiScanS = 10;      // zweites Bild nach AI spätestens dann
// Fehlt ein Sensor seit mehreren Zyklen, wird trotzdem so lange zugehört.
constexpr uint32_t kTimerMinS = 10;
constexpr uint32_t kTimerMaxS = 90;    // nach Timer-Aufwachen spätestens schlafen
constexpr int kZeichenVersuche = 3;    // für das Bild vor dem Schlafen

}  // namespace config
