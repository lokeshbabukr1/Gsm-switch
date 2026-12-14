import 'dart:async';
import 'dart:convert';
import 'dart:io' show Platform;

import 'package:another_telephony/telephony.dart';
import 'package:flutter/foundation.dart';
import 'package:mqtt_client/mqtt_client.dart';
import 'package:mqtt_client/mqtt_server_client.dart';
import 'package:url_launcher/url_launcher.dart';

import '../config.dart';

/// How the app is currently reaching the board.
enum LinkMode { none, data, sms }

/// Talks to the board over 4G data (MQTT) and falls back to SMS.
///
/// Protocol (see PROTOCOL.md):
///   cmd   topic  gsmsw/<id>/cmd    {"v":1,"rid":17,"pin":"1234","op":"set","ch":2,"on":true}
///                                  {"rid":18,"pin":"1234","op":"get"}
///                                  {"rid":19,"pin":"1234","op":"all","on":false}
///   state topic  gsmsw/<id>/state  {"rid":17,"ok":true,"sw":[1,0,0,1],"rssi":-71,"online":true}
///                (retained; Last-Will = {"online":false})
///   SMS          "1234 ON 2", "1234 OFF 2", "1234 ALL OFF", "1234 STATUS"
///   SMS reply    "SW1:ON SW2:OFF SW3:OFF SW4:ON"   or  "ERR PIN"
class DeviceLink extends ChangeNotifier {
  String number = ''; // digits incl. country code, e.g. 919876543210
  String _pin = '';

  LinkMode mode = LinkMode.none;
  bool deviceOnline = false;
  int? rssi;
  DateTime? lastUpdate;
  String statusText = '';

  /// null = state unknown (e.g. iOS SMS mode, no reply readable)
  final List<bool?> sw = List<bool?>.filled(AppConfig.channels, null);
  final List<bool> busy = List<bool>.filled(AppConfig.channels, false);

  MqttServerClient? _mqtt;
  StreamSubscription? _mqttSub;
  int _rid = DateTime.now().millisecondsSinceEpoch % 60000;
  final Map<int, Completer<Map<String, dynamic>>> _waiting = {};
  final Telephony _telephony = Telephony.instance;
  Completer<String>? _smsReply;
  bool _smsListening = false;

  String get _cmdTopic => '${AppConfig.topicRoot}/$number/cmd';
  String get _stateTopic => '${AppConfig.topicRoot}/$number/state';
  bool get canReadSms => Platform.isAndroid;

  /// Normalises "+91 98765 43210", "09876543210", "9876543210" -> "919876543210".
  static String normalise(String raw) {
    var d = raw.replaceAll(RegExp(r'[^0-9]'), '');
    if (d.startsWith('00')) d = d.substring(2);
    if (d.length == 11 && d.startsWith('0')) d = d.substring(1);
    if (d.length == 10) d = AppConfig.defaultCountryCode + d;
    return d;
  }

  void _set(String s) {
    statusText = s;
    notifyListeners();
  }

  // ------------------------------------------------------------------ connect
  /// Tries 4G data first, then SMS. Returns true when the board answered
  /// (or, on iOS SMS mode, when the STATUS message was handed to Messages).
  Future<bool> connect(String rawNumber, String pin) async {
    await disconnect();
    number = normalise(rawNumber);
    _pin = pin;

    bool dataOk = false;
    if (AppConfig.brokerConfigured) {
      _set('Connecting over 4G data…');
      try {
        dataOk = await _connectData();
      } on _PinError {
        return false; // statusText already says Wrong PIN / Locked
      }
    }
    if (dataOk) {
      mode = LinkMode.data;
      _set('Connected over 4G data');
      return true;
    }

    _set(AppConfig.brokerConfigured
        ? 'Data link not available - trying SMS…'
        : 'Connecting by SMS…');
    final ok = await _connectSms();
    if (ok) mode = LinkMode.sms;
    notifyListeners();
    return ok;
  }

  Future<void> disconnect() async {
    await _mqttSub?.cancel();
    _mqttSub = null;
    try {
      _mqtt?.disconnect();
    } catch (_) {}
    _mqtt = null;
    for (final c in _waiting.values) {
      if (!c.isCompleted) c.completeError(TimeoutException('closed'));
    }
    _waiting.clear();
    mode = LinkMode.none;
    deviceOnline = false;
    rssi = null;
    for (var i = 0; i < sw.length; i++) {
      sw[i] = null;
      busy[i] = false;
    }
    notifyListeners();
  }

