# sticky-van

**Alle wichtigen Werte aus dem Wohnmobil auf einem E-Paper-Display: Temperaturen, Frischwasser, Gas und Batterien.**

sticky-van ist eine Firmware für den Seeed Studio reTerminal Sticky. Das Gerät liest die Bluetooth-Sensoren im Fahrzeug direkt aus. Es braucht dafür weder Internet noch WLAN, Home Assistant oder eine Cloud.

> **In English:** Firmware for the Seeed Studio reTerminal Sticky that shows camper van sensors (temperature, fresh water, LPG, batteries) on its e-paper display. It reads the Bluetooth sensors directly, without internet or a hub. The user interface and documentation are in German.

<p>
  <img src="docs/bilder/uebersicht.png" width="240" alt="Übersicht mit Temperaturen, Wasser, zwei Gasflaschen und Batterien">
  <img src="docs/bilder/verlauf-gas.png" width="240" alt="Verlauf einer Gasflasche als Kurve">
  <img src="docs/bilder/einstellungen.png" width="240" alt="Einstellungen mit Intervall und Sensorliste">
</p>

> [!NOTE]
> **Versionen 0.x sind Vorabversionen.** Version 1.0 erscheint erst, wenn alle Geräte aus der Liste unten im Fahrzeug getestet sind. Ausgenommen sind Nutzerwünsche für Geräte, die ich selbst nicht habe.

