# BBQ Temp Monitor: BLE-Gateway für ein Grillthermometer (ESP32, MQTT, Home Assistant, Flutter-App)

English version: [README.md](README.md)

Ich habe ein Inkbird IBT-2X BBQ-Thermometer mit zwei Fühlern. Das Gerät funkt
nur per Bluetooth, und die Original-App braucht eine ständige Verbindung. Pulled
Pork dauert 8 bis 12 Stunden, ich müsste also die ganze Zeit mit dem Handy in
Bluetooth-Reichweite bleiben. Kurz ins Haus gehen, und die Verbindung ist weg,
die Daten auch.

Dieses Repo ist meine Lösung: Ein ESP32 steht neben dem Grill, verbindet sich
per BLE mit dem Thermometer und bringt die Temperaturen ins WLAN. Von dort gehen
sie per MQTT an Home Assistant, auf eine Webseite, die der ESP32 selbst
ausliefert, und an eine kleine Android-App, die Alarm schlägt, wenn die
Zieltemperatur erreicht ist.

![Home Assistant Dashboard mit beiden Fühlern und Verlauf](docs/images/ha-dashboard.png)

Projektseite: https://bastelix-lab.com/project/bbq-temp-monitor
Bericht: https://bastelix-lab.com/blog/bbq-thermometer-ble-gateway

Das ist ein privates Bastelprojekt. Es stammt nicht von Inkbird, ist nicht mit
Inkbird verbunden und wird vom Hersteller nicht unterstützt. „Inkbird“ und
„IBT-2X“ sind Namen des jeweiligen Inhabers und stehen hier nur, damit klar ist,
mit welchem Thermometer das Gateway spricht.

## Was hier drin ist

| Pfad | Inhalt |
|------|--------|
| `platformio.ini` | Build-Konfiguration für ein normales ESP32 Dev-Board (`esp32dev`), Arduino-Framework |
| `src/ibbq_ble.cpp`, `include/ibbq_ble.h` | BLE-Client: Scan, Connect, Auth, Temperatur per Notify, Batterie |
| `src/mqtt_ha.cpp`, `include/mqtt_ha.h` | MQTT-Publish und Home Assistant Discovery |
| `src/webserver.cpp`, `include/webserver.h` | Web-UI, Einstellungen, `/status` und `/history` als JSON, Firmware-Upload |
| `include/config.h` | Einstellungen im NVS (Preferences) |
| `src/main.cpp` | Verbindet die Module, WLAN, ArduinoOTA |
| `homeassistant/dashboard-inkbird.yaml` | Home Assistant Dashboard (Gauges, 6 h Verlauf, Batterie) |
| `app/` | Flutter-App für Android: Live-Werte, Alarm, Hintergrund-Service |
| `docs/images/` | Screenshots |

Code-Kommentare und alle Oberflächen (Webseite, App) sind deutsch.

## Teile

- ESP32 Dev-Board, jedes Board, das mit `board = esp32dev` läuft. Meins hat
  etwa 8 Euro gekostet.
- Inkbird IBT-2X Thermometer mit 2 Fühlern, etwa 25 Euro. Nur dieses Modell
  habe ich getestet.
- USB-Netzteil für den ESP32.

Verdrahtet wird nichts. Der ESP32 braucht nur Strom und muss in
Bluetooth-Reichweite des Thermometers stehen. Bei mir ist das etwa 1 m.

## Firmware bauen und flashen

Gebraucht wird PlatformIO. Die Bibliotheken kommen über `platformio.ini`:
NimBLE-Arduino 1.4.x, PubSubClient 2.8, ArduinoJson 7. Der Code nutzt die API
von NimBLE 1.x, also bei 1.4.x bleiben.

```bash
pio run                # bauen
pio run -t upload      # per USB flashen
pio device monitor     # serielles Log, 115200 Baud
```

Spätere Updates gehen über WLAN, entweder mit ArduinoOTA (Hostname ist der
Gerätename, Standard `inkbird-ibt2x`) oder indem man die `firmware.bin` auf der
Seite `/update` im Web-UI hochlädt.

## Ersteinrichtung

Es gibt keine Secrets-Datei und nichts, was vor dem Bauen ausgefüllt werden
muss. WLAN und MQTT werden im Browser eingetragen und im NVS des ESP32
gespeichert.

1. ESP32 flashen.
2. Ohne WLAN-Daten öffnet er einen eigenen Access Point `Inkbird-Setup`,
   Passwort `inkbird123`.