  // --------------------------------------------------------------- data (MQTT)
  Future<bool> _connectData() async {
    final clientId = 'app_${number}_${DateTime.now().millisecondsSinceEpoch % 100000}';
    final c = MqttServerClient.withPort(AppConfig.brokerHost, clientId, AppConfig.brokerPort)
      ..secure = true
      ..keepAlivePeriod = 30
      ..autoReconnect = true
      ..logging(on: false)
      ..setProtocolV311();
    c.connectionMessage = MqttConnectMessage().withClientIdentifier(clientId).startClean();
    c.onDisconnected = () {
      if (mode == LinkMode.data) _set('4G link lost - reconnecting…');
    };
    c.onAutoReconnected = () {
      if (mode == LinkMode.data) {
        c.subscribe(_stateTopic, MqttQos.atLeastOnce);
        _set('Connected over 4G data');
      }
    };

    try {
      await c
          .connect(AppConfig.brokerUser, AppConfig.brokerPass)
          .timeout(AppConfig.dataConnectTimeout);
    } catch (_) {
      try {
        c.disconnect();
      } catch (_) {}
      return false; // phone has no internet or broker unreachable
    }
    if (c.connectionStatus?.state != MqttConnectionState.connected) return false;

    _mqtt = c;
    _mqttSub = c.updates?.listen(_onMqtt);
    c.subscribe(_stateTopic, MqttQos.atLeastOnce);

    // Ask the board for a fresh state; the retained message alone may be stale.
    try {
      final r = await _request({'op': 'get'});
      if (r['ok'] == false) {
        _set(_errText(r['err']?.toString()));
        // Wrong PIN / locked: the board IS reachable, so do not fall back to SMS.
        await _mqttSub?.cancel();
        _mqttSub = null;
        try {
          c.disconnect();
        } catch (_) {}
        _mqtt = null;
        throw _PinError();
      }
      return true;
    } on _PinError {
      rethrow;
    } catch (_) {
      // Board is not on data (no 4G coverage / data plan) -> let SMS take over.
      await _mqttSub?.cancel();
      _mqttSub = null;
      try {
        c.disconnect();
      } catch (_) {}
      _mqtt = null;
      return false;
    }
  }

  void _onMqtt(List<MqttReceivedMessage<MqttMessage?>>? msgs) {
    if (msgs == null) return;
    for (final m in msgs) {
      if (m.topic != _stateTopic) continue;
      final p = m.payload as MqttPublishMessage;
      final text = MqttPublishPayload.bytesToStringAsString(p.payload.message);
      Map<String, dynamic> j;
      try {
        j = jsonDecode(text) as Map<String, dynamic>;
      } catch (_) {
        continue;
      }
      _applyState(j);
      // A retained copy is an old reply: show its state, never treat it as this command's answer.
      final retained = p.header?.retain ?? false;
      final rid = j['rid'];
      if (!retained && rid is int && _waiting.containsKey(rid)) {
        _waiting.remove(rid)!.complete(j);
      }
    }
  }

  void _applyState(Map<String, dynamic> j) {
    if (j.containsKey('online')) deviceOnline = j['online'] == true;
    if (j['sw'] is List) {
      final l = j['sw'] as List;
      for (var i = 0; i < sw.length && i < l.length; i++) {
        sw[i] = l[i] == 1 || l[i] == true;
      }
      deviceOnline = true;
    }
    if (j['rssi'] is int) rssi = j['rssi'] as int;
    lastUpdate = DateTime.now();
    notifyListeners();
  }

  Future<Map<String, dynamic>> _request(Map<String, dynamic> body) {
    final c = _mqtt;
    if (c == null || c.connectionStatus?.state != MqttConnectionState.connected) {
      return Future.error(StateError('no data link'));
    }
    _rid = _rid % 65535 + 1;
    final rid = _rid;
    final msg = {'v': 1, 'rid': rid, 'pin': _pin, ...body};
    final comp = Completer<Map<String, dynamic>>();
    _waiting[rid] = comp;
    final b = MqttClientPayloadBuilder()..addString(jsonEncode(msg));
    c.publishMessage(_cmdTopic, MqttQos.atLeastOnce, b.payload!);
    return comp.future.timeout(AppConfig.dataReplyTimeout, onTimeout: () {
      _waiting.remove(rid);
      throw TimeoutException('no reply');
    });
  }

  // ---------------------------------------------------------------------- SMS
  Future<bool> _connectSms() async {
    if (canReadSms) {
      final granted = await _telephony.requestPhoneAndSmsPermissions ?? false;
      if (!granted) {
        _set('SMS permission denied');
        return false;
      }
      _listenSms();
      try {
        final reply = await _smsCommand('STATUS');
        return _applySmsReply(reply);
      } catch (_) {
        _set('No reply from the board by SMS. Check the number, PIN and SIM balance.');
        return false;
      }
    } else {
      // iOS: apps cannot send or read SMS silently. Open Messages with the text ready.
      final sent = await _openSmsComposer('STATUS');
      if (sent) {
        _set('SMS mode (iPhone): tap Send in Messages. Switch states are shown as unknown.');
      } else {
        _set('Could not open Messages');
      }
      return sent;
    }
  }

