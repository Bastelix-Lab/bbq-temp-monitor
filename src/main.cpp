#include <Arduino.h>
#include <WiFi.h>
#include <ArduinoOTA.h>
#include "config.h"
#include "ibbq_ble.h"
#include "mqtt_ha.h"
#include "webserver.h"

ConfigManager configMgr;
IbbqBle ble;
MqttHA mqtt;
InkbirdWebServer web;

bool wifiConnected = false;
unsigned long lastWifiCheck = 0;

void connectWifi() {
    if (configMgr.config.wifi_ssid.isEmpty()) return;

    Serial.printf("WiFi verbinde: %s\n", configMgr.config.wifi_ssid.c_str());
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(configMgr.config.device_name.c_str());
    WiFi.begin(configMgr.config.wifi_ssid.c_str(), configMgr.config.wifi_password.c_str());

    int tries = 0;
    while (WiFi.status() != WL_CONNECTED && tries < 20) {
        delay(500);
        Serial.print(".");
        tries++;
    }

    if (WiFi.status() == WL_CONNECTED) {
        wifiConnected = true;
        Serial.printf("\nWiFi verbunden: %s\n", WiFi.localIP().toString().c_str());
    } else {
        Serial.println("\nWiFi fehlgeschlagen -> AP Modus");
        wifiConnected = false;
    }
}

void setup() {
    Serial.begin(115200);
    delay(500);
    Serial.println("\n=== BBQ Temp Monitor by Bastelix-Lab ===");

    // Konfiguration laden
    configMgr.begin();
    Serial.printf("Device: %s\n", configMgr.config.device_name.c_str());

    // WiFi verbinden oder AP-Modus starten
    bool apMode = false;
    if (configMgr.config.wifi_ssid.isEmpty()) {
        apMode = true;
        Serial.println("Keine WiFi-Config -> AP Modus");
    } else {
        connectWifi();
        if (!wifiConnected) apMode = true;
    }

    // Webserver starten
    web.begin(&configMgr, apMode);
    web.onSave([]() {
        delay(1000);
        ESP.restart();
    });

    // BLE starten
    ble.begin();

    // BLE Callbacks
    ble.onTemperature([](float temps[], bool connected[], int count) {
        for (int i = 0; i < count && i < 2; i++) {
            web.probeTemp[i] = temps[i];
            web.probeConnected[i] = connected[i];

            if (wifiConnected) {
                mqtt.publishTemperature(i, temps[i], connected[i]);
            }

            if (connected[i]) {
                Serial.printf("Probe %d: %.1f°C\n", i + 1, temps[i]);
                web.recordTemp(i, temps[i]);
            }
        }
    });

    ble.onBattery([](int percent) {
        web.batteryPercent = percent;
        if (wifiConnected) {
            mqtt.publishBattery(percent);
        }
    });

    ble.onConnect([](bool connected) {
        web.bleConnected = connected;
        if (!connected) {
            for (int i = 0; i < 2; i++) {
                web.probeConnected[i] = false;
                web.probeTemp[i] = 0;
            }
        }
        Serial.printf("BLE: %s\n", connected ? "verbunden" : "getrennt");
    });

    // MQTT starten (nur wenn WiFi vorhanden)
    if (wifiConnected) {
        mqtt.begin(&configMgr);

        // OTA
        ArduinoOTA.setHostname(configMgr.config.device_name.c_str());
        ArduinoOTA.onStart([]() { Serial.println("OTA Start..."); });
        ArduinoOTA.onEnd([]() { Serial.println("\nOTA Fertig!"); });
        ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
            Serial.printf("OTA: %u%%\r", (progress / (total / 100)));
        });
        ArduinoOTA.onError([](ota_error_t error) {
            Serial.printf("OTA Fehler [%u]\n", error);
        });
        ArduinoOTA.begin();
        Serial.println("OTA bereit");
    }

    Serial.println("=== Setup fertig ===");
}

void loop() {
    // Webserver
    web.loop();

    // BLE
    ble.loop();

    // OTA
    if (wifiConnected) {
        ArduinoOTA.handle();
    }

    // MQTT
    if (wifiConnected) {
        mqtt.loop();
        web.mqttConnected = mqtt.isConnected();

        // WiFi Reconnect
        if (millis() - lastWifiCheck > 30000) {
            lastWifiCheck = millis();
            if (WiFi.status() != WL_CONNECTED) {
                Serial.println("WiFi verloren, reconnect...");
                WiFi.reconnect();
            }
        }
    }

    delay(10);
}
