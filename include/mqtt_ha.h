#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "config.h"

class MqttHA {
public:
    void begin(ConfigManager* configMgr);
    void loop();
    bool isConnected() { return _mqtt.connected(); }

    void publishTemperature(int probe, float temp, bool connected);
    void publishBattery(int percent);
    void publishAvailability(bool online);

private:
    WiFiClient _wifiClient;
    PubSubClient _mqtt{_wifiClient};
    ConfigManager* _config = nullptr;
    unsigned long _lastReconnect = 0;
    unsigned long _lastRepublish = 0;
    bool _discoveryPublished = false;

    // Letzte bekannte Werte fuer Re-Publish
    float _lastTemp[2] = {0, 0};
    bool _lastProbeConnected[2] = {false, false};
    int _lastBattery = -1;

    void _reconnect();
    void _publishDiscovery();
    void _republishLast();
    String _uniqueId();
};
