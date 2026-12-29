// Eigenes WLAN mit einer Seite fürs Handy (Schlüssel bzw. Tankwerte). Nur
// solange die passende Seite auf dem Display offen ist.
#pragma once

#include <string>

// Bekommt den Inhalt der gesendeten Form und liefert die Antwortseite.
// Läuft im Task des Webservers.
using PostHandler = std::string (*)(const std::string &body);
// Liefert die Startseite.
using PageProvider = std::string (*)();

bool portal_start(const std::string &ssid, const std::string &password, PageProvider page, PostHandler handler);
// Schaltet Webserver, DNS und WLAN vollständig aus.
void portal_stop();
bool portal_running();
// Führt work im Task des Webservers aus und wartet darauf.
bool portal_run(void (*work)(void *), void *arg);
