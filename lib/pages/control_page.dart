import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:shared_preferences/shared_preferences.dart';

import '../config.dart';
import '../services/device_link.dart';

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

  Future<void> _toggle(int i, bool on) async {
    final err = await _link.setSwitch(i, on);
    if (err != null && mounted) _toast(err);
  }

  @override
  Widget build(BuildContext context) {
    final connected = _link.mode != LinkMode.none;
    return Scaffold(
      appBar: AppBar(
        title: Text(connected ? 'Switches' : 'Connect to board'),
        actions: [
          if (connected)
            IconButton(
              tooltip: 'Refresh',
              icon: const Icon(Icons.refresh_rounded),
              onPressed: () async {
                final e = await _link.refresh();
                if (e != null && mounted) _toast(e);
              },
            ),
          if (connected)
            IconButton(
              tooltip: 'Disconnect',
              icon: const Icon(Icons.logout_rounded),
              onPressed: () => _link.disconnect(),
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
          Icon(Icons.sim_card_rounded, size: 64, color: cs.primary),
          const SizedBox(height: 12),
          Text('Enter the mobile number of the SIM fitted in the board',
              textAlign: TextAlign.center, style: Theme.of(context).textTheme.titleMedium),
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
    return ListView(
      padding: const EdgeInsets.all(16),
      children: [
        Card(
          child: ListTile(
            leading: CircleAvatar(
              backgroundColor: _link.deviceOnline ? Colors.green : cs.outline,
              child: Icon(data ? Icons.cloud_done_rounded : Icons.sms_rounded, color: Colors.white),
            ),
            title: Text('+${_link.number}'),
            subtitle: Text([
              data ? 'Connected over 4G data' : 'Connected over SMS',
              if (_link.rssi != null) 'Signal ${_link.rssi} dBm',
              if (!_link.deviceOnline && data) 'Board offline',
            ].join('  ·  ')),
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
          style: OutlinedButton.styleFrom(minimumSize: const Size.fromHeight(50)),
          icon: const Icon(Icons.power_off_rounded),
          label: const Text('All OFF'),
          onPressed: () async {
            final e = await _link.allOff();
            if (e != null && mounted) _toast(e);
          },
        ),
        if (_link.lastUpdate != null)
          Padding(
            padding: const EdgeInsets.only(top: 12),
            child: Text('Updated ${TimeOfDay.fromDateTime(_link.lastUpdate!).format(context)}',
                textAlign: TextAlign.center, style: TextStyle(color: cs.onSurfaceVariant)),
          ),
      ],
    );
  }

  Widget _tile(BuildContext context, int i) {
    final cs = Theme.of(context).colorScheme;
    final on = _link.sw[i];
    final busy = _link.busy[i];
    final bg = on == true ? cs.primary : cs.surfaceContainerHighest;
    final fg = on == true ? cs.onPrimary : cs.onSurface;
    return Material(
      color: bg,
      borderRadius: BorderRadius.circular(20),
      child: InkWell(
        borderRadius: BorderRadius.circular(20),
        onTap: busy ? null : () => _toggle(i, !(on ?? false)),
        child: Padding(
          padding: const EdgeInsets.all(16),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Row(children: [
                Icon(Icons.power_settings_new_rounded, color: fg, size: 30),
                const Spacer(),
                if (busy)
                  SizedBox(
                      width: 20,
                      height: 20,
                      child: CircularProgressIndicator(strokeWidth: 2.5, color: fg)),
              ]),
              const Spacer(),
              Text('Switch ${i + 1}',
                  style: TextStyle(color: fg, fontSize: 18, fontWeight: FontWeight.w600)),
              const SizedBox(height: 4),
              Text(on == null ? 'Unknown' : (on ? 'ON' : 'OFF'),
                  style: TextStyle(color: fg.withOpacity(0.8))),
            ],
          ),
        ),
      ),
    );
  }
}