3. Damit verbinden und `http://192.168.4.1` öffnen. Im AP-Modus leitet der ESP32
   jede andere Anfrage auf diese Seite um.
4. „Einstellungen“ öffnen und WLAN-SSID und Passwort, MQTT-Server, Port,
   optional MQTT-Benutzer und Passwort, Topic Prefix und Gerätename eintragen.
   Speichern.
5. Der ESP32 startet neu, meldet sich im WLAN an und verbindet sich mit dem
   Broker.
6. Thermometer einschalten. Das Gateway scannt alle 10 Sekunden, verbindet sich
   selbst und findet das Thermometer wieder, wenn es aus war.

Danach ist das Web-UI unter `http://inkbird-ibt2x.local` oder über die
IP-Adresse des ESP32 erreichbar. „Werkseinstellungen“ in den Einstellungen
löscht alles und bringt den Access Point zurück.

![Live-Status](docs/images/web-status.png)
![Alarm-Einstellung](docs/images/web-alarm.png)
![Einstellungen](docs/images/web-settings.png)

Die Screenshots zeigen noch eine ältere Überschrift. In der aktuellen Firmware
heißt die Seite „BBQ Temp Monitor“.

## Web-UI

- Live-Temperaturen beider Fühler, BLE- und MQTT-Status, Batterie des
  Thermometers. Die Seite fragt `/status` alle 3 Sekunden ab.
- Alarm pro Fühler: Zieltemperatur eintragen oder eine von 11 Vorlagen wählen
  (Pulled Pork 93 °C, Hähnchen 80 °C, Steak von 48 bis 68 °C und so weiter).
  Ist der Wert erreicht, piept die Seite, das Handy vibriert und ein rotes
  Overlay erscheint.
- Verlaufsdiagramm pro Fühler. Der ESP32 zeichnet alle 10 Sekunden einen Wert
  auf und hält bis zu 6 Stunden im RAM.

Der Alarm läuft im Browser, nicht auf dem ESP32. Er kommt nur, solange die Seite
offen ist, und die Alarm-Einstellungen liegen im `localStorage` dieses Browsers.

## MQTT und Home Assistant

| Topic | Inhalt |
|-------|--------|
| `inkbird/probe/1/temperature` | Fühler 1 in °C |
| `inkbird/probe/2/temperature` | Fühler 2 in °C |
| `inkbird/battery` | Batterie in % |
| `inkbird/status` | `online` / `offline` (Last Will) |

`inkbird` ist der voreingestellte Topic Prefix und lässt sich in den
Einstellungen ändern.

Das Gateway schickt Discovery-Nachrichten für Home Assistant. Das Gerät taucht
also ohne YAML mit drei Sensoren auf: `sensor.inkbird_ibt2x_probe_1`,
`sensor.inkbird_ibt2x_probe_2` und ein Batterie-Sensor. Die Namen hängen am
Gerätenamen. Wer ihn geändert hat, schaut unter Einstellungen, Geräte nach.

Die Werte werden alle 30 Sekunden erneut gesendet. Die Fühler-Sensoren haben
`expire_after: 120`: Kommt 2 Minuten nichts, zeigt Home Assistant sie als nicht
verfügbar. Ein nicht eingesteckter Fühler sendet nichts.

Für das Dashboard in Home Assistant ein neues Dashboard anlegen, den
Raw-Konfigurationseditor öffnen und `homeassistant/dashboard-inkbird.yaml`
einfügen. Entity-IDs anpassen, falls sie bei dir anders heißen.

Alarme, die mich überall erreichen sollen, baue ich als Automation in Home
Assistant auf diese Sensoren, zum Beispiel eine Nachricht, wenn die
Kerntemperatur über 90 °C steigt.

## Android-App

Die App in `app/` spricht direkt per HTTP mit dem ESP32 (`/status`). Sie braucht
weder Home Assistant noch MQTT, aber das Handy muss den ESP32 erreichen, also im
selben Netz sein.

- Live-Temperaturen beider Fühler
- Alarm pro Fühler mit denselben Vorlagen wie im Web-UI
- Foreground Service: Die App fragt auch minimiert alle 5 Sekunden ab und
  schickt eine System-Benachrichtigung, wenn das Ziel erreicht ist, auch bei
  gesperrtem Bildschirm
- Verlaufsdiagramm aus den letzten 1440 Messwerten, nur im Speicher

Gebaut wird mit Flutter. Ich habe Flutter 3.41.6 benutzt, `pubspec.lock`
verlangt mindestens 3.35.

```bash
cd app
flutter pub get
flutter build apk --release
```

