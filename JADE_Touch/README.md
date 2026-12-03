# JADE Touch – JADE mit Farbdisplay, Touch und Sprachausgabe

> **Andere Hardware als das Haupt-JADE.** JADE Touch läuft auf einem **Freenove ESP32-S3 Display (FNK0104B)** mit 2,8-Zoll-Farbdisplay, Touchscreen und Lautsprecher, nicht auf dem ESP8266 mit OLED. Sketch, Bibliotheken, Board-Einstellungen und Installation sind deshalb verschieden. Was gleich bleibt: die Seiten, die Datenquellen und die Weboberfläche.
> Zum Original für den ESP8266: [README im Hauptordner](../README.md).

![Die Seiten von JADE Touch](../docs/bilder/touch/touch-uebersicht.png)

## Was anders ist als beim Original

| | JADE (Original) | JADE Touch |
|---|---|---|
| Board | ideaspark NodeMCU ESP8266 mit 0,96" OLED | Freenove ESP32-S3 Display FNK0104B |
| Display | 128 × 64, einfarbig | 320 × 240, Farbe (ILI9341) |
| Bedienung | nur über die Weboberfläche | zusätzlich **Wischen** zwischen den Seiten |
| Ton | – | **Vorlesen** jeder Seite auf Knopfdruck oder automatisch, deutsche Neural-Stimme |
| Nachrichten | Überschrift | Antippen zeigt **mehr zur Meldung**; **Eilmeldungen** der tagesschau mit Warnton |
| Standby | – | Display geht nach einigen Durchläufen aus; ein **Geräusch** (Mikrofon) oder eine Berührung weckt es |
| Datenabruf | zwischen zwei Seiten, nacheinander | in einer eigenen Aufgabe auf dem zweiten Prozessorkern, das Display bleibt immer flüssig |
| Grafikbibliothek | U8g2 | LovyanGFX (mit U8g2-Schriften) |
| Adresse im Netz | `jade.local`, Hotspot „JADE-Setup“ | `jade-touch.local`, Hotspot „JADE-Touch-Setup“ |

Beide Geräte können gleichzeitig im selben Netz laufen.

## Bedienung am Display

- **Wischen** nach links blättert weiter, nach rechts zurück. Die Seite folgt dem Finger wie auf dem iPhone. Ein kurzer, schneller Wisch reicht auch.
- **Vorlesen** (Taste unten rechts): liest die gezeigte Seite in ganzen Sätzen vor, zum Beispiel „In Köln sind es jetzt 6 Grad, bedeckt. Heute höchstens 6 und mindestens 2 Grad.“ Solange vorgelesen wird, bleibt die Seite stehen.
- **Leuchte auf der Rückseite:** Während vorgelesen wird, leuchtet die RGB-LED hinten am Board sanft blau auf die Wand. Ihre Helligkeit folgt der Lautstärke der Stimme.
- **Stumm:** Während die Stimme spricht, wird aus „Vorlesen“ die Taste „Stumm“. Ein Tipp beendet die Ansage.
- **Automatisch vorlesen:** Ist der Schalter in der Weboberfläche an, liest JADE Touch jede neue Seite vor. Im Nachtmodus bleibt es still. Am Display schaltet ein **langer Druck** auf die Taste das automatische Vorlesen ein oder aus. Ist es an, ist das Lautsprecher-Symbol blau. „Stumm“ schaltet es ebenfalls ab.
- **Mehr zur Nachricht:** Tippen auf eine Nachricht zeigt die Überschrift mit dem Anreißertext der tagesschau (zwei bis vier Sätze, eine Seite). Die Seite bleibt so lange stehen, wie man im Schnitt zum Lesen braucht (etwa 180 Wörter pro Minute, 6 bis 45 Sekunden), danach geht es zur nächsten Nachricht. Erneutes Tippen führt zurück zur Überschrift. „Vorlesen“ liest dann auch den Text vor.
- **Eilmeldung:** Gibt die tagesschau eine Eilmeldung heraus, unterbricht JADE Touch die Anzeige, weckt das Display auch aus dem Standby und zeigt die Meldung mit rotem Etikett mindestens eine Minute lang. Dazu ertönt ein anschwellender Doppelton (880/660 Hz, in 4 Sekunden von leise auf die eingestellte Lautstärke, mindestens 40), die LED blinkt rot. Nachts bleibt der Ton aus. Ist automatisches Vorlesen an, wird die Meldung danach vorgelesen. Anschließend bleibt die Seite in der Seitenfolge, bis die tagesschau die Eilmeldung zurücknimmt (höchstens drei Stunden). Ohne Eilmeldung ist die Seite unsichtbar.
- Die **Punkte unten links** zeigen, auf welcher Seite du bist.
- **Nachts** ist das Display gedimmt oder aus; eine Berührung macht es 30 Sekunden lang hell.
- **Standby:** Nach einer einstellbaren Zahl von Durchläufen durch alle Seiten (1 bis 10) geht das Display aus. Wie lange es an bleibt, ergibt sich also aus den Anzeigezeiten der Seiten. Im Standby atmet die LED auf der Rückseite ruhig blau. Ein **Geräusch** oder eine **Berührung** weckt das Display, es beginnt dann wieder mit der ersten Seite. Die eigene Stimme beim Vorlesen weckt es nicht.
- Ohne Berührung wechseln die Seiten wie beim Original von selbst.

