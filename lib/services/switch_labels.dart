import 'package:flutter/material.dart';
import 'package:shared_preferences/shared_preferences.dart';

import '../config.dart';

/// Icons the user can pick for a switch. The key is what gets saved.
const Map<String, IconData> kSwitchIcons = {
  'power': Icons.power_settings_new_rounded,
  'bulb': Icons.lightbulb_rounded,
  'fan': Icons.air_rounded,
  'pump': Icons.water_drop_rounded,
  'ac': Icons.ac_unit_rounded,
  'heater': Icons.local_fire_department_rounded,
  'tv': Icons.tv_rounded,
  'socket': Icons.electrical_services_rounded,
};

/// Names and icons for the 4 switches, saved on the phone per board number.
class SwitchLabels {
  SwitchLabels._(this.number, this.names, this.icons);

  final String number;
  final List<String> names;
  final List<String> icons;

  static String defaultName(int i) => 'Switch ${i + 1}';

  IconData iconOf(int i) => kSwitchIcons[icons[i]] ?? kSwitchIcons['power']!;

  static Future<SwitchLabels> load(String number) async {
    final p = await SharedPreferences.getInstance();
    final n = p.getStringList('names_$number') ?? [];
    final ic = p.getStringList('icons_$number') ?? [];
    return SwitchLabels._(
      number,
      List.generate(AppConfig.channels, (i) => i < n.length && n[i].trim().isNotEmpty ? n[i] : defaultName(i)),
      List.generate(AppConfig.channels, (i) => i < ic.length && kSwitchIcons.containsKey(ic[i]) ? ic[i] : 'power'),
    );
  }

  Future<void> save() async {
    final p = await SharedPreferences.getInstance();
    await p.setStringList('names_$number', names);
    await p.setStringList('icons_$number', icons);
  }
}
