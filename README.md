# GSM Switch app (Android + iOS)

Flutter app for the GSM/4G 4-channel triac switch, Rev D.6. One codebase for Android and iOS.
It uses 4G data (MQTT broker) first and falls back to SMS.

## Pages

1. **Start-up page.** Shows the logo, the three key features and a "Get started" button.
2. **Connect and control page.**
   - Enter the board's mobile number and PIN, then tap Connect.
   - The app tries 4G data first. If the board doesn't answer within 10 s, it switches to SMS.
   - Once connected, the same page shows the link type (4G or SMS) and signal strength.
   - It also shows 4 switch tiles (tap to toggle; a spinner shows while a command is in progress), All OFF (asks first), Refresh and Disconnect.
   - Long-press a tile to give the socket a name and an icon (e.g. "Water pump"). Names are saved on the phone, per board.
   - Signal strength is shown as bars (Excellent / Good / Fair / Weak). Pull down to refresh.
   - While `lib/config.dart` still has the placeholder broker, the app skips 4G and connects by SMS straight away.

## Build (on your PC)

1. Install Flutter 3.22 or newer, Android Studio, and Xcode (Xcode is Mac-only and needed for iOS).
2. Unzip this folder, then run inside it:
   ```
   flutter create --org com.yourcompany --platforms=android,ios .
   flutter pub get
   ```
   `flutter create .` adds the android/ and ios/ folders and keeps lib/ as it is.
3. Paste the lines from `platform/AndroidManifest_additions.xml` into
   `android/app/src/main/AndroidManifest.xml`. Set `minSdk = 23` in `android/app/build.gradle`.
4. Paste the lines from `platform/Info_plist_additions.xml` into `ios/Runner/Info.plist`.
5. Set up the broker in `lib/config.dart`:
   - Create a free HiveMQ Cloud or EMQX Cloud cluster.
   - Create one user for the app and one for the boards.
   - Put the host, user and password into `lib/config.dart`.
6. Run and build:
   - Run on a phone: `flutter run`
   - Android APK: `flutter build apk --release`
   - Play Store bundle: `flutter build appbundle`
   - iOS: `flutter build ipa` (needs an Apple Developer account for TestFlight / App Store)

## Notes

- **Board firmware:** in `firmware/` (CH32V003 + A7670C, see `firmware/README.md`); built by Actions → "Build board firmware". It follows `docs/PROTOCOL.md` (full ICD: `docs/GSM_Switch_RevD6_App_Device_ICD.pdf`).
- **SIM plan:** the board's SIM needs a data plan with SMS. An IoT SIM with data works.
- **iPhone in SMS mode:** Apple doesn't let apps send or read SMS by themselves. When data is down, the app opens Messages with the command ready and the user taps Send.
- **Play Store and SMS permissions:** Google Play restricts SMS permissions. You may need to fill in the SMS permissions declaration, or remove the Android SMS fallback from the Play Store build and keep it for directly installed APKs.
- **Security:** the broker password is built into the app, so the board's PIN is the real protection.
  For production, use a separate broker user per board, or a small backend that issues tokens.

## Get the APK without installing anything (GitHub builds it)

Every push to `main` runs the **Build Android APK** workflow (`.github/workflows/build-apk.yml`).
You can also start it by hand: **Actions** tab > **Build Android APK** > **Run workflow**.

1. Fill in `lib/config.dart` (broker host, user, password). Without it the app still builds, but only SMS mode works.
2. Push to `main` (or run the workflow by hand) and wait about 5 to 10 minutes.
3. Open the finished run and download **GSM_Switch_app_apk** (a zip with `app-release.apk` inside).
4. Copy the APK to the phone and install it. Android asks you to allow "Install unknown apps" the first time.

The workflow adds the Android permissions and the SMS receiver itself, so the `platform/` files are only
needed for a local build (steps 3 and 4 above).

This APK is signed with a debug key: fine for installing directly on phones, but not accepted by the
Play Store. For the store, create a release keystore (see Flutter's "Build and release an Android app").

## Repository layout

```
lib/                      app source (main.dart, config.dart, pages/, services/)
assets/icon/              app icon (flutter_launcher_icons makes the Android/iOS icons from it)
pubspec.yaml              Flutter dependencies
.github/workflows/        GitHub Actions APK build
docs/PROTOCOL.md          app <-> board protocol quick reference
docs/GSM_Switch_RevD6_App_Device_ICD.pdf   full Interface Control Document
platform/                 AndroidManifest / Info.plist additions for local builds
```
