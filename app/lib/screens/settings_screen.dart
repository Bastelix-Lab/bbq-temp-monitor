import 'package:flutter/material.dart';
import '../services/alarm_service.dart';

class SettingsScreen extends StatefulWidget {
  final AlarmService alarm;

  const SettingsScreen({super.key, required this.alarm});

  @override
  State<SettingsScreen> createState() => _SettingsScreenState();
}

class _SettingsScreenState extends State<SettingsScreen> {
  late TextEditingController _hostCtrl;
  bool _saved = false;

  @override
  void initState() {
    super.initState();
    _hostCtrl = TextEditingController(text: widget.alarm.host);
  }

  @override
  void dispose() {
    _hostCtrl.dispose();
    super.dispose();
  }

  void _save() {
    widget.alarm.setHost(_hostCtrl.text.trim());
    setState(() => _saved = true);
    Future.delayed(const Duration(seconds: 2), () {
      if (mounted) setState(() => _saved = false);
    });
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      backgroundColor: const Color(0xFF0C0C1E),
      appBar: AppBar(
        title: const Text('Einstellungen'),
        backgroundColor: const Color(0xFF1B1B3A),
      ),
      body: SingleChildScrollView(
        padding: const EdgeInsets.all(20),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            _sectionTitle('Verbindung'),
            _buildCard([
              _buildTextField(
                controller: _hostCtrl,
                label: 'ESP32 Adresse',
                hint: 'inkbird-ibt2x.local oder 192.168.x.x',
                icon: Icons.wifi,
              ),
              const SizedBox(height: 8),
              Text(
                'Hostname (mDNS) oder IP-Adresse des ESP32 Gateway',
                style: TextStyle(
                    fontSize: 12,
                    color: Colors.white.withValues(alpha: 0.4)),
              ),
            ]),

            const SizedBox(height: 24),
            _sectionTitle('Info'),
            _buildCard([
              _infoRow('App Version', '1.0.0'),
              _infoRow('Polling Intervall', '5 Sekunden'),
              _infoRow('Protokoll', 'HTTP → ESP32 /status'),
            ]),

            const SizedBox(height: 24),
            _sectionTitle('ESP32 Webinterface'),
            _buildCard([
              Text(
                'Das ESP32 Gateway hat ein eigenes Webinterface mit erweiterten Einstellungen (WiFi, MQTT, OTA Update).',
                style: TextStyle(
                    fontSize: 13,
                    color: Colors.white.withValues(alpha: 0.6)),
              ),
              const SizedBox(height: 12),
              OutlinedButton.icon(
                onPressed: () {
                  // Einfach Info anzeigen
                  ScaffoldMessenger.of(context).showSnackBar(
                    SnackBar(
                      content: Text(
                          'Oeffne im Browser: http://${_hostCtrl.text.trim()}'),
                      backgroundColor: const Color(0xFF1B1B3A),
                    ),
                  );
                },
                icon: const Icon(Icons.open_in_browser),
                label: const Text('Webinterface oeffnen'),
                style: OutlinedButton.styleFrom(
                  foregroundColor: const Color(0xFFA78BFA),
                  side: BorderSide(
                      color: const Color(0xFF7C3AED).withValues(alpha: 0.4)),
                  padding: const EdgeInsets.symmetric(vertical: 12),
                ),
              ),
            ]),

            const SizedBox(height: 32),
            ElevatedButton(
              onPressed: _save,
              style: ElevatedButton.styleFrom(
                backgroundColor: const Color(0xFF7C3AED),
                foregroundColor: Colors.white,
                padding: const EdgeInsets.symmetric(vertical: 16),
                shape: RoundedRectangleBorder(
                    borderRadius: BorderRadius.circular(14)),
              ),
              child: Text(
                _saved ? 'Gespeichert!' : 'Speichern',
                style:
                    const TextStyle(fontWeight: FontWeight.w600, fontSize: 16),
              ),
            ),
          ],
        ),
      ),
    );
  }

  Widget _sectionTitle(String title) {
    return Padding(
      padding: const EdgeInsets.only(bottom: 8, left: 4),
      child: Text(
        title.toUpperCase(),
        style: TextStyle(
          fontSize: 12,
          fontWeight: FontWeight.w600,
          letterSpacing: 1,
          color: Colors.white.withValues(alpha: 0.4),
        ),
      ),
    );
  }

  Widget _buildCard(List<Widget> children) {
    return Container(
      padding: const EdgeInsets.all(20),
      decoration: BoxDecoration(
        color: const Color(0xFF1B1B3A),
        borderRadius: BorderRadius.circular(16),
        border: Border.all(color: Colors.white.withValues(alpha: 0.08)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: children,
      ),
    );
  }

  Widget _buildTextField({
    required TextEditingController controller,
    required String label,
    required String hint,
    required IconData icon,
  }) {
    return TextField(
      controller: controller,
      decoration: InputDecoration(
        labelText: label,
        hintText: hint,
        labelStyle: TextStyle(color: Colors.white.withValues(alpha: 0.5)),
        hintStyle: TextStyle(color: Colors.white.withValues(alpha: 0.2)),
        prefixIcon:
            Icon(icon, color: const Color(0xFFA78BFA), size: 20),
        border: OutlineInputBorder(borderRadius: BorderRadius.circular(12)),
        contentPadding:
            const EdgeInsets.symmetric(horizontal: 14, vertical: 12),
        filled: true,
        fillColor: Colors.white.withValues(alpha: 0.05),
      ),
    );
  }

  Widget _infoRow(String label, String value) {
    return Padding(
      padding: const EdgeInsets.symmetric(vertical: 6),
      child: Row(
        mainAxisAlignment: MainAxisAlignment.spaceBetween,
        children: [
          Text(label,
              style: TextStyle(
                  fontSize: 13,
                  color: Colors.white.withValues(alpha: 0.5))),
          Text(value,
              style: const TextStyle(
                  fontSize: 13, color: Color(0xFFA78BFA))),
        ],
      ),
    );
  }
}
