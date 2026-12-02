# JADE – Just another DevicE

JADE ist ein kleines Infodisplay auf Basis eines ESP8266 mit eingebautem 0,96-Zoll-OLED. Es zeigt im Wechsel Uhrzeit und Datum, deine DSL-Geschwindigkeit, Latenz und letzten Ausfall des Internetanschlusses, das Wetter, eine Regenwarnung, Sonnenauf- und -untergang, die nächsten Abfahrten von Bus und Bahn, die Müllabfuhr-Termine (Köln), die drei wichtigsten Nachrichten aus aller Welt sowie die Kurse von DAX und NASDAQ an. Eingestellt wird alles über eine Weboberfläche im Stil der iOS-Einstellungen, direkt vom iPhone oder Mac aus.

![JADE in Aktion](docs/bilder/jade-animation.gif)

## Zwei Varianten

Dieses Repository enthält JADE für zwei verschiedene Boards. Sketch, Bibliotheken und Installation sind getrennt:

| | **JADE** (dieser Ordner `JADE/`) | **JADE Touch** (Ordner [`JADE_Touch/`](JADE_Touch/)) |
|---|---|---|
| Board | ideaspark NodeMCU **ESP8266** mit 0,96" OLED | Freenove **ESP32-S3** Display FNK0104B |
| Display | 128 × 64, einfarbig | 2,8", 320 × 240, Farbe, **Touchscreen** |
| Audio | – | **Lautsprecher**: Seiten vorlesen, auch automatisch (deutsche Neural-Stimme über einen kleinen Sprachdienst im Heimnetz) |
| Bedienung | Weboberfläche | Weboberfläche und Wischen am Display |
| Anleitung | diese Seite | [JADE_Touch/README.md](JADE_Touch/README.md) |

Die Seiten, Datenquellen und die Weboberfläche sind bei beiden gleich. Die folgende Anleitung beschreibt die ESP8266-Variante.

<img src="docs/bilder/touch/touch-uebersicht.png" alt="JADE Touch auf dem ESP32-S3 mit Farbdisplay" width="600">

## Was JADE anzeigt

![Die Seiten von JADE](docs/bilder/display-uebersicht.png)

