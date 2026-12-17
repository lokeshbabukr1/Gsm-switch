import 'package:flutter/material.dart';
import '../config.dart';
import '../theme.dart';
import '../widgets/mascot.dart';
import 'control_page.dart';

/// Page 1 - start-up page (Volt Buddy style).
class StartPage extends StatelessWidget {
  const StartPage({super.key});

  @override
  Widget build(BuildContext context) {
    final tt = Theme.of(context).textTheme;
    return Scaffold(
      body: Stack(
        children: [
          const Positioned.fill(child: BoltStripes()),
          SafeArea(
            child: Padding(
              padding: const EdgeInsets.symmetric(horizontal: 28, vertical: 24),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  const SizedBox(height: 8),
                  Text('SMART EXTENSION · 4G + SMS',
                      style: tt.labelMedium?.copyWith(color: VB.lime, letterSpacing: 3, fontWeight: FontWeight.w600)),
                  const Spacer(flex: 2),
                  const Center(child: VoltBuddyMascot(size: 168)),
                  const SizedBox(height: 28),
                  Text('Volt Buddy', style: tt.displaySmall?.copyWith(color: VB.text, fontSize: 52)),
                  const SizedBox(height: 6),
                  Text('Switch any of your 4 sockets from anywhere',
                      style: tt.titleMedium?.copyWith(color: VB.muted, fontFamily: VB.sans, fontWeight: FontWeight.w400)),
                  const Spacer(flex: 2),
                  const Wrap(spacing: 10, runSpacing: 10, children: [
                    _Chip(icon: Icons.signal_cellular_alt_rounded, text: '4G data'),
                    _Chip(icon: Icons.sms_rounded, text: 'SMS fallback'),
                    _Chip(icon: Icons.lock_rounded, text: 'PIN protected'),
                  ]),
                  const SizedBox(height: 28),
                  SizedBox(
                    width: double.infinity,
                    height: 56,
                    child: FilledButton(
                      onPressed: () => Navigator.of(context).pushReplacement(
                        MaterialPageRoute(builder: (_) => const ControlPage()),
                      ),
                      child: const Text('Get started'),
                    ),
                  ),
                  const SizedBox(height: 14),
                  Center(
                    child: Text('App ${AppConfig.appVersion} · Volt Buddy 4+1 · Board Rev D.6',
                        style: const TextStyle(color: VB.muted, fontSize: 12)),
                  ),
                ],
              ),
            ),
          ),
        ],
      ),
    );
  }
}

class _Chip extends StatelessWidget {
  const _Chip({required this.icon, required this.text});
  final IconData icon;
  final String text;

  @override
  Widget build(BuildContext context) => Container(
        padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 9),
        decoration: BoxDecoration(
          borderRadius: BorderRadius.circular(999),
          border: Border.all(color: VB.line),
          color: VB.panel,
        ),
        child: Row(mainAxisSize: MainAxisSize.min, children: [
          Icon(icon, size: 18, color: VB.lime),
          const SizedBox(width: 8),
          Text(text, style: const TextStyle(color: Color(0xFFC6D0E2), fontSize: 14)),
        ]),
      );
}
