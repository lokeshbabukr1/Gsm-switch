import 'package:flutter/material.dart';

/// Volt Buddy brand: deep navy body, lime accent, electric-blue mascot,
/// Space Grotesk headings and Inter body text.
class VB {
  static const navy = Color(0xFF0D1424);      // page background
  static const panel = Color(0xFF121C31);     // cards
  static const tile = Color(0xFF1A2744);      // switch tiles (off)
  static const body = Color(0xFF1E2D52);      // product body
  static const line = Color(0xFF33415C);      // borders, chips
  static const lime = Color(0xFFC8F031);      // accent: ON, buttons, LED
  static const limeHi = Color(0xFFE4FF7A);
  static const blue = Color(0xFF2F7BFF);      // mascot
  static const text = Color(0xFFE8EDF7);
  static const muted = Color(0xFFA9B4C8);
  static const red = Color(0xFFFF5A4E);       // master switch red

  static const display = 'SpaceGrotesk';
  static const sans = 'Inter';

  static ThemeData theme() {
    const scheme = ColorScheme(
      brightness: Brightness.dark,
      primary: lime,
      onPrimary: navy,
      primaryContainer: Color(0xFF3A4A12),
      onPrimaryContainer: limeHi,
      secondary: blue,
      onSecondary: Colors.white,
      error: red,
      onError: Colors.white,
      surface: panel,
      onSurface: text,
      onSurfaceVariant: muted,
      surfaceContainerHighest: tile,
      outline: line,
      outlineVariant: line,
    );
    final base = ThemeData(useMaterial3: true, colorScheme: scheme, fontFamily: sans);
    final t = base.textTheme;
    TextStyle? g(TextStyle? s, [FontWeight w = FontWeight.w700]) =>
        s?.copyWith(fontFamily: display, fontWeight: w, letterSpacing: -0.3);
    return base.copyWith(
      scaffoldBackgroundColor: navy,
      textTheme: t.copyWith(
        displaySmall: g(t.displaySmall),
        headlineLarge: g(t.headlineLarge),
        headlineMedium: g(t.headlineMedium),
        headlineSmall: g(t.headlineSmall),
        titleLarge: g(t.titleLarge),
        titleMedium: g(t.titleMedium, FontWeight.w500),
      ),
      appBarTheme: AppBarTheme(
        backgroundColor: navy,
        foregroundColor: text,
        elevation: 0,
        scrolledUnderElevation: 0,
        titleTextStyle: const TextStyle(fontFamily: display, fontWeight: FontWeight.w700, fontSize: 22, color: text),
      ),
      cardTheme: CardThemeData(
        color: panel,
        elevation: 0,
        shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(22)),
      ),
      filledButtonTheme: FilledButtonThemeData(
        style: FilledButton.styleFrom(
          backgroundColor: lime,
          foregroundColor: navy,
          disabledBackgroundColor: lime.withOpacity(0.35),
          textStyle: const TextStyle(fontFamily: display, fontWeight: FontWeight.w700, fontSize: 17),
          shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(16)),
        ),
      ),
      outlinedButtonTheme: OutlinedButtonThemeData(
        style: OutlinedButton.styleFrom(
          foregroundColor: text,
          side: const BorderSide(color: line, width: 1.5),
          shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(16)),
        ),
      ),
      inputDecorationTheme: InputDecorationTheme(
        filled: true,
        fillColor: panel,
        border: OutlineInputBorder(borderRadius: BorderRadius.circular(14), borderSide: const BorderSide(color: line)),
        enabledBorder: OutlineInputBorder(borderRadius: BorderRadius.circular(14), borderSide: const BorderSide(color: line)),
        focusedBorder: OutlineInputBorder(borderRadius: BorderRadius.circular(14), borderSide: const BorderSide(color: lime, width: 2)),
        labelStyle: const TextStyle(color: muted),
        prefixIconColor: muted,
      ),
      switchTheme: SwitchThemeData(
        thumbColor: WidgetStateProperty.resolveWith((s) => s.contains(WidgetState.selected) ? navy : muted),
        trackColor: WidgetStateProperty.resolveWith((s) => s.contains(WidgetState.selected) ? lime : tile),
      ),
      snackBarTheme: const SnackBarThemeData(backgroundColor: tile, contentTextStyle: TextStyle(color: text)),
      dialogTheme: const DialogThemeData(backgroundColor: panel),
      bottomSheetTheme: const BottomSheetThemeData(backgroundColor: panel),
      progressIndicatorTheme: const ProgressIndicatorThemeData(color: lime),
    );
  }
}
