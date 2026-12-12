import 'package:flutter/material.dart';
import 'pages/start_page.dart';

void main() => runApp(const GsmSwitchApp());

class GsmSwitchApp extends StatelessWidget {
  const GsmSwitchApp({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'GSM Switch',
      debugShowCheckedModeBanner: false,
      theme: ThemeData(
        colorSchemeSeed: const Color(0xFF1F6F4A),
        useMaterial3: true,
        brightness: Brightness.light,
      ),
      darkTheme: ThemeData(
        colorSchemeSeed: const Color(0xFF1F6F4A),
        useMaterial3: true,
        brightness: Brightness.dark,
      ),
      home: const StartPage(),
    );
  }
}