**Inhalt:** [Hardware](#benötigte-hardware) · [Geräte und Sensoren](#unterstützte-geräte-und-sensoren) · [Funktionen](#funktionen) · [Screens](#screens) · [Installation](#installation) · [Für Entwickler](#hinweise-für-entwickler) · [Mitmachen](#mitmachen) · [Lizenz](#lizenz-und-rechtliches)

## Benötigte Hardware

- **[Seeed Studio reTerminal Sticky](https://www.seeedstudio.com/sticky/)**: ESP32-S3, 3,97-Zoll-E-Paper mit Touch (800 × 480), Akku mit 750 mAh
- **USB-C-Kabel**, das auch Daten überträgt
- **Computer** mit Chrome oder Edge für die Installation
- **Mindestens ein unterstützter Sensor.** Für die Innentemperatur reicht der Sticky allein.

## Unterstützte Geräte und Sensoren

| Messwert | Gerät | Status |
| --- | --- | --- |
| Innentemperatur | Eingebauter Sensor des Sticky | ✅ Getestet |
| Gas, zwei Flaschen mit 5 oder 11 kg | Mopeka Pro | ✅ Getestet |
| Gas, zwei Flaschen mit 5 oder 11 kg | Mopeka Standard | ✅ Getestet |
| Innen- und Außentemperatur | Ruuvi (Datenformat 5) | 🧪 Noch nicht getestet |
| Innen- und Außentemperatur | ORIA und baugleiche (App Sensor Blue) | 🧪 Noch nicht getestet (Nutzerwunsch) |
| Aufbau- und Starterbatterie | Victron SmartShunt | 🧪 Noch nicht getestet |
| Frischwasser | SuperSense mit eingebautem Bluetooth | 🧪 Noch nicht getestet |
| Bis zu zwei Aufbaubatterien einzeln | Supervolt SX100 | 🧪 Noch nicht getestet |

- **✅ Getestet:** läuft mit dem echten Gerät.
- **🧪 Noch nicht getestet:** eingebaut und mit nachgestellten Daten geprüft, aber noch nicht mit dem echten Gerät.

Was genau geprüft ist, steht im [Teststand](docs/teststand.md).

**Dein Sensor fehlt?** Unter [Mitmachen](#mitmachen) steht, wann ein neuer dazukommt.

Du hast eines der ungetesteten Geräte? Dann freue ich mich über eine [Rückmeldung](#mitmachen), auch wenn alles klappt.

**Gut zu wissen**

- Beim SuperSense ist der Funkweg an echten Sensoren bestätigt, allerdings mit anderer Software. Mit dem Sticky steht der Test noch aus.
- Die Hersteller-Apps von SuperSense und Supervolt müssen geschlossen sein, weil diese Geräte nur eine Bluetooth-Verbindung zulassen.
- Der SmartShunt braucht "Instant Readout" und den Schlüssel aus der App VictronConnect.
- Die Starterbatterie erscheint nur, wenn sie am Aux-Eingang des SmartShunt angeschlossen und dort eingestellt ist.

## Funktionen

- **Übersicht** mit allen Werten auf einen Blick, auch im Sonnenlicht gut lesbar
- **Verlauf** über 24 Stunden, 7 oder 30 Tage für jeden Messwert
- **Sensoren am Gerät zuordnen:** suchen, antippen, fertig
- **Einrichten per Handy**, wo etwas einzutippen ist: QR-Code scannen, Werte eingeben, speichern
- **Wassertank abgleichen**, am Gerät oder mit der Einstellungsdatei der SuperSense-App
- **Uhr per Handy stellen:** QR-Code scannen genügt. Sommer- und Winterzeit stellt der Sticky in der EU selbst um.
- **Messintervall** von 5 bis 120 Minuten
- **Sparsam:** Bei 30 Minuten Intervall hält der Akku etwa 3 bis 4 Wochen, bei schwachem Empfang weniger. Das ist aus einzelnen Nächten mit zwei Gassensoren hochgerechnet.
- **Alles bleibt im Gerät:** keine Anmeldung, keine Cloud. Das eigene WLAN des Sticky läuft nur während der Einrichtung per Handy.

> [!WARNING]
> sticky-van zeigt Messwerte zur Information an. Es ersetzt keinen Gaswarner und keine Sicherheitseinrichtung.

## Screens

| Übersicht | Noch ohne Sensoren | Einstellungen |
| :---: | :---: | :---: |
| <img src="docs/bilder/uebersicht.png" width="220" alt="Übersicht"> | <img src="docs/bilder/uebersicht-nicht-konfiguriert.png" width="220" alt="Übersicht ohne Sensoren"> | <img src="docs/bilder/einstellungen.png" width="220" alt="Einstellungen"> |

| Gassensor wählen | Wasser | Batterien |
| :---: | :---: | :---: |
| <img src="docs/bilder/gas-liste.png" width="220" alt="Liste der gefundenen Gassensoren"> | <img src="docs/bilder/wasser-detail.png" width="220" alt="Sensorseite Wasser"> | <img src="docs/bilder/batterien.png" width="220" alt="Seite Batterien"> |

| Verlauf | Uhr |
| :---: | :---: |
| <img src="docs/bilder/verlauf-gas.png" width="220" alt="Verlauf einer Gasflasche"> | <img src="docs/bilder/uhr.png" width="220" alt="Seite Uhr"> |

Die Bilder zeigen Beispielwerte.

## Installation

Du brauchst keine Programmierkenntnisse. Die Firmware wird im Browser aufgespielt.

> [!IMPORTANT]
> sticky-van ersetzt die Firmware, mit der der Sticky geliefert wird. Seeed bietet das Original im [Sticky Playground](https://www.seeedstudio.com/sticky/playground/firmware/) wieder zum Aufspielen an. Persönliche Einstellungen der Originalfirmware gehen verloren.

### 1. Firmware aufspielen

1. Den Sticky per USB-C mit dem Computer verbinden und einschalten.
2. Die **[Installationsseite](https://adahmen.github.io/sticky-van/)** in Chrome oder Edge öffnen.
3. Auf "Installieren" klicken, den Sticky aus der Liste wählen und dann "Install sticky-van".
4. Der Browser fragt auf Englisch "Erase device", also ob der Sticky gelöscht werden soll:
   - **Erste Installation:** Häkchen setzen.
   - **Update:** Häkchen leer lassen, sonst sind Sensoren und Verlauf weg.
5. Warten, bis die Übersicht auf dem Display erscheint.

### 2. Uhr stellen

Stelle die Uhr einmal, auch wenn schon eine Uhrzeit angezeigt wird. Sie kann noch von der Originalfirmware stammen.

1. Unten auf der Übersicht "Einstellungen" antippen, dann "Uhr" und "Mit dem Handy stellen".
2. Den QR-Code mit dem Handy scannen und dem WLAN beitreten.
3. Die Seite öffnet sich und stellt die Uhr von selbst. Falls nicht, im Browser `192.168.4.1` öffnen.

Ohne Uhrzeit zeichnet der Sticky keinen Verlauf auf.

### 3. Sensoren zuordnen

In den "Einstellungen" den Messwert antippen:

| Messwert | So geht es |
| --- | --- |
| Innen | "Sticky" für den eingebauten Sensor, einen Ruuvi oder einen SensorBlue antippen |
| Außen | Den Ruuvi oder SensorBlue antippen |
| Gas 1 und Gas 2 | Suchen, den Knopf am Mopeka drücken, Sensor und Flaschengröße wählen |
| Wasser | SuperSense suchen und antippen, dann die Tankgröße einstellen |
| Batterien | SmartShunt oder Supervolt suchen und antippen. Den Schlüssel des SmartShunt gibst du per Handy ein. |

**Den Wassertank solltest du abgleichen**, sonst kann der Füllstand deutlich falsch sein. Lade dafür unter "Tank abgleichen" die Einstellungsdatei der SuperSense-App oder speichere am Gerät die Werte für leer und voll.

### Bedienung

| Aktion | Wirkung |
| --- | --- |
| Messwert antippen | Verlauf anzeigen |
| Taste AI kurz drücken | Zur Übersicht, Werte neu lesen |
| Taste AI 3 Sekunden halten | Im Akkubetrieb ausschalten, mit AI wieder einschalten. Am Kabel startet der Sticky neu. |

Im Akkubetrieb schläft der Sticky nach 60 Sekunden ein. Oben erscheint dann ein Mond, und er aktualisiert sich im eingestellten Intervall selbst.

Alle Einzelheiten stehen in der [Bedienungsanleitung](docs/bedienung.md).

### Wenn etwas nicht klappt

| Problem | Lösung |
| --- | --- |
| Der Browser findet den Sticky nicht | Anderes USB-Kabel nehmen, den Sticky mit AI wecken |
| Ein Sensor wird nicht gefunden | Näher herangehen, die Hersteller-App schließen, prüfen, ob der Sensor Strom hat |
| Statt eines Werts steht "--" | Seit Längerem kein Empfang. AI drücken und kurz warten. |
| Die Innentemperatur ist zu hoch | Am Ladekabel und in der Sonne misst der Sticky einige Grad zu warm. |

## Hinweise für Entwickler

Gebaut wird mit ESP-IDF v5.4. Die Logik in `core/` läuft auch ohne Gerät.

```bash
idf.py build          # Firmware bauen
make -C test          # Tests am Computer
make -C test render   # alle Seiten als Bilder erzeugen
make -C test bilder   # die Bilder in docs/bilder neu erzeugen
```

Auch die Tests am Computer brauchen ESP-IDF, weil sie dessen Verschlüsselung mitbenutzen.

Mit dem eingebauten Testmodus lassen sich die Seiten ohne echte Sensoren ausprobieren: am Kabel in der Konsole `sim an` eingeben, mit `sim aus` beenden.

Mehr dazu in [docs/entwicklung.md](docs/entwicklung.md): Aufbau des Codes, Flashen, Konsolenbefehle, Schlafprotokoll, Sensorprotokolle.

## Mitmachen

sticky-van ist für unser eigenes Wohnmobil entstanden. Neue Sensoren kommen in engen Grenzen
dazu. Deshalb gilt:

| Anliegen | Weg |
| --- | --- |
| Verbindungsproblem oder falscher Wert bei einem Gerät **aus der Liste** | Gern ein [Ticket](../../issues) oder ein Pull Request |
| Konkrete Fehlerbehebung oder kleine Anpassung | Gern ein Pull Request |
| Rückmeldung, dass ein ungetestetes Gerät funktioniert | Gern ein [Ticket](../../issues) |
| **Neuer Sensor** für Wasser, Temperatur, Gas oder Strom | [Ticket "Neuer Sensor"](../../issues/new?template=neuer-sensor.yml) |
| **Andere Sensortypen** (z. B. Level-Systeme, Solar) oder ein anderer Aufbau | Bitte einen eigenen Fork anlegen |

Weitere Sensoren nehme ich auf, wenn alle drei Punkte erfüllt sind:

1. Sie passen in eine der vier Kategorien: Wasser, Temperatur, Gas, Strom (Batterien).
2. Das Bluetooth-Protokoll ist bekannt und öffentlich dokumentiert, oder es gibt offenen Code
   dazu.
3. Jemand testet den Sensor am echten Gerät mit dem Sticky.

Andere Typen, etwa Level-Systeme oder Solar, nehme ich vorerst nicht auf, weil der Bildschirm
dafür keinen Platz hat. Dafür bitte einen eigenen Fork anlegen. Es ist ein Hobbyprojekt: kein
Anspruch auf Umsetzung und kein Termin.

Vor dem Absenden bitte MAC-Adressen, den Schlüssel des SmartShunt und WLAN-Daten aus Protokollen entfernen. Mehr in [CONTRIBUTING.md](CONTRIBUTING.md).

## Lizenz und Rechtliches

sticky-van steht unter der [MIT-Lizenz](LICENSE). Übernommene Bausteine und ihre Lizenzen stehen in [NOTICE.md](NOTICE.md).

Dies ist ein privates Projekt ohne Verbindung zu Seeed Studio, Mopeka, Ruuvi, Victron Energy, SuperSense, Supervolt, ORIA, Brifit, ThermoPlus oder SensorBlue. Die Namen gehören ihren Inhabern. Nutzung auf eigene Gefahr.
