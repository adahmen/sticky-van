# Mitmachen

sticky-van ist für unser eigenes Wohnmobil entstanden. Neue Sensoren kommen in engen Grenzen
dazu.

**Willkommen** sind Tickets und Pull Requests

- zu Geräten aus der [Liste](README.md#unterstützte-geräte-und-sensoren): Verbindungsprobleme,
  falsche Werte, Rückmeldungen zu ungetesteten Geräten,
- zu konkreten Fehlern und kleinen Anpassungen.

## Neue Sensoren

Weitere Sensoren nehme ich auf, wenn alle drei Punkte erfüllt sind:

1. Sie passen in eine der vier Kategorien: Wasser, Temperatur, Gas, Strom (Batterien).
2. Das Bluetooth-Protokoll ist bekannt und öffentlich dokumentiert, oder es gibt offenen Code
   dazu.
3. Jemand testet den Sensor am echten Gerät mit dem Sticky.

Pull Requests für neue Sensoren sind unter denselben Bedingungen willkommen. Lege vorher bitte
ein Ticket "Neuer Sensor" an. Wie ein Sensor in den Code kommt, steht unter
[Einen neuen Sensor ergänzen](docs/entwicklung.md#einen-neuen-sensor-ergänzen).

Andere Typen, etwa Level-Systeme oder Solar, nehme ich vorerst nicht auf, weil der Bildschirm
dafür keinen Platz hat. Dafür bitte einen eigenen Fork anlegen. Es ist ein Hobbyprojekt: kein
Anspruch auf Umsetzung und kein Termin.

Für einen anderen Aufbau gilt ebenfalls: eigener Fork. Die [Lizenz](LICENSE) erlaubt das.

## Vor dem Absenden

Entferne vor dem Absenden MAC-Adressen, den Schlüssel des SmartShunt, Passwörter und
WLAN-Namen aus Protokollen und Fotos.

Vor einem Pull Request: `make -C test`, die beiden Tests `test/*.mjs`,
`python3 tools/pruefe_daten.py` und `idf.py build` ohne Warnungen. Mehr in
[docs/entwicklung.md](docs/entwicklung.md).
