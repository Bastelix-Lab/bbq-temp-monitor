#include "ibbq_ble.h"

IbbqBle* IbbqBle::_instance = nullptr;

void IbbqBle::begin() {
    _instance = this;
    NimBLEDevice::init("Inkbird-GW");
    NimBLEDevice::setPower(ESP_PWR_LVL_P9);
    Serial.println("BLE initialisiert");
}

void IbbqBle::loop() {
    unsigned long now = millis();

    // Verbindung verloren? Neu scannen
    if (!_connected && !_scanning) {
        if (_deviceFound) {
            Serial.println("Verbinde mit IBT-2X...");
            if (_connectToDevice()) {
                Serial.println("BLE verbunden & authentifiziert!");
            } else {
                Serial.println("Verbindung fehlgeschlagen, scanne erneut...");
                _deviceFound = false;
            }
        } else if (now - _lastScanTime > 10000) {
            _startScan();
            _lastScanTime = now;
        }
    }

    // Batterie alle 60s abfragen
    if (_connected && (now - _lastBatteryReq > 60000)) {
        _lastBatteryReq = now;
        if (_client && _client->isConnected()) {
            NimBLERemoteService* svc = _client->getService(IBBQ_SERVICE_UUID);
            if (svc) {
                NimBLERemoteCharacteristic* settings = svc->getCharacteristic(IBBQ_SETTINGS_DATA);
                if (settings) {
                    settings->writeValue(CMD_REQ_BATTERY, sizeof(CMD_REQ_BATTERY), false);
                }
            }
        }
    }
}

void IbbqBle::disconnect() {
    if (_client && _client->isConnected()) {
        _client->disconnect();
    }
    _connected = false;
    _authenticated = false;
}

void IbbqBle::_startScan() {
    Serial.println("BLE Scan gestartet...");
    _scanning = true;
    _deviceFound = false;

    NimBLEScan* scan = NimBLEDevice::getScan();
    scan->setAdvertisedDeviceCallbacks(new _ScanCallbacks(), false);
    scan->setActiveScan(true);
    scan->setInterval(100);
    scan->setWindow(99);
    scan->start(5, nullptr, false);
}

void IbbqBle::_ScanCallbacks::onResult(NimBLEAdvertisedDevice* device) {
    // iBBQ Geraete haben den Service UUID FFF0 oder "iBBQ" / "xBBQ" im Namen
    if (device->haveServiceUUID() && device->isAdvertisingService(NimBLEUUID(IBBQ_SERVICE_UUID))) {
        Serial.printf("iBBQ Geraet gefunden: %s (%s)\n",
                       device->getName().c_str(),
                       device->getAddress().toString().c_str());
        NimBLEDevice::getScan()->stop();
        _instance->_targetDevice = device;
        _instance->_deviceFound = true;
        _instance->_scanning = false;
        return;
    }

    // Manche IBT-2X advertisen ohne Service-UUID, pruefe Namen
    String name = device->getName().c_str();
    if (name.indexOf("iBBQ") >= 0 || name.indexOf("xBBQ") >= 0 || name.indexOf("BBQ") >= 0) {
        Serial.printf("iBBQ Geraet (Name-Match): %s (%s)\n",
                       device->getName().c_str(),
                       device->getAddress().toString().c_str());
        NimBLEDevice::getScan()->stop();
        _instance->_targetDevice = device;
        _instance->_deviceFound = true;
        _instance->_scanning = false;
    }
}

void IbbqBle::_ClientCallbacks::onDisconnect(NimBLEClient* pClient) {
    Serial.println("BLE getrennt");
    _instance->_connected = false;
    _instance->_authenticated = false;
    for (int i = 0; i < IBBQ_MAX_PROBES; i++) {
        _instance->_probeConnected[i] = false;
        _instance->_temps[i] = 0;
    }
    if (_instance->_connectCb) _instance->_connectCb(false);
}

bool IbbqBle::_connectToDevice() {
    if (!_targetDevice) return false;

    _client = NimBLEDevice::createClient();
    _client->setClientCallbacks(new _ClientCallbacks());
    _client->setConnectionParams(12, 12, 0, 400);
    _client->setConnectTimeout(10);

    if (!_client->connect(_targetDevice)) {
        Serial.println("BLE Connect fehlgeschlagen");
        NimBLEDevice::deleteClient(_client);
        _client = nullptr;
        return false;
    }

    Serial.println("BLE verbunden, authentifiziere...");

    if (!_authenticate()) {
        Serial.println("Auth fehlgeschlagen");
        _client->disconnect();
        NimBLEDevice::deleteClient(_client);
        _client = nullptr;
        return false;
    }

    if (!_enableRealtimeData()) {
        Serial.println("Realtime-Data aktivieren fehlgeschlagen");
        _client->disconnect();
        NimBLEDevice::deleteClient(_client);
        _client = nullptr;
        return false;
    }

    _connected = true;
    _lastBatteryReq = 0;  // Sofort Batterie abfragen
    if (_connectCb) _connectCb(true);
    return true;
}

