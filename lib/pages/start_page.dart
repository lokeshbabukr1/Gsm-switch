import 'package:flutter/material.dart';
import '../config.dart';
import 'control_page.dart';

/// Page 1 - start-up page.
class StartPage extends StatelessWidget {
  const StartPage({super.key});

  @override
  Widget build(BuildContext context) {
    final cs = Theme.of(context).colorScheme;
    return Scaffold(
      body: Container(
        decoration: BoxDecoration(
          gradient: LinearGradient(
            begin: Alignment.topCenter,
            end: Alignment.bottomCenter,
            colors: [cs.primary, cs.primaryContainer],
          ),
        ),
        child: SafeArea(
          child: Padding(
            padding: const EdgeInsets.symmetric(horizontal: 28, vertical: 24),
            child: Column(
              children: [
                const Spacer(flex: 2),
                Container(
                  width: 120,
                  height: 120,
                  decoration: BoxDecoration(
                    color: cs.onPrimary.withOpacity(0.15),
                    shape: BoxShape.circle,
                  ),
                  child: Icon(Icons.power_settings_new_rounded, size: 72, color: cs.onPrimary),
                ),
                const SizedBox(height: 28),
                Text('GSM Switch',
                    style: Theme.of(context)
                        .textTheme
                        .headlineLarge
                        ?.copyWith(color: cs.onPrimary, fontWeight: FontWeight.w700)),
                const SizedBox(height: 8),
                Text('4-channel 4G remote switch',
                    style: Theme.of(context)
                        .textTheme
                        .titleMedium
                        ?.copyWith(color: cs.onPrimary.withOpacity(0.85))),
                const Spacer(flex: 3),
                _Feature(icon: Icons.signal_cellular_alt_rounded, text: 'Works over 4G data', color: cs.onPrimary),
                _Feature(icon: Icons.sms_rounded, text: 'Falls back to SMS automatically', color: cs.onPrimary),
                _Feature(icon: Icons.lock_rounded, text: 'PIN-protected control', color: cs.onPrimary),
                const SizedBox(height: 32),
                SizedBox(
                  width: double.infinity,
                  height: 54,
                  child: FilledButton(
                    style: FilledButton.styleFrom(
                      backgroundColor: cs.onPrimary,
                      foregroundColor: cs.primary,
                      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(16)),
                    ),
                    onPressed: () => Navigator.of(context).pushReplacement(
                      MaterialPageRoute(builder: (_) => const ControlPage()),
                    ),
                    child: const Text('Get started',
                        style: TextStyle(fontSize: 17, fontWeight: FontWeight.w600)),
                  ),
                ),
                const SizedBox(height: 12),
                Text('App ${AppConfig.appVersion} · Board Rev D.6', style: TextStyle(color: cs.onPrimary.withOpacity(0.6), fontSize: 12)),
              ],
            ),
          ),
        ),
      ),
    );
  }
}

class _Feature extends StatelessWidget {
  const _Feature({required this.icon, required this.text, required this.color});
  final IconData icon;
  final String text;
  final Color color;

  @override
  Widget build(BuildContext context) => Padding(
        padding: const EdgeInsets.symmetric(vertical: 6),
        child: Row(children: [
          Icon(icon, color: color, size: 22),
          const SizedBox(width: 14),
          Text(text, style: TextStyle(color: color, fontSize: 15)),
        ]),
      );
}
