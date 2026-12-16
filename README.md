# BBQ Temp Monitor: BLE gateway for a grill thermometer (ESP32, MQTT, Home Assistant, Flutter app)

Deutsche Fassung: [README.de.md](README.de.md)

I have an Inkbird IBT-2X BBQ thermometer with two probes. It only talks
Bluetooth, and the original app needs a permanent connection. Pulled pork takes
8 to 12 hours, so I would have to stay in Bluetooth range with my phone the
whole time. Go inside for a moment and the connection is gone, and so is the
data.

This repo is my fix: an ESP32 sits next to the grill, connects to the
thermometer over BLE and pushes the temperatures into the WiFi. From there they
go to MQTT and Home Assistant, to a web page served by the ESP32 itself, and to
a small Android app that raises an alarm when the target temperature is reached.

![Home Assistant dashboard with both probes and history](docs/images/ha-dashboard.png)

Project page: https://bastelix-lab.com/en/project/bbq-temp-monitor
Write-up: https://bastelix-lab.com/en/blog/bbq-thermometer-ble-gateway

This is a private hobby project. It is not made by Inkbird, not affiliated with
Inkbird and not endorsed by them. "Inkbird" and "IBT-2X" are names of the
respective owner and are only used here to say which thermometer the gateway
talks to.

## What's in here

| Path | What it is |
|------|-----------|
| `platformio.ini` | Build config for a generic ESP32 dev board (`esp32dev`), Arduino framework |
| `src/ibbq_ble.cpp`, `include/ibbq_ble.h` | BLE client: scan, connect, auth, temperature notify, battery |
| `src/mqtt_ha.cpp`, `include/mqtt_ha.h` | MQTT publish and Home Assistant discovery |
| `src/webserver.cpp`, `include/webserver.h` | Web UI, settings, `/status` and `/history` JSON, firmware upload |
| `include/config.h` | Settings stored in NVS (Preferences) |
| `src/main.cpp` | Ties the modules together, WiFi, ArduinoOTA |
| `homeassistant/dashboard-inkbird.yaml` | Home Assistant dashboard (gauges, 6 h history, battery) |
| `app/` | Flutter app for Android: live values, alarm, background service |
| `docs/images/` | Screenshots |

Code comments and all UI texts (web page, app) are German.

## Parts

- ESP32 dev board, any board that works with `board = esp32dev`. Mine cost
  about 8 euros.
- Inkbird IBT-2X thermometer with 2 probes, about 25 euros. This is the only
  model I tested.
- USB power supply for the ESP32.

There is no wiring. The ESP32 only needs power and has to be within Bluetooth
range of the thermometer. I put it about 1 m away.

## Build and flash the firmware

You need PlatformIO. The libraries come in through `platformio.ini`:
NimBLE-Arduino 1.4.x, PubSubClient 2.8, ArduinoJson 7. The code uses the
NimBLE 1.x API, so stay on 1.4.x.

```bash
pio run                # build
pio run -t upload      # flash over USB
pio device monitor     # serial log, 115200 baud
```

Later updates work over WiFi, either with ArduinoOTA (hostname is the device
name, default `inkbird-ibt2x`) or by uploading the `firmware.bin` on the
`/update` page of the web UI.

## First setup

There is no secrets file and nothing to fill in before building. WiFi and MQTT
are entered in the browser and stored in the NVS of the ESP32.

1. Flash the ESP32.
2. With no WiFi configured it opens its own access point `Inkbird-Setup`,
   password `inkbird123`.
3. Connect to it and open `http://192.168.4.1`. In AP mode the ESP32 redirects
   every other request to that page.
4. Open "Einstellungen" and enter WiFi SSID and password, MQTT server, port,
   optionally MQTT user and password, topic prefix and device name. Save.
5. The ESP32 restarts, joins your WiFi and connects to the broker.
6. Switch the thermometer on. The gateway scans every 10 seconds, connects on
   its own and reconnects when the thermometer was off.

After that the web UI is at `http://inkbird-ibt2x.local` or at the IP address
of the ESP32. "Werkseinstellungen" in the settings clears everything and brings
back the setup access point.

![Live status](docs/images/web-status.png)
![Alarm settings](docs/images/web-alarm.png)
![Settings](docs/images/web-settings.png)

The screenshots show an earlier headline. The current firmware calls the page
"BBQ Temp Monitor".

## Web UI

- Live temperatures of both probes, BLE and MQTT status, battery of the
  thermometer. The page polls `/status` every 3 seconds.
- Alarm per probe: enter a target temperature or pick one of 11 presets
  (pulled pork 93 °C, chicken 80 °C, steak from 48 to 68 °C and so on). When
  the value is reached the page beeps, vibrates and shows a red overlay.
- History chart per probe. The ESP32 records one value every 10 seconds and
  keeps up to 6 hours in RAM.

The alarm runs in the browser, not on the ESP32. It only fires while the page is
open, and the alarm settings live in the `localStorage` of that browser.