| Seite | Inhalt | Quelle |
|---|---|---|
| **Uhrzeit und Datum** | Große Uhr mit Sekunden, Wochentag, Datum, Kalenderwoche | Zeitserver (NTP) |
| **DSL-Leitung** | Synchronisierte Leitungsgeschwindigkeit im Down- und Upload | FRITZ!Box (UPnP, ohne Passwort) |
| **Internet** | Latenz in Millisekunden mit Verlauf der letzten 15 Minuten, letzter Ausfall, Dauer der aktuellen Verbindung | FRITZ!Box (UPnP) und eigene Messung |
| **Wetter aktuell** | Temperatur, Wettersymbol, Beschreibung, Tageshöchst- und Tiefstwert | [Open-Meteo](https://open-meteo.com) |
| **3-Tage-Vorhersage** | Heute und die nächsten zwei Tage mit Symbol, Höchst- und Tiefstwert, Regenwahrscheinlichkeit | Open-Meteo |
| **Regen** | „Regen erwartet in 5:11 Std.“ oder, wenn es schon regnet, wann er aufhört | Open-Meteo, 15-Minuten-Raster für 24 Stunden |
| **Sonne** | Sonnenauf- und -untergang am Wetter-Standort, Tagbogen mit dem aktuellen Sonnenstand, verbleibende Helligkeit; nach Sonnenuntergang die Zeiten für morgen | Eigene Berechnung, ohne Internet |
| **Abfahrten** | Bis zu drei Linien an deinen Haltestellen, jeweils in einer Richtung: nächste und übernächste Abfahrt als Uhrzeit, mit Verspätung, ausgefallene Fahrten werden ausgelassen | [Transitous](https://transitous.org) (offene Fahrplandaten mit Echtzeit) |
| **Müllabfuhr** | Nächster Termin für Restmüll, Gelbe Tonne und Altpapier; „Morgen“ und „Heute“ werden hervorgehoben | Abfallkalender der [AWB Köln](https://www.awbkoeln.de) (nur Köln) |
| **Nachricht 1–3** | Die drei Top-Meldungen aus dem Ausland, jede auf einer eigenen Seite | [tagesschau.de](https://www.tagesschau.de/ausland), RSS |
| **DAX** | Kurs, Veränderung zum Vortag in Prozent, Tagesverlauf als Mini-Chart | Yahoo Finance |
| **NASDAQ Composite** | wie DAX | Yahoo Finance |
| **QR-Code** | Code zum Abscannen, öffnet die Weboberfläche auf dem Handy | – |

Die Seiten wechseln automatisch mit einer weichen Schiebe-Animation. Jede Seite lässt sich einzeln ein- und ausschalten, hat eine eigene Anzeigedauer, und die Reihenfolge ist frei wählbar.

**Nachtmodus:** Von 22 bis 6 Uhr wird das Display stark gedimmt, auf Wunsch auch ganz ausgeschaltet. Zeitraum und Nachthelligkeit sind einstellbar.

## Weboberfläche

![Weboberfläche im hellen und dunklen Modus](docs/bilder/web-hell-dunkel.png)

Erreichbar unter **http://jade.local** (oder über die IP-Adresse, die das Display nach dem Start kurz anzeigt).

- **Live-Ansicht** des Displays, wird jede Sekunde aktualisiert
- **Seiten** ein- und ausschalten, jede mit eigener **Anzeigedauer** (Auswahl 2 bis 10 Sekunden, über die Schnittstelle bis 60)
- **Reihenfolge** der Seiten per Drag & Drop am Griff ≡ ändern, wie in iOS (mit der Tastatur: Griff fokussieren, Pfeil hoch oder runter)
- **Helligkeit** des Displays
- **Nachtmodus**: Zeitraum, Nachthelligkeit oder ganz aus
- **Abfahrten**: Haltestelle suchen, dann Linie und Richtung antippen; optional ein kurzes Logo wie „KVB“ statt der Überschrift
- **Müllabfuhr**: Straße und Hausnummer in Köln
- **Wetter-Standort** als Name und Koordinaten
- **FRITZ!Box-Adresse**, falls sie nicht das Standard-Gateway ist
- WLAN-Status, Laufzeit, freier Speicher
- **WLAN neu einrichten**

Änderungen werden sofort gespeichert und bleiben auch nach einem Stromausfall erhalten. Die Oberfläche folgt den Apple Human Interface Guidelines und schaltet automatisch in den dunklen Modus.

## Hardware

- **ideaspark NodeMCU ESP8266 Development Board mit 0,96" OLED** (ESP8266EX, 4 MB Flash, USB-Seriell über CH340)
- USB-Kabel und ein USB-Netzteil für den Dauerbetrieb

Das eingebaute OLED (SSD1306, 128 × 64 Pixel, I²C-Adresse `0x3C`) hängt bei diesem Board **nicht** an den üblichen Pins D2/D1, sondern an:

| Signal | GPIO | Pin-Beschriftung |
|---|---|---|
| SDA | GPIO12 | D6 |
| SCL | GPIO14 | D5 |

Wenn du Beispiele aus dem Internet verwendest, musst du die Pins entsprechend anpassen.

## Installation

Getestet mit `arduino-cli` 1.6 auf einem Raspberry Pi. Mit der Arduino IDE geht es genauso; dort Board und Bibliotheken über die Menüs installieren.

**1. ESP8266-Unterstützung installieren**

```bash
arduino-cli config init
arduino-cli config add board_manager.additional_urls https://arduino.esp8266.com/stable/package_esp8266com_index.json
arduino-cli core update-index
arduino-cli core install esp8266:esp8266
```

**2. Bibliotheken installieren**

```bash
arduino-cli lib install U8g2 WiFiManager ArduinoJson QRCode
```

Getestete Versionen: ESP8266-Core 3.1.2, U8g2 2.36, WiFiManager 2.0.17, ArduinoJson 7.4, QRCode 0.0.1 (Richard Moore).

**3. Passwort für Updates per WLAN festlegen**

Lege die Datei `JADE/secrets.h` an. Sie ist in `.gitignore` eingetragen und landet nie im Repository.

```c
#pragma once
#define OTA_PASSWORD "ein-langes-zufälliges-passwort"
```

Ohne diese Datei funktioniert JADE auch, nimmt Updates per WLAN dann aber ohne Passwort an.

**4. Kompilieren und das erste Mal per USB hochladen**

```bash
git clone https://github.com/AndiCologne/JADE.git
cd JADE
arduino-cli compile --fqbn esp8266:esp8266:nodemcuv2 --upload -p /dev/ttyUSB0 JADE
```

Der Port heißt unter Linux meist `/dev/ttyUSB0`, auf dem Mac `/dev/cu.usbserial-…`. Mit `arduino-cli board list` findest du ihn.

**5. Alle weiteren Updates per WLAN**

```bash
arduino-cli compile --fqbn esp8266:esp8266:nodemcuv2 --output-dir build JADE
python3 ~/.arduino15/packages/esp8266/hardware/esp8266/3.1.2/tools/espota.py \
  -i jade.local -a "DEIN-OTA-PASSWORT" -f build/JADE.ino.bin
```

Auf dem Mac liegt `espota.py` unter `~/Library/Arduino15/packages/esp8266/…`. In der Arduino IDE erscheint JADE als Netzwerk-Port „jade“. Während des Updates zeigt das Display einen Fortschrittsbalken und startet danach neu. Einstellungen bleiben erhalten.

## Erste Einrichtung

1. Beim ersten Start zeigt das Display **„WLAN einrichten“** und öffnet den Hotspot **„JADE-Setup“**.
2. Verbinde dein iPhone mit diesem WLAN. Die Einrichtungsseite öffnet sich meist von selbst, sonst im Browser `192.168.4.1` aufrufen.
3. Tippe auf **„Configure WiFi“**, wähle dein WLAN und gib das Passwort ein.
4. JADE verbindet sich, zeigt seine IP-Adresse und beginnt mit der Anzeige.

Das WLAN-Passwort wird nur auf dem Board gespeichert, nicht im Code.

**FRITZ!Box:** Für die DSL-Seite muss unter *Heimnetz → Netzwerk → Netzwerkeinstellungen* die Option **„Statusinformationen über UPnP übertragen“** aktiv sein. Bei den meisten FRITZ!Boxen ist sie das bereits.

**Abfahrten:** In der Weboberfläche unter *Abfahrten* auf „Linie hinzufügen“ tippen, die Haltestelle suchen und dann Linie und Richtung wählen. Die Richtung ergibt sich aus dem Bahnsteig. Den angezeigten Namen kannst du antippen und kürzen, damit er aufs Display passt. Die Suche fragt Transitous direkt aus deinem Browser ab und bevorzugt Haltestellen nahe dem Wetter-Standort.

**Müllabfuhr:** Straße und Hausnummer eintragen. Die Weboberfläche sucht die Adresse direkt bei der AWB Köln und zeigt an, für welche Adresse der Kalender gilt. Die Adresse wird nur auf dem Gerät gespeichert.

**Wetter-Standort:** Voreingestellt ist die Kölner Innenstadt. Trage in der Weboberfläche die Koordinaten deines Orts ein. Apple Karten zeigt sie an, wenn du einen Ort antippst und nach unten scrollst.

## Wie oft JADE Daten abruft

| Daten | Intervall | Bei Fehler |
|---|---|---|
| DSL-Leitung | alle 10 Minuten | neuer Versuch nach 1 Minute, letzter Wert bleibt stehen |
| Internet (Latenz, Verbindungsstatus) | alle 30 Sekunden | wie oben |
| Wetter, Vorhersage, Regen | alle 10 Minuten (ein gemeinsamer Abruf) | wie oben |
| Abfahrten | jede Haltestelle jede Minute | wie oben |
| Müllabfuhr | alle 3 Stunden | neuer Versuch nach 5 Minuten |
| Nachrichten | alle 15 Minuten | neuer Versuch nach 5 Minuten |
| DAX, NASDAQ | alle 2 Minuten | wie oben |

Abgerufen wird nur, wenn die zugehörige Seite eingeschaltet ist, und nur, während das Display gerade stillsteht. So bleiben die Animationen flüssig.

## Projektstruktur

```
JADE/
├── JADE/            Variante für den ESP8266 mit OLED
│   ├── JADE.ino     Firmware: Datenabruf, Display-Seiten, Animation, Webserver
│   ├── web.h        Weboberfläche (HTML, CSS, JavaScript in einer Datei)
│   ├── types.h      Datenstrukturen (Börsenkurse, Haltestellen)
│   └── secrets.h    OTA-Passwort, nur lokal (nicht im Repository)
├── JADE_Touch/      Variante für das Freenove ESP32-S3 Display mit Touch und Lautsprecher
│   ├── README.md    eigene Anleitung
│   └── sprachdienst/  Sprachdienst für das Vorlesen (Python, läuft z. B. auf einem Raspberry Pi)
├── docs/bilder/     Bilder für diese Anleitung (touch/: JADE Touch)
├── LICENSE
└── README.md
```

## Technische Details

- **Flüssige Animation:** Beide Seiten werden je einmal in den Bildspeicher gezeichnet. Für die Animation werden nur noch Spalten verschoben (12 Bilder, Ease-out), das kostet kaum Rechenzeit. Der I²C-Bus läuft mit 400 kHz.
- **Schriften:** Helvetica aus der U8g2-Bibliothek, angelehnt an die iOS-Widgets. Die große Uhr nutzt Logisoso. Die Wettersymbole sind im Stil der SF Symbols gezeichnet.
- **Sonnenzeiten:** werden auf dem Gerät aus Datum und Koordinaten des Wetter-Standorts berechnet (Sonnenaufgangsgleichung mit Lichtbrechung am Horizont), auf etwa eine Minute genau.
- **Speicher:** Etwa 24 KB RAM bleiben im Betrieb frei. HTTPS-Abrufe nutzen 1-KB-Puffer statt der üblichen 16 KB (TLS Max Fragment Length, das Yahoo und Transitous unterstützen). Mit den großen Puffern lief der Speicher voll, sobald gleichzeitig mDNS-Pakete ankamen.
- **Nachtdimmung:** Der Kontrast-Wert allein dimmt ein SSD1306 nur wenig. Für niedrige Stufen senkt JADE zusätzlich Pre-Charge und VCOMH, dadurch wird das Panel deutlich dunkler.
- **Updates per WLAN:** ArduinoOTA, abgesichert mit dem Passwort aus `secrets.h`.

### Schnittstellen

| Adresse | Methode | Zweck |
|---|---|---|
| `/` | GET | Weboberfläche |
| `/api/state` | GET | Alle aktuellen Werte, Einstellungen und Systemdaten als JSON |
| `/api/config` | POST | Einstellungen ändern (Formularfelder, nur die übergebenen werden geändert) |
| `/screen` | GET | Aktueller Bildschirminhalt als 1024 Byte (SSD1306-Bildspeicher) |
| `/wifi` | POST | WLAN-Zugang löschen und neu starten |

Seitenschlüssel: `clock`, `dsl`, `net`, `now`, `days`, `rain`, `sun`, `dep`, `waste`, `news1`, `news2`, `news3`, `dax`, `ndq`, `qr`.

Felder für `/api/config`: `p_<Seite>` (`1` oder `0`, Seite ein/aus), `t_<Seite>` (Anzeigedauer 2–60 Sekunden), `sec` (setzt die Anzeigedauer aller Seiten), `order` (Reihenfolge als Kommaliste der Seiten, z. B. `clock,dsl,net,…`; fehlende Seiten behalten ihren Standardplatz), `br` (0–255), `place`, `lat`, `lon`, `router`, `nt` (Nachtmodus `1`/`0`), `nf` und `ne` (Beginn und Ende, volle Stunde 0–23), `nb` (Nachthelligkeit 0–255), `noff` (nachts aus `1`/`0`), `dt` (Logo-Text, max. 8 Zeichen, leer = „Abfahrten“), `ws`, `wn`, `wa`, `wl` (Müllabfuhr: AWB-Straßencode, Hausnummer, Zusatz, Anzeigetext), `stops` (JSON-Liste mit bis zu drei Einträgen `{"id": Bahnsteig-ID bei Transitous, "line": "18", "name": "Anzeigename", "to": "Richtung"}`).

Beispiel: NASDAQ ausschalten und die Abfahrten 12 Sekunden lang zeigen:

```bash
curl -d 'p_ndq=0&t_dep=12' http://jade.local/api/config
```

## Gut zu wissen

- **Kein Passwort für die Weboberfläche.** Jeder in deinem Heimnetz kann die Einstellungen ändern. Für ein Infodisplay ist das üblich. Aus dem Internet ist JADE nicht erreichbar.
- **Börsenkurse:** Die Yahoo-Finance-Schnittstelle ist nicht offiziell dokumentiert. Sie läuft zuverlässig, kann sich aber ändern. Die Kurse sind etwa 15 Minuten verzögert. Am Wochenende zeigt JADE den Schlusskurs vom Freitag.
- **HTTPS ohne Zertifikatsprüfung:** Für die Kursabfrage prüft der ESP8266 das Zertifikat nicht, weil er keinen Zertifikatsspeicher hat. Es werden nur öffentliche Kurse gelesen, keine Daten gesendet.
- **Latenz:** JADE misst die Zeit für einen TCP-Verbindungsaufbau zu `1.1.1.1` (Cloudflare), das entspricht einem Ping. Die WLAN-Strecke zur FRITZ!Box ist mitgemessen, der Wert liegt deshalb ein paar Millisekunden über dem, was ein per Kabel angeschlossener Rechner sieht.
- **Letzter Ausfall:** Die FRITZ!Box meldet ohne Passwort, seit wann die aktuelle Internetverbindung besteht. Der Beginn dieser Verbindung gilt als Ende des letzten Ausfalls. Erlebt JADE einen Ausfall selbst mit, kennt es auch dessen Dauer. Auch eine nächtliche Zwangstrennung durch den Anbieter zählt als Ausfall.
- **Nachrichten:** die ersten drei Meldungen aus dem RSS-Feed „Ausland“ der tagesschau, in der Reihenfolge der Redaktion. Gezeigt wird nur die Überschrift, immer in der größten Schrift, mit der sie vollständig auf das Display passt (crox, fünf Größen), mit etwas mehr Zeilenabstand, damit die Fläche ausgefüllt ist. Weil crox an der Stelle der Umlaute kyrillische Buchstaben hat, zeichnet JADE Umlaute und Akzente (ä, é, ñ …) selbst über den Grundbuchstaben.
- **Abfahrten:** Transitous ist ein gemeinschaftlich betriebener, offener Dienst. Die Echtzeitdaten kommen aus DELFI, dem bundesweiten Fahrplan-Datenpool. Sie decken ganz Deutschland ab, nicht nur Köln.
- **Uhrzeit:** kommt per NTP aus dem Internet, mit automatischer Sommerzeit.

## Fehlerbehebung

| Problem | Lösung |
|---|---|
| Display zeigt „Keine Daten“ und „HTTP -1“ | Keine Verbindung zur Quelle. WLAN-Signal in der Weboberfläche prüfen. |
| DSL-Seite meldet einen Fehler | UPnP-Statusinformationen in der FRITZ!Box aktivieren, oder die FRITZ!Box-Adresse in der Weboberfläche eintragen. |
| `jade.local` geht nicht | Die IP-Adresse verwenden. Manche Android-Geräte und Windows-Rechner kennen `.local`-Adressen nicht. |
| Anderes WLAN | In der Weboberfläche „WLAN neu einrichten“ antippen und dann wie bei der ersten Einrichtung vorgehen. |
| Update per WLAN: „No Answer“ | JADE war gerade beim Neustart oder hing an einem Abruf. Ein paar Sekunden warten und nochmal versuchen. Bei „Authentication Failed“ stimmt das Passwort nicht. |
| Display bleibt dunkel | Nachtmodus und Helligkeit prüfen. Bei anderen Boards stimmen eventuell die Pins nicht (siehe Hardware). |

## Lizenz

[MIT](LICENSE). Du darfst JADE frei verwenden, verändern und weitergeben.
