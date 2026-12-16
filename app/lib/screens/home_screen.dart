import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:flutter_foreground_task/flutter_foreground_task.dart';
import '../models/preset.dart';
import '../services/esp_api.dart';
import '../services/alarm_service.dart';
import '../services/foreground_service.dart';
import 'settings_screen.dart';
import 'history_screen.dart';

class HomeScreen extends StatefulWidget {
  const HomeScreen({super.key});

  @override
  State<HomeScreen> createState() => _HomeScreenState();
}

class _HomeScreenState extends State<HomeScreen> with WidgetsBindingObserver {
  late final AlarmService _alarm;
  final List<TextEditingController> _tempControllers = [
    TextEditingController(),
    TextEditingController(),
  ];
  bool _serviceRunning = false;

  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
    _alarm = AlarmService(EspApi());
    _initService();
  }

  Future<void> _initService() async {
    await _alarm.init();
    await _alarm.loadHost();
    await ForegroundServiceHelper.init();

    // Restore temp fields
    for (int i = 0; i < 2; i++) {
      if (_alarm.alarms[i].targetTemp != null) {
        _tempControllers[i].text =
            _alarm.alarms[i].targetTemp!.toStringAsFixed(0);
      }
    }

    _alarm.addListener(() {
      if (mounted) setState(() {});
    });

    // Foreground Service + normales Polling starten
    _alarm.startPolling();
    await _startService();

    // Daten vom Foreground Service empfangen
    ForegroundServiceHelper.setupReceivePort((data) {
      if (data is Map && mounted) {
        final status = EspStatus.fromJson(Map<String, dynamic>.from(data));
        _alarm.updateFromService(status);
      }
    });
  }

  Future<void> _startService() async {
    try {
      final started = await ForegroundServiceHelper.start();
      if (mounted) {
        setState(() => _serviceRunning = started);
        if (!started) {
          ScaffoldMessenger.of(context).showSnackBar(
            const SnackBar(
              content: Text('Hintergrund-Service konnte nicht gestartet werden. Bitte Benachrichtigungen erlauben.'),
              backgroundColor: Color(0xFFF87171),
            ),
          );
        }
      }
    } catch (e) {
      if (mounted) {
        ScaffoldMessenger.of(context).showSnackBar(
          SnackBar(
            content: Text('Service-Fehler: $e'),
            backgroundColor: const Color(0xFFF87171),
          ),
        );
      }
    }
  }

  Future<void> _stopService() async {
    await ForegroundServiceHelper.stop();
    if (mounted) setState(() => _serviceRunning = false);
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    if (state == AppLifecycleState.resumed) {
      if (!_alarm.isPolling) _alarm.startPolling();
      _checkServiceStatus();
    }
  }

  void _openHistory(int probe) {
    Navigator.push(
      context,
      MaterialPageRoute(
        builder: (_) => HistoryScreen(
          probe: probe,
          history: _alarm.tempHistory,
          alarmTemp: _alarm.alarms[probe].targetTemp,
        ),
      ),
    );
  }

  Future<void> _checkServiceStatus() async {
    _serviceRunning = await ForegroundServiceHelper.isRunning;
    if (mounted) setState(() {});
  }

  @override
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    _alarm.dispose();
    for (var c in _tempControllers) {
      c.dispose();
    }
    super.dispose();
  }

  Future<bool> _onWillPop() async {
    final result = await showDialog<bool>(
      context: context,
      builder: (context) => AlertDialog(
        backgroundColor: const Color(0xFF1B1B3A),
        shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(20)),
        title: const Text('App beenden?'),
        content: Text(
          _serviceRunning
              ? 'Das Hintergrund-Monitoring wird gestoppt und du erhaeltst keine Alarm-Benachrichtigungen mehr.'
              : 'BBQ Temp Monitor beenden?',
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.of(context).pop(false),
            child: const Text('Abbrechen'),
          ),
          TextButton(
            onPressed: () => Navigator.of(context).pop(true),
            style: TextButton.styleFrom(foregroundColor: const Color(0xFFF87171)),
            child: const Text('Beenden'),
          ),
        ],
      ),
    );

    if (result == true) {
      await _stopService();
      _alarm.stopPolling();
      SystemNavigator.pop();
      return true;
    }
    return false;
  }

  @override
  Widget build(BuildContext context) {
    final hasAlarm = _alarm.triggered.any((t) => t);

    return PopScope(
      canPop: false,
      onPopInvokedWithResult: (didPop, _) {
        if (!didPop) _onWillPop();
      },
      child: Scaffold(
      appBar: AppBar(
        backgroundColor: Colors.transparent,
        title: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            ShaderMask(
              shaderCallback: (bounds) => const LinearGradient(
                colors: [Color(0xFFA78BFA), Color(0xFF7C3AED), Color(0xFFC084FC)],
              ).createShader(bounds),
              child: const Text('BBQ Temp Monitor',
                  style: TextStyle(fontWeight: FontWeight.bold, color: Colors.white, fontSize: 20)),
            ),
            Text('by Bastelix-Lab',
                style: TextStyle(
                    fontSize: 11,
                    color: Colors.white.withValues(alpha: 0.35),
                    letterSpacing: 0.5)),
          ],
        ),
        actions: [
          // Service Status
          IconButton(
            icon: Icon(
              _serviceRunning ? Icons.sensors : Icons.sensors_off,
              color: _serviceRunning
                  ? const Color(0xFF34D399)
                  : const Color(0xFFF87171),
            ),
            onPressed: () {
              if (_serviceRunning) {
                _stopService();
              } else {
                _startService();
              }
            },
            tooltip: _serviceRunning
                ? 'Hintergrund-Monitoring aktiv'
                : 'Hintergrund-Monitoring aus',
          ),
          // Settings
          IconButton(
            icon: const Icon(Icons.settings, color: Color(0xFFA78BFA)),
            onPressed: () {
              Navigator.push(
                context,
                MaterialPageRoute(
                    builder: (_) => SettingsScreen(alarm: _alarm)),
              ).then((_) {
                // Config an Service senden nach Rueckkehr
                // Config wird vom Service automatisch neu geladen
              });
            },
          ),
        ],
      ),
      body: SafeArea(
        child: Stack(
          children: [
            SingleChildScrollView(
              padding: const EdgeInsets.all(20),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  // Service Info Banner
                  if (!_serviceRunning)
                    Container(
                      margin: const EdgeInsets.only(bottom: 16),
                      padding: const EdgeInsets.symmetric(
                          horizontal: 16, vertical: 12),
                      decoration: BoxDecoration(
                        color: const Color(0xFFF59E0B).withValues(alpha: 0.15),
                        borderRadius: BorderRadius.circular(12),
                        border: Border.all(
                            color:
                                const Color(0xFFF59E0B).withValues(alpha: 0.3)),
                      ),
                      child: Row(
                        children: [
                          const Icon(Icons.warning_amber,
                              color: Color(0xFFF59E0B), size: 20),
                          const SizedBox(width: 10),
                          const Expanded(
                            child: Text(
                              'Hintergrund-Monitoring ist aus.\nAlarm funktioniert nur bei offener App.',
                              style: TextStyle(
                                  fontSize: 12, color: Color(0xFFF59E0B)),
                            ),
                          ),
                          TextButton(
                            onPressed: _startService,
                            child: const Text('Aktivieren',
                                style: TextStyle(color: Color(0xFFF59E0B))),
                          ),
                        ],
                      ),
                    ),

                  _buildStatusCard(),
                  const SizedBox(height: 16),
                  _buildAlarmCard(0),
                  const SizedBox(height: 12),
                  _buildAlarmCard(1),
                  const SizedBox(height: 40),
                ],
              ),
            ),
            if (hasAlarm) _buildAlarmOverlay(),
          ],
        ),
      ),
      ),
    );
  }

  Widget _buildStatusCard() {
    final status = _alarm.lastStatus;
    final connected = _alarm.isConnected;

    return Card(
      child: Padding(
        padding: const EdgeInsets.all(20),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                const Icon(Icons.thermostat, color: Color(0xFFC084FC)),
                const SizedBox(width: 8),
                const Text('Live Status',
                    style:
                        TextStyle(fontWeight: FontWeight.w600, fontSize: 16)),
                const Spacer(),
                Container(
                  width: 10,
                  height: 10,
                  decoration: BoxDecoration(
                    shape: BoxShape.circle,
                    color: connected
                        ? const Color(0xFF34D399)
                        : const Color(0xFFF87171),
                    boxShadow: [
                      BoxShadow(
                        color: (connected
                                ? const Color(0xFF34D399)
                                : const Color(0xFFF87171))
                            .withValues(alpha: 0.6),
                        blurRadius: 8,
                      ),
                    ],
                  ),
                ),
              ],
            ),
            const SizedBox(height: 20),
            Row(
              children: [
                Expanded(
                  child: GestureDetector(
                    onTap: () => _openHistory(0),
                    child: _buildProbeDisplay(0, status),
                  ),
                ),
                const SizedBox(width: 14),
                Expanded(
                  child: GestureDetector(
                    onTap: () => _openHistory(1),
                    child: _buildProbeDisplay(1, status),
                  ),
                ),
              ],
            ),
            if (status != null) ...[
              const SizedBox(height: 16),
              _buildInfoRow(Icons.bluetooth,
                  status.ble ? 'BLE verbunden' : 'BLE getrennt', status.ble),
              _buildInfoRow(
                  Icons.cloud,
                  status.mqtt ? 'MQTT verbunden' : 'MQTT getrennt',
                  status.mqtt),
              _buildInfoRow(Icons.battery_std,
                  status.battery >= 0 ? '${status.battery}%' : '--', true),
            ],
          ],
        ),
      ),
    );
  }

  Widget _buildProbeDisplay(int i, EspStatus? status) {
    final connected =
        status != null && i < status.probes.length && status.probes[i].connected;
    final temp = connected ? status!.probes[i].temp : 0.0;

    return Container(
      padding: const EdgeInsets.symmetric(vertical: 20, horizontal: 12),
      decoration: BoxDecoration(
        color: const Color(0xFF7C3AED).withValues(alpha: 0.12),
        border:
            Border.all(color: const Color(0xFF7C3AED).withValues(alpha: 0.25)),
        borderRadius: BorderRadius.circular(16),
      ),
      child: Column(
        children: [
          Text(
            'PROBE ${i + 1}',
            style: TextStyle(
              fontSize: 11,
              letterSpacing: 1,
              color: Colors.white.withValues(alpha: 0.45),
            ),
          ),
          const SizedBox(height: 6),
          ShaderMask(
            shaderCallback: (bounds) => LinearGradient(
              colors: connected
                  ? [const Color(0xFFC084FC), const Color(0xFF7C3AED)]
                  : [
                      Colors.white.withValues(alpha: 0.2),
                      Colors.white.withValues(alpha: 0.2)
                    ],
            ).createShader(bounds),
            child: Text(
              connected ? '${temp.toStringAsFixed(1)}°C' : '--',
              style: const TextStyle(
                fontSize: 28,
                fontWeight: FontWeight.w700,
                color: Colors.white,
              ),
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildInfoRow(IconData icon, String text, bool active) {
    return Padding(
      padding: const EdgeInsets.symmetric(vertical: 4),
      child: Row(
        children: [
          Icon(icon,
              size: 16,
              color: active
                  ? const Color(0xFF34D399)
                  : const Color(0xFFF87171)),
          const SizedBox(width: 8),
          Text(text,
              style: TextStyle(
                  fontSize: 13, color: Colors.white.withValues(alpha: 0.7))),
        ],
      ),
    );
  }

  Widget _buildAlarmCard(int probe) {
    final alarm = _alarm.alarms[probe];
    final status = _alarm.lastStatus;
    final probeConnected = status != null &&
        probe < status.probes.length &&
        status.probes[probe].connected;
    final currentTemp = probeConnected ? status!.probes[probe].temp : null;

    double? progress;
    if (alarm.enabled && alarm.targetTemp != null && currentTemp != null) {
      progress = (currentTemp / alarm.targetTemp!).clamp(0.0, 1.0);
    }

    return Card(
      child: Padding(
        padding: const EdgeInsets.all(20),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                Icon(
                  alarm.enabled ? Icons.alarm_on : Icons.alarm_off,
                  color: alarm.enabled
                      ? const Color(0xFFF59E0B)
                      : Colors.white.withValues(alpha: 0.3),
                  size: 20,
                ),
                const SizedBox(width: 8),
                Text('Alarm Probe ${probe + 1}',
                    style: const TextStyle(
                        fontWeight: FontWeight.w600, fontSize: 15)),
                const Spacer(),
                Switch(
                  value: alarm.enabled,
                  activeColor: const Color(0xFF7C3AED),
                  onChanged: (v) {
                    _alarm.setAlarm(probe, enabled: v);
                    // Config wird vom Service via SharedPreferences gelesen
                  },
                ),
              ],
            ),
            const SizedBox(height: 12),

            DropdownButtonFormField<double>(
              value: AlarmPreset.presets
                      .any((p) => p.name == alarm.presetName)
                  ? AlarmPreset.presets
                      .firstWhere((p) => p.name == alarm.presetName)
                      .temperature
                  : null,
              decoration: InputDecoration(
                labelText: 'Vorlage',
                labelStyle:
                    TextStyle(color: Colors.white.withValues(alpha: 0.5)),
                border: OutlineInputBorder(
                    borderRadius: BorderRadius.circular(12)),
                contentPadding:
                    const EdgeInsets.symmetric(horizontal: 14, vertical: 10),
                filled: true,
                fillColor: Colors.white.withValues(alpha: 0.05),
              ),
              dropdownColor: const Color(0xFF1B1B3A),
              items: [
                const DropdownMenuItem(
                    value: null, child: Text('-- Vorlage --')),
                ...AlarmPreset.presets.map((p) => DropdownMenuItem(
                      value: p.temperature,
                      child: Text(
                          '${p.icon} ${p.name} ${p.temperature.toStringAsFixed(0)}°C'),
                    )),
              ],
              onChanged: (v) {
                if (v != null) {
                  final preset =
                      AlarmPreset.presets.firstWhere((p) => p.temperature == v);
                  _tempControllers[probe].text = v.toStringAsFixed(0);
                  _alarm.setAlarm(probe,
                      targetTemp: v, presetName: preset.name, enabled: true);
                  // Config wird vom Service automatisch neu geladen
                }
              },
            ),
            const SizedBox(height: 10),

            TextField(
              controller: _tempControllers[probe],
              keyboardType: TextInputType.number,
              decoration: InputDecoration(
                labelText: 'Zieltemperatur °C',
                labelStyle:
                    TextStyle(color: Colors.white.withValues(alpha: 0.5)),
                border: OutlineInputBorder(
                    borderRadius: BorderRadius.circular(12)),
                contentPadding:
                    const EdgeInsets.symmetric(horizontal: 14, vertical: 10),
                filled: true,
                fillColor: Colors.white.withValues(alpha: 0.05),
                suffixText: '°C',
              ),
              onChanged: (v) {
                final temp = double.tryParse(v);
                if (temp != null && temp > 0) {
                  _alarm.setAlarm(probe, targetTemp: temp, presetName: '');
                  // Config wird vom Service automatisch neu geladen
                }
              },
            ),

            if (progress != null) ...[
              const SizedBox(height: 12),
              ClipRRect(
                borderRadius: BorderRadius.circular(6),
                child: LinearProgressIndicator(
                  value: progress,
                  minHeight: 8,
                  backgroundColor: Colors.white.withValues(alpha: 0.1),
                  valueColor: AlwaysStoppedAnimation(
                    progress >= 1.0
                        ? const Color(0xFFF87171)
                        : progress > 0.8
                            ? const Color(0xFFF59E0B)
                            : const Color(0xFF7C3AED),
                  ),
                ),
              ),
              const SizedBox(height: 4),
              Text(
                '${currentTemp!.toStringAsFixed(1)}°C / ${alarm.targetTemp!.toStringAsFixed(0)}°C',
                style: TextStyle(
                    fontSize: 12,
                    color: Colors.white.withValues(alpha: 0.5)),
              ),
            ],
          ],
        ),
      ),
    );
  }

  Widget _buildAlarmOverlay() {
    int triggeredProbe = _alarm.triggered.indexOf(true);
    final status = _alarm.lastStatus;
    double temp = 0;
    double target = 0;

    if (triggeredProbe >= 0 && status != null) {
      temp = status.probes[triggeredProbe].temp;
      target = _alarm.alarms[triggeredProbe].targetTemp ?? 0;
    }

    return Container(
      color: const Color(0xFFDC2626).withValues(alpha: 0.92),
      child: Center(
        child: Column(
          mainAxisAlignment: MainAxisAlignment.center,
          children: [
            const Icon(Icons.alarm, size: 60, color: Colors.white),
            const SizedBox(height: 16),
            Text(
              'ALARM! Probe ${triggeredProbe + 1}',
              style: const TextStyle(
                  fontSize: 24,
                  fontWeight: FontWeight.bold,
                  color: Colors.white),
            ),
            const SizedBox(height: 12),
            Text(
              '${temp.toStringAsFixed(1)}°C',
              style: const TextStyle(
                  fontSize: 56,
                  fontWeight: FontWeight.w800,
                  color: Colors.white),
            ),
            const SizedBox(height: 8),
            Text(
              'Ziel: ${target.toStringAsFixed(0)}°C erreicht!',
              style: TextStyle(
                  fontSize: 18,
                  color: Colors.white.withValues(alpha: 0.85)),
            ),
            const SizedBox(height: 40),
            OutlinedButton(
              onPressed: () {
                _alarm.dismissAllAlarms();
                // Service liest Config-Aenderungen automatisch
              },
              style: OutlinedButton.styleFrom(
                foregroundColor: Colors.white,
                side: const BorderSide(color: Colors.white, width: 2),
                padding:
                    const EdgeInsets.symmetric(horizontal: 48, vertical: 16),
                shape: RoundedRectangleBorder(
                    borderRadius: BorderRadius.circular(14)),
              ),
              child: const Text('Alarm bestaetigen',
                  style:
                      TextStyle(fontSize: 18, fontWeight: FontWeight.w700)),
            ),
          ],
        ),
      ),
    );
  }
}