  void _listenSms() {
    if (_smsListening) return;
    _smsListening = true;
    _telephony.listenIncomingSms(
      onNewMessage: (SmsMessage m) {
        final from = (m.address ?? '').replaceAll(RegExp(r'[^0-9]'), '');
        if (from.length < 10 || number.length < 10) return;
        if (from.substring(from.length - 10) != number.substring(number.length - 10)) return;
        final c = _smsReply;
        if (c != null && !c.isCompleted) {
          c.complete(m.body ?? '');
        } else {
          // Late or unsolicited reply from the board: still update the tiles.
          if (_applySmsReply(m.body ?? '') && mode == LinkMode.none) mode = LinkMode.sms;
          notifyListeners();
        }
      },
      listenInBackground: false,
    );
  }

  Future<String> _smsCommand(String cmd) async {
    _smsReply = Completer<String>();
    await _telephony.sendSms(to: '+$number', message: '$_pin $cmd');
    _set('SMS sent - waiting for the board to reply…');
    return _smsReply!.future.timeout(AppConfig.smsReplyTimeout);
  }

  /// Parses "SW1:ON SW2:OFF SW3:OFF SW4:ON" (extra text such as "RSSI:-71" allowed).
  bool _applySmsReply(String body) {
    final up = body.toUpperCase();
    final e = RegExp(r'ERR\s+(\w+)').firstMatch(up);
    if (e != null) {
      _set(_errText(e.group(1) == 'CMD' ? 'OP' : e.group(1)));
      return false;
    }
    final re = RegExp(r'SW([1-4])\s*[:=]\s*(ON|OFF)');
    var found = false;
    for (final m in re.allMatches(up)) {
      sw[int.parse(m.group(1)!) - 1] = m.group(2) == 'ON';
      found = true;
    }
    final r = RegExp(r'RSSI\s*[:=]\s*(-?\d+)').firstMatch(up);
    if (r != null) rssi = int.tryParse(r.group(1)!);
    if (found) {
      deviceOnline = true;
      lastUpdate = DateTime.now();
      _set('Connected over SMS');
    }
    return found;
  }

  Future<bool> _openSmsComposer(String cmd) async {
    final body = Uri.encodeComponent('$_pin $cmd');
    final uri = Uri.parse('sms:+$number&body=$body');
    try {
      return await launchUrl(uri);
    } catch (_) {
      return false;
    }
  }

  // ----------------------------------------------------------------- commands
  /// Switch one channel (0-based index). Returns an error text or null on success.
  Future<String?> setSwitch(int i, bool on) =>
      _command(() => {'op': 'set', 'ch': i + 1, 'on': on}, '${on ? 'ON' : 'OFF'} ${i + 1}',
          only: i);

  Future<String?> allOff() => _command(() => {'op': 'all', 'on': false}, 'ALL OFF');

  Future<String?> refresh() => _command(() => {'op': 'get'}, 'STATUS');

  Future<String?> _command(Map<String, dynamic> Function() data, String smsText,
      {int? only}) async {
    final idx = only == null ? List.generate(sw.length, (i) => i) : [only];
    for (final i in idx) {
      busy[i] = true;
    }
    notifyListeners();
    try {
      if (mode == LinkMode.data) {
        try {
          final r = await _request(data());
          if (r['ok'] == false) return _errText(r['err']?.toString());
          return null;
        } catch (_) {
          // Data path failed -> fall back to SMS automatically.
          _set('4G link not answering - sending by SMS…');
        }
      }
      if (canReadSms) {
        _listenSms();
        try {
          final reply = await _smsCommand(smsText);
          if (!_applySmsReply(reply)) return 'Board replied: $reply';
          mode = mode == LinkMode.none ? LinkMode.sms : mode;
          return null;
        } catch (_) {
          return 'No SMS reply from the board';
        }
      } else {
        final ok = await _openSmsComposer(smsText);
        if (!ok) return 'Could not open Messages';
        if (only != null) sw[only] = null; // unknown until the user checks
        return null;
      }
    } finally {
      for (final i in idx) {
        busy[i] = false;
      }
      notifyListeners();
    }
  }

  static String _errText(String? code) {
    switch (code) {
      case 'PIN':
        return 'Wrong PIN';
      case 'LOCK':
        return 'Too many wrong PINs - board locked for 15 min';
      case 'CH':
        return 'Invalid channel';
      case 'VER':
        return 'Please update the app';
      default:
        return 'Board rejected the command';
    }
  }

  bool _disposed = false;

  @override
  void notifyListeners() {
    if (!_disposed) super.notifyListeners();
  }

  @override
  void dispose() {
    _disposed = true;
    disconnect();
    super.dispose();
  }
}

class _PinError implements Exception {}
