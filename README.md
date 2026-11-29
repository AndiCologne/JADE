# JADE – Just another DevicE

JADE ist ein kleines Infodisplay auf Basis eines ESP8266 mit eingebautem 0,96-Zoll-OLED. Es zeigt im Wechsel deine DSL-Geschwindigkeit, das Wetter, eine Regenwarnung sowie die Kurse von DAX und NASDAQ an. Eingestellt wird alles über eine Weboberfläche im Stil der iOS-Einstellungen, direkt vom iPhone oder Mac aus.

![JADE in Aktion](docs/bilder/jade-animation.gif)

## Was JADE anzeigt

![Alle sechs Seiten](docs/bilder/display-uebersicht.png)

| Seite | Inhalt | Quelle |
|---|---|---|
| **DSL-Leitung** | Synchronisierte Leitungsgeschwindigkeit im Down- und Upload | FRITZ!Box (UPnP, ohne Passwort) |
| **Wetter aktuell** | Temperatur, Wettersymbol, Beschreibung, Tageshöchst- und Tiefstwert | [Open-Meteo](https://open-meteo.com) |
| **3-Tage-Vorhersage** | Heute und die nächsten zwei Tage mit Symbol, Höchst- und Tiefstwert, Regenwahrscheinlichkeit | Open-Meteo |
| **Regen** | „Regen erwartet in 5:11 Std.“ oder, wenn es schon regnet, wann er aufhört | Open-Meteo, 15-Minuten-Raster für 24 Stunden |
| **DAX** | Kurs, Veränderung zum Vortag in Prozent, Tagesverlauf als Mini-Chart | Yahoo Finance |
| **NASDAQ Composite** | wie DAX | Yahoo Finance |

Die Seiten wechseln automatisch mit einer weichen Schiebe-Animation. Jede Seite lässt sich einzeln ein- und ausschalten.

## Weboberfläche

![Weboberfläche im hellen und dunklen Modus](docs/bilder/web-hell-dunkel.png)

Erreichbar unter **http://jade.local** (oder über die IP-Adresse, die das Display nach dem Start kurz anzeigt).

- **Live-Ansicht** des Displays, wird jede Sekunde aktualisiert
- **Seiten** ein- und ausschalten
- **Anzeigedauer** pro Seite: 2 bis 60 Sekunden
- **Helligkeit** des Displays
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
arduino-cli lib install U8g2 WiFiManager ArduinoJson
```

Getestete Versionen: ESP8266-Core 3.1.2, U8g2 2.36, WiFiManager 2.0.17, ArduinoJson 7.4.

**3. Kompilieren und hochladen**

```bash
git clone https://github.com/AndiCologne/JADE.git
cd JADE
arduino-cli compile --fqbn esp8266:esp8266:nodemcuv2 --upload -p /dev/ttyUSB0 JADE
```

Der Port heißt unter Linux meist `/dev/ttyUSB0`, auf dem Mac `/dev/cu.usbserial-…`. Mit `arduino-cli board list` findest du ihn.

## Erste Einrichtung

1. Beim ersten Start zeigt das Display **„WLAN einrichten“** und öffnet den Hotspot **„JADE-Setup“**.
2. Verbinde dein iPhone mit diesem WLAN. Die Einrichtungsseite öffnet sich meist von selbst, sonst im Browser `192.168.4.1` aufrufen.
3. Tippe auf **„Configure WiFi“**, wähle dein WLAN und gib das Passwort ein.
4. JADE verbindet sich, zeigt seine IP-Adresse und beginnt mit der Anzeige.

Das WLAN-Passwort wird nur auf dem Board gespeichert, nicht im Code.

**FRITZ!Box:** Für die DSL-Seite muss unter *Heimnetz → Netzwerk → Netzwerkeinstellungen* die Option **„Statusinformationen über UPnP übertragen“** aktiv sein. Bei den meisten FRITZ!Boxen ist sie das bereits.

**Wetter-Standort:** Voreingestellt ist die Kölner Innenstadt. Trage in der Weboberfläche die Koordinaten deines Orts ein. Apple Karten zeigt sie an, wenn du einen Ort antippst und nach unten scrollst.

## Wie oft JADE Daten abruft

| Daten | Intervall | Bei Fehler |
|---|---|---|
| DSL-Leitung | alle 10 Minuten | neuer Versuch nach 1 Minute, letzter Wert bleibt stehen |
| Wetter, Vorhersage, Regen | alle 10 Minuten (ein gemeinsamer Abruf) | wie oben |
| DAX, NASDAQ | alle 2 Minuten | wie oben |

Abgerufen wird nur, wenn die zugehörige Seite eingeschaltet ist, und nur, während das Display gerade stillsteht. So bleiben die Animationen flüssig.

## Projektstruktur

```
JADE/
├── JADE/
│   ├── JADE.ino     Firmware: Datenabruf, Display-Seiten, Animation, Webserver
│   ├── web.h        Weboberfläche (HTML, CSS, JavaScript in einer Datei)
│   └── types.h      Datenstruktur für Börsenkurse
├── docs/bilder/     Bilder für diese Anleitung
├── LICENSE
└── README.md
```

## Technische Details

- **Flüssige Animation:** Beide Seiten werden je einmal in den Bildspeicher gezeichnet. Für die Animation werden nur noch Spalten verschoben (12 Bilder, Ease-out), das kostet kaum Rechenzeit. Der I²C-Bus läuft mit 400 kHz.
- **Schriften:** Helvetica aus der U8g2-Bibliothek, angelehnt an die iOS-Widgets. Die Wettersymbole sind im Stil der SF Symbols gezeichnet.
- **Speicher:** Etwa 31 KB RAM bleiben im Betrieb frei. Die Kursabfrage über HTTPS braucht davon am meisten.

### Schnittstellen

| Adresse | Methode | Zweck |
|---|---|---|
| `/` | GET | Weboberfläche |
| `/api/state` | GET | Alle aktuellen Werte, Einstellungen und Systemdaten als JSON |
| `/api/config` | POST | Einstellungen ändern (Formularfelder, nur die übergebenen werden geändert) |
| `/screen` | GET | Aktueller Bildschirminhalt als 1024 Byte (SSD1306-Bildspeicher) |
| `/wifi` | POST | WLAN-Zugang löschen und neu starten |

Felder für `/api/config`: `p_dsl`, `p_now`, `p_days`, `p_rain`, `p_dax`, `p_ndq` (jeweils `1` oder `0`), `sec` (2–60), `br` (0–255), `place`, `lat`, `lon`, `router`.

Beispiel: NASDAQ ausschalten und 8 Sekunden pro Seite einstellen:

```bash
curl -d 'p_ndq=0&sec=8' http://jade.local/api/config
```

## Gut zu wissen

- **Kein Passwort für die Weboberfläche.** Jeder in deinem Heimnetz kann die Einstellungen ändern. Für ein Infodisplay ist das üblich. Aus dem Internet ist JADE nicht erreichbar.
- **Börsenkurse:** Die Yahoo-Finance-Schnittstelle ist nicht offiziell dokumentiert. Sie läuft zuverlässig, kann sich aber ändern. Die Kurse sind etwa 15 Minuten verzögert. Am Wochenende zeigt JADE den Schlusskurs vom Freitag.
- **HTTPS ohne Zertifikatsprüfung:** Für die Kursabfrage prüft der ESP8266 das Zertifikat nicht, weil er keinen Zertifikatsspeicher hat. Es werden nur öffentliche Kurse gelesen, keine Daten gesendet.
- **Uhrzeit:** kommt per NTP aus dem Internet, mit automatischer Sommerzeit.

## Fehlerbehebung

| Problem | Lösung |
|---|---|
| Display zeigt „Keine Daten“ und „HTTP -1“ | Keine Verbindung zur Quelle. WLAN-Signal in der Weboberfläche prüfen. |
| DSL-Seite meldet einen Fehler | UPnP-Statusinformationen in der FRITZ!Box aktivieren, oder die FRITZ!Box-Adresse in der Weboberfläche eintragen. |
| `jade.local` geht nicht | Die IP-Adresse verwenden. Manche Android-Geräte und Windows-Rechner kennen `.local`-Adressen nicht. |
| Anderes WLAN | In der Weboberfläche „WLAN neu einrichten“ antippen und dann wie bei der ersten Einrichtung vorgehen. |
| Display bleibt dunkel | Helligkeit prüfen. Bei anderen Boards stimmen eventuell die Pins nicht (siehe Hardware). |

## Lizenz

[MIT](LICENSE). Du darfst JADE frei verwenden, verändern und weitergeben.
