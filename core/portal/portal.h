// Texte, Eingabeprüfung und Seiten der Einrichtung per Handy (ohne WLAN testbar).
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

#include "../decoder/victron.h"
#include "../settings/zone.h"
#include "../tank/calibration.h"

namespace portal {

constexpr char kSsid[] = "Sticky-Van";
constexpr char kAddress[] = "192.168.4.1";
constexpr size_t kMaxBody = 256;
constexpr size_t kPasswordLength = 10;
constexpr size_t kSuffixLength = 4;  // Zusatz am Namen, "Sticky-Van-7K3M"

enum class KeyError { None, Length, Characters };

// 32 Hex-Zeichen; Leerzeichen und Großbuchstaben sind erlaubt.
KeyError parse_key(const std::string &text, victron::Key &out);
std::string key_error_text(KeyError error, const std::string &text);
// Wert eines Felds aus "application/x-www-form-urlencoded".
bool form_value(const std::string &body, const char *name, std::string &out);

// Zufälliges Passwort ohne verwechselbare Zeichen (0/O, 1/I/L).
std::string make_password(const std::function<uint32_t()> &random);
// kSsid mit zufälligem Zusatz.
std::string make_ssid(const std::function<uint32_t()> &random);
// Inhalt des QR-Codes im üblichen WLAN-Format.
std::string wifi_qr_text(const std::string &ssid, const std::string &password);

// Warum ein Schlüssel nicht passt. key_first steht offen im Bluetooth-Paket.
std::string rejected_text(victron::Verdict verdict, uint8_t key_first);
// Die Seite fürs Handy. message: Fehlertext über dem Feld, leer ohne.
// Ein Schlüssel wird nie zurückgegeben.
std::string key_page(const std::string &message, const std::string &ssid);
// Inhalt der Tankform: t (Liter) und p0, p20 ... p100 (Rohwerte).
struct TankForm {
    int tank_l = 0;
    bool has_calibration = false;  // sonst nur die Tankgröße
    tank::Calibration calibration;
};
// Prüft alles selbst. Leer: gültig; sonst der Fehlertext für die Seite.
std::string parse_tank(const std::string &body, TankForm &out);
// sensor: Name des zugeordneten Sensors, für die Auswahl in der Datei.
std::string tank_page(const std::string &message, const std::string &sensor);
// Inhalt der Uhr-Form: zeit (Sekunden seit 1970), abstand (Minuten zu UTC
// ohne Sommerzeit) und regel ("EU" oder "fest").
struct ClockForm {
    uint32_t base_s = 0;  // Grundzeit seit 2000
    Zone zone;
};
// Prüft alles selbst. Leer: gültig; sonst der Fehlertext.
std::string parse_clock(const std::string &body, ClockForm &out);
// Die Seite, die beim Öffnen von selbst sendet.
std::string clock_page();
// Antworten an das JavaScript: je Zeile ein Wert.
std::string clock_done(const std::string &time, const std::string &date, bool automatic);
std::string clock_error(const std::string &message);
// Antwort nach dem Senden.
std::string result_page(const std::string &title, const std::string &text);

}  // namespace portal