## MQTT and Home Assistant

| Topic | Content |
|-------|---------|
| `inkbird/probe/1/temperature` | Probe 1 in °C |
| `inkbird/probe/2/temperature` | Probe 2 in °C |
| `inkbird/battery` | Battery in % |
| `inkbird/status` | `online` / `offline` (last will) |

`inkbird` is the default topic prefix and can be changed in the settings.

The gateway publishes Home Assistant discovery messages, so the device shows up
with three sensors without any YAML: `sensor.inkbird_ibt2x_probe_1`,
`sensor.inkbird_ibt2x_probe_2` and a battery sensor. The names follow the device
name, so check them under Settings, Devices if you changed it.

Values are published again every 30 seconds. The probe sensors have
`expire_after: 120`: if nothing arrives for 2 minutes, Home Assistant marks them
as unavailable. A probe that is not plugged in publishes nothing.

For the dashboard, create a new dashboard in Home Assistant, open the raw
configuration editor and paste `homeassistant/dashboard-inkbird.yaml`. Adjust
the entity IDs if yours differ.

Alarms that should reach me anywhere I build as Home Assistant automations on
these sensors, for example a message when the core temperature passes 90 °C.

## Android app

The app in `app/` talks directly to the ESP32 over HTTP (`/status`). It does not
need Home Assistant or MQTT, but the phone has to reach the ESP32, so it must be
in the same network.

- Live temperatures of both probes
- Alarm per probe with the same presets as the web UI
- Foreground service: the app keeps polling every 5 seconds when it is
  minimized and raises a system notification when the target is reached, also
  on a locked screen
- History chart from the last 1440 readings, kept in memory only

Build it with Flutter. I used Flutter 3.41.6, `pubspec.lock` wants at least
3.35.

```bash
cd app
flutter pub get
flutter build apk --release
```

`gradlew`, the Gradle wrapper jar and `android/local.properties` are not in the
repo, as usual for Flutter projects. The Flutter tool creates them on the first
build. The release build is signed with the debug key, there is no keystore in
here. That is fine for sideloading onto your own phone, not for a store.

In the app settings, enter the hostname or IP address of the ESP32. Default is
`inkbird-ibt2x.local`. Allow notifications, otherwise the background service
does not start.

## iBBQ protocol in short

- Service `0xFFF0`
- Auth: write a fixed 15 byte sequence to `0xFFF2`, the same for all iBBQ
  devices
- Temperature: notify on `0xFFF4`, 2 bytes per probe (int16 little endian,
  divided by 10 gives °C)
- Commands go to `0xFFF5`: enable realtime data, set unit to Celsius, request
  battery
- Battery answer comes on `0xFFF1` as current and maximum voltage, the gateway
  turns that into a percentage. It is asked once per minute.

## Status and limits

It works for me with one IBT-2X. The code is the state of April 2026. What you
should know before you rebuild it:

- Only tested with the IBT-2X. Other iBBQ thermometers may work, I can't
  promise it. The code handles 2 probes and one thermometer at a time.
- The scan takes the first device that advertises service `FFF0` or has "BBQ"
  in its name. With two such thermometers nearby you can't choose.
- The gateway switches the thermometer to Celsius on every connect.
- The web UI has no login. Anyone in the same network can read the values,
  change the settings, reset the device or upload firmware. ArduinoOTA runs
  without a password, MQTT without TLS. The settings form also contains the
  stored WiFi and MQTT passwords in its HTML. Use it only in a network you
  trust and don't expose it to the internet.
- The setup access point has a fixed password that is written right here. Do the
  setup quickly and don't leave the device in AP mode.
- If the WiFi is not reachable at boot (about 10 seconds of trying), the ESP32
  falls back to AP mode and stays there until the next restart. No MQTT in that
  state.
- History on the ESP32 and in the app is RAM only and gone after a restart.
- A reading of exactly 0.0 °C is treated as "probe not connected".
- The battery percentage is a plain ratio of two voltages, take it as a rough
  hint.
- The app is Android only and German only.

Ideas I have not built: several thermometers at once, an ESPHome port.

## Safety

The ESP32 and its power supply are not made for heat, grease or rain. Keep them
away from the hot grill and keep the USB cable off hot surfaces. The alarm is a
convenience. WiFi, Bluetooth or the phone can fail at any time, so don't leave a
fire unattended because of it, and don't rely on it alone for food safety.

## License

Private, non-commercial use is allowed (PolyForm Noncommercial 1.0.0, see
[LICENSE.md](LICENSE.md)). Commercial use only by arrangement. No warranty,
rebuild at your own risk.

Required Notice: Copyright (c) 2026 Mike Sobczinski (https://bastelix-lab.com)

There are no finished devices or kits. Individual adaptations via Fiverr:
https://www.fiverr.com/bastelixiot

Contact: info@bastelix-lab.com
