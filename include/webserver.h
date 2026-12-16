#pragma once
#include <WebServer.h>
#include <DNSServer.h>
#include "config.h"

// 6h bei 10s Intervall = 2160 Punkte pro Probe
#define HISTORY_MAX 2160

struct TempPoint {
    uint32_t timestamp;  // millis()/1000
    int16_t temp10;      // Temperatur * 10 (spart RAM vs float)
};

class InkbirdWebServer {
public:
    void begin(ConfigManager* configMgr, bool apMode);
    void loop();
    bool isApMode() { return _apMode; }

    // Callback wenn Settings gespeichert werden -> Restart
    void onSave(std::function<void()> cb) { _onSave = cb; }

    // Temperatur aufzeichnen (aus main.cpp aufrufen)
    void recordTemp(int probe, float temp);

    // Status-Infos die vom Hauptprogramm gesetzt werden
    float probeTemp[2] = {0, 0};
    bool probeConnected[2] = {false, false};
    bool bleConnected = false;
    bool mqttConnected = false;
    int batteryPercent = -1;

private:
    WebServer _server{80};
    DNSServer _dns;
    ConfigManager* _config = nullptr;
    bool _apMode = false;
    std::function<void()> _onSave = nullptr;

    // History Ringbuffer
    TempPoint _history[2][HISTORY_MAX];
    int _historyIdx[2] = {0, 0};
    int _historyCount[2] = {0, 0};
    unsigned long _lastRecord[2] = {0, 0};

    void _handleRoot();
    void _handleSave();
    void _handleStatus();
    void _handleHistory();
    void _handleReset();
    void _handleOtaPage();
    void _handleOtaUpload();
    String _buildPage();
};
