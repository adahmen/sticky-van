# Teststand

Was mit echten Geräten am Sticky geprüft ist und was noch fehlt. Alles andere ist mit
Tests auf dem Computer und mit dem [Testmodus](entwicklung.md#testmodus) geprüft.

Version 1.0 erscheint erst, wenn alle Geräte der Liste im Fahrzeug getestet sind.
Ausgenommen sind Nutzerwünsche für Geräte, die ich selbst nicht habe.

## Mit echten Geräten geprüft

- Display, Touch, Tasten, Akkuanzeige, Schlafen und Aufwachen
- Eingebauter Temperatursensor
- Mopeka Pro mit zwei Flaschen (5 und 11 kg), Werte mit der Mopeka-App verglichen
- Mopeka Standard: Suche, Bauart, Empfang und Zuordnen; die Werte am Gerät passen zur
  Mopeka-App. Vorher schon vom Sticky aufgezeichnete Pakete mit der App verglichen
  (70 % gegen 70 %, 3,4 % gegen 3 %)
- Installation über die Installationsseite, lokal ausgeliefert: als Update ohne Löschen
  (Einstellungen und Verlauf bleiben) und als Erstinstallation mit "Erase device"
- Nach der Erstinstallation zeigt die Übersicht überall "noch nicht konfiguriert"
- Uhr mit dem Handy stellen, auch ohne vorhandenen Uhr-Eintrag im Gerät (seit v0.7.0)
- Laden der Tankdatei über die Handy-Seite
- Mehrere Nächte im Akkubetrieb mit Gassensoren und eingebautem Sensor

## Noch offen

**Mopeka Standard**

- [ ] "Knopf gedrückt": Rückt der Sensor in der Liste nach oben?
- [ ] Fast leere Flasche: Bleibt der Wert stabil?

**Uhr**

- [ ] Handy-Seite auf iPhone und Android: öffnet sich von selbst, stellt ohne Tippen
- [ ] Der Verlauf bleibt beim Stellen an seiner Stelle
- [ ] Umstellung auf Sommerzeit ohne Zutun

**Ruuvi** (noch nicht mit echtem Gerät)

- [ ] Zuordnen; sind mehrere an den letzten vier Zeichen zu unterscheiden?
- [ ] Temperatur, Feuchte und Sensorbatterie mit der Ruuvi-App vergleichen

**ORIA und baugleiche (App Sensor Blue)** (🧪 Noch nicht getestet, Nutzerwunsch)

- [ ] Wird erkannt und lässt sich zuordnen
- [ ] Temperatur, Feuchte und Sensorbatterie mit der App vergleichen
- [ ] Empfang im Schlafbetrieb

**Victron SmartShunt** (noch nicht mit echtem Gerät)

- [ ] Suchen, Schlüssel eingeben, Dauer der Prüfung
- [ ] Ladestand, beide Spannungen, Strom (mit Vorzeichen) und Restlaufzeit mit
      VictronConnect vergleichen
- [ ] Handy-Seite auf iPhone und Android

**SuperSense** (noch nicht mit echtem Gerät am Sticky; das Protokoll hat ein Tester an
vier Sensoren mit anderer Software bestätigt)

- [ ] Suchen, zuordnen, Dauer
- [ ] Kommt nach dem Weckbefehl eine Meldung, und nach wie vielen Sekunden?
- [ ] Rohwert und Liter mit der SuperSense-App vergleichen
- [ ] Leer und voll abgleichen; echte Einstellungsdatei laden
- [ ] Ohne 12 V: Was zeigen Seite und Übersicht, kommt der Wert danach von selbst wieder?

**Supervolt SX100** (noch nicht mit echtem Gerät)

- [ ] Beide Batterien zuordnen
- [ ] Ladestand, Spannung, Strom (mit Vorzeichen) und Temperatur mit der App vergleichen
- [ ] Verlangt die Batterie ein Passwort?
- [ ] Dauer der Abfrage; Verbindung am Einbauort

**Nacht mit allen Sensoren**

- [ ] Sind die Werte am Morgen aktuell?
- [ ] Zeigen alle Verläufe Kurven?
- [ ] Verbrauch mit Verbindungen
