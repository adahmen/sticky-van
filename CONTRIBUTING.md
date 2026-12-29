# Mitmachen

sticky-van ist auf unser eigenes Wohnmobil zugeschnitten.

**Willkommen** sind Tickets und Pull Requests

- zu Geräten aus der [Liste](README.md#unterstützte-geräte-und-sensoren): Verbindungsprobleme,
  falsche Werte, Rückmeldungen zu ungetesteten Geräten,
- zu konkreten Fehlern und kleinen Anpassungen.

**Für andere Geräte oder einen anderen Aufbau** lege bitte einen eigenen Fork an. Die
[Lizenz](LICENSE) erlaubt das.

Entferne vor dem Absenden MAC-Adressen, den Schlüssel des SmartShunt, Passwörter und
WLAN-Namen aus Protokollen und Fotos.

Vor einem Pull Request: `make -C test`, die beiden Tests `test/*.mjs`,
`python3 tools/pruefe_daten.py` und `idf.py build` ohne Warnungen. Mehr in
[docs/entwicklung.md](docs/entwicklung.md).
