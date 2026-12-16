import 'package:flutter/material.dart';
import 'package:shared_preferences/shared_preferences.dart';
import 'screens/home_screen.dart';

void main() async {
  WidgetsFlutterBinding.ensureInitialized();
  await SharedPreferences.getInstance();
  runApp(const InkbirdApp());
}

class InkbirdApp extends StatelessWidget {
  const InkbirdApp({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'BBQ Temp Monitor',
      debugShowCheckedModeBanner: false,
      theme: ThemeData(
        brightness: Brightness.dark,
        scaffoldBackgroundColor: const Color(0xFF0C0C1E),
        colorSchemeSeed: const Color(0xFF7C3AED),
        useMaterial3: true,
        cardTheme: CardThemeData(
          color: const Color(0xFF1B1B3A),
          shape: RoundedRectangleBorder(
            borderRadius: BorderRadius.circular(20),
            side: BorderSide(color: Colors.white.withValues(alpha: 0.08)),
          ),
          elevation: 8,
        ),
      ),
      home: const HomeScreen(),
    );
  }
}
