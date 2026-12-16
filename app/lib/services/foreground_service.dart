import 'dart:async';
import 'dart:isolate';
import 'dart:convert';
import 'package:flutter_foreground_task/flutter_foreground_task.dart';
import 'package:flutter_local_notifications/flutter_local_notifications.dart'
    as local;
import 'package:http/http.dart' as http;
import 'package:shared_preferences/shared_preferences.dart';

// Top-level callback
@pragma('vm:entry-point')
void startCallback() {
  FlutterForegroundTask.setTaskHandler(BbqTaskHandler());
}

class BbqTaskHandler extends TaskHandler {
  final local.FlutterLocalNotificationsPlugin _notifications =
      local.FlutterLocalNotificationsPlugin();
  String _host = 'inkbird-ibt2x.local';
  final List<double> _alarmTemps = [0, 0];
  final List<bool> _alarmEnabled = [false, false];
  final List<bool> _alarmTriggered = [false, false];

  @override
  @override
  Future<void> onStart(DateTime timestamp, SendPort? sendPort) async {
    const androidSettings =
        local.AndroidInitializationSettings('@mipmap/ic_launcher');
    await _notifications.initialize(
        const local.InitializationSettings(android: androidSettings));

    await _loadConfig();
  }

  Future<void> _loadConfig() async {
    final prefs = await SharedPreferences.getInstance();
    _host = prefs.getString('esp_host') ?? 'inkbird-ibt2x.local';
    for (int i = 0; i < 2; i++) {
      _alarmEnabled[i] = prefs.getBool('alarm_${i}_enabled') ?? false;
      _alarmTemps[i] = prefs.getDouble('alarm_${i}_temp') ?? 0;
    }
  }

  @override
  void onRepeatEvent(DateTime timestamp, SendPort? sendPort) async {
    // Config neu laden (UI koennte sie geaendert haben)
    await _loadConfig();

    try {
      final response = await http
          .get(Uri.parse('http://$_host/status'))
          .timeout(const Duration(seconds: 5));

      if (response.statusCode == 200) {
        final data = jsonDecode(response.body);
        final probes = data['probes'] as List;

        String statusText = '';
        for (int i = 0; i < 2 && i < probes.length; i++) {
          if (probes[i]['connected'] == true) {
            double temp = (probes[i]['temp'] ?? 0).toDouble();
            statusText += 'P${i + 1}: ${temp.toStringAsFixed(1)}°C  ';

            // Alarm pruefen
            if (_alarmEnabled[i] &&
                _alarmTemps[i] > 0 &&
                temp >= _alarmTemps[i] &&
                !_alarmTriggered[i]) {
              _alarmTriggered[i] = true;
              _fireAlarm(i, temp, _alarmTemps[i]);
            }
          }
        }

        if (statusText.isNotEmpty) {
          FlutterForegroundTask.updateService(
            notificationTitle: 'BBQ Temp Monitor',
            notificationText: statusText.trim(),
          );
        }

        // Status an UI senden
        sendPort?.send(data);
      }
    } catch (_) {
      FlutterForegroundTask.updateService(
        notificationTitle: 'BBQ Temp Monitor',
        notificationText: 'Verbindung unterbrochen...',
      );
    }
  }

  Future<void> _fireAlarm(int probe, double temp, double target) async {
    const androidDetails = local.AndroidNotificationDetails(
      'inkbird_alarm',
      'BBQ Alarm',
      channelDescription: 'Alarm bei Zieltemperatur',
      importance: local.Importance.max,
      priority: local.Priority.max,
      fullScreenIntent: true,
      ongoing: true,
      autoCancel: false,
      category: local.AndroidNotificationCategory.alarm,
    );

    await _notifications.show(
      100 + probe,
      'BBQ ALARM - Probe ${probe + 1}',
      '${temp.toStringAsFixed(1)}°C erreicht! (Ziel: ${target.toStringAsFixed(0)}°C)',
      const local.NotificationDetails(android: androidDetails),
    );
  }

  @override
  void onDestroy(DateTime timestamp, SendPort? sendPort) {}
}

class ForegroundServiceHelper {
  static ReceivePort? _receivePort;

  static Future<void> init() async {
    FlutterForegroundTask.init(
      androidNotificationOptions: AndroidNotificationOptions(
        channelId: 'inkbird_monitor',
        channelName: 'BBQ Monitor',
        channelDescription: 'Temperaturueberwachung im Hintergrund',
        channelImportance: NotificationChannelImportance.LOW,
        priority: NotificationPriority.LOW,
      ),
      iosNotificationOptions: const IOSNotificationOptions(),
      foregroundTaskOptions: const ForegroundTaskOptions(
        interval: 5000,
        autoRunOnBoot: false,
        allowWakeLock: true,
        allowWifiLock: true,
      ),
    );
  }

  static Future<bool> start() async {
    if (await FlutterForegroundTask.isRunningService) {
      return true;
    }

    // Notification Permission abfragen (Android 13+)
    var permission =
        await FlutterForegroundTask.checkNotificationPermission();
    if (permission != NotificationPermission.granted) {
      await FlutterForegroundTask.requestNotificationPermission();
      // Nochmal pruefen
      permission =
          await FlutterForegroundTask.checkNotificationPermission();
      if (permission != NotificationPermission.granted) {
        return false;
      }
    }

    final result = await FlutterForegroundTask.startService(
      notificationTitle: 'BBQ Temp Monitor',
      notificationText: 'Verbinde...',
      callback: startCallback,
    );

    // Kurz warten und pruefen ob Service wirklich laeuft
    await Future.delayed(const Duration(milliseconds: 500));
    return result;
  }

  static Future<bool> stop() async {
    return await FlutterForegroundTask.stopService();
  }

  static Future<bool> get isRunning async =>
      await FlutterForegroundTask.isRunningService;

  static void setupReceivePort(Function(dynamic) onData) {
    _receivePort?.close();
    _receivePort = FlutterForegroundTask.receivePort;
    _receivePort?.listen(onData);
  }
}
