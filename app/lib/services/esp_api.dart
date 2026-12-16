import 'dart:convert';
import 'package:http/http.dart' as http;

class ProbeData {
  final bool connected;
  final double temp;

  ProbeData({required this.connected, required this.temp});

  factory ProbeData.fromJson(Map<String, dynamic> json) {
    return ProbeData(
      connected: json['connected'] ?? false,
      temp: (json['temp'] ?? 0).toDouble(),
    );
  }
}

class EspStatus {
  final bool ble;
  final bool mqtt;
  final int battery;
  final List<ProbeData> probes;

  EspStatus({
    required this.ble,
    required this.mqtt,
    required this.battery,
    required this.probes,
  });

  factory EspStatus.fromJson(Map<String, dynamic> json) {
    return EspStatus(
      ble: json['ble'] ?? false,
      mqtt: json['mqtt'] ?? false,
      battery: json['battery'] ?? -1,
      probes: (json['probes'] as List?)
              ?.map((p) => ProbeData.fromJson(p))
              .toList() ??
          [],
    );
  }
}

class EspApi {
  String _baseUrl;

  EspApi({String host = 'inkbird-ibt2x.local'}) : _baseUrl = 'http://$host';

  void setHost(String host) {
    _baseUrl = 'http://$host';
  }

  String get host => Uri.parse(_baseUrl).host;

  Future<EspStatus?> getStatus() async {
    try {
      final response = await http
          .get(Uri.parse('$_baseUrl/status'))
          .timeout(const Duration(seconds: 5));
      if (response.statusCode == 200) {
        return EspStatus.fromJson(jsonDecode(response.body));
      }
    } catch (_) {}
    return null;
  }
}
