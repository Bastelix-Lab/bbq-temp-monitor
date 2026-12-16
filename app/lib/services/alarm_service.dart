import 'dart:async';
import 'package:flutter/foundation.dart';
import 'package:flutter_local_notifications/flutter_local_notifications.dart';
import 'package:shared_preferences/shared_preferences.dart';
import 'esp_api.dart';
import 'temp_history.dart';

class AlarmConfig {
  bool enabled;
  double? targetTemp;
  String presetName;

  AlarmConfig({this.enabled = false, this.targetTemp, this.presetName = ''});

  Map<String, dynamic> toJson() => {
        'enabled': enabled,
        'targetTemp': targetTemp,
        'presetName': presetName,
      };

  factory AlarmConfig.fromJson(Map<String, dynamic> json) => AlarmConfig(
        enabled: json['enabled'] ?? false,
        targetTemp: json['targetTemp']?.toDouble(),
        presetName: json['presetName'] ?? '',
      );
}

class AlarmService extends ChangeNotifier {
  final EspApi _api;
  final FlutterLocalNotificationsPlugin _notifications =
      FlutterLocalNotificationsPlugin();

  Timer? _pollTimer;
  EspStatus? lastStatus;
  bool isPolling = false;
  bool isConnected = false;
  final List<AlarmConfig> alarms = [AlarmConfig(), AlarmConfig()];
  final List<bool> triggered = [false, false];
  final TempHistory tempHistory = TempHistory();

  AlarmService(this._api);

  Future<void> init() async {
    const androidSettings =
        AndroidInitializationSettings('@mipmap/ic_launcher');
    const initSettings = InitializationSettings(android: androidSettings);
    await _notifications.initialize(initSettings);

    // Create notification channel for alarm
    const androidChannel = AndroidNotificationChannel(
      'inkbird_alarm',
      'BBQ Alarm',
      description: 'Alarm bei Zieltemperatur',
      importance: Importance.max,
      playSound: true,
      enableVibration: true,
    );

    await _notifications
        .resolvePlatformSpecificImplementation<
            AndroidFlutterLocalNotificationsPlugin>()
        ?.createNotificationChannel(androidChannel);

    await _loadAlarms();
  }

  void setHost(String host) {
    _api.setHost(host);
    _saveHost(host);
  }

  String get host => _api.host;

  Future<void> _saveHost(String host) async {
    final prefs = await SharedPreferences.getInstance();
    await prefs.setString('esp_host', host);
  }

  Future<String> loadHost() async {
    final prefs = await SharedPreferences.getInstance();
    final host = prefs.getString('esp_host') ?? 'inkbird-ibt2x.local';
    _api.setHost(host);
    return host;
  }

  void startPolling() {
    if (isPolling) return;
    isPolling = true;
    _poll(); // sofort einmal
    _pollTimer = Timer.periodic(const Duration(seconds: 3), (_) => _poll());
    notifyListeners();
  }

  void stopPolling() {
    _pollTimer?.cancel();
    _pollTimer = null;
    isPolling = false;
    isConnected = false;
    notifyListeners();
  }

  Future<void> _poll() async {
    final status = await _api.getStatus();
    final wasConnected = isConnected;
    isConnected = status != null;

    if (status != null) {
      lastStatus = status;
      // Temperatur-History aufzeichnen
      for (int i = 0; i < status.probes.length && i < 2; i++) {
        if (status.probes[i].connected) {
          tempHistory.addPoint(i, status.probes[i].temp);
        }
      }
      _checkAlarms(status);
    }

    if (wasConnected != isConnected || status != null) {
      notifyListeners();
    }
  }

  void _checkAlarms(EspStatus status) {
    for (int i = 0; i < 2 && i < status.probes.length; i++) {
      if (!alarms[i].enabled) continue;
      if (!status.probes[i].connected) continue;
      if (alarms[i].targetTemp == null) continue;

      if (status.probes[i].temp >= alarms[i].targetTemp! && !triggered[i]) {
        triggered[i] = true;
        _fireAlarm(i, status.probes[i].temp, alarms[i].targetTemp!);
        notifyListeners();
      }
    }
  }

  Future<void> _fireAlarm(int probe, double temp, double target) async {
    final title = 'BBQ Alarm - Probe ${probe + 1}';
    final body =
        '${temp.toStringAsFixed(1)}°C erreicht! (Ziel: ${target.toStringAsFixed(0)}°C)';

    const androidDetails = AndroidNotificationDetails(
      'inkbird_alarm',
      'BBQ Alarm',
      channelDescription: 'Alarm bei Zieltemperatur',
      importance: Importance.max,
      priority: Priority.max,
      fullScreenIntent: true,
      ongoing: true,
      autoCancel: false,
      category: AndroidNotificationCategory.alarm,
      visibility: NotificationVisibility.public,
    );

    await _notifications.show(
      probe,
      title,
      body,
      const NotificationDetails(android: androidDetails),
    );
  }

  // Update von Foreground Service
  void updateFromService(EspStatus status) {
    lastStatus = status;
    isConnected = true;
    _checkAlarms(status);
    notifyListeners();
  }

  void dismissAlarm(int probe) {
    triggered[probe] = false;
    alarms[probe].enabled = false;
    _notifications.cancel(probe);
    _saveAlarms();
    notifyListeners();
  }

  void dismissAllAlarms() {
    for (int i = 0; i < 2; i++) {
      if (triggered[i]) {
        triggered[i] = false;
        alarms[i].enabled = false;
        _notifications.cancel(i);
      }
    }
    _saveAlarms();
    notifyListeners();
  }

  void setAlarm(int probe, {bool? enabled, double? targetTemp, String? presetName}) {
    if (enabled != null) alarms[probe].enabled = enabled;
    if (targetTemp != null) alarms[probe].targetTemp = targetTemp;
    if (presetName != null) alarms[probe].presetName = presetName;
    triggered[probe] = false; // Reset trigger bei neuer Config
    _saveAlarms();
    notifyListeners();
  }

  Future<void> _saveAlarms() async {
    final prefs = await SharedPreferences.getInstance();
    for (int i = 0; i < 2; i++) {
      await prefs.setBool('alarm_${i}_enabled', alarms[i].enabled);
      await prefs.setDouble(
          'alarm_${i}_temp', alarms[i].targetTemp ?? 0);
      await prefs.setString(
          'alarm_${i}_preset', alarms[i].presetName);
    }
  }

  Future<void> _loadAlarms() async {
    final prefs = await SharedPreferences.getInstance();
    for (int i = 0; i < 2; i++) {
      alarms[i].enabled = prefs.getBool('alarm_${i}_enabled') ?? false;
      final temp = prefs.getDouble('alarm_${i}_temp') ?? 0;
      alarms[i].targetTemp = temp > 0 ? temp : null;
      alarms[i].presetName = prefs.getString('alarm_${i}_preset') ?? '';
    }
  }

  @override
  void dispose() {
    stopPolling();
    super.dispose();
  }
}