`gradlew`, das Gradle-Wrapper-Jar und `android/local.properties` liegen nicht im
Repo, wie bei Flutter-Projekten üblich. Das Flutter-Tool legt sie beim ersten
Build an. Der Release-Build wird mit dem Debug-Key signiert, ein Keystore ist
nicht dabei. Für das eigene Handy reicht das, für einen Store nicht.

In den Einstellungen der App den Hostnamen oder die IP-Adresse des ESP32
eintragen. Voreingestellt ist `inkbird-ibt2x.local`. Benachrichtigungen
erlauben, sonst startet der Hintergrund-Service nicht.

## iBBQ-Protokoll in Kurzform

- Service `0xFFF0`
- Auth: feste Folge von 15 Bytes an `0xFFF2` schreiben, bei allen iBBQ-Geräten
  gleich
- Temperatur: Notify auf `0xFFF4`, 2 Bytes pro Fühler (int16 Little Endian,
  geteilt durch 10 ergibt °C)
- Befehle gehen an `0xFFF5`: Realtime-Daten einschalten, Einheit auf Celsius
  setzen, Batterie abfragen
- Die Batterie-Antwort kommt auf `0xFFF1` als aktuelle und maximale Spannung,
  das Gateway rechnet daraus Prozent. Abgefragt wird einmal pro Minute.

## Stand und Einschränkungen

Bei mir läuft es mit einem IBT-2X. Der Code ist der Stand von April 2026. Was
man vor dem Nachbau wissen sollte:

- Nur mit dem IBT-2X getestet. Andere iBBQ-Thermometer können funktionieren,
  versprechen kann ich es nicht. Der Code kann 2 Fühler und ein Thermometer
  gleichzeitig.
- Der Scan nimmt das erste Gerät, das den Service `FFF0` meldet oder „BBQ“ im
  Namen hat. Mit zwei solchen Thermometern in der Nähe kann man nicht wählen.
- Das Gateway stellt das Thermometer bei jedem Verbinden auf Celsius.
- Das Web-UI hat keinen Login. Jeder im selben Netz kann die Werte lesen,
  Einstellungen ändern, das Gerät zurücksetzen oder Firmware hochladen.
  ArduinoOTA läuft ohne Passwort, MQTT ohne TLS. Das Einstellungsformular
  enthält außerdem die gespeicherten WLAN- und MQTT-Passwörter im HTML. Nur in
  einem Netz betreiben, dem man vertraut, und nicht ins Internet freigeben.
- Der Access Point für die Einrichtung hat ein festes Passwort, das hier oben
  steht. Einrichtung zügig erledigen und das Gerät nicht im AP-Modus stehen
  lassen.
- Ist das WLAN beim Start nicht erreichbar (etwa 10 Sekunden Versuche), fällt
  der ESP32 in den AP-Modus und bleibt dort bis zum nächsten Neustart. MQTT gibt
  es in dem Zustand nicht.
- Der Verlauf auf dem ESP32 und in der App liegt nur im RAM und ist nach einem
  Neustart weg.
- Ein Messwert von genau 0,0 °C gilt als „Fühler nicht verbunden“.
- Die Batterie-Prozente sind ein einfaches Verhältnis zweier Spannungen, also
  nur ein grober Anhaltspunkt.
- Die App gibt es nur für Android und nur auf Deutsch.

Ideen, die ich nicht gebaut habe: mehrere Thermometer gleichzeitig, ein
ESPHome-Port.

## Sicherheit

Der ESP32 und sein Netzteil sind nicht für Hitze, Fett oder Regen gemacht. Weg
vom heißen Grill damit, und das USB-Kabel nicht über heiße Flächen legen. Der
Alarm ist eine Hilfe. WLAN, Bluetooth oder das Handy können jederzeit ausfallen,
also deswegen kein Feuer unbeaufsichtigt lassen und sich bei der
Lebensmittelsicherheit nicht allein darauf verlassen.

## Lizenz

Private, nicht-kommerzielle Nutzung erlaubt (PolyForm Noncommercial 1.0.0, siehe
[LICENSE.md](LICENSE.md)). Kommerzielle Nutzung nur nach Absprache. Ohne Gewähr,
Nachbau auf eigenes Risiko.

Required Notice: Copyright (c) 2026 Mike Sobczinski (https://bastelix-lab.com)

Fertige Geräte oder Bausätze gibt es nicht. Individuelle Anpassungen über
Fiverr: https://www.fiverr.com/bastelixiot

Kontakt: info@bastelix-lab.com
