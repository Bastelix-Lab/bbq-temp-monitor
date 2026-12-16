#include "webserver.h"
#include <WiFi.h>
#include <ArduinoJson.h>
#include <Update.h>

void InkbirdWebServer::begin(ConfigManager* configMgr, bool apMode) {
    _config = configMgr;
    _apMode = apMode;

    if (_apMode) {
        WiFi.softAP("Inkbird-Setup", "inkbird123");
        _dns.start(53, "*", WiFi.softAPIP());
        Serial.printf("AP Mode: %s\n", WiFi.softAPIP().toString().c_str());
    }

    _server.on("/", HTTP_GET, [this]() { _handleRoot(); });
    _server.on("/save", HTTP_POST, [this]() { _handleSave(); });
    _server.on("/status", HTTP_GET, [this]() { _handleStatus(); });
    _server.on("/history", HTTP_GET, [this]() { _handleHistory(); });
    _server.on("/reset", HTTP_POST, [this]() { _handleReset(); });

    // OTA Web-Upload
    _server.on("/update", HTTP_GET, [this]() { _handleOtaPage(); });
    _server.on("/update", HTTP_POST, [this]() {
        _server.sendHeader("Connection", "close");
        _server.send(200, "text/html",
            Update.hasError()
            ? "<html><body style='background:#1b1b3a;color:#f87171;text-align:center;padding:60px;font-family:sans-serif'>"
              "<h2>Update fehlgeschlagen!</h2><a href='/' style='color:#a78bfa'>Zurueck</a></body></html>"
            : "<html><body style='background:#1b1b3a;color:#34d399;text-align:center;padding:60px;font-family:sans-serif'>"
              "<h2>Update erfolgreich!</h2><p>ESP32 startet neu...</p>"
              "<script>setTimeout(()=>location='/',10000)</script></body></html>");
        if (!Update.hasError()) {
            delay(500);
            ESP.restart();
        }
    }, [this]() { _handleOtaUpload(); });

    _server.onNotFound([this]() {
        if (_apMode) {
            _server.sendHeader("Location", "/");
            _server.send(302, "text/plain", "");
        } else {
            _server.send(404, "text/plain", "Not found");
        }
    });

    _server.begin();
    Serial.println("Webserver gestartet");
}

void InkbirdWebServer::loop() {
    if (_apMode) _dns.processNextRequest();
    _server.handleClient();
}

void InkbirdWebServer::recordTemp(int probe, float temp) {
    if (probe < 0 || probe >= 2) return;
    unsigned long now = millis();
    // Alle 10 Sekunden aufzeichnen
    if (now - _lastRecord[probe] < 10000) return;
    _lastRecord[probe] = now;

    TempPoint p;
    p.timestamp = now / 1000;
    p.temp10 = (int16_t)(temp * 10);

    _history[probe][_historyIdx[probe]] = p;
    _historyIdx[probe] = (_historyIdx[probe] + 1) % HISTORY_MAX;
    if (_historyCount[probe] < HISTORY_MAX) _historyCount[probe]++;
}

void InkbirdWebServer::_handleHistory() {
    _server.sendHeader("Access-Control-Allow-Origin", "*");

    // Kompaktes JSON: [[timestamp,temp10],[...]]
    String json = "{";
    for (int p = 0; p < 2; p++) {
        json += "\"p" + String(p) + "\":[";
        int count = _historyCount[p];
        int start = (count < HISTORY_MAX) ? 0 : _historyIdx[p];
        for (int i = 0; i < count; i++) {
            int idx = (start + i) % HISTORY_MAX;
            if (i > 0) json += ",";
            json += "[" + String(_history[p][idx].timestamp) + "," + String(_history[p][idx].temp10) + "]";
        }
        json += "]";
        if (p == 0) json += ",";
    }
    json += ",\"uptime\":" + String(millis() / 1000) + "}";

    _server.send(200, "application/json", json);
}

void InkbirdWebServer::_handleStatus() {
    _server.sendHeader("Access-Control-Allow-Origin", "*");

    JsonDocument doc;
    doc["ble"] = bleConnected;
    doc["mqtt"] = mqttConnected;
    doc["battery"] = batteryPercent;

    JsonArray probes = doc["probes"].to<JsonArray>();
    for (int i = 0; i < 2; i++) {
        JsonObject p = probes.add<JsonObject>();
        p["connected"] = probeConnected[i];
        p["temp"] = probeConnected[i] ? probeTemp[i] : 0;
    }

    String json;
    serializeJson(doc, json);
    _server.send(200, "application/json", json);
}

