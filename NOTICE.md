# Übernommene Bausteine

sticky-van selbst steht unter der [MIT-Lizenz](LICENSE). Hier steht, was von anderen
stammt: Code, Daten und die Angaben, nach denen eigener Code geschrieben ist.

**Inhalt:** [Im Quellcode](#im-quellcode) · [Testdaten](#testdaten) ·
[Nur Fakten übernommen](#nur-fakten-übernommen) · [In der fertigen Firmware](#in-der-fertigen-firmware) ·
[Auf der Installationsseite](#auf-der-installationsseite) · [Nur zum Bauen](#nur-zum-bauen)

## Im Quellcode

| Baustein | Verwendung | Lizenz |
| --- | --- | --- |
| [OSHW-reTerminal-Sticky](https://github.com/Seeed-Projects/OSHW-reTerminal-Sticky) von Seeed Studio | Treiber in `components/gt911`, `components/seeed_epaper`, `components/debug_logging`; Teile von `main/hw/` und `core/power/battery.h`, zum Teil angepasst (siehe Dateiköpfe) | [MIT](components/LICENSE-Seeed) |
| [espressif/button](https://github.com/espressif/esp-iot-solution/tree/master/components/button) 4.1.6 | Tasten, `components/button`, mit [eigenen Änderungen](components/button/LOCAL_PATCHES.md) | [Apache-2.0](components/button/license.txt) |
| [QR-Code-generator](https://github.com/nayuki/QR-Code-generator) 1.8.0 von Project Nayuki | QR-Codes, `core/third_party/qrcodegen` | MIT (Text im Dateikopf) |
| [Barlow](https://github.com/jpt/barlow) Semi Condensed, Copyright 2017 The Barlow Project Authors | Schrift auf dem Display: `assets/fonts` und die daraus erzeugte `core/ui/fonts_data.cpp` | [SIL OFL 1.1](assets/fonts/OFL.txt) |

## Testdaten

| Quelle | Verwendung | Lizenz |
| --- | --- | --- |
| [aiobmsble](https://github.com/patman15/aiobmsble), `tests/bms/test_jbd_bms.py`, Copyright (c) 2024-present Patrick Loschmidt | zwei Antwortrahmen in `test/link_tests.cpp`; Feldbelegung nach `jbd_bms.py` in `core/decoder/jbd.*` | [Apache-2.0](test/aiobmsble-LICENSE.txt) |
| [victron-ble](https://github.com/keshavdv/victron-ble), `tests/test_battery_monitor.py` | Testpakete und öffentlicher Testschlüssel in den Tests und im Testmodus; Paketaufbau in `core/decoder/victron.*` | Unlicense (gemeinfrei) |
| [Ruuvi Data Format 5](https://docs.ruuvi.com/communication/bluetooth-advertisements/data-format-5-rawv2) | Paketaufbau in `core/decoder/ruuvi.*`; Testvektoren, die MAC darin ist ersetzt | Herstellerdokumentation |

## Nur Fakten übernommen

Der Code hierzu ist selbst geschrieben. Aus den genannten Quellen stammen nur Angaben zum
Protokoll (Kennungen, Aufbau der Pakete, Formeln, Zahlenwerte), **kein Code**.

| Quelle | Was daraus stammt | Lizenz der Quelle |
| --- | --- | --- |
| [mopeka-iot-ble](https://github.com/Bluetooth-Devices/mopeka-iot-ble) | Mopeka Pro: Paketaufbau, Modellkennungen, Füllhöhenformel | [MIT](licenses/mopeka-iot-ble-MIT.txt) |
| [ThermoBeacon](https://github.com/iskalchev/ThermoBeacon) (`tb_protocol.py`), Copyright (c) 2021 Ivko Kalchev | ORIA und baugleiche: Herstellerkennungen und Paketaufbau | MIT |
| [thermobeacon-ble](https://github.com/Bluetooth-Devices/thermobeacon-ble) (`parser.py`), Copyright (c) 2022 J. Nick Koston | ORIA und baugleiche: dieselben Angaben | MIT |
| [ESPHome `mopeka_std_check`](https://github.com/esphome/esphome/tree/dev/esphome/components/mopeka_std_check) | Mopeka Standard: Paketaufbau, Typkennungen, Formeln für Batterie, Temperatur und Schallgeschwindigkeit, Mindestwerte für ein gültiges Echo | GPL-3.0 (C++-Teil) |
| [ESPHome, Tanktabelle](https://github.com/esphome/esphome/blob/dev/esphome/components/mopeka_std_check/sensor.py) `EUROPE_11KG` | die Werte 38 und 366 mm für die 11-kg-Flasche | MIT (Python-Teil) |
| [supersense-laser-pro-ha](https://github.com/brewie12/supersense-laser-pro-ha) | SuperSense: Kanäle, Weckbefehl, 8 Byte mit vier BCD-Werten, 9999 | keine Lizenzdatei |
| [VanNode](https://github.com/hflocki/vannode) | SuperSense: dieselben Angaben | GPL-3.0 |

Beide SuperSense-Quellen nennen ihrerseits
[supersense-homeassistant](https://github.com/adahmen/supersense-homeassistant) (MIT, von
adahmen) als Ausgangspunkt.

## In der fertigen Firmware

Die Firmware-Datei enthält außer den Teilen oben:

| Baustein | Lizenz |
| --- | --- |
| [ESP-IDF](https://github.com/espressif/esp-idf) v5.4 samt den Funkbibliotheken von Espressif (WLAN, Bluetooth, Funkteil) | [Apache-2.0](licenses/Apache-2.0.txt) |
| [Apache Mynewt NimBLE](https://github.com/apache/mynewt-nimble) (Bluetooth) | [Apache-2.0](licenses/Apache-2.0.txt), [NOTICE](licenses/nimble-NOTICE.txt) |
| [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) (wahlweise Apache-2.0 oder GPL-2.0; hier Apache-2.0) | [Apache-2.0](licenses/Apache-2.0.txt) |
| FreeRTOS, lwIP, wpa_supplicant, TLSF, http_parser, linenoise, argtable3, Xtensa HAL | [MIT bzw. BSD](licenses/esp-idf-weitere.txt) |
| newlib (C-Bibliothek) | [BSD und weitere](licenses/newlib.txt) |
| libgcc und libstdc++ aus dem GCC-Compiler | GPL-3.0 **mit** der [GCC Runtime Library Exception](https://www.gnu.org/licenses/gcc-exception-3.1.html), die die Weitergabe in Programmen unter anderen Lizenzen erlaubt |

## Auf der Installationsseite

`web/vendor/esp-web-tools` ist der unveränderte Ordner `dist/web` aus dem npm-Paket.

| Baustein | Lizenz |
| --- | --- |
| [ESP Web Tools](https://github.com/esphome/esp-web-tools) 10.5.2 | [Apache-2.0](licenses/Apache-2.0.txt) |
| [esptool-js](https://github.com/espressif/esptool-js) 0.7.0 | [Apache-2.0](licenses/Apache-2.0.txt) |
| Flasher-Stubs aus [esp-flasher-stub](https://github.com/espressif/esp-flasher-stub) 1.2.2, in esptool-js enthalten (wahlweise Apache-2.0 oder MIT) | [Apache-2.0](licenses/Apache-2.0.txt) |
| [Improv Wi-Fi Serial SDK](https://github.com/improv-wifi/sdk-serial-js) 3.0.0 | [Apache-2.0](licenses/Apache-2.0.txt) |
| [Material Web](https://github.com/material-components/material-web) 2.5.0 | [Apache-2.0](licenses/Apache-2.0.txt) |
| [Lit](https://github.com/lit/lit) 3.3.3 mit seinen Teilpaketen | [BSD-3-Clause](licenses/esp-web-tools-pakete.txt) |
| pako 2.2.0 | [MIT und Zlib](licenses/esp-web-tools-pakete.txt) |
| atob-lite 2.0.0 | [MIT](licenses/esp-web-tools-pakete.txt) |
| tslib 2.9.1 | [0BSD](licenses/esp-web-tools-pakete.txt) |

## Nur zum Bauen

| Baustein | Verwendung | Lizenz |
| --- | --- | --- |
| [espressif/cmake_utilities](https://components.espressif.com/components/espressif/cmake_utilities) 0.5.3 | wird beim Bauen geladen, steckt nicht in der Firmware | Apache-2.0 |

Die Produkt- und Firmennamen gehören ihren Inhabern. sticky-van ist mit keinem von ihnen
verbunden.
