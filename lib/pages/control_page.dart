import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:shared_preferences/shared_preferences.dart';

import '../config.dart';
import '../theme.dart';
import '../widgets/mascot.dart';
import '../services/device_link.dart';
import '../services/switch_labels.dart';

/// Page 2 - enter the board's mobile number + PIN, connect, then control 4 switches.
class ControlPage extends StatefulWidget {
  const ControlPage({super.key});

  @override
  State<ControlPage> createState() => _ControlPageState();
}

class _ControlPageState extends State<ControlPage> {
  final _link = DeviceLink();
  final _numCtl = TextEditingController();
  final _pinCtl = TextEditingController();
  final _formKey = GlobalKey<FormState>();
  bool _connecting = false;
  bool _remember = true;
  SwitchLabels? _labels;

  @override
  void initState() {
    super.initState();
    _link.addListener(_onLink);
    _loadSaved();
  }

  Future<void> _loadSaved() async {
    final p = await SharedPreferences.getInstance();
    final n = p.getString('number');
    if (n != null && mounted) setState(() => _numCtl.text = n);
  }

  void _onLink() {
    if (mounted) setState(() {});
  }

  @override
  void dispose() {
    _link.removeListener(_onLink);
    _link.dispose();
    _numCtl.dispose();
    _pinCtl.dispose();
    super.dispose();
  }

  Future<void> _connect() async {
    if (!_formKey.currentState!.validate()) return;
    FocusScope.of(context).unfocus();
    setState(() => _connecting = true);
    final ok = await _link.connect(_numCtl.text, _pinCtl.text);
    if (!mounted) return;
    setState(() => _connecting = false);
    if (ok) {
      final labels = await SwitchLabels.load(_link.number);
      if (mounted) setState(() => _labels = labels);
      final p = await SharedPreferences.getInstance();
      if (_remember) {
        await p.setString('number', _numCtl.text.trim());
      } else {
        await p.remove('number');
      }
    } else {
      _toast(_link.statusText.isEmpty ? 'Could not reach the board' : _link.statusText);
    }
  }

  void _toast(String s) =>
      ScaffoldMessenger.of(context).showSnackBar(SnackBar(content: Text(s)));

  String _name(int i) => _labels?.names[i] ?? SwitchLabels.defaultName(i);

  Future<void> _toggle(int i, bool on) async {
    HapticFeedback.selectionClick();
    final err = await _link.setSwitch(i, on);
    if (err != null && mounted) _toast(err);
  }

  Future<void> _refresh() async {
    final e = await _link.refresh();
    if (e != null && mounted) _toast(e);
  }

  Future<void> _confirmAllOff() async {
    final yes = await showDialog<bool>(
      context: context,
      builder: (c) => AlertDialog(
        icon: const Icon(Icons.power_off_rounded),
        title: const Text('Turn all switches OFF?'),
        content: const Text('Every socket on the board will be switched off.'),
        actions: [
          TextButton(onPressed: () => Navigator.pop(c, false), child: const Text('Cancel')),
          FilledButton(onPressed: () => Navigator.pop(c, true), child: const Text('All OFF')),
        ],
      ),
    );
    if (yes != true) return;
    HapticFeedback.mediumImpact();
    final e = await _link.allOff();
    if (e != null && mounted) _toast(e);
  }