void InkbirdWebServer::_handleSave() {
    _config->config.wifi_ssid = _server.arg("wifi_ssid");
    _config->config.wifi_password = _server.arg("wifi_pass");
    _config->config.mqtt_server = _server.arg("mqtt_srv");
    _config->config.mqtt_port = _server.arg("mqtt_port").toInt();
    _config->config.mqtt_user = _server.arg("mqtt_user");
    _config->config.mqtt_password = _server.arg("mqtt_pass");
    _config->config.mqtt_topic_prefix = _server.arg("mqtt_prefix");
    _config->config.device_name = _server.arg("dev_name");
    _config->save();

    _server.send(200, "text/html",
        "<html><body><h2>Gespeichert!</h2>"
        "<p>ESP32 startet neu...</p>"
        "<script>setTimeout(()=>location='/',5000)</script>"
        "</body></html>");

    if (_onSave) _onSave();
}

void InkbirdWebServer::_handleReset() {
    _config->reset();
    _server.send(200, "text/html",
        "<html><body><h2>Einstellungen zurueckgesetzt!</h2>"
        "<p>ESP32 startet neu...</p>"
        "</body></html>");
    if (_onSave) _onSave();
}

void InkbirdWebServer::_handleOtaUpload() {
    HTTPUpload& upload = _server.upload();
    if (upload.status == UPLOAD_FILE_START) {
        Serial.printf("OTA Web-Upload: %s\n", upload.filename.c_str());
        if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
            Update.printError(Serial);
        }
    } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
            Update.printError(Serial);
        }
    } else if (upload.status == UPLOAD_FILE_END) {
        if (Update.end(true)) {
            Serial.printf("OTA OK: %u Bytes\n", upload.totalSize);
        } else {
            Update.printError(Serial);
        }
    }
}

void InkbirdWebServer::_handleOtaPage() {
    _server.send(200, "text/html",
        "<html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>Firmware Update</title>"
        "<style>*{box-sizing:border-box;margin:0;padding:0}"
        "body{font-family:system-ui,sans-serif;min-height:100vh;"
        "background:linear-gradient(135deg,#0c0c1e,#1b1b3a,#2a1a3e,#0c0c1e);"
        "color:#e8e8f0;display:flex;justify-content:center;align-items:center;padding:20px}"
        ".card{background:rgba(255,255,255,.06);backdrop-filter:blur(20px);"
        "border:1px solid rgba(255,255,255,.12);border-radius:20px;padding:32px;max-width:400px;width:100%;"
        "box-shadow:0 8px 32px rgba(0,0,0,.4)}"
        "h2{text-align:center;margin-bottom:20px;background:linear-gradient(135deg,#a78bfa,#7c3aed);"
        "-webkit-background-clip:text;-webkit-text-fill-color:transparent}"
        "input[type=file]{width:100%;padding:12px;border:2px dashed rgba(124,58,237,.4);border-radius:12px;"
        "background:rgba(124,58,237,.08);color:#e8e8f0;cursor:pointer;margin:16px 0}"
        ".btn{display:block;width:100%;padding:13px;border:none;border-radius:12px;font-size:.95em;"
        "cursor:pointer;font-weight:600;background:linear-gradient(135deg,#7c3aed,#a78bfa);color:#fff;"
        "box-shadow:0 4px 15px rgba(124,58,237,.3)}"
        ".btn:hover{box-shadow:0 6px 20px rgba(124,58,237,.5)}"
        "a{display:block;text-align:center;margin-top:16px;color:#a78bfa;text-decoration:none}"
        "</style></head><body>"
        "<div class='card'>"
        "<h2>Firmware Update</h2>"
        "<p style='text-align:center;color:rgba(255,255,255,.5);font-size:.85em;margin-bottom:8px'>"
        "Firmware .bin Datei auswaehlen</p>"
        "<form method='POST' action='/update' enctype='multipart/form-data'>"
        "<input type='file' name='update' accept='.bin'>"
        "<button type='submit' class='btn'>Firmware hochladen</button>"
        "</form>"
        "<a href='/'>Zurueck</a>"
        "</div></body></html>");
}

void InkbirdWebServer::_handleRoot() {
    _server.send(200, "text/html", _buildPage());
}

