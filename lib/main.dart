import 'package:flutter/material.dart';
import 'pages/start_page.dart';
import 'theme.dart';

void main() => runApp(const VoltBuddyApp());

class VoltBuddyApp extends StatelessWidget {
  const VoltBuddyApp({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'Volt Buddy',
      debugShowCheckedModeBanner: false,
      theme: VB.theme(),          // the brand is dark navy + lime in both phone modes
      darkTheme: VB.theme(),
      themeMode: ThemeMode.dark,
      home: const StartPage(),
    );
  }
}
