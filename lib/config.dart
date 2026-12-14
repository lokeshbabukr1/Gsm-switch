/// Broker settings - the board firmware must use the same values.
/// For prototypes use a private HiveMQ Cloud / EMQX Cloud free-tier broker with TLS.
/// Do NOT use a public test broker in the field: anyone could read the topics.
class AppConfig {
  static const String brokerHost = 'YOUR-CLUSTER.s1.eu.hivemq.cloud';
  static const int brokerPort = 8883; // MQTT over TLS
  static const String brokerUser = 'gsmsw_app';
  static const String brokerPass = 'CHANGE_ME';

  /// Topic root. Device id = its SIM number in digits with country code, e.g. 919876543210
  static const String topicRoot = 'gsmsw';

  static const Duration dataConnectTimeout = Duration(seconds: 8);
  static const Duration dataReplyTimeout = Duration(seconds: 10);
  static const Duration smsReplyTimeout = Duration(seconds: 120);

  /// False while the broker above is still the placeholder: the app then goes straight to SMS
  /// instead of waiting for a 4G connection that cannot succeed.
  static bool get brokerConfigured =>
      !brokerHost.startsWith('YOUR-') && brokerPass != 'CHANGE_ME';

  static const int channels = 4;
  static const String defaultCountryCode = '91';
  static const String appVersion = '1.1.0';
}
