import 'package:flutter/material.dart';
import '../services/temp_history.dart';

class HistoryScreen extends StatelessWidget {
  final int probe;
  final TempHistory history;
  final double? alarmTemp;

  const HistoryScreen({
    super.key,
    required this.probe,
    required this.history,
    this.alarmTemp,
  });

  @override
  Widget build(BuildContext context) {
    final data = history.getHistory(probe);

    return Scaffold(
      backgroundColor: const Color(0xFF0C0C1E),
      appBar: AppBar(
        title: Text('Probe ${probe + 1} Verlauf'),
        backgroundColor: const Color(0xFF1B1B3A),
      ),
      body: Padding(
        padding: const EdgeInsets.all(20),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            // Aktuelle Temp
            if (data.isNotEmpty)
              Container(
                padding: const EdgeInsets.all(20),
                decoration: BoxDecoration(
                  color: const Color(0xFF1B1B3A),
                  borderRadius: BorderRadius.circular(16),
                  border: Border.all(
                      color: Colors.white.withValues(alpha: 0.08)),
                ),
                child: Row(
                  mainAxisAlignment: MainAxisAlignment.spaceBetween,
                  children: [
                    Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        Text('Aktuell',
                            style: TextStyle(
                                fontSize: 12,
                                color:
                                    Colors.white.withValues(alpha: 0.5))),
                        Text(
                          '${data.last.temp.toStringAsFixed(1)}°C',
                          style: const TextStyle(
                              fontSize: 32,
                              fontWeight: FontWeight.w700,
                              color: Color(0xFFC084FC)),
                        ),
                      ],
                    ),
                    if (alarmTemp != null)
                      Column(
                        crossAxisAlignment: CrossAxisAlignment.end,
                        children: [
                          Text('Ziel',
                              style: TextStyle(
                                  fontSize: 12,
                                  color: Colors.white
                                      .withValues(alpha: 0.5))),
                          Text(
                            '${alarmTemp!.toStringAsFixed(0)}°C',
                            style: const TextStyle(
                                fontSize: 24,
                                fontWeight: FontWeight.w600,
                                color: Color(0xFFF59E0B)),
                          ),
                        ],
                      ),
                  ],
                ),
              ),

            const SizedBox(height: 16),

            // Stats
            if (data.length >= 2)
              Container(
                padding: const EdgeInsets.all(16),
                decoration: BoxDecoration(
                  color: const Color(0xFF1B1B3A),
                  borderRadius: BorderRadius.circular(16),
                  border: Border.all(
                      color: Colors.white.withValues(alpha: 0.08)),
                ),
                child: Row(
                  mainAxisAlignment: MainAxisAlignment.spaceAround,
                  children: [
                    _statItem(
                        'Min',
                        '${data.map((p) => p.temp).reduce((a, b) => a < b ? a : b).toStringAsFixed(1)}°C'),
                    _statItem(
                        'Max',
                        '${data.map((p) => p.temp).reduce((a, b) => a > b ? a : b).toStringAsFixed(1)}°C'),
                    _statItem(
                        'Dauer',
                        _formatDuration(
                            data.last.time.difference(data.first.time))),
                    _statItem('Punkte', '${data.length}'),
                  ],
                ),
              ),

            const SizedBox(height: 16),

            // Chart
            Expanded(
              child: data.length < 2
                  ? Center(
                      child: Text(
                        'Noch nicht genug Daten...\nTemperaturen werden alle 5 Sekunden aufgezeichnet.',
                        textAlign: TextAlign.center,
                        style: TextStyle(
                            color: Colors.white.withValues(alpha: 0.4)),
                      ),
                    )
                  : Container(
                      padding: const EdgeInsets.all(16),
                      decoration: BoxDecoration(
                        color: const Color(0xFF1B1B3A),
                        borderRadius: BorderRadius.circular(16),
                        border: Border.all(
                            color: Colors.white.withValues(alpha: 0.08)),
                      ),
                      child: CustomPaint(
                        painter: _ChartPainter(
                          data: data,
                          alarmTemp: alarmTemp,
                        ),
                        size: Size.infinite,
                      ),
                    ),
            ),
          ],
        ),
      ),
    );
  }

  Widget _statItem(String label, String value) {
    return Column(
      children: [
        Text(label,
            style: TextStyle(
                fontSize: 11,
                color: Colors.white.withValues(alpha: 0.4),
                letterSpacing: 0.5)),
        const SizedBox(height: 4),
        Text(value,
            style: const TextStyle(
                fontSize: 15,
                fontWeight: FontWeight.w600,
                color: Color(0xFFA78BFA))),
      ],
    );
  }

  String _formatDuration(Duration d) {
    if (d.inHours > 0) {
      return '${d.inHours}h ${d.inMinutes % 60}m';
    } else if (d.inMinutes > 0) {
      return '${d.inMinutes}m ${d.inSeconds % 60}s';
    }
    return '${d.inSeconds}s';
  }
}

class _ChartPainter extends CustomPainter {
  final List<TempPoint> data;
  final double? alarmTemp;

  _ChartPainter({required this.data, this.alarmTemp});

