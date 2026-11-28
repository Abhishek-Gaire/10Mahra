# Android build (#30)

Native raylib client packaged as an Android app. The C++ sources are the same
ones used by the desktop client in `10Mahra/client_rl/`; nothing is duplicated.

## Icons

Brand assets live once in `assets/icons/` at the repo root (masters, Linux,
Windows, iOS, web, raylib window icon and Android densities). Gradle pulls the
Android ones in via `res.srcDirs` in `app/build.gradle`; the manifest sets
`android:icon` / `android:roundIcon` to the adaptive launcher. The desktop
client loads `assets/icons/raylib/window_icon_256.png` after `InitWindow`.

## Layout

- `app/src/main/cpp/CMakeLists.txt` — builds `libnepali_game.so` from `core/`,
  `net/` and `client_rl/` plus the vendored raylib (`PLATFORM=Android`). Raylib's
  patched `fopen()` wrapper reads APK assets and writes to internal storage.
- `app/src/main/assets` — sourced from `10Mahra/client_rl/assets` (the #38 Nepali
  atlas, fonts and fallback assets); the full 21-effect #8 bank is baked into
  `libnepali_game.so` from `10Mahra/ui/sounds/`.
- `app/src/main/AndroidManifest.xml` — `NativeActivity`, landscape, INTERNET.

## Prerequisites

Android SDK (platform 36, build-tools 36.x, NDK 27.1.12297006, CMake 3.22.1)
and a JDK 17. Set `ANDROID_HOME`/`ANDROID_SDK_ROOT` or add `sdk.dir` to
`android/local.properties`. Gradle 9.3.1 and AGP 9.0.0 are used via the wrapper.

## Build and install

```bash
cd android
./gradlew assembleDebug                       # -> app/build/outputs/apk/debug/app-debug.apk
adb install -r app/build/outputs/apk/debug/app-debug.apk
adb logcat | grep -E "10 Mahra|nepali|raylib"   # useful if it crashes on launch
```

ABIs: `arm64-v8a` (phones) and `x86_64` (emulator). To install only the phone
ABI, add `adb install --abi arm64-v8a ...`.

The debug APK is signed with the standard debug key. A signed release/AAB is
roadmap #42, not part of this build.

Verified on a real phone (Xiaomi 23090RA98G, arm64-v8a): raylib 6.2 initialises
on OpenGL ES 3, the home screen and trump-pick/gameplay scenes render, the
#38 atlas and the #8 sound bank load from the APK, and `snapshot.json` is
written under `/data/user/0/<pkg>/files`. On MIUI, `adb shell input tap` can be
blocked by "USB debugging (Security settings)"; just tap the screen by hand.

## Lifecycle (#26)

`client_rl/android_jni.hpp` chains raylib's native `onAppCmd` callback: it
clears `FLAG_KEEP_SCREEN_ON` on pause/focus-loss/window-teardown and restores
it on resume. The render loop recreates its render target on focus gain and
re-initialises the audio device if needed. Landscape is locked in the
manifest, so rotation does not restart the Activity. Check it with:

```bash
adb shell monkey -p com.nepalimahra.game.debug -c android.intent.category.LAUNCHER 1
adb shell am start -a android.intent.action.MAIN -c android.intent.category.HOME
adb shell dumpsys window windows | grep nepalimahra   # fl= should lose KEEP_SCREEN_ON
```

The UI is edge-to-edge: `main.cpp` reads the real display metrics over JNI
(attaching the native thread first) and sizes the raylib screen to that aspect
(e.g. 1601x720 on a 2712x1220 panel). `client_rl/layout.hpp` then centres the
1280x720 design space inside the wider canvas and inverse-transforms touch
coordinates, so nothing is stretched. The gesture-bar safe area is not inset
yet.

## Runtime behaviour

The app starts in the in-process host (`--local` on desktop): one human seat
and three AI seats over the same framed JSON used for remote play. On Android
(#31) `ThreadedLocalLink` pumps `GameRoom` on a worker thread, so the host keeps
running while the Activity is backgrounded; `HostService` (a `specialUse`
foreground service) shows an ongoing "Hosting a game on this device"
notification. It is started from JNI at launch and stopped on shutdown, so a
host-less notification cannot linger. `POST_NOTIFICATIONS` is requested once at
startup (API 33+); the service itself runs even if the prompt is declined.
Settings, save snapshot and lifetime stats are stored in the app's internal
data dir via `chdir()` in `client_rl/app.cpp`.

## Bluetooth Classic (#35)

`BtHelper.java` owns the RFCOMM sockets: `startServer()` listens on a fixed
service UUID, `connect(address)` opens a paired host, and each connection reads
on its own thread and calls the native `onBtConnected/onBtBytes/onBtDisconnected`
callbacks (id + byte chunk). `client_rl/android_bluetooth.cpp` implements those
callbacks and feeds a `BluetoothRelayTransport`, so GameRoom sees the exact same
length-prefixed JSON frames as over TCP. `BluetoothHostLink` hosts a game with a
local player on the relay and remote players over RFCOMM; `BluetoothLink` joins
one. The Home screen has a **BLUETOOTH HOST** button (Android only) and the Join
screen lists paired devices under the LAN tables.

API 31+ needs `BLUETOOTH_SCAN/CONNECT/ADVERTISE`; older versions use
`BLUETOOTH`/`BLUETOOTH_ADMIN` plus `ACCESS_FINE_LOCATION` for discovery. All are
declared in the manifest (with `usesPermissionFlags="neverForLocation"` where
relevant) and requested once at launch from `client_rl/app.cpp`. Phones must be
paired first; the app does not scan for unpaired devices. VERIFIED: the debug APK
builds for `arm64-v8a` and `x86_64` and exports the three JNI callbacks — an
on-device two-phone playtest is still recommended before release.