  /// Long-press a tile: rename it and pick an icon. Saved on this phone for this board.
  Future<void> _editLabel(int i) async {
    final labels = _labels;
    if (labels == null) return;
    final ctl = TextEditingController(text: labels.names[i]);
    var icon = labels.icons[i];
    final saved = await showModalBottomSheet<bool>(
      context: context,
      isScrollControlled: true,
      showDragHandle: true,
      builder: (c) => StatefulBuilder(
        builder: (c, setSheet) => Padding(
          padding: EdgeInsets.fromLTRB(24, 0, 24, 24 + MediaQuery.of(c).viewInsets.bottom),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              Text('Socket ${i + 1}', style: Theme.of(c).textTheme.titleLarge),
              const SizedBox(height: 16),
              TextField(
                controller: ctl,
                autofocus: true,
                maxLength: 16,
                textCapitalization: TextCapitalization.words,
                decoration: const InputDecoration(
                  labelText: 'Name',
                  hintText: 'e.g. Water pump',
                  border: OutlineInputBorder(),
                ),
              ),
              const SizedBox(height: 8),
              Text('Icon', style: Theme.of(c).textTheme.titleSmall),
              const SizedBox(height: 8),
              Wrap(
                spacing: 8,
                runSpacing: 8,
                children: kSwitchIcons.entries
                    .map((e) => ChoiceChip(
                          label: Icon(e.value, size: 22),
                          selected: icon == e.key,
                          onSelected: (_) => setSheet(() => icon = e.key),
                        ))
                    .toList(),
              ),
              const SizedBox(height: 20),
              Row(children: [
                TextButton(
                  onPressed: () {
                    ctl.text = SwitchLabels.defaultName(i);
                    setSheet(() => icon = 'power');
                  },
                  child: const Text('Reset'),
                ),
                const Spacer(),
                TextButton(onPressed: () => Navigator.pop(c, false), child: const Text('Cancel')),
                const SizedBox(width: 8),
                FilledButton(onPressed: () => Navigator.pop(c, true), child: const Text('Save')),
              ]),
            ],
          ),
        ),
      ),
    );
    if (saved == true) {
      final n = ctl.text.trim();
      labels.names[i] = n.isEmpty ? SwitchLabels.defaultName(i) : n;
      labels.icons[i] = icon;
      await labels.save();
      if (mounted) setState(() {});
    }
    ctl.dispose();
  }

  /// dBm -> 0..4 bars (typical LTE RSSI range).
  static int _bars(int? rssi) {
    if (rssi == null) return -1;
    if (rssi >= -65) return 4;
    if (rssi >= -75) return 3;
    if (rssi >= -85) return 2;
    if (rssi >= -95) return 1;
    return 0;
  }

  Widget _signal(BuildContext context) {
    final b = _bars(_link.rssi);
    final cs = Theme.of(context).colorScheme;
    if (b < 0) return const SizedBox.shrink();
    final icon = b >= 4
        ? Icons.signal_cellular_alt_rounded
        : b == 3
            ? Icons.signal_cellular_alt_rounded
            : b == 2
                ? Icons.signal_cellular_alt_2_bar_rounded
                : b == 1
                    ? Icons.signal_cellular_alt_1_bar_rounded
                    : Icons.signal_cellular_0_bar_rounded;
    final label = ['No signal', 'Weak', 'Fair', 'Good', 'Excellent'][b];
    return Tooltip(
      message: '${_link.rssi} dBm',
      child: Column(mainAxisSize: MainAxisSize.min, children: [
        Icon(icon, color: b <= 1 ? cs.error : cs.primary),
        Text(label, style: Theme.of(context).textTheme.labelSmall),
      ]),
    );
  }

  @override
  Widget build(BuildContext context) {
    final connected = _link.mode != LinkMode.none;
    return Scaffold(
      appBar: AppBar(
        titleSpacing: 16,
        title: Row(children: [
          const VoltBuddyMascot(size: 34),
          const SizedBox(width: 10),
          Text(connected ? 'My sockets' : 'Connect'),
        ]),
        actions: [
          if (connected)
            IconButton(
              tooltip: 'Refresh',
              icon: const Icon(Icons.refresh_rounded),
              onPressed: _refresh,
            ),
          if (connected)
            IconButton(
              tooltip: 'Disconnect',
              icon: const Icon(Icons.logout_rounded),
              onPressed: () {
                _link.disconnect();
                setState(() => _labels = null);
              },
            ),
        ],
      ),
      body: SafeArea(child: connected ? _controls(context) : _form(context)),
    );
  }

  // ---------------------------------------------------------------- connect form
  Widget _form(BuildContext context) {
    final cs = Theme.of(context).colorScheme;
    return Form(
      key: _formKey,
      child: ListView(
        padding: const EdgeInsets.all(24),
        children: [
          const Center(child: VoltBuddyMascot(size: 110)),
          const SizedBox(height: 16),
          Text('Connect your Volt Buddy',
              textAlign: TextAlign.center, style: Theme.of(context).textTheme.headlineSmall),
          const SizedBox(height: 6),
          Text('Enter the mobile number of the SIM fitted inside, and its PIN',
              textAlign: TextAlign.center, style: TextStyle(color: cs.onSurfaceVariant)),
          const SizedBox(height: 28),
          TextFormField(
            controller: _numCtl,
            keyboardType: TextInputType.phone,
            inputFormatters: [FilteringTextInputFormatter.allow(RegExp(r'[0-9+ ]'))],
            decoration: const InputDecoration(
              labelText: 'Board mobile number',
              hintText: '98765 43210',
              prefixText: '+${AppConfig.defaultCountryCode} ',
              prefixIcon: Icon(Icons.phone_rounded),
              border: OutlineInputBorder(),
            ),
            validator: (v) {
              final d = DeviceLink.normalise(v ?? '');
              return d.length < 11 || d.length > 15 ? 'Enter a valid mobile number' : null;
            },
          ),
          const SizedBox(height: 16),
          TextFormField(
            controller: _pinCtl,
            keyboardType: TextInputType.number,
            obscureText: true,
            maxLength: 6,
            inputFormatters: [FilteringTextInputFormatter.digitsOnly],
            decoration: const InputDecoration(
              labelText: 'Device PIN',
              prefixIcon: Icon(Icons.lock_rounded),
              border: OutlineInputBorder(),
              counterText: '',
            ),
            validator: (v) => (v ?? '').length < 4 ? 'PIN is 4-6 digits' : null,
          ),
          SwitchListTile(
            contentPadding: EdgeInsets.zero,
            title: const Text('Remember this number'),
            value: _remember,
            onChanged: (v) => setState(() => _remember = v),
          ),
          const SizedBox(height: 12),
          SizedBox(
            height: 54,
            child: FilledButton.icon(
              onPressed: _connecting ? null : _connect,
              icon: _connecting
                  ? const SizedBox(
                      width: 20, height: 20, child: CircularProgressIndicator(strokeWidth: 2.5))
                  : const Icon(Icons.link_rounded),
              label: Text(_connecting ? 'Connecting…' : 'Connect',
                  style: const TextStyle(fontSize: 17)),
            ),
          ),
          const SizedBox(height: 16),
          if (_link.statusText.isNotEmpty)
            Text(_link.statusText,
                textAlign: TextAlign.center, style: TextStyle(color: cs.onSurfaceVariant)),
        ],
      ),
    );
  }

  // ------------------------------------------------------------------- controls
  Widget _controls(BuildContext context) {
    final cs = Theme.of(context).colorScheme;
    final data = _link.mode == LinkMode.data;
    return RefreshIndicator(
      onRefresh: _refresh,
      child: ListView(
      physics: const AlwaysScrollableScrollPhysics(),
      padding: const EdgeInsets.all(16),
      children: [
        Card(
          child: ListTile(
            contentPadding: const EdgeInsets.symmetric(horizontal: 16, vertical: 6),
            leading: CircleAvatar(
              backgroundColor: _link.deviceOnline ? VB.lime : VB.tile,
              child: Icon(data ? Icons.cloud_done_rounded : Icons.sms_rounded,
                  color: _link.deviceOnline ? VB.navy : VB.muted),
            ),
            title: Text('+${_link.number}'),
            subtitle: Text([
              data ? 'Connected over 4G data' : 'Connected over SMS',
              if (!_link.deviceOnline && data) 'Board offline',
            ].join('  ·  ')),
            trailing: _signal(context),
          ),
        ),
        if (_link.statusText.isNotEmpty && !data)
          Padding(
            padding: const EdgeInsets.symmetric(horizontal: 4, vertical: 8),
            child: Text(_link.statusText, style: TextStyle(color: cs.onSurfaceVariant)),
          ),
        const SizedBox(height: 8),
        GridView.count(
          crossAxisCount: 2,
          shrinkWrap: true,
          physics: const NeverScrollableScrollPhysics(),
          mainAxisSpacing: 12,
          crossAxisSpacing: 12,
          children: List.generate(AppConfig.channels, (i) => _tile(context, i)),
        ),
        const SizedBox(height: 20),
        OutlinedButton.icon(
          style: OutlinedButton.styleFrom(minimumSize: const Size.fromHeight(52)),
          icon: const Icon(Icons.power_off_rounded, color: VB.red),
          label: const Text('All OFF'),
          onPressed: _confirmAllOff,
        ),
        if (_link.lastUpdate != null)
          Padding(
            padding: const EdgeInsets.only(top: 12),
            child: Text('Updated ${TimeOfDay.fromDateTime(_link.lastUpdate!).format(context)}',
                textAlign: TextAlign.center, style: TextStyle(color: cs.onSurfaceVariant)),
          ),
        Padding(
          padding: const EdgeInsets.only(top: 8),
          child: Text('Pull down to refresh · long-press a switch to rename it',
              textAlign: TextAlign.center,
              style: Theme.of(context).textTheme.bodySmall?.copyWith(color: cs.onSurfaceVariant)),
        ),
      ],
      ),
    );
  }

  Widget _tile(BuildContext context, int i) {
    final on = _link.sw[i];
    final busy = _link.busy[i];
    final isOn = on == true;
    final fg = isOn ? VB.navy : VB.text;
    return AnimatedContainer(
      duration: const Duration(milliseconds: 220),
      decoration: BoxDecoration(
        color: isOn ? VB.lime : VB.tile,
        borderRadius: BorderRadius.circular(22),
        border: Border.all(color: isOn ? VB.limeHi : VB.line, width: 1.5),
        boxShadow: isOn ? [BoxShadow(color: VB.lime.withOpacity(0.35), blurRadius: 18, spreadRadius: 1)] : const [],
      ),
      child: Material(
        type: MaterialType.transparency,
        child: InkWell(
          borderRadius: BorderRadius.circular(22),
          onTap: busy ? null : () => _toggle(i, !(on ?? false)),
          onLongPress: () => _editLabel(i),
          child: Padding(
            padding: const EdgeInsets.all(16),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Row(children: [
                  // socket face with the Volt Buddy accent ring
                  Container(
                    width: 46,
                    height: 46,
                    decoration: BoxDecoration(
                      shape: BoxShape.circle,
                      color: isOn ? VB.navy : const Color(0xFFF3F5FA),
                      border: Border.all(color: isOn ? VB.navy : VB.lime, width: 3),
                    ),
                    child: Icon(_labels?.iconOf(i) ?? Icons.power_settings_new_rounded,
                        color: isOn ? VB.lime : VB.navy, size: 24),
                  ),
                  const Spacer(),
                  if (busy)
                    SizedBox(width: 20, height: 20, child: CircularProgressIndicator(strokeWidth: 2.5, color: fg)),
                ]),
                const Spacer(),
                Text(_name(i),
                    maxLines: 1,
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(color: fg, fontSize: 17, fontWeight: FontWeight.w600)),
                const SizedBox(height: 2),
                Text(on == null ? 'Unknown' : (isOn ? 'ON' : 'OFF'),
                    style: TextStyle(
                        color: fg.withOpacity(isOn ? 0.9 : 0.7),
                        fontFamily: VB.display,
                        fontWeight: FontWeight.w700,
                        letterSpacing: 2)),
              ],
            ),
          ),
        ),
      ),
    );
  }
}
