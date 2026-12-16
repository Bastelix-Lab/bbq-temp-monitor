import 'dart:collection';

class TempPoint {
  final DateTime time;
  final double temp;

  TempPoint(this.time, this.temp);
}

class TempHistory {
  // Max 2h bei 5s Intervall = 1440 Punkte
  static const int maxPoints = 1440;
  final List<Queue<TempPoint>> _history = [
    Queue<TempPoint>(),
    Queue<TempPoint>(),
  ];

  List<TempPoint> getHistory(int probe) {
    if (probe < 0 || probe >= 2) return [];
    return _history[probe].toList();
  }

  void addPoint(int probe, double temp) {
    if (probe < 0 || probe >= 2) return;
    _history[probe].addLast(TempPoint(DateTime.now(), temp));
    while (_history[probe].length > maxPoints) {
      _history[probe].removeFirst();
    }
  }

  void clear(int probe) {
    if (probe < 0 || probe >= 2) return;
    _history[probe].clear();
  }

  Duration get timeSpan {
    Duration max = Duration.zero;
    for (var q in _history) {
      if (q.length >= 2) {
        final span = q.last.time.difference(q.first.time);
        if (span > max) max = span;
      }
    }
    return max;
  }
}