Das **Mikrofon** dient nur zum Aufwecken aus dem Standby. Die Firmware misst lediglich die Lautstärke (etwa alle 23 ms) und vergleicht sie mit der Weckschwelle; es wird nichts aufgezeichnet, gespeichert oder übertragen. Die Empfindlichkeit stellst du in der Weboberfläche ein (0 = Mikrofon aus, 1 = nur laute Geräusche, 10 = sehr empfindlich). Eine Live-Pegelanzeige mit Markierung der Schwelle hilft dabei. Ein ruhiger Raum liegt bei etwa −74 dB, Stufe 7 (Voreinstellung) weckt ab −51 dB.

## Hardware

- **Freenove ESP32-S3 Display FNK0104B** (2,8", 240 × 320, kapazitiver Touch). ESP32-S3 mit 16 MB Flash und 8 MB PSRAM, Audio-Codec ES8311 mit Verstärker, Lautsprecher am PH1.25-Anschluss.
- USB-C-Kabel und Netzteil
- Für die Sprachausgabe: ein Rechner im Heimnetz, der den **JADE-Sprachdienst** ausführt (zum Beispiel ein Raspberry Pi, siehe unten)

Die Variante FNK0104A (ohne Touch) zeigt die Seiten auch, kann aber nicht wischen und nicht vorlesen.

| Funktion | Pins |
|---|---|
| Display (SPI) | MOSI 11, SCLK 12, MISO 13, CS 10, DC 46, Hintergrundlicht 45 |
| Touch FT6336U (I²C `0x38`) | SDA 16, SCL 15, Reset 18 |
| Audio ES8311 (I²C `0x18`, I²S) | MCLK 4, BCLK 5, WS 7, DOUT 8, DIN 6 (Mikrofon); Verstärker an GPIO 1 (LOW = an) |
| RGB-LED (WS2812, Rückseite) | GPIO 42 |

## Installation

Getestet mit `arduino-cli` 1.6 auf einem Raspberry Pi 5.

**1. ESP32-Unterstützung installieren**

```bash
arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index
arduino-cli core install esp32:esp32@3.3.13
```

Getestet mit Core 3.3.13. Die Version 4.0 ist noch nicht getestet.

**2. Bibliotheken installieren**

```bash
arduino-cli lib install LovyanGFX U8g2 WiFiManager ArduinoJson
```

Getestete Versionen: LovyanGFX 1.3.0, U8g2 2.36 (nur für die Schriften), WiFiManager 2.0.17, ArduinoJson 7.4. Der Treiber für den Audio-Codec (`es8311.cpp`, Apache-2.0, von Espressif) liegt im Sketch-Ordner. Er ist so angepasst, dass er über `Wire` spricht. Der Originaltreiber aus den Freenove-Beispielen bringt das Board mit Core 3.x in eine Neustart-Schleife („CONFLICT! driver_ng“).

**3. Passwort für Updates per WLAN** (optional): `JADE_Touch/secrets.h` anlegen, genau wie beim Original:

```c
#pragma once
#define OTA_PASSWORD "ein-langes-zufälliges-passwort"
```

**4. Kompilieren und per USB hochladen**

```bash
FQBN="esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi"
arduino-cli compile --fqbn "$FQBN" --upload -p /dev/ttyACM0 JADE_Touch
```

Das Board meldet sich über seine eingebaute USB-Schnittstelle, unter Linux als `/dev/ttyACM0`, auf dem Mac als `/dev/cu.usbmodem…`. Klappt das Hochladen nicht, die Taste BOOT gedrückt halten und kurz RESET drücken.

**5. Weitere Updates per WLAN**

```bash
arduino-cli compile --fqbn "$FQBN" --output-dir build JADE_Touch
python3 ~/.arduino15/packages/esp32/hardware/esp32/3.3.13/tools/espota.py \
  -i jade-touch.local -a "DEIN-OTA-PASSWORT" -f build/JADE_Touch.ino.bin
```

## Erste Einrichtung

1. Beim ersten Start zeigt das Display **„WLAN einrichten“** mit einem QR-Code. Scanne ihn mit dem iPhone, oder verbinde dich von Hand mit dem WLAN **„JADE-Touch-Setup“**.
2. Die Einrichtungsseite öffnet sich meist von selbst, sonst im Browser `192.168.4.1` aufrufen. Dort WLAN wählen und Passwort eingeben.
3. Danach ist die Weboberfläche unter **http://jade-touch.local** erreichbar. Alle Einstellungen funktionieren wie beim [Original](../README.md#erste-einrichtung): Abfahrten, Müllabfuhr, Wetter-Standort, FRITZ!Box, Nachtmodus, Reihenfolge der Seiten.
4. Im Abschnitt **Vorlesen** die Adresse des Sprachdienstes eintragen, zum Beispiel `http://raspberrypi.local:8765`, und mit „Probehören“ testen.

## Der JADE-Sprachdienst

Der ESP32 kann selbst keine natürlich klingende deutsche Sprache erzeugen. Das übernimmt ein kleiner Dienst im Heimnetz (`sprachdienst/jade_tts.py`). JADE Touch schickt ihm den Text der Seite und bekommt eine fertige WAV-Datei zurück (44,1 kHz, 16 Bit, mono). Die lädt es in den PSRAM und spielt sie ab.

Für die Stimmen nutzt der Dienst die Neural-Stimmen von Microsoft Edge über die Bibliothek [edge-tts](https://github.com/rany2/edge-tts). Das ist kostenlos und braucht keinen Schlüssel, aber eine Internetverbindung. Zu Microsoft geht nur der vorgelesene Text. Zur Auswahl stehen in der Weboberfläche:

| Stimme | |
|---|---|
| Tanja | Deutsch (Deutschland), Standard |
| Ava, Emma | mehrsprachig, sehr natürlich, sprechen auch Deutsch |
| Ingrid, Leni | Deutsch aus Österreich bzw. der Schweiz |

**Installation auf einem Raspberry Pi** (oder einem anderen Linux-Rechner mit Python 3 und ffmpeg):

```bash
sudo apt install ffmpeg python3-venv
mkdir -p ~/jade-tts && cp JADE_Touch/sprachdienst/* ~/jade-tts/
python3 -m venv ~/jade-tts/venv
~/jade-tts/venv/bin/pip install -r ~/jade-tts/requirements.txt
~/jade-tts/venv/bin/python ~/jade-tts/jade_tts.py     # Test, läuft auf Port 8765
```

Testen im Browser: `http://<rechner>:8765/tts?text=Hallo` spielt eine WAV-Datei ab.

Damit der Dienst nach jedem Neustart automatisch läuft, gibt es eine systemd-Unit. Sie geht vom Benutzer `pi` und dem Ordner `~/jade-tts` aus. Bei einem anderen Benutzer passt du `User=` und die Pfade in der Datei an.

```bash
sudo cp ~/jade-tts/jade-tts.service /etc/systemd/system/
sudo systemctl enable --now jade-tts
```

Der Dienst hält die letzten 40 Ansagen im Speicher, Wiederholungen kommen deshalb sofort. Eine neue Ansage dauert etwa 2 bis 4 Sekunden.

## Projektstruktur

```
JADE_Touch/
├── JADE_Touch.ino   Firmware: Seiten, Touch, Vorlesen, Datenabruf, Webserver
├── web.h            Weboberfläche (wie beim Original, mit Farb-Live-Ansicht und Abschnitt „Vorlesen“)
├── types.h          Datenstrukturen
├── es8311.*         Treiber für den Audio-Codec (Espressif, angepasst)
├── secrets.h        OTA-Passwort, nur lokal (nicht im Repository)
└── sprachdienst/
    ├── jade_tts.py        Sprachdienst (Text → WAV)
    ├── jade-tts.service   systemd-Unit
    └── requirements.txt
```

## Schnittstellen

Wie beim Original (`/`, `/api/state`, `/api/config`, `/wifi`), dazu:

| Adresse | Methode | Zweck |
|---|---|---|
| `/screen` | GET | Aktueller Bildschirminhalt als PNG (320 × 240) |
| `/screen?p=<Seite>` | GET | Eine bestimmte Seite als PNG, z. B. `?p=rain` |
| `/api/speak` | POST | Aktuelle Seite vorlesen; mit `text=…` einen eigenen Text; während des Vorlesens: stoppen |
| `/api/breaking` | POST | Probe-Eilmeldung mit Warnton anzeigen (verschwindet nach drei Minuten) |
| `/screen?p=news1&more=1` | GET | Nachricht in der Detailansicht als PNG |
| `/api/mic` | GET | Lautester Mikrofonpegel seit der letzten Abfrage in dB, Weckschwelle, Standby-Zustand (`{"l":-73,"t":-51,"s":1}`) |

Zusätzliche Felder für `/api/config`: `tts` (Adresse des Sprachdienstes), `voice` (z. B. `de-DE-TanjaNeural`), `vol` (Lautstärke 0–100), `auto` (Seiten automatisch vorlesen, `1`/`0`), `sby` (Standby, `1`/`0`), `cyc` (Durchläufe bis Standby, 1–10), `sens` (Mikrofon-Empfindlichkeit 0–10), `alarm` (Warnton bei Eilmeldungen, `1`/`0`).

```bash
curl -d 'text=Der Kaffee ist fertig.' http://jade-touch.local/api/speak
```

## Technische Details

- **Bildaufbau:** Jede Seite wird in einen Bildspeicher (Sprite, 320 × 240, 16 Bit, im PSRAM) gezeichnet und dann als Ganzes zum Display geschickt. Für das Wischen liegen zwei Sprites nebeneinander und werden versetzt ausgegeben. Der SPI-Bus läuft mit 40 MHz.
- **Schriften:** FreeUniversal und Logisoso aus der U8g2-Sammlung, mit Umlauten. LovyanGFX kann U8g2-Schriften direkt nutzen. Formen und Symbole werden kantengeglättet gezeichnet.
- **Datenabruf:** Eine eigene FreeRTOS-Aufgabe auf Kern 0 holt die Daten, ein Mutex schützt sie beim Zeichnen. Touch und Animation laufen auf Kern 1 und bleiben so immer flüssig, auch während eines langsamen HTTPS-Abrufs.
- **Touch:** Der FT6336U wird direkt per I²C abgefragt (Register `0x02` bis `0x06`). Für das Querformat gilt `x = 319 − y_roh`, `y = x_roh`.
- **Ton:** I²S mit 44,1 kHz, MCLK = 256 × fs für den ES8311. Die Lautstärke wird in Software eingestellt. Der Verstärker ist nur während einer Ansage eingeschaltet, damit es dazwischen nicht rauscht.
- **Eilmeldungen:** Alle 2 Minuten fragt JADE Touch die kleine Statusabfrage `api2u/newStoriesCount` der tagesschau ab (etwa 260 Byte), die auch die tagesschau-App nutzt. Ihre Liste `breakingNews` ist leer, solange es keine Eilmeldung gibt. Ist sie gefüllt, liest JADE Touch einmal den Nachrichten-Feed `api2u/homepage` (gefiltert beim Einlesen, nur Titel, erster Satz, Zeit) und nimmt die Meldung mit `breakingNews: true`. Welche Meldung schon angekündigt wurde, merkt sich das Board im Flash, damit ein Neustart nicht erneut Alarm gibt. Die Nutzungsbedingungen der tagesschau-API erlauben höchstens 60 Abrufe pro Stunde und nur die private Nutzung.
- **Warnton:** wird auf dem Board berechnet (Sinus mit zwei Obertönen, weiche Tonübergänge), kein Sprachdienst nötig.
- **Mikrofon:** Derselbe I²S-Bus liest parallel den ADC des ES8311 (eigener Empfangskanal, eigene Aufgabe). Pro Block von 1024 Samples wird der Effektivwert ohne Gleichanteil berechnet und in dB umgerechnet. Während einer Ansage und 1,5 Sekunden danach wird der Pegel ignoriert.

## Lizenz

[MIT](../LICENSE), wie das ganze Projekt. Ausnahme: `es8311.cpp`, `es8311.h` und `es8311_reg.h` stehen unter Apache-2.0 (Espressif Systems).
