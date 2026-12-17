import 'package:flutter/material.dart';
import '../theme.dart';

/// The Volt Buddy mascot (blue buddy with a lime bolt), drawn from the brand SVG (96 x 96 units).
class VoltBuddyMascot extends StatelessWidget {
  const VoltBuddyMascot({super.key, this.size = 96});
  final double size;

  @override
  Widget build(BuildContext context) =>
      CustomPaint(size: Size.square(size), painter: _MascotPainter());
}

class _MascotPainter extends CustomPainter {
  @override
  void paint(Canvas canvas, Size size) {
    canvas.scale(size.width / 96, size.height / 96);
    Paint stroke(Color c, double w) => Paint()
      ..color = c
      ..style = PaintingStyle.stroke
      ..strokeWidth = w
      ..strokeCap = StrokeCap.round;
    // arms + sparks
    canvas.drawLine(const Offset(19, 62), const Offset(10, 56), stroke(VB.blue, 6));
    canvas.drawLine(const Offset(77, 62), const Offset(86, 56), stroke(VB.blue, 6));
    canvas.drawLine(const Offset(8, 46), const Offset(12, 52), stroke(VB.lime, 3));
    canvas.drawLine(const Offset(88, 46), const Offset(84, 52), stroke(VB.lime, 3));
    // body
    canvas.drawCircle(const Offset(48, 60), 30, Paint()..color = VB.blue);
    canvas.drawCircle(const Offset(48, 60), 30, stroke(const Color(0x999CC2FF), 2));
    canvas.drawOval(Rect.fromCenter(center: const Offset(38, 46), width: 18, height: 10),
        Paint()..color = Colors.white.withOpacity(0.25));
    // eyes
    final eye = Paint()..color = VB.navy;
    canvas.drawRRect(RRect.fromLTRBR(34, 52, 43, 66, const Radius.circular(4.5)), eye);
    canvas.drawRRect(RRect.fromLTRBR(53, 52, 62, 66, const Radius.circular(4.5)), eye);
    canvas.drawCircle(const Offset(40, 56), 2, Paint()..color = Colors.white);
    canvas.drawCircle(const Offset(59, 56), 2, Paint()..color = Colors.white);
    // smile
    final smile = Path()
      ..moveTo(40, 74)
      ..quadraticBezierTo(48, 80, 56, 74);
    canvas.drawPath(smile, stroke(VB.navy, 3));
    // bolt
    final bolt = Path()
      ..moveTo(52, 2)
      ..lineTo(40, 22)
      ..lineTo(50, 22)
      ..lineTo(42, 38)
      ..lineTo(60, 16)
      ..lineTo(50, 16)
      ..close();
    canvas.drawPath(bolt, Paint()..color = VB.lime);
  }

  @override
  bool shouldRepaint(covariant CustomPainter oldDelegate) => false;
}

/// The two diagonal "bolt stripes" from the product lid, as a background decoration.
class BoltStripes extends StatelessWidget {
  const BoltStripes({super.key, this.opacity = 1});
  final double opacity;
  @override
  Widget build(BuildContext context) => CustomPaint(painter: _StripesPainter(opacity), size: Size.infinite);
}

class _StripesPainter extends CustomPainter {
  _StripesPainter(this.opacity);
  final double opacity;
  @override
  void paint(Canvas canvas, Size s) {
    void stripe(double x0, double w, double a) {
      final p = Path()
        ..moveTo(x0, 0)
        ..lineTo(x0 + w, 0)
        ..lineTo(x0 + w - s.height * 0.35, s.height)
        ..lineTo(x0 - s.height * 0.35, s.height)
        ..close();
      canvas.drawPath(p, Paint()..color = VB.lime.withOpacity(a * opacity));
    }
    stripe(s.width * 0.70, s.width * 0.09, 0.10);
    stripe(s.width * 0.83, s.width * 0.035, 0.16);
  }

  @override
  bool shouldRepaint(covariant _StripesPainter old) => old.opacity != opacity;
}