  @override
  void paint(Canvas canvas, Size size) {
    if (data.length < 2) return;

    final paddingLeft = 45.0;
    final paddingBottom = 30.0;
    final paddingTop = 10.0;
    final paddingRight = 10.0;

    final chartW = size.width - paddingLeft - paddingRight;
    final chartH = size.height - paddingTop - paddingBottom;

    // Temp range
    double minTemp = data.map((p) => p.temp).reduce((a, b) => a < b ? a : b);
    double maxTemp = data.map((p) => p.temp).reduce((a, b) => a > b ? a : b);
    if (alarmTemp != null) {
      if (alarmTemp! > maxTemp) maxTemp = alarmTemp!;
      if (alarmTemp! < minTemp) minTemp = alarmTemp!;
    }
    double tempRange = maxTemp - minTemp;
    if (tempRange < 5) {
      minTemp -= 2.5;
      maxTemp += 2.5;
      tempRange = 5;
    }
    minTemp -= tempRange * 0.05;
    maxTemp += tempRange * 0.05;
    tempRange = maxTemp - minTemp;

    // Time range
    final startTime = data.first.time;
    final endTime = data.last.time;
    final timeRange = endTime.difference(startTime).inMilliseconds.toDouble();
    if (timeRange <= 0) return;

    // Grid
    final gridPaint = Paint()
      ..color = Colors.white.withValues(alpha: 0.06)
      ..strokeWidth = 1;

    final textStyle = TextStyle(
        color: Colors.white.withValues(alpha: 0.35), fontSize: 10);

    // Y-Axis grid + labels
    int ySteps = 5;
    for (int i = 0; i <= ySteps; i++) {
      double temp = minTemp + (tempRange * i / ySteps);
      double y = paddingTop + chartH - (chartH * i / ySteps);
      canvas.drawLine(
          Offset(paddingLeft, y), Offset(size.width - paddingRight, y), gridPaint);

      final tp = TextPainter(
        text: TextSpan(text: '${temp.toStringAsFixed(0)}°', style: textStyle),
        textDirection: TextDirection.ltr,
      );
      tp.layout();
      tp.paint(canvas, Offset(paddingLeft - tp.width - 6, y - tp.height / 2));
    }

    // X-Axis time labels
    int xSteps = 4;
    for (int i = 0; i <= xSteps; i++) {
      double x = paddingLeft + (chartW * i / xSteps);
      final time = startTime.add(Duration(
          milliseconds: (timeRange * i / xSteps).round()));
      final label = '${time.hour.toString().padLeft(2, '0')}:${time.minute.toString().padLeft(2, '0')}';

      final tp = TextPainter(
        text: TextSpan(text: label, style: textStyle),
        textDirection: TextDirection.ltr,
      );
      tp.layout();
      tp.paint(canvas,
          Offset(x - tp.width / 2, size.height - paddingBottom + 8));
    }

    // Alarm line
    if (alarmTemp != null) {
      double alarmY =
          paddingTop + chartH - (chartH * (alarmTemp! - minTemp) / tempRange);
      final alarmPaint = Paint()
        ..color = const Color(0xFFF59E0B).withValues(alpha: 0.6)
        ..strokeWidth = 1.5
        ..style = PaintingStyle.stroke;

      // Dashed line
      double dashX = paddingLeft;
      while (dashX < size.width - paddingRight) {
        canvas.drawLine(Offset(dashX, alarmY),
            Offset((dashX + 6).clamp(0, size.width - paddingRight), alarmY), alarmPaint);
        dashX += 12;
      }

      final tp = TextPainter(
        text: TextSpan(
            text: 'Ziel ${alarmTemp!.toStringAsFixed(0)}°',
            style: textStyle.copyWith(color: const Color(0xFFF59E0B))),
        textDirection: TextDirection.ltr,
      );
      tp.layout();
      tp.paint(canvas, Offset(paddingLeft + 4, alarmY - tp.height - 2));
    }

    // Temperature line
    final linePaint = Paint()
      ..color = const Color(0xFF7C3AED)
      ..strokeWidth = 2.5
      ..style = PaintingStyle.stroke
      ..strokeCap = StrokeCap.round
      ..strokeJoin = StrokeJoin.round;

    final path = Path();
    for (int i = 0; i < data.length; i++) {
      final xFrac =
          data[i].time.difference(startTime).inMilliseconds / timeRange;
      final yFrac = (data[i].temp - minTemp) / tempRange;

      final x = paddingLeft + chartW * xFrac;
      final y = paddingTop + chartH - chartH * yFrac;

      if (i == 0) {
        path.moveTo(x, y);
      } else {
        path.lineTo(x, y);
      }
    }
    canvas.drawPath(path, linePaint);

    // Gradient fill under line
    final fillPath = Path.from(path);
    fillPath.lineTo(
        paddingLeft + chartW * 1.0, paddingTop + chartH);
    fillPath.lineTo(paddingLeft, paddingTop + chartH);
    fillPath.close();

    final fillPaint = Paint()
      ..shader = LinearGradient(
        begin: Alignment.topCenter,
        end: Alignment.bottomCenter,
        colors: [
          const Color(0xFF7C3AED).withValues(alpha: 0.3),
          const Color(0xFF7C3AED).withValues(alpha: 0.0),
        ],
      ).createShader(Rect.fromLTWH(0, paddingTop, size.width, chartH));
    canvas.drawPath(fillPath, fillPaint);

    // Current point (last)
    if (data.isNotEmpty) {
      final last = data.last;
      final xFrac =
          last.time.difference(startTime).inMilliseconds / timeRange;
      final yFrac = (last.temp - minTemp) / tempRange;
      final cx = paddingLeft + chartW * xFrac;
      final cy = paddingTop + chartH - chartH * yFrac;

      canvas.drawCircle(
          Offset(cx, cy),
          5,
          Paint()..color = const Color(0xFFC084FC));
      canvas.drawCircle(
          Offset(cx, cy),
          3,
          Paint()..color = Colors.white);
    }
  }

  @override
  bool shouldRepaint(covariant _ChartPainter old) => true;
}
