class AlarmPreset {
  final String name;
  final double temperature;
  final String icon;

  const AlarmPreset({
    required this.name,
    required this.temperature,
    required this.icon,
  });

  static const List<AlarmPreset> presets = [
    AlarmPreset(name: 'Kochschinken', temperature: 70, icon: '🥩'),
    AlarmPreset(name: 'Schweinebraten', temperature: 75, icon: '🍖'),
    AlarmPreset(name: 'Haehnchen', temperature: 80, icon: '🍗'),
    AlarmPreset(name: 'Pulled Pork', temperature: 93, icon: '🐷'),
    AlarmPreset(name: 'Rind rosa', temperature: 55, icon: '🥩'),
    AlarmPreset(name: 'Steak rare', temperature: 48, icon: '🥩'),
    AlarmPreset(name: 'Steak medium rare', temperature: 52, icon: '🥩'),
    AlarmPreset(name: 'Steak medium', temperature: 56, icon: '🥩'),
    AlarmPreset(name: 'Steak well done', temperature: 68, icon: '🥩'),
    AlarmPreset(name: 'Lachs', temperature: 52, icon: '🐟'),
    AlarmPreset(name: 'Brot', temperature: 85, icon: '🍞'),
  ];
}
