#pragma once
#include <Arduino.h>
#include <NimBLEDevice.h>

// iBBQ Protokoll-Konstanten
#define IBBQ_SERVICE_UUID        "FFF0"
#define IBBQ_SETTINGS_RESULT     "FFF1"  // Notify - Battery etc.
#define IBBQ_ACCOUNT_VERIFY      "FFF2"  // Write  - Auth
#define IBBQ_REALTIME_DATA       "FFF4"  // Notify - Temperatur
#define IBBQ_SETTINGS_DATA       "FFF5"  // Write  - Befehle

// Auth-Credentials (identisch fuer alle iBBQ Geraete)
static const uint8_t IBBQ_CREDENTIALS[] = {
    0x21, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01,
    0xB8, 0x22, 0x00, 0x00, 0x00, 0x00, 0x00
};

// Befehle fuer FFF5
static const uint8_t CMD_ENABLE_REALTIME[] = {0x0B, 0x01, 0x00, 0x00, 0x00, 0x00};
static const uint8_t CMD_SET_CELSIUS[]     = {0x02, 0x00, 0x00, 0x00, 0x00, 0x00};
static const uint8_t CMD_REQ_BATTERY[]     = {0x08, 0x24, 0x00, 0x00, 0x00, 0x00};

#define IBBQ_MAX_PROBES 2

class IbbqBle {
public:
    // Callback-Typen
    using TempCallback = std::function<void(float temps[], bool connected[], int count)>;
    using BatteryCallback = std::function<void(int percent)>;
    using ConnectCallback = std::function<void(bool connected)>;

    void begin();
    void loop();

    bool isConnected() { return _connected; }
    void disconnect();

    void onTemperature(TempCallback cb) { _tempCb = cb; }
    void onBattery(BatteryCallback cb) { _batteryCb = cb; }
    void onConnect(ConnectCallback cb) { _connectCb = cb; }

    float getTemp(int probe) { return (probe < IBBQ_MAX_PROBES) ? _temps[probe] : 0; }
    bool isProbeConnected(int probe) { return (probe < IBBQ_MAX_PROBES) ? _probeConnected[probe] : false; }

private:
    bool _connected = false;
    bool _authenticated = false;
    bool _scanning = false;
    unsigned long _lastScanTime = 0;
    unsigned long _lastBatteryReq = 0;

    float _temps[IBBQ_MAX_PROBES] = {0};
    bool _probeConnected[IBBQ_MAX_PROBES] = {false};

    NimBLEClient* _client = nullptr;
    NimBLEAdvertisedDevice* _targetDevice = nullptr;
    bool _deviceFound = false;

    TempCallback _tempCb = nullptr;
    BatteryCallback _batteryCb = nullptr;
    ConnectCallback _connectCb = nullptr;

    void _startScan();
    bool _connectToDevice();
    bool _authenticate();
    bool _enableRealtimeData();

    // Static callbacks die auf die Instanz verweisen
    static IbbqBle* _instance;
    static void _onRealtimeData(NimBLERemoteCharacteristic* pChar,
                                uint8_t* pData, size_t length, bool isNotify);
    static void _onSettingsResult(NimBLERemoteCharacteristic* pChar,
                                  uint8_t* pData, size_t length, bool isNotify);

    class _ScanCallbacks : public NimBLEAdvertisedDeviceCallbacks {
        void onResult(NimBLEAdvertisedDevice* device) override;
    };

    class _ClientCallbacks : public NimBLEClientCallbacks {
        void onDisconnect(NimBLEClient* pClient) override;
    };
};