String InkbirdWebServer::_buildPage() {
    String html = R"rawliteral(
<!DOCTYPE html>
<html><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>BBQ Temp Monitor</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{font-family:system-ui,-apple-system,sans-serif;min-height:100vh;
background:linear-gradient(135deg,#0c0c1e 0%,#1b1b3a 40%,#2a1a3e 70%,#0c0c1e 100%);
color:#e8e8f0;padding:20px;display:flex;flex-direction:column;align-items:center}
.glass{background:rgba(255,255,255,.06);backdrop-filter:blur(20px);-webkit-backdrop-filter:blur(20px);
border:1px solid rgba(255,255,255,.12);border-radius:20px;box-shadow:0 8px 32px rgba(0,0,0,.4),inset 0 1px 0 rgba(255,255,255,.1)}
.container{width:100%;max-width:420px}
h1{text-align:center;margin-bottom:20px;font-size:1.4em;font-weight:600;
background:linear-gradient(135deg,#a78bfa,#7c3aed,#c084fc);-webkit-background-clip:text;
-webkit-text-fill-color:transparent;letter-spacing:.5px}
h2{color:#c084fc;margin-bottom:12px;font-size:1em;font-weight:600;letter-spacing:.3px}
.card{padding:24px;margin-bottom:16px}
.status{display:flex;gap:14px;flex-wrap:wrap}
.probe{flex:1;min-width:130px;background:rgba(124,58,237,.12);border:1px solid rgba(124,58,237,.25);
border-radius:16px;padding:20px 16px;text-align:center;transition:all .3s}
.probe:hover{background:rgba(124,58,237,.2);border-color:rgba(167,139,250,.4)}
.probe .temp{font-size:1.8em;font-weight:700;
background:linear-gradient(135deg,#c084fc,#7c3aed);-webkit-background-clip:text;
-webkit-text-fill-color:transparent;line-height:1.2;white-space:nowrap}
.probe .temp.inactive{background:none;-webkit-text-fill-color:rgba(255,255,255,.2)}
.probe .lbl{color:rgba(255,255,255,.45);font-size:.8em;margin-bottom:6px;text-transform:uppercase;letter-spacing:1px}
.info-row{display:flex;justify-content:space-between;align-items:center;padding:8px 0;
border-bottom:1px solid rgba(255,255,255,.06)}
.info-row:last-child{border-bottom:none}
.indicator{display:inline-block;width:8px;height:8px;border-radius:50%;margin-right:8px;
transition:all .3s;box-shadow:0 0 6px currentColor}
.on{background:#34d399;color:#34d399}
.off{background:#f87171;color:#f87171}
.btn-settings{display:block;width:100%;padding:14px;border:1px solid rgba(124,58,237,.35);
border-radius:14px;font-size:.95em;cursor:pointer;font-weight:600;
background:rgba(124,58,237,.15);color:#c084fc;backdrop-filter:blur(10px);
transition:all .3s;margin-top:8px;letter-spacing:.3px}
.btn-settings:hover{background:rgba(124,58,237,.3);border-color:rgba(167,139,250,.5)}

/* Alarm */
.alarm-probe{margin-bottom:16px;padding:14px;background:rgba(124,58,237,.08);
border:1px solid rgba(124,58,237,.2);border-radius:14px}
.alarm-probe:last-of-type{margin-bottom:0}
.alarm-header{display:flex;justify-content:space-between;align-items:center;margin-bottom:10px}
.alarm-header span{font-weight:600;font-size:.9em}
.switch{position:relative;display:inline-block;width:44px;height:24px}
.switch input{opacity:0;width:0;height:0}
.slider{position:absolute;cursor:pointer;top:0;left:0;right:0;bottom:0;
background:rgba(255,255,255,.15);border-radius:24px;transition:.3s}
.slider:before{content:"";position:absolute;height:18px;width:18px;left:3px;bottom:3px;
background:#fff;border-radius:50%;transition:.3s}
.switch input:checked+.slider{background:#7c3aed}
.switch input:checked+.slider:before{transform:translateX(20px)}
.alarm-controls{display:flex;gap:8px;align-items:center}
.alarm-controls select,.alarm-controls input{flex:1;padding:9px 10px;
border:1px solid rgba(255,255,255,.1);border-radius:10px;
background:rgba(255,255,255,.05);color:#e8e8f0;font-size:.85em}
.alarm-controls select{max-width:60%}
.alarm-controls input{max-width:35%;text-align:center}
.alarm-controls select:focus,.alarm-controls input:focus{outline:none;
border-color:rgba(124,58,237,.5);background:rgba(124,58,237,.08)}
select option{background:#1b1b3a;color:#e8e8f0}
.alarm-status{margin-top:8px;font-size:.8em;color:rgba(255,255,255,.4)}
.alarm-status.active{color:#f59e0b}
.alarm-status.triggered{color:#f87171;font-weight:600}

/* Alarm Overlay */
.alarm-overlay{display:none;position:fixed;top:0;left:0;width:100%;height:100%;
z-index:999;justify-content:center;align-items:center;flex-direction:column;
background:rgba(220,38,38,.85);backdrop-filter:blur(12px);animation:alarmPulse 1s infinite}
.alarm-overlay.show{display:flex}
@keyframes alarmPulse{0%,100%{background:rgba(220,38,38,.85)}50%{background:rgba(220,38,38,.6)}}
.alarm-overlay h2{font-size:2em;color:#fff;margin-bottom:10px;text-align:center}
.alarm-overlay .alarm-temp{font-size:3.5em;font-weight:800;color:#fff}
.alarm-overlay .alarm-target{font-size:1.1em;color:rgba(255,255,255,.8);margin:8px 0 30px}
.alarm-dismiss{padding:16px 48px;border:2px solid #fff;border-radius:14px;
background:rgba(255,255,255,.15);color:#fff;font-size:1.1em;font-weight:700;cursor:pointer}
.alarm-dismiss:hover{background:rgba(255,255,255,.3)}

/* Modal */
.overlay{display:none;position:fixed;top:0;left:0;width:100%;height:100%;
background:rgba(0,0,0,.6);backdrop-filter:blur(8px);-webkit-backdrop-filter:blur(8px);
z-index:100;justify-content:center;align-items:flex-start;padding:20px;overflow-y:auto}
.overlay.show{display:flex}
.modal{width:100%;max-width:420px;padding:28px;margin:20px 0;animation:slideUp .3s ease}
@keyframes slideUp{from{opacity:0;transform:translateY(30px)}to{opacity:1;transform:translateY(0)}}
.modal-header{display:flex;justify-content:space-between;align-items:center;margin-bottom:20px}
.modal-close{background:none;border:none;color:rgba(255,255,255,.5);font-size:1.5em;cursor:pointer;
padding:4px 8px;border-radius:8px;transition:all .2s}
.modal-close:hover{color:#fff;background:rgba(255,255,255,.1)}
label{display:block;margin:10px 0 4px;color:rgba(255,255,255,.5);font-size:.82em;
text-transform:uppercase;letter-spacing:.8px}
input[type=text],input[type=password],input[type=number]{width:100%;padding:11px 14px;
border:1px solid rgba(255,255,255,.1);border-radius:10px;
background:rgba(255,255,255,.05);color:#e8e8f0;font-size:.95em;transition:all .2s}
input:focus{outline:none;border-color:rgba(124,58,237,.5);background:rgba(124,58,237,.08);
box-shadow:0 0 12px rgba(124,58,237,.15)}
.section{margin-top:20px;padding-top:16px;border-top:1px solid rgba(255,255,255,.06)}
.btn{display:block;width:100%;padding:13px;border:none;border-radius:12px;
font-size:.95em;cursor:pointer;margin-top:14px;font-weight:600;transition:all .3s;letter-spacing:.3px}
.btn-save{background:linear-gradient(135deg,#7c3aed,#a78bfa);color:#fff;
box-shadow:0 4px 15px rgba(124,58,237,.3)}
.btn-save:hover{box-shadow:0 6px 20px rgba(124,58,237,.5);transform:translateY(-1px)}
.btn-reset{background:rgba(248,113,113,.1);color:#f87171;border:1px solid rgba(248,113,113,.2)}
.btn-reset:hover{background:rgba(248,113,113,.2)}
.btn-ota{background:rgba(52,211,153,.1);color:#34d399;border:1px solid rgba(52,211,153,.2)}
.btn-ota:hover{background:rgba(52,211,153,.2)}

/* Chart Modal */
.chart-overlay{display:none;position:fixed;top:0;left:0;width:100%;height:100%;
background:rgba(0,0,0,.7);backdrop-filter:blur(8px);z-index:200;
justify-content:center;align-items:center;padding:16px}
.chart-overlay.show{display:flex}
.chart-modal{width:100%;max-width:600px;padding:24px;animation:slideUp .3s ease}
.chart-header{display:flex;justify-content:space-between;align-items:center;margin-bottom:16px}
.chart-stats{display:flex;gap:16px;margin-bottom:14px;flex-wrap:wrap}
.chart-stat{text-align:center}
.chart-stat .val{font-size:1.2em;font-weight:700;color:#a78bfa}
.chart-stat .lbl{font-size:.7em;color:rgba(255,255,255,.4);text-transform:uppercase;letter-spacing:.5px}
canvas{width:100%;border-radius:12px;background:rgba(0,0,0,.3)}
.info-btn{width:28px;height:28px;border-radius:50%;border:1.5px solid rgba(167,139,250,.5);
background:rgba(124,58,237,.15);color:#a78bfa;font-size:.85em;font-style:italic;font-weight:700;
cursor:pointer;display:flex;align-items:center;justify-content:center;font-family:Georgia,serif}
.info-btn:hover{background:rgba(124,58,237,.3);border-color:#a78bfa}
.chart-info{margin-bottom:12px;padding:12px 14px;background:rgba(124,58,237,.1);
border:1px solid rgba(124,58,237,.2);border-radius:10px;animation:slideUp .2s ease}
.chart-info p{font-size:.78em;color:rgba(255,255,255,.55);margin:4px 0;line-height:1.4}
</style>
</head><body>
<div class="container">
<h1>BBQ Temp Monitor</h1>
<div style="text-align:center;color:rgba(255,255,255,.35);font-size:.75em;margin-top:-14px;margin-bottom:16px;letter-spacing:.5px">by Bastelix-Lab</div>

<div class="card glass">
<h2>Live Status</h2>
<div class="status">
<div class="probe" onclick="openChart(0)" style="cursor:pointer">
<div class="lbl">Probe 1</div>
<div class="temp inactive" id="t0">--</div>
<div style="font-size:.65em;color:rgba(255,255,255,.25);margin-top:4px">Tap fuer Verlauf</div>
</div>
<div class="probe" onclick="openChart(1)" style="cursor:pointer">
<div class="lbl">Probe 2</div>
<div class="temp inactive" id="t1">--</div>
<div style="font-size:.65em;color:rgba(255,255,255,.25);margin-top:4px">Tap fuer Verlauf</div>
</div>
</div>
<div style="margin-top:16px">
<div class="info-row"><span><span class="indicator off" id="ble_ind"></span>Bluetooth</span><span id="ble_st">Getrennt</span></div>
<div class="info-row"><span><span class="indicator off" id="mqtt_ind"></span>MQTT</span><span id="mqtt_st">Getrennt</span></div>
<div class="info-row"><span>Batterie</span><span id="batt">--</span></div>
</div>
</div>

<!-- Alarm Karte -->
<div class="card glass">
<h2>Alarm</h2>

<div class="alarm-probe">
<div class="alarm-header">
<span>Probe 1</span>
<label class="switch"><input type="checkbox" id="a0_on" onchange="saveAlarms()"><span class="slider"></span></label>
</div>
<div class="alarm-controls">
<select id="a0_preset" onchange="applyPreset(0)">
<option value="">-- Vorlage --</option>
<option value="70">Kochschinken 70°C</option>
<option value="75">Schweinebraten 75°C</option>
<option value="80">Haehnchen 80°C</option>
<option value="93">Pulled Pork 93°C</option>
<option value="55">Rind rosa 55°C</option>
<option value="48">Steak rare 48°C</option>
<option value="52">Steak medium rare 52°C</option>
<option value="56">Steak medium 56°C</option>
<option value="68">Steak well done 68°C</option>
<option value="52">Lachs 52°C</option>
<option value="85">Brot 85°C</option>
</select>
<input type="number" id="a0_temp" placeholder="°C" min="0" max="300" step="1" onchange="saveAlarms()">
</div>
<div class="alarm-status" id="a0_status">Alarm aus</div>
</div>

<div class="alarm-probe">
<div class="alarm-header">
<span>Probe 2</span>
<label class="switch"><input type="checkbox" id="a1_on" onchange="saveAlarms()"><span class="slider"></span></label>
</div>
<div class="alarm-controls">
<select id="a1_preset" onchange="applyPreset(1)">
<option value="">-- Vorlage --</option>
<option value="70">Kochschinken 70°C</option>
<option value="75">Schweinebraten 75°C</option>
<option value="80">Haehnchen 80°C</option>
<option value="93">Pulled Pork 93°C</option>
<option value="55">Rind rosa 55°C</option>
<option value="48">Steak rare 48°C</option>
<option value="52">Steak medium rare 52°C</option>
<option value="56">Steak medium 56°C</option>
<option value="68">Steak well done 68°C</option>
<option value="52">Lachs 52°C</option>
<option value="85">Brot 85°C</option>
</select>
<input type="number" id="a1_temp" placeholder="°C" min="0" max="300" step="1" onchange="saveAlarms()">
</div>
<div class="alarm-status" id="a1_status">Alarm aus</div>
</div>
</div>

<button class="btn-settings glass" onclick="openSettings()">Einstellungen</button>
</div>

<!-- Alarm Overlay -->
<div class="alarm-overlay" id="alarmOverlay">
<h2 id="alarmTitle">ALARM!</h2>
<div class="alarm-temp" id="alarmTemp">--</div>
<div class="alarm-target" id="alarmTarget">Ziel: --</div>
<button class="alarm-dismiss" onclick="dismissAlarm()">Alarm bestaetigen</button>
</div>

<!-- Chart Modal -->
<div class="chart-overlay" id="chartModal">
<div class="chart-modal glass">
<div class="chart-header">
<h2 style="margin:0" id="chartTitle">Probe 1 Verlauf</h2>
<div style="display:flex;gap:8px;align-items:center">
<button class="info-btn" onclick="toggleChartInfo()" title="Info">i</button>
<button class="modal-close" onclick="closeChart()">&times;</button>
</div>
</div>
<div class="chart-info" id="chartInfo" style="display:none">
<p>Aufzeichnung alle 10 Sekunden, max. 6 Stunden pro Probe.</p>
<p>Daten werden im ESP32 RAM gespeichert und ueberleben Seiten-Reloads. Bei ESP-Neustart wird die History zurueckgesetzt.</p>
<p>Die gestrichelte gelbe Linie zeigt die eingestellte Alarm-Zieltemperatur.</p>
</div>
<div class="chart-stats">
<div class="chart-stat"><div class="val" id="ch_cur">--</div><div class="lbl">Aktuell</div></div>
<div class="chart-stat"><div class="val" id="ch_min">--</div><div class="lbl">Min</div></div>
<div class="chart-stat"><div class="val" id="ch_max">--</div><div class="lbl">Max</div></div>
<div class="chart-stat"><div class="val" id="ch_dur">--</div><div class="lbl">Dauer</div></div>
</div>
<canvas id="chartCanvas" height="250"></canvas>
</div>
</div>

<!-- Settings Modal -->
<div class="overlay" id="modal">
<div class="modal glass">
<div class="modal-header">
<h2 style="margin:0">Einstellungen</h2>
<button class="modal-close" onclick="closeSettings()">&times;</button>
</div>
<form method="POST" action="/save">
<h2>WiFi</h2>
<label>SSID</label>
<input type="text" name="wifi_ssid" value=")rawliteral";
    html += _config->config.wifi_ssid;
    html += R"rawliteral(">
<label>Passwort</label>
<input type="password" name="wifi_pass" value=")rawliteral";
    html += _config->config.wifi_password;
    html += R"rawliteral(">

<div class="section">
<h2>MQTT</h2>
<label>Server</label>
<input type="text" name="mqtt_srv" value=")rawliteral";
    html += _config->config.mqtt_server;
    html += R"rawliteral(">
<label>Port</label>
<input type="number" name="mqtt_port" value=")rawliteral";
    html += String(_config->config.mqtt_port);
    html += R"rawliteral(">
<label>Benutzer</label>
<input type="text" name="mqtt_user" value=")rawliteral";
    html += _config->config.mqtt_user;
    html += R"rawliteral(">
<label>Passwort</label>
<input type="password" name="mqtt_pass" value=")rawliteral";
    html += _config->config.mqtt_password;
    html += R"rawliteral(">
<label>Topic Prefix</label>
<input type="text" name="mqtt_prefix" value=")rawliteral";
    html += _config->config.mqtt_topic_prefix;
    html += R"rawliteral(">
</div>

<div class="section">
<h2>Geraet</h2>
<label>Geraetename</label>
<input type="text" name="dev_name" value=")rawliteral";
    html += _config->config.device_name;
    html += R"rawliteral(">
</div>

<button type="submit" class="btn btn-save">Speichern & Neustarten</button>
</form>
<a href="/update"><button type="button" class="btn btn-ota" style="margin-top:10px">Firmware Update (OTA)</button></a>
<form method="POST" action="/reset">
<button type="submit" class="btn btn-reset">Werkseinstellungen</button>
</form>
</div>
</div>

<script>
// === Chart ===
let chartProbe=-1;
let chartData=null;

function openChart(p){
  chartProbe=p;
  document.getElementById('chartTitle').textContent='Probe '+(p+1)+' Verlauf';
  document.getElementById('chartModal').classList.add('show');
  fetchHistory();
}
function closeChart(){
  document.getElementById('chartModal').classList.remove('show');
  document.getElementById('chartInfo').style.display='none';
  chartProbe=-1;
}
function toggleChartInfo(){
  let el=document.getElementById('chartInfo');
  el.style.display=el.style.display==='none'?'block':'none';
}
document.getElementById('chartModal').addEventListener('click',function(e){
  if(e.target===this)closeChart()});

function fetchHistory(){
  fetch('/history').then(r=>r.json()).then(d=>{
    chartData=d;
    drawChart();
  }).catch(()=>{});
}

function drawChart(){
  if(!chartData||chartProbe<0)return;
  let pts=chartData['p'+chartProbe];
  if(!pts||pts.length<2)return;

  let canvas=document.getElementById('chartCanvas');
  let ctx=canvas.getContext('2d');
  let dpr=window.devicePixelRatio||1;
  canvas.width=canvas.clientWidth*dpr;
  canvas.height=canvas.clientHeight*dpr;
  ctx.scale(dpr,dpr);
  let W=canvas.clientWidth,H=canvas.clientHeight;

  // Daten aufbereiten (temp10 -> temp)
  let temps=pts.map(p=>p[1]/10);
  let times=pts.map(p=>p[0]);

  let minT=Math.min(...temps),maxT=Math.max(...temps);
  let range=maxT-minT;
  if(range<3){minT-=1.5;maxT+=1.5;range=3}
  minT-=range*.05;maxT+=range*.05;range=maxT-minT;

  let t0=times[0],tEnd=times[times.length-1];
  let tRange=tEnd-t0;if(tRange<=0)return;

  // Stats
  let cur=temps[temps.length-1];
  document.getElementById('ch_cur').textContent=cur.toFixed(1)+'\u00B0C';
  document.getElementById('ch_min').textContent=minT.toFixed(1)+'\u00B0C';
  document.getElementById('ch_max').textContent=maxT.toFixed(1)+'\u00B0C';
  let durS=tEnd-t0;
  let durM=Math.floor(durS/60),durH=Math.floor(durM/60);
  document.getElementById('ch_dur').textContent=durH>0?(durH+'h '+(durM%60)+'m'):(durM+'m '+(durS%60)+'s');

  let pl=42,pr=10,pt=10,pb=28;
  let cW=W-pl-pr,cH=H-pt-pb;

  // Clear
  ctx.clearRect(0,0,W,H);

  // Grid
  ctx.strokeStyle='rgba(255,255,255,.08)';ctx.lineWidth=1;
  ctx.font='10px system-ui';ctx.fillStyle='rgba(255,255,255,.35)';
  for(let i=0;i<=5;i++){
    let y=pt+cH-cH*i/5;
    ctx.beginPath();ctx.moveTo(pl,y);ctx.lineTo(W-pr,y);ctx.stroke();
    let tv=(minT+range*i/5).toFixed(0)+'\u00B0';
    ctx.fillText(tv,pl-ctx.measureText(tv).width-4,y+3);
  }
  // X labels
  for(let i=0;i<=4;i++){
    let t=t0+tRange*i/4;
    let totalS=Math.floor(t);let h=Math.floor(totalS/3600)%24;let m=Math.floor(totalS/60)%60;
    // Relative time since start
    let relS=Math.floor(tRange*i/4);
    let rh=Math.floor(relS/3600);let rm=Math.floor((relS%3600)/60);
    let lbl=rh>0?(rh+'h'+String(rm).padStart(2,'0')):rm+'m';
    let x=pl+cW*i/4;
    ctx.fillText(lbl,x-ctx.measureText(lbl).width/2,H-pb+16);
  }

  // Alarm line
  let aTemp=parseFloat(document.getElementById('a'+chartProbe+'_temp').value);
  if(!isNaN(aTemp)&&document.getElementById('a'+chartProbe+'_on').checked){
    let ay=pt+cH-(cH*(aTemp-minT)/range);
    ctx.strokeStyle='rgba(245,158,11,.5)';ctx.lineWidth=1.5;ctx.setLineDash([6,6]);
    ctx.beginPath();ctx.moveTo(pl,ay);ctx.lineTo(W-pr,ay);ctx.stroke();
    ctx.setLineDash([]);
    ctx.fillStyle='#f59e0b';ctx.font='10px system-ui';
    ctx.fillText('Ziel '+aTemp.toFixed(0)+'\u00B0',pl+4,ay-4);
  }

  // Line
  ctx.strokeStyle='#7c3aed';ctx.lineWidth=2;
  ctx.beginPath();
  for(let i=0;i<temps.length;i++){
    let x=pl+cW*(times[i]-t0)/tRange;
    let y=pt+cH-(cH*(temps[i]-minT)/range);
    if(i===0)ctx.moveTo(x,y);else ctx.lineTo(x,y);
  }
  ctx.stroke();

  // Gradient fill
  let last=temps.length-1;
  ctx.lineTo(pl+cW*(times[last]-t0)/tRange,pt+cH);
  ctx.lineTo(pl,pt+cH);ctx.closePath();
  let grad=ctx.createLinearGradient(0,pt,0,pt+cH);
  grad.addColorStop(0,'rgba(124,58,237,.3)');grad.addColorStop(1,'rgba(124,58,237,0)');
  ctx.fillStyle=grad;ctx.fill();

  // Current dot
  let lx=pl+cW*(times[last]-t0)/tRange;
  let ly=pt+cH-(cH*(temps[last]-minT)/range);
  ctx.beginPath();ctx.arc(lx,ly,5,0,Math.PI*2);ctx.fillStyle='#c084fc';ctx.fill();
  ctx.beginPath();ctx.arc(lx,ly,3,0,Math.PI*2);ctx.fillStyle='#fff';ctx.fill();
}

// === Alarm State ===
let alarmTriggered=[false,false];
let alarmAudioCtx=null;
let alarmOsc=null;
let alarmInterval=null;

function applyPreset(i){
  let v=document.getElementById('a'+i+'_preset').value;
  if(v){document.getElementById('a'+i+'_temp').value=v;saveAlarms()}
}

function saveAlarms(){
  let d={};
  for(let i=0;i<2;i++){
    d['a'+i]={on:document.getElementById('a'+i+'_on').checked,
              temp:document.getElementById('a'+i+'_temp').value,
              preset:document.getElementById('a'+i+'_preset').value};
  }
  localStorage.setItem('inkbird_alarm',JSON.stringify(d));
  updateAlarmStatus();
}

function loadAlarms(){
  try{
    let d=JSON.parse(localStorage.getItem('inkbird_alarm'));
    if(!d)return;
    for(let i=0;i<2;i++){
      if(d['a'+i]){
        document.getElementById('a'+i+'_on').checked=d['a'+i].on;
        document.getElementById('a'+i+'_temp').value=d['a'+i].temp||'';
        document.getElementById('a'+i+'_preset').value=d['a'+i].preset||'';
      }
    }
  }catch(e){}
  updateAlarmStatus();
}

function updateAlarmStatus(){
  for(let i=0;i<2;i++){
    let el=document.getElementById('a'+i+'_status');
    let on=document.getElementById('a'+i+'_on').checked;
    let temp=parseFloat(document.getElementById('a'+i+'_temp').value);
    if(!on){el.textContent='Alarm aus';el.className='alarm-status'}
    else if(isNaN(temp)){el.textContent='Temperatur eingeben';el.className='alarm-status'}
    else if(alarmTriggered[i]){el.textContent='ALARM AUSGELOEST!';el.className='alarm-status triggered'}
    else{el.textContent='Alarm aktiv: '+temp+'\u00B0C';el.className='alarm-status active'}
  }
}

function checkAlarms(data){
  for(let i=0;i<2;i++){
    if(!document.getElementById('a'+i+'_on').checked)continue;
    if(!data.probes[i].connected)continue;
    let target=parseFloat(document.getElementById('a'+i+'_temp').value);
    if(isNaN(target))continue;
    if(data.probes[i].temp>=target&&!alarmTriggered[i]){
      alarmTriggered[i]=true;
      triggerAlarm(i,data.probes[i].temp,target);
    }
  }
  updateAlarmStatus();
}

function triggerAlarm(probe,temp,target){
  // Overlay
  document.getElementById('alarmTitle').textContent='ALARM! Probe '+(probe+1);
  document.getElementById('alarmTemp').textContent=temp.toFixed(1)+'\u00B0C';
  document.getElementById('alarmTarget').textContent='Ziel: '+target+'\u00B0C erreicht!';
  document.getElementById('alarmOverlay').classList.add('show');

  // Audio
  startAlarmSound();

  // Vibration
  if(navigator.vibrate)navigator.vibrate([500,200,500,200,500]);
}

function startAlarmSound(){
  try{
    if(!alarmAudioCtx)alarmAudioCtx=new(window.AudioContext||window.webkitAudioContext)();
    function beep(){
      let o=alarmAudioCtx.createOscillator();
      let g=alarmAudioCtx.createGain();
      o.connect(g);g.connect(alarmAudioCtx.destination);
      o.frequency.value=880;o.type='square';
      g.gain.value=0.4;
      o.start();
      g.gain.exponentialRampToValueAtTime(0.01,alarmAudioCtx.currentTime+0.3);
      o.stop(alarmAudioCtx.currentTime+0.35);
    }
    beep();
    alarmInterval=setInterval(beep,800);
  }catch(e){console.log('Audio nicht verfuegbar:',e)}
}

function stopAlarmSound(){
  if(alarmInterval){clearInterval(alarmInterval);alarmInterval=null}
}

function dismissAlarm(){
  document.getElementById('alarmOverlay').classList.remove('show');
  stopAlarmSound();
  // Alarm fuer diese Probe deaktivieren damit er nicht sofort wieder kommt
  for(let i=0;i<2;i++){
    if(alarmTriggered[i]){
      document.getElementById('a'+i+'_on').checked=false;
      alarmTriggered[i]=false;
    }
  }
  saveAlarms();
}

// === Settings Modal ===
function openSettings(){document.getElementById('modal').classList.add('show')}
function closeSettings(){document.getElementById('modal').classList.remove('show')}
document.getElementById('modal').addEventListener('click',function(e){
if(e.target===this)closeSettings()});

// === Status Update ===
function update(){
fetch('/status').then(r=>r.json()).then(d=>{
for(let i=0;i<2;i++){
let el=document.getElementById('t'+i);
if(d.probes[i].connected){el.textContent=d.probes[i].temp.toFixed(1)+'\u00B0C';el.classList.remove('inactive')}
else{el.textContent='--';el.classList.add('inactive')}
}
document.getElementById('ble_ind').className='indicator '+(d.ble?'on':'off');
document.getElementById('ble_st').textContent=d.ble?'Verbunden':'Getrennt';
document.getElementById('mqtt_ind').className='indicator '+(d.mqtt?'on':'off');
document.getElementById('mqtt_st').textContent=d.mqtt?'Verbunden':'Getrennt';
document.getElementById('batt').textContent=d.battery>=0?d.battery+'%':'--';
checkAlarms(d);
}).catch(()=>{});
}

// Init
loadAlarms();
update();
setInterval(update,3000);
</script>
</body></html>)rawliteral";
    return html;
}
