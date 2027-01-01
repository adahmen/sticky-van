# Bedienungsanleitung

So benutzt du sticky-van im Alltag. Installation und erste Schritte stehen im
[README](../README.md#installation).

**Inhalt:** [Übersicht](#übersicht) · [Kopfzeile](#kopfzeile) · [Tasten und Tippen](#tasten-und-tippen) ·
[Einstellungen](#einstellungen) · [Sensoren zuordnen](#sensoren-zuordnen) ·
[Die Sensorseiten](#die-sensorseiten) · [Wassertank](#wassertank) · [SmartShunt](#smartshunt-einrichten) ·
[Uhr](#uhr) · [Verlauf](#verlauf) · [Schlafen](#schlafen) · [Laufzeit](#laufzeit) ·
[Fehlerhilfe](#fehlerhilfe)

## Übersicht

<img src="bilder/uebersicht.png" width="240" alt="Übersicht">

| Feld | Zeigt |
| --- | --- |
| Innen, Außen | Temperatur |
| Wasser | Liter im Frischwassertank |
| Gas 1, Gas 2 | Füllstand der beiden Gasflaschen |
| Aufbaubatterien | Ladestand |
| Starterbatterie | Spannung |

- Ohne Sensor steht im Feld "noch nicht konfiguriert".
- "--" heißt: seit Längerem kein gültiger Wert. Die Frist ist das Zweieinhalbfache des
  Intervalls, mindestens 75 Minuten. Für Wasser und Supervolt sind es mindestens
  2 Stunden 15 Minuten.
- Die Gasplätze heißen "Gas 1" (links) und "Gas 2" (rechts). Bei verschiedenen Größen
  steht "Gas 11 kg" bzw. "Gas 5 kg" darüber, bei zwei gleichen der Platzname.
- "Stand" unten links ist der Zeitpunkt, zu dem das Bild gezeichnet wurde. Weckst du
  den Sticky mit AI aus dem Schlaf, steht dort stattdessen die Zeit der neuesten
  gespeicherten Messung, bis er die Übersicht das nächste Mal regulär zeichnet. Ohne
  gestellte Uhr steht dort "Stand --:--".

## Kopfzeile

| Zeichen | Bedeutung |
| --- | --- |
| Mond | Der Sticky schläft. |
| Blitz | Er hängt am Kabel und ist wach. Das heißt nicht, dass der Akku gerade lädt. |
| keines | Er ist wach und läuft mit Akku. |
| Zahl im Akku | Akkustand des Sticky; unter 20 % mit "!". "--": nicht lesbar. |

## Tasten und Tippen

| Aktion | Wirkung |
| --- | --- |
| Feld mit Sensor antippen | Verlauf (Innen und Außen gemeinsam als "Temperatur") |
| Feld ohne Sensor antippen | Seine Sensorseite |
| "Einstellungen" | Intervall, Sensoren und Uhr |
| Pfeil oben links | Eine Seite zurück |
| Taste UP / DOWN | In einer Geräteliste blättern |
| Taste AI kurz (oben rechts) | Von jeder Seite zur Übersicht, Werte neu lesen |
| Taste AI 3 Sekunden halten | Im Akkubetrieb ausschalten. Mit AI wieder einschalten. Am Kabel startet der Sticky neu. |

Nach 60 Sekunden ohne Eingabe geht es zurück zur Übersicht. Eine laufende Suche endet
mit AI, an den Zuordnungen ändert sich dabei nichts.

## Einstellungen

<img src="bilder/einstellungen.png" width="240" alt="Einstellungen">

- **Aktualisierung alle:** mit "−5" und "+5" von 5 bis 120 Minuten, Vorgabe 30. Kürzer
  heißt: Der Akku ist schneller leer. Gespeichert wird beim Verlassen der Seite.
- **Sensoren und Uhr:** Tippe eine Zeile an. Rechts steht, welcher Sensor zugeordnet
  ist, mit Typ und den letzten vier Zeichen seiner Adresse, zum Beispiel "SensorBlue 2233"
  oder "Pro 8F21 · 11 kg". Ein SuperSense steht mit dem Namen da, den er sendet. Reicht der
  Platz nicht, wird gekürzt und mit "…" beendet. Kurz nach einem Update kann bei Gas noch
  "Mopeka" stehen, bis der Sensor einmal empfangen wurde.
- **Version:** Unter der Überschrift steht, welche Firmware läuft, zum Beispiel
  "sticky-van v0.9.0". Ein Plus dahinter ("v0.9.0+") heißt: ein Zwischenstand nach
  dieser Version, nicht veröffentlicht. "Eigenbau" heißt: Beim Bauen war keine Version
  bekannt.

Am Kabel zeichnet der Sticky die Übersicht im eingestellten Intervall neu, außerdem beim
ersten Wert eines Feldes, beim Ein- und Ausstecken und wenn der Akku unter 20 % fällt.

## Sensoren zuordnen

<img src="bilder/uebersicht-nicht-konfiguriert.png" width="240" alt="Übersicht ohne Sensoren">

Tippe in den Einstellungen den Messwert an, dann "Sensor zuordnen" bzw. den Suchknopf.
Jede Suche dauert 30 Sekunden. "Erneut suchen" beginnt sie neu.

| Messwert | So geht es |
| --- | --- |
| Innen | "Sticky" für den eingebauten Sensor, einen Ruuvi oder einen SensorBlue antippen |
| Außen | Den Ruuvi oder SensorBlue antippen |
| Gas 1, Gas 2 | Den Knopf am Mopeka drücken, Sensor antippen, Größe 5 oder 11 kg wählen, "Zuordnen" |
| Wasser | "SuperSense suchen", Gerät antippen, verbinden (bis zu 75 Sekunden) |
| Batterien | SmartShunt, Supervolt 1 oder Supervolt 2 antippen und suchen |

<img src="bilder/gas-liste.png" width="240" alt="Liste der gefundenen Gassensoren">

- Von Mopeka gehen die Pro-Familie und die Standard-Familie (Standard, XL, eTrailer).
- Von Ruuvi wird nur das Datenformat 5 angezeigt.
- Thermometer von ORIA und baugleiche (Brifit, ThermoPlus, SensorBlue; App "Sensor
  Blue") heißen in der Liste "SensorBlue" mit den letzten vier Zeichen ihrer Adresse,
  weil sich die Marke nicht aus dem Funk erkennen lässt. Ruuvi und SensorBlue stehen in
  derselben Liste, und Innen und Außen dürfen verschiedene haben. Der Knopf am Sensor wird
  nicht ausgewertet.
- Ein Thermometer gehört nur zu einem Platz. Hängst du es um, beginnt der Verlauf beider
  Felder neu.
- **Zuordnung löschen:** Die Rückfrage "Löschen?" ändert erst mit "Löschen" etwas.

## Die Sensorseiten

**Gas:** Füllstand, Füllhöhe, Flaschengröße, Sensor, Signal, Sensorbatterie und wann
zuletzt etwas ankam. Mit "Sensor oder Größe ändern" suchst du neu. Gerechnet wird wie in
der Mopeka-App zwischen "leer" (38 mm) und "voll" (11 kg: 366 mm, 5 kg: 280 mm). Die
Standard-Sensoren senden rohe Echos, die Füllhöhe rechnet der Sticky selbst. Kommt kein
brauchbares Echo, bleibt der letzte Wert stehen, bis er zu alt ist.

**Innen:** Mit dem eingebauten Sensor misst der Sticky am Ladekabel und in der Sonne
einige Grad zu warm. Mit Ruuvi oder SensorBlue siehst du dort
Temperatur, Feuchte, Signal und Sensorbatterie, so wie auf der Seite "Außen".

**Batterien:** oben der Wert, der auch auf der Übersicht steht, darunter SmartShunt und
zwei Supervolt. Ist ein SmartShunt zugeordnet, gilt nur er. Sonst zeigt die Übersicht den
Mittelwert der Supervolt.

<img src="bilder/batterien.png" width="240" alt="Seite Batterien">

**SmartShunt:** Ladestand, beide Spannungen, Strom, Restlaufzeit. Die Starterbatterie
erscheint nur, wenn sie am Aux-Eingang angeschlossen und dort als "Starterbatterie"
eingestellt ist.

**Supervolt SX100:** Ladestand, Spannung, Strom und Temperatur. Schließe vorher die
Supervolt-App. Der Sticky liest nur, er schaltet nichts.

## Wassertank

<img src="bilder/wasser-detail.png" width="240" alt="Sensorseite Wasser">

Der SuperSense braucht seine 12-V-Versorgung und nimmt nur eine Verbindung an:
**Schließe vorher seine App.** Stelle auf der Seite "Wasser" mit "−5" und "+5" die
Tankgröße ein (5 bis 500 Liter).

Unter dem Rohwert steht "Empfangen", wenn der Sensor nach dem Weckbefehl neu gemeldet
hat, und "Gelesen", wenn der Sticky nur den gespeicherten Wert lesen konnte. Der kann alt
sein.

Abgefragt wird höchstens einmal pro Stunde, außerdem nach AI und beim Öffnen der Seite.
Nach drei erfolglosen Abfragen nur noch alle 4 Stunden. War der Sensor gar nicht zu
hören, wird er abgefragt, sobald er wieder auftaucht. Für die Supervolt gilt dasselbe.

### Tank abgleichen

**Gleiche den Tank ab, sonst kann der Füllstand deutlich falsch sein.** Die Vorgabe
(leer 0, voll 2475) passt nicht zu jedem Tank. Es gibt zwei Wege.

**Am Gerät:**

1. Bringe den Tank auf eine bekannte Menge, am besten erst leer und dann voll.
2. Tippe auf "Tank abgleichen" und stelle die Menge ein ("Leer", "Voll" oder "−5"/"+5").
3. Tippe auf "Menge merken". Der Sticky fragt dafür neu ab und übernimmt nur eine neue
   Messung. Bleibt sie aus, erscheint nach bis zu 75 Sekunden "Keine neue Messung", und
   der Abgleich bleibt, wie er war.

Zwischen 2 bis 6 gespeicherten Punkten rechnet der Sticky gerade, außerhalb gilt leer
bzw. voll.

**Datei aus der SuperSense-App laden:**

1. Sichere in der SuperSense-App die Einstellungen als Datei.
2. Tippe am Sticky unter "Tank abgleichen" auf "Mit dem Handy laden".
3. Scanne den QR-Code und wähle auf der Seite die Datei.

Die Datei bleibt auf dem Handy, gesendet werden nur Tankgröße und Rohwerte. Öffnet das
Anmeldefenster keine Dateiauswahl, rufe `192.168.4.1` in Safari oder Chrome auf.

Löschst du die Zuordnung, bleiben Tankgröße und Abgleich stehen. Bei einem anderen Sensor
gilt wieder die Vorgabe.

## SmartShunt einrichten

1. Schalte in VictronConnect beim SmartShunt "Instant Readout" ein und kopiere in den
   Produktinformationen den Schlüssel. Schließe VictronConnect danach.
2. Am Sticky: Einstellungen → Batterien → SmartShunt → "SmartShunt suchen" → Gerät wählen.
3. Scanne den QR-Code mit dem Handy. Die Seite öffnet sich meist von selbst, sonst rufe
   `192.168.4.1` auf.
4. Füge den Schlüssel ein und tippe auf "Speichern".

- Das WLAN des Sticky läuft nur, solange die Schlüsselseite offen ist, höchstens
  5 Minuten. Name und Passwort sind jedes Mal neu.
- Zugeordnet ist der SmartShunt erst, wenn der Schlüssel passt.
- Passt er nicht, nennt die Handy-Seite den Grund: den Anfang, mit dem der Schlüssel
  beginnen muss, oder dass später ein Zeichen falsch ist.
- Zeigen die Batterien danach "--" oder Unsinn, gib den Schlüssel neu ein.
- Bei "Kein Empfang" geh näher heran und tippe auf "Noch einmal versuchen".
- Der Schlüssel bleibt im Speicher des Sticky und erscheint in keiner Ausgabe.
  "Zuordnung löschen" entfernt ihn. Eine Sicherung des ganzen Speichers enthält ihn, gib
  so eine Datei nicht weiter.

## Uhr

<img src="bilder/uhr.png" width="240" alt="Seite Uhr">

Stelle die Uhr einmal, auch wenn schon eine Uhrzeit angezeigt wird. Sie kann noch von der
Originalfirmware stammen.

1. Einstellungen → "Uhr" → "Mit dem Handy stellen".
2. Scanne den QR-Code und tritt dem WLAN bei.
3. Die Seite öffnet sich und stellt die Uhr von selbst. Falls nicht, rufe `192.168.4.1`
   auf.

Sommer- und Winterzeit stellt der Sticky danach selbst um, wenn dein Handy in einer Zone
mit EU-Regel ist (West-, Mittel- und Osteuropa). Sonst gilt der Abstand zur Weltzeit vom
Moment des Stellens. Bist du in einer anderen Zeitzone, stelle die Uhr neu.

## Verlauf

<img src="bilder/verlauf-gas.png" width="240" alt="Verlauf einer Gasflasche">

Tippe auf der Übersicht einen Wert an. Du kannst zwischen 24 Stunden, 7 und 30 Tagen
wählen.

- Je Intervall wird ein Messwert gespeichert. Ohne Empfang oder ohne gestellte Uhr bleibt
  eine Lücke.
- Löschst du eine Zuordnung oder wechselst Sensor oder Flaschengröße, beginnt der Verlauf
  dieses Feldes neu.
- Stellst du die Uhr zurück, gelten für doppelte Zeiten die neueren Werte.
- Der Verlauf bleibt bei einem Update erhalten.

## Schlafen

Im Akkubetrieb schläft der Sticky nach 60 Sekunden ohne Eingabe. Oben erscheint dann ein
Mond.

- Zum nächsten Intervall wacht er kurz auf, liest die Sensoren, zeichnet die Übersicht
  und schläft weiter. Das WLAN startet dabei nie.
- Antwortet ein Sensor dreimal hintereinander nicht, wartet der Sticky nicht mehr lange
  auf ihn. Mit dem nächsten Wert zählt er wieder normal.
- **AI weckt ihn:** Sofort erscheint die Übersicht mit den gespeicherten Werten, nach
  spätestens 10 Sekunden mit neuen.
- Unter 0 °C zeichnet er beim automatischen Aufwachen nicht; das alte Bild bleibt stehen.
- Am Kabel schläft er nie. Steckst du ihn im Schlaf ein, merkt er das erst beim nächsten
  Aufwachen.
- Bei Frost lädt der Akku nicht.

## Laufzeit

Bei 30 Minuten Intervall hält der Akku etwa 3 bis 4 Wochen, bei schwachem Empfang
weniger. Das ist aus einzelnen Nächten hochgerechnet, nicht über Wochen gemessen. Kürzere
Intervalle und häufiges Drücken von AI verkürzen die Zeit.

## Fehlerhilfe

| Problem | Lösung |
| --- | --- |
| Ein Sensor wird nicht gefunden | Näher herangehen, die Hersteller-App schließen, prüfen, ob der Sensor Strom hat |
| Der Mopeka taucht nicht auf | Während der Suche den Knopf am Sensor drücken |
| Statt eines Werts steht "--" | Seit Längerem kein Empfang. AI drücken und kurz warten. |
| "Keine Verbindung" beim Wasser | 12-V-Versorgung prüfen, SuperSense-App schließen |
| Der Füllstand im Tank stimmt nicht | [Tank abgleichen](#tank-abgleichen) |
| Die Innentemperatur ist zu hoch | Am Ladekabel und in der Sonne misst der Sticky einige Grad zu warm |
| Kein Verlauf | Die Uhr ist nicht gestellt |
| Die Handy-Seite öffnet sich nicht | Im Browser `192.168.4.1` aufrufen |
| Der Sticky reagiert nicht | AI drücken. Hängt das Programm, startet er nach 60 Sekunden selbst neu. |
