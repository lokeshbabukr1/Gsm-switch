/// Broker settings - the board firmware must use the same values.
/// Prototype broker: EMQX Cloud Serverless (free tier), TLS on 8883.
/// Do NOT use a public test broker in the field: anyone could read the topics.
class AppConfig {
  // Host, user and password are NOT stored here (the repo is public). The build gets them from
  // GitHub Secrets BROKER_HOST / BROKER_USER / BROKER_PASS via --dart-define.
  // Local build: flutter build apk --dart-define=BROKER_HOST=... --dart-define=BROKER_USER=... --dart-define=BROKER_PASS=...
  static const String brokerHost =
      String.fromEnvironment('BROKER_HOST', defaultValue: 'YOUR-CLUSTER.example.com');
  static const int brokerPort = 8883; // MQTT over TLS
  static const String brokerUser =
      String.fromEnvironment('BROKER_USER', defaultValue: 'gsmsw_app');
  static const String brokerPass =
      String.fromEnvironment('BROKER_PASS', defaultValue: 'CHANGE_ME');

  /// Topic root. Device id = its SIM number in digits with country code, e.g. 919876543210
  static const String topicRoot = 'gsmsw';

  static const Duration dataConnectTimeout = Duration(seconds: 8);
  static const Duration dataReplyTimeout = Duration(seconds: 10);
  static const Duration smsReplyTimeout = Duration(seconds: 120);

  /// False while the broker above is still the placeholder: the app then goes straight to SMS
  /// instead of waiting for a 4G connection that cannot succeed.
  static bool get brokerConfigured =>
      !brokerHost.startsWith('YOUR-') && brokerPass != 'CHANGE_ME' && brokerPass.isNotEmpty;

  static const int channels = 4;
  static const String defaultCountryCode = '91';
  static const String appVersion = '1.2.0';
}
