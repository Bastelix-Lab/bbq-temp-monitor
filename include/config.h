#pragma once
#include <Arduino.h>
#include <Preferences.h>

struct Config {
    // WiFi
    String wifi_ssid;
    String wifi_password;

    // MQTT
    String mqtt_server;
    uint16_t mqtt_port;
    String mqtt_user;
    String mqtt_password;
    String mqtt_topic_prefix;

    // Device
    String device_name;
    uint16_t ble_scan_interval;  // Sekunden zwischen BLE-Reconnect-Versuchen
};

class ConfigManager {
public:
    Config config;

    void begin() {
        _prefs.begin("inkbird", false);
        load();
    }

    void load() {
        config.wifi_ssid = _prefs.getString("wifi_ssid", "");
        config.wifi_password = _prefs.getString("wifi_pass", "");
        config.mqtt_server = _prefs.getString("mqtt_srv", "");
        config.mqtt_port = _prefs.getUShort("mqtt_port", 1883);
        config.mqtt_user = _prefs.getString("mqtt_user", "");
        config.mqtt_password = _prefs.getString("mqtt_pass", "");
        config.mqtt_topic_prefix = _prefs.getString("mqtt_prefix", "inkbird");
        config.device_name = _prefs.getString("dev_name", "inkbird-ibt2x");
        config.ble_scan_interval = _prefs.getUShort("ble_scan_s", 10);
    }

    void save() {
        _prefs.putString("wifi_ssid", config.wifi_ssid);
        _prefs.putString("wifi_pass", config.wifi_password);
        _prefs.putString("mqtt_srv", config.mqtt_server);
        _prefs.putUShort("mqtt_port", config.mqtt_port);
        _prefs.putString("mqtt_user", config.mqtt_user);
        _prefs.putString("mqtt_pass", config.mqtt_password);
        _prefs.putString("mqtt_prefix", config.mqtt_topic_prefix);
        _prefs.putString("dev_name", config.device_name);
        _prefs.putUShort("ble_scan_s", config.ble_scan_interval);
    }

    void reset() {
        _prefs.clear();
        load();
    }

private:
    Preferences _prefs;
};
