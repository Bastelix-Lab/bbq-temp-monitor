#include "mqtt_ha.h"

void MqttHA::begin(ConfigManager* configMgr) {
    _config = configMgr;
    _mqtt.setBufferSize(1024);
}

void MqttHA::loop() {
    if (_config->config.mqtt_server.isEmpty()) return;

    if (!_mqtt.connected()) {
        unsigned long now = millis();
        if (now - _lastReconnect > 5000) {
            _lastReconnect = now;
            _reconnect();
        }
    } else {
        _mqtt.loop();

        // Alle 30s Werte erneut publishen damit expire_after nicht greift
        unsigned long now = millis();
        if (now - _lastRepublish > 30000) {
            _lastRepublish = now;
            _republishLast();
        }
    }
}

void MqttHA::_reconnect() {
    _mqtt.setServer(_config->config.mqtt_server.c_str(), _config->config.mqtt_port);

    String clientId = _config->config.device_name;
    String willTopic = _config->config.mqtt_topic_prefix + "/status";

    _mqtt.setKeepAlive(60);

    bool connected;
    if (_config->config.mqtt_user.isEmpty()) {
        connected = _mqtt.connect(clientId.c_str(), willTopic.c_str(), 1, true, "offline");
    } else {
        connected = _mqtt.connect(clientId.c_str(),
                                   _config->config.mqtt_user.c_str(),
                                   _config->config.mqtt_password.c_str(),
                                   willTopic.c_str(), 1, true, "offline");
    }

    if (connected) {
        Serial.println("MQTT verbunden");
        publishAvailability(true);
        if (!_discoveryPublished) {
            _publishDiscovery();
            _discoveryPublished = true;
        }
        // Nach Reconnect letzte bekannte Werte erneut publishen
        _republishLast();
    } else {
        Serial.printf("MQTT Fehler: %d\n", _mqtt.state());
    }
}

String MqttHA::_uniqueId() {
    uint8_t mac[6];
    WiFi.macAddress(mac);
    char buf[13];
    snprintf(buf, sizeof(buf), "%02x%02x%02x%02x%02x%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return String(buf);
}

void MqttHA::_publishDiscovery() {
    String uid = _uniqueId();
    String prefix = _config->config.mqtt_topic_prefix;
    String devName = _config->config.device_name;

    // Discovery fuer Probe 1 & 2
    for (int i = 0; i < 2; i++) {
        String probeName = "Probe " + String(i + 1);
        String entityId = uid + "_probe_" + String(i + 1);
        String discoveryTopic = "homeassistant/sensor/" + entityId + "/config";

        JsonDocument doc;
        doc["name"] = probeName;
        doc["unique_id"] = entityId;
        doc["object_id"] = devName + "_probe_" + String(i + 1);
        doc["state_topic"] = prefix + "/probe/" + String(i + 1) + "/temperature";
        doc["availability_topic"] = prefix + "/status";
        doc["unit_of_measurement"] = "\xC2\xB0""C";
        doc["device_class"] = "temperature";
        doc["state_class"] = "measurement";
        doc["expire_after"] = 120;
        doc["force_update"] = true;

        JsonObject device = doc["device"].to<JsonObject>();
        device["identifiers"][0] = uid;
        device["name"] = devName;
        device["model"] = "IBT-2X";
        device["manufacturer"] = "Inkbird";

        String payload;
        serializeJson(doc, payload);
        bool ok = _mqtt.publish(discoveryTopic.c_str(), payload.c_str(), true);
        Serial.printf("HA Discovery [%s] (%d bytes): %s\n",
                       ok ? "OK" : "FAIL", payload.length(), discoveryTopic.c_str());
        Serial.println(payload);
    }

    // Discovery fuer Batterie
    {
        String entityId = uid + "_battery";
        String discoveryTopic = "homeassistant/sensor/" + entityId + "/config";

        JsonDocument doc;
        doc["name"] = devName + " Batterie";
        doc["unique_id"] = entityId;
        doc["state_topic"] = prefix + "/battery";
        doc["availability_topic"] = prefix + "/status";
        doc["payload_available"] = "online";
        doc["payload_not_available"] = "offline";
        doc["unit_of_measurement"] = "%";
        doc["device_class"] = "battery";
        doc["state_class"] = "measurement";
        doc["icon"] = "mdi:battery-bluetooth";

        JsonObject device = doc["device"].to<JsonObject>();
        device["identifiers"][0] = uid;
        device["name"] = devName;
        device["model"] = "IBT-2X";
        device["manufacturer"] = "Inkbird";

        String payload;
        serializeJson(doc, payload);
        _mqtt.publish(discoveryTopic.c_str(), payload.c_str(), true);
    }
}

void MqttHA::publishTemperature(int probe, float temp, bool connected) {
    if (!_mqtt.connected()) return;
    if (probe < 0 || probe >= 2) return;

    String topic = _config->config.mqtt_topic_prefix + "/probe/" + String(probe + 1) + "/temperature";

    // Letzten Wert merken fuer Re-Publish nach MQTT-Reconnect
    _lastTemp[probe] = temp;
    _lastProbeConnected[probe] = connected;

    if (connected) {
        char buf[10];
        snprintf(buf, sizeof(buf), "%.1f", temp);
        _mqtt.publish(topic.c_str(), buf, true);
    }
    // Wenn nicht connected: nichts publishen, expire_after raeumt auf
}

void MqttHA::publishBattery(int percent) {
    _lastBattery = percent;
    if (!_mqtt.connected()) return;

    String topic = _config->config.mqtt_topic_prefix + "/battery";
    _mqtt.publish(topic.c_str(), String(percent).c_str(), true);
}

void MqttHA::publishAvailability(bool online) {
    if (!_mqtt.connected()) return;

    String topic = _config->config.mqtt_topic_prefix + "/status";
    _mqtt.publish(topic.c_str(), online ? "online" : "offline", true);
}

void MqttHA::_republishLast() {
    for (int i = 0; i < 2; i++) {
        publishTemperature(i, _lastTemp[i], _lastProbeConnected[i]);
    }
    if (_lastBattery >= 0) {
        publishBattery(_lastBattery);
    }
}