bool IbbqBle::_authenticate() {
    NimBLERemoteService* svc = _client->getService(IBBQ_SERVICE_UUID);
    if (!svc) {
        Serial.println("Service FFF0 nicht gefunden");
        return false;
    }

    NimBLERemoteCharacteristic* authChar = svc->getCharacteristic(IBBQ_ACCOUNT_VERIFY);
    if (!authChar) {
        Serial.println("Auth-Characteristic FFF2 nicht gefunden");
        return false;
    }

    // Credentials schreiben
    if (!authChar->writeValue(IBBQ_CREDENTIALS, sizeof(IBBQ_CREDENTIALS), false)) {
        Serial.println("Auth-Write fehlgeschlagen");
        return false;
    }

    delay(200);
    _authenticated = true;
    Serial.println("iBBQ authentifiziert");
    return true;
}

bool IbbqBle::_enableRealtimeData() {
    NimBLERemoteService* svc = _client->getService(IBBQ_SERVICE_UUID);
    if (!svc) return false;

    // Notifications fuer SettingsResult (FFF1) - Batterie etc.
    NimBLERemoteCharacteristic* settingsResult = svc->getCharacteristic(IBBQ_SETTINGS_RESULT);
    if (settingsResult && settingsResult->canNotify()) {
        settingsResult->subscribe(true, _onSettingsResult);
        Serial.println("FFF1 Notifications aktiviert");
    }

    // Notifications fuer RealtimeData (FFF4) - Temperatur
    NimBLERemoteCharacteristic* realtimeData = svc->getCharacteristic(IBBQ_REALTIME_DATA);
    if (realtimeData && realtimeData->canNotify()) {
        realtimeData->subscribe(true, _onRealtimeData);
        Serial.println("FFF4 Notifications aktiviert");
    } else {
        Serial.println("FFF4 Notify nicht verfuegbar!");
        return false;
    }

    // Einheit auf Celsius setzen
    NimBLERemoteCharacteristic* settings = svc->getCharacteristic(IBBQ_SETTINGS_DATA);
    if (settings) {
        settings->writeValue(CMD_SET_CELSIUS, sizeof(CMD_SET_CELSIUS), false);
        delay(100);
        // Realtime-Daten aktivieren
        settings->writeValue(CMD_ENABLE_REALTIME, sizeof(CMD_ENABLE_REALTIME), false);
        Serial.println("Realtime-Daten aktiviert");
    }

    return true;
}

void IbbqBle::_onRealtimeData(NimBLERemoteCharacteristic* pChar,
                               uint8_t* pData, size_t length, bool isNotify) {
    if (!_instance || length < 2) return;

    int numProbes = length / 2;
    if (numProbes > IBBQ_MAX_PROBES) numProbes = IBBQ_MAX_PROBES;

    for (int i = 0; i < numProbes; i++) {
        int16_t raw = (int16_t)(pData[i * 2] | (pData[i * 2 + 1] << 8));
        if (raw == 0 || raw < -300 || raw > 3500) {
            _instance->_probeConnected[i] = false;
            _instance->_temps[i] = 0;
        } else {
            _instance->_probeConnected[i] = true;
            _instance->_temps[i] = raw / 10.0f;
        }
    }

    if (_instance->_tempCb) {
        _instance->_tempCb(_instance->_temps, _instance->_probeConnected, numProbes);
    }
}

void IbbqBle::_onSettingsResult(NimBLERemoteCharacteristic* pChar,
                                 uint8_t* pData, size_t length, bool isNotify) {
    if (!_instance || length < 1) return;

    // Battery-Response: Header 0x24
    if (pData[0] == 0x24 && length >= 5) {
        uint16_t currentV = pData[1] | (pData[2] << 8);
        uint16_t maxV = pData[3] | (pData[4] << 8);
        if (maxV == 0) maxV = 6550;

        int percent = (int)((float)currentV / (float)maxV * 100.0f);
        if (percent > 100) percent = 100;
        if (percent < 0) percent = 0;

        Serial.printf("Batterie: %d%% (%d/%d)\n", percent, currentV, maxV);
        if (_instance->_batteryCb) _instance->_batteryCb(percent);
    }
}
