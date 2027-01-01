# Für Entwickler

**Inhalt:** [Hardware](#hardware) · [Bauen](#bauen) · [Sichern der Originalfirmware](#sichern-der-originalfirmware) ·
[Flashen](#flashen) · [Installationsseite](#installationsseite) · [Aufbau des Codes](#aufbau-des-codes) · [Testmodus](#testmodus) ·
[Konsolenbefehle](#konsolenbefehle) · [Schlafprotokoll](#schlafprotokoll) ·
[Sensorprotokolle](#sensorprotokolle) ·
[Neuer Sensor](#einen-neuen-sensor-ergänzen) · [Verbrauchsmessungen](#verbrauchsmessungen)

## Hardware

Seeed Studio reTerminal Sticky: ESP32-S3, 32 MB Flash, 8 MB PSRAM, 3,97-Zoll-E-Paper
(800 × 480) mit Touch, Akku mit 750 mAh.

## Bauen

Du brauchst ESP-IDF v5.4, hier in `~/esp/esp-idf`.

```bash
. ~/esp/esp-idf/export.sh
idf.py build
```

Die Version auf der Seite "Einstellungen" kommt aus `git describe`. ESP-IDF liest sie nur
beim Konfigurieren: Nach einem neuen Tag oder Commit `idf.py reconfigure build` aufrufen.

Ohne Gerät:

```bash
make -C test                   # Unit-Tests
make -C test render            # alle Seiten als PNG nach test/build/png
make -C test bilder            # die Bilder in docs/bilder neu erzeugen
node test/tank_page_test.mjs   # JavaScript der Handy-Seite "Wassertank"
node test/clock_page_test.mjs  # JavaScript der Handy-Seite "Uhr"
python3 tools/fontgen.py       # Schriften neu erzeugen (braucht Pillow)
```

Die Tests auf dem Computer benutzen die mbedTLS aus ESP-IDF. Liegt ESP-IDF woanders, gib
den Ort an: `make -C test IDF_PATH=/pfad/zu/esp-idf`.

## Sichern der Originalfirmware

Gerät per USB-C anschließen und den Port suchen (macOS):

```bash
ls /dev/cu.usbmodem* /dev/cu.usbserial*
```

**Vor dem ersten Flashen** den ganzen Flash sichern:

```bash
mkdir -p backup
esptool.py --chip esp32s3 -p PORT -b 460800 read_flash 0 0x2000000 backup/werk.bin
stat -f %z backup/werk.bin     # muss 33554432 sein
shasum -a 256 backup/werk.bin
```

Die Datei kann Zugangsdaten enthalten. `backup/` wird nicht eingecheckt.

Zurückspielen:

```bash
esptool.py --chip esp32s3 -p PORT -b 460800 write_flash 0x0 backup/werk.bin
```

Ohne eigene Sicherung: Seeed bietet das Original im
[Sticky Playground](https://www.seeedstudio.com/sticky/playground/firmware/) an. Abbilder
und Anleitung stehen auch im
[Seeed-Repo](https://github.com/Seeed-Projects/OSHW-reTerminal-Sticky/tree/main/firmware).

## Flashen

```bash
idf.py -p PORT flash monitor   # beenden mit Ctrl+]
```

Schläft das Gerät, vorher AI drücken: Im Tiefschlaf nimmt es nichts an.

**Kein `erase_flash`.** Die Einstellungen liegen im NVS (ab 0x9000), der Verlauf in der
Partition `verlauf` (ab 0x410000, 1 MB). Beides übersteht ein normales Update. Über der
Originalfirmware kann der NVS-Bereich beim ersten Start neu angelegt werden.

Die Aufteilung steht in [partitions.csv](../partitions.csv).

## Installationsseite

Die Seite liegt in `web/`. Nach `idf.py build`:

```bash
make -C web serve   # web/_site bauen und unter http://localhost:8000 ausliefern
make -C web check   # Prüfsummen von ESP Web Tools
```

`web/manifest.py` übernimmt die Adressen aus dem Build und bricht ab, wenn ein Teil die
Einstellungen oder den Verlauf überschreiben würde. ESP Web Tools liegt unverändert in
`web/vendor/`; für eine neue Version den Ordner `dist/web` aus dem npm-Paket ersetzen, die
Prüfsummen neu erzeugen und [NOTICE.md](../NOTICE.md) nachziehen.

## Aufbau des Codes

| Ordner | Inhalt |
| --- | --- |
| `core/` | Decoder, Datenmodell, Einstellungen, Seiten, Verlauf, Verbindungsablauf, Schlaflogik; ohne Hardware testbar |
| `main/hw/` | Display, Touch, Tasten, Uhr, Bluetooth, Sensoren, Akku, Speicher, Schlafen |
| `components/` | Treiber aus dem Seeed-Repo und Espressifs `button` |
| `assets/fonts/` | Barlow Semi Condensed ([OFL](../assets/fonts/OFL.txt)) |
| `test/` | Tests auf dem Computer |
| `web/` | Installationsseite |
| `tools/` | Bilder erzeugen, Schriften erzeugen, Mopeka mitschreiben |

Herkunft und Lizenzen der übernommenen Teile stehen in [NOTICE.md](../NOTICE.md).

Feste Werte (Flaschenmaße, Fristen, Signalstufen, Drehung um 180 Grad, Korrektur des
eingebauten Temperatursensors) stehen in [core/config.h](../core/config.h).

## Testmodus

Nur am Kabel, im Monitor:

```
sim an
sim an fest          # der SmartShunt sendet immer denselben Zähler
sim ss zweitwert     # SuperSense: zweiter bis vierter Wert belegt
sim ss nur-gelesen   # keine Meldung, nur der gespeicherte Wert
sim ss vorher        # Meldung mit anderem Wert vor dem Weckbefehl, danach keine
sim ss abgelehnt     # Weckbefehl abgelehnt
sim sx langsam       # Supervolt: Antwort erst nach 30 s, also "keine Daten"
sim sx zweiter       # Supervolt: Antwort erst auf den zweiten Lesebefehl
sim aus
```

- Spielt einen Mopeka Standard, zwei Ruuvis (21 und 3 °C), einen
  SensorBlue (12,5 °C) und einen SmartShunt (87 %,
  13,28 V, −4,2 A, Starter 12,7 V) als vollständige Bluetooth-Pakete vor. Zugeordnet wird
  wie mit echten Geräten.
- Dazu ein SuperSense ("SSBT1A2B", Rohwert 1802) und zwei SX100 (88 % und 76 %).
  Vorgespielt wird nur die Funkverbindung; Ablauf und Decoder sind dieselben wie bei
  echten Geräten. Verhalten je Art (`ss`, `sx`): `ok`, `zweitwert`, `fehler`,
  `keine-daten`, `ungueltig`, `langsam`, `abbruch`; nur `sx` auch `zweiter`, nur `ss` auch
  `nur-gelesen`, `vorher`, `abgelehnt`.
- Schlüssel für die Handy-Seite ist der öffentliche Testschlüssel aus victron-ble:
  `aff4d0995b7d1e176c0c33ecb9e70dcd`. Er ist kein Geheimnis und gehört zu keinem echten
  Gerät.
- Die Übersicht zeigt "Testmodus". Kein Schlaf, keine Verlaufssätze, nichts wird
  gespeichert. `sim aus`, ein Neustart oder das Ausstecken stellen den Stand davor her.

## Konsolenbefehle

| Befehl | Wirkung |
| --- | --- |
| `zeit` | Uhr anzeigen |
| `zeit 2026-12-25 14:32` | Uhr stellen, als Ortszeit der eingestellten Zone |
| `schlaf` | letzte 50 Zyklen mit Wachdauer, Sensoren, Akku und Fehlern |
| `schlaf jetzt 60` | einmal 60 s schlafen, auch am Kabel |
| `schlaf test 60 20` | 20-mal den Akkubetrieb trotz Kabel nachspielen; AI bricht ab |
| `schlaf test 60 3 ai` | ebenso, jedes Aufwachen wie nach AI (60 s wach) |
| `verlauf` | Anzahl, Zeitraum und die letzten 20 Sätze |
| `sim an [fest]` / `sim aus` | Testmodus |
| `sim ss\|sx <verhalten>` | Verhalten der vorgespielten Geräte |
| `selbsttest` | nur am Kabel: Entschlüsselung, Schlüsseleingabe und Speicher bei WLAN und Verbindungen |

Echtzeituhr und Verlauf laufen intern ganzjährig in UTC+1. Eine Umstellung der Zeit
verschiebt keine gespeicherten Werte.

## Schlafprotokoll

**Nach dem Einstecken zuerst AI drücken**, damit das Gerät das Kabel erkennt und das
Protokoll sichert. Dann ohne Reset verbinden:

```bash
idf.py -p PORT monitor --no-reset
```

und `schlaf` eingeben.

- Das Protokoll liegt im RTC-Speicher und geht bei Reset oder Ausschalten verloren.
  Deshalb wird es beim Einstecken und vor dem Ausschalten ins NVS gesichert; `schlaf`
  zeigt diese Fassung dann gekennzeichnet an.
- `schlaf` zeigt nur die zuletzt gesicherte Akkuphase. Ältere werden beim nächsten
  Sichern ersetzt.
- `schlaf test` schreibt nichts in den Verlauf.

So läuft ein Wachzyklus:

- Geschlafen wird bis zum nächsten fälligen Verlaufssatz (mindestens 60 s, höchstens ein
  Intervall).
- Dann misst das Gerät innen, hört die Sensoren, bis alle zugeordneten gemessen haben
  (höchstens 40 s), fragt fällige Geräte ab (bis spätestens Sekunde 80), zeichnet die
  Übersicht und schläft weiter.
- Liefert ein Sensor in drei Zyklen hintereinander keinen gültigen Wert, wird nicht mehr
  auf ihn gewartet, aber jedes Mal mindestens 10 s zugehört.

## Sensorprotokolle

Die Kurzfassung; verbindlich ist der Code in `core/decoder/` und `core/link/`. Woher die
Angaben stammen, steht in [NOTICE.md](../NOTICE.md).

**Mitgehört, ohne Verbindung:**

| Gerät | Erkennung | Inhalt |
| --- | --- | --- |
| Mopeka Pro | Herstellerdaten 0x0059, 10 Byte | Modell, Batterie, Temperatur, Füllhöhe, Güte |
| Mopeka Standard | Herstellerdaten 0x000D, 23 Byte, Dienst 0xADA0 | Typ, Batterie, Temperatur, bis zu 12 Echos (Zeit und Stärke) |
| Ruuvi | Herstellerdaten 0x0499, Datenformat 5 | Temperatur, Feuchte, Batterie |
| ORIA und baugleiche ("Sensor Blue") | Herstellerdaten 0x0010, 0x0011, 0x0014, 0x0015, 0x0018, 0x001B oder 0x0030, 18 Byte mit eigener MAC (meist Dienst 0xFFF0) | Knopf, Batterie in mV, Temperatur und Feuchte in 1/16, Sekunden seit dem Einschalten |
| Victron SmartShunt | Herstellerdaten 0x02E1, "Instant Readout", AES-128-CTR | Spannung, Strom, Ladestand, Restlaufzeit, Aux |

Beim ORIA-Paket zählt das niedrigste Byte zuerst: Byte 0 ist 0x00, Byte 1 der Knopf
(0x80), 2 bis 7 die MAC rückwärts, dann je zwei Byte Spannung, Temperatur (mit Vorzeichen)
und Feuchte, zuletzt vier Byte Laufzeit. Weil die Kennungen anderen Firmen gehören, gilt
ein Paket nur, wenn die MAC zum Absender passt. Das Paket mit 20 Byte (kleinste und größte
Werte) wird ignoriert.

Die Suche beginnt passiv. Findet sie nach 10 s nichts, scannt sie aktiv; bei Gas, Wasser
und Supervolt von Anfang an.

**Über eine Verbindung.** Jedes Gerät nimmt nur einen Teilnehmer an. Es läuft immer nur
eine Verbindung, der Scan ruht so lange.

*SuperSense*, Dienst `a0eeb190-6b2a-45fb-966e-d8e49323691f`:

- `8215dd0f-…`: Messwert, nur lesen und abonnieren. **Nie beschreiben.**
- `8d81b2f7-…`: Befehle. `0E 01 02 03 04 05 06` löst eine neue Messung aus.
- Die Antwort hat 8 Byte: vier Werte zu je vier BCD-Ziffern, 9999 heißt "kein Wert".
  Verwendet wird nur der erste, die übrigen stehen im Monitor.
- Als neue Messung zählt nur eine Meldung nach dem Weckbefehl. Kommt nach dem
  angenommenen Befehl keine, zeigt der Sticky den gelesenen Wert als "Gelesen". Wird der
  Befehl nicht angenommen oder bricht die Verbindung vorher ab, ist die Abfrage
  fehlgeschlagen.

*Supervolt SX100* (JBD), Dienst 0xFF00, Meldungen auf 0xFF01, Befehle auf 0xFF02:

- Gesendet wird nur der Lesebefehl für die Grunddaten, alle 3 s wiederholt, bis eine
  vollständige, gültige Antwort da ist.

**Zeitgrenzen** ab dem Start der Abfrage, Verbindungsaufbau samt Dienstsuche und
Abonnieren eingeschlossen: im Akkubetrieb höchstens 10 s bis zur Verbindung und 25 s
insgesamt, und nur, wenn das Gerät im selben Scan gehört wurde. Wach 15 s bis zur
Verbindung, SuperSense insgesamt 75 s, Supervolt 25 s. Eine offene Abfrage hält den
Schlaf höchstens bis 180 s nach der letzten Eingabe auf.

**Gasfüllstand:** `(Füllhöhe − leer) / (voll − leer) × 100`, begrenzt auf 0 bis 100 %.

| Flasche | leer | voll | Herkunft von "voll" |
| --- | --- | --- | --- |
| 11 kg | 38 mm | 366 mm | ESPHome-Tanktabelle (`EUROPE_11KG`) |
| 5 kg | 38 mm | 280 mm | aus einem Messpunkt der Mopeka-App abgeleitet |

Vergleich mit der Mopeka-App (Pro): 11 kg 145 mm = 33 %, 5 kg 261 mm = 92 %.

**SmartShunt-Schlüssel:** Geprüft wird möglichst an zwei Paketen mit verschiedenem Zähler
(beide plausibel, Spannungen höchstens 1 V auseinander). Fehlt das zweite, wartet der
Sticky bis zu 30 s; dann genügt eines, wenn das erste Schlüsselbyte stimmt und die Werte
plausibel sind. In diesem Fall rutscht etwa jeder zehnte Tippfehler mit richtigem Anfang
durch.

## Einen neuen Sensor ergänzen

Welche Sensoren dazukommen, steht in [CONTRIBUTING.md](../CONTRIBUTING.md#neue-sensoren).

- Eigener Decoder in `core/decoder/`, ohne Hardware, mit Tests in `test/`. Die neue Datei
  kommt in `core/CMakeLists.txt`; die Tests auf dem Computer finden sie selbst.
- Mitgehörte Sensoren ruft `Model::receive` in `core/model/model.cpp` auf. Bei Sensoren mit
  Verbindung liegt der Ablauf zusätzlich in `core/link/`.
- Aus fremden Quellen nur Fakten übernehmen, **keinen GPL-Code**. Jede Quelle samt Lizenz in
  [NOTICE.md](../NOTICE.md) eintragen.
- In Tests nur erfundene MAC-Adressen (erstes Byte `00` oder `02`);
  `python3 tools/pruefe_daten.py` prüft das.
- Den Sensor im [README](../README.md#unterstützte-geräte-und-sensoren) und im
  [Teststand](teststand.md) als "Noch nicht getestet" eintragen.

## Verbrauchsmessungen

Alle mit 30 Minuten Intervall und ohne Bedienung, abgelesen am Ladezustand des Akkus.

| Dauer | Sensoren | Akku | Etwa |
| --- | --- | --- | --- |
| rund 18 Stunden | zwei Gassensoren | 748,7 auf 729,6 mAh | 1,1 mAh pro Stunde |
| 9 Stunden | zwei Gassensoren, innen | 744,3 auf 734,4 mAh | 1,1 mAh pro Stunde |
| knapp 17 Stunden (36 Zyklen), Empfang −95 bis −99 dBm | zwei Gassensoren, innen | 750,0 auf 720,6 mAh | 1,8 mAh pro Stunde |

Daraus folgt bei 750 mAh eine Laufzeit von etwa 3 bis 4 Wochen, bei schwachem Empfang
weniger. Das ist eine Hochrechnung. Nicht gemessen sind das Laden im Schlaf und die
Abfragen über eine Verbindung an echten Geräten.
