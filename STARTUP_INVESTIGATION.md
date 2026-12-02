# Android startup investigation

**Date:** 2026-12-02  
**Device:** Xiaomi 23090RA98G, Android API 36  
**Package:** `com.nepalimahra.game.debug`

## Summary

The Android debug build initially spent about ten seconds before reaching the game: roughly 1.3 seconds through host startup, then another 8.8 seconds on the splash. We found that the APK was not optimized despite a CMake cache-flags change. Applying `-O2` directly to the `nepali_game` target fixed that. Reducing splash pre-warming to Home and Lobby also shortened the splash.

A later intermittent delay remained: some cold launches took about 4.5 seconds before the first custom splash frame appeared. Per-stage logging first localized it to `EndDrawing()`, then a temporary raylib stage trace showed the delay was in Android `PollInputEvents()` (about 4.5 seconds), not the buffer swap, logo or text. The `FLAG_WINDOW_ALWAYS_RUN` A/B removed the delay in five cold launches. The flag is now enabled for Android only; the temporary raylib stage trace was removed.

## Changes made during the investigation

- Added Android startup timing logs to `10Mahra/client_rl/app.cpp`.
- Initially set Debug flags through CMake cache variables. The runtime `__OPTIMIZE__` marker showed this did **not** optimize the Android target. The generated compile command lacked `-O2`.
- Changed `android/app/src/main/cpp/CMakeLists.txt` to apply `-O2` directly to `nepali_game` for Debug. The compile command then contained `-O2`, and the APK logged `build: OPTIMISED`.
- Reduced splash pre-warming from seven menu screens to the Home/Lobby play path and lowered the minimum splash duration from 1.6 to 1.0 seconds.
- Reordered startup to draw an initial splash frame before audio initialization, sound loading, text-atlas loading, and host startup. Fonts, translation/theme configuration, and the render target are initialized first.
- Added a dark `windowBackground` and an API 31+ `windowSplashScreenBackground` using `#060F0B` in the Android theme resources.
- Added temporary per-stage logging in `renderSplash()` to time render-target setup, logo drawing, text drawing, and `EndDrawing()`.
- Temporarily instrumented raylib `EndDrawing()` to time flush, swap, frame wait, and Android input polling separately; removed that trace after identifying the poll as the blocking stage.
- Enabled `FLAG_WINDOW_ALWAYS_RUN` only on Android after the A/B confirmed it avoids the startup focus-poll stall.
- Tried logging process age from `/proc/self/stat`. Those readings were not a dependable tap-to-frame measurement, so use Android launch timing and the in-render trace instead.

## Measurements

### Optimization and reduced pre-warming

The original run logged `build: UNOPTIMISED (-O0)`, then:

```text
startup +1277 ms: host started; splash begins
startup +10034 ms: splash finished
```

After applying `-O2` to the target and pre-warming only Home and Lobby:

```text
build: OPTIMISED (-O1 or higher)
startup +390 ms: host started; splash begins
prewarm home: 449 ms
prewarm lobby: 192 ms
startup +2183 ms: splash finished
```

This addressed the long multi-scene splash, but did not resolve the intermittent first-frame delay.

### Android `am start -W`

Five initial cold launches, before the detailed frame trace, reported these `TotalTime` / `WaitTime` values (ms):

```text
648 / 653
386 / 398
473 / 476
338 / 350
469 / 474
```

Mean: **463 / 470 ms**. Median: **469 / 474 ms**.

With the frame-trace build and the API 31+ theme active, three further launches reported:

| Run | `TotalTime` / `WaitTime` | First frame `EndDrawing()` |
|---:|---:|---:|
| 1 | 1149 / 1171 ms | 26 ms |
| 2 | 411 / 415 ms | 4536 ms |
| 3 | 422 / 426 ms | 4497 ms |

### Frame trace with the API 31+ theme active

A fast first frame completed its stages at approximately:

```text
render target + raster scale ready: +0 ms
glow + logo drawn:                 +9 ms
title/text/bar/footer drawn:       +16 ms
EndDrawing returned:               +26 ms
```

In the two slow runs, the logo and text still finished within about 15 ms, but `EndDrawing()` returned only after **4536 ms** and **4497 ms**. The first custom splash frame was presented at startup `+4646 ms` and `+4630 ms`, respectively. This points to the platform draw/swap path; it does not identify what inside that path is blocking. (Later resolved — see the stage trace below.)

### A/B without `values-v31/styles.xml`

The API 31+ style file was temporarily moved out of Android's resource tree, the APK rebuilt and installed, and three cold launches measured:

| Run | `TotalTime` / `WaitTime` | First frame `EndDrawing()` |
|---:|---:|---:|
| 1 | 1234 / 1237 ms | 76 ms |
| 2 | 401 / 416 ms | 4533 ms |
| 3 | 371 / 374 ms | 4515 ms |

The intermittent delay persisted at essentially the same duration. This makes the explicit API 31+ `windowSplashScreenBackground` override an unlikely sole cause. The base theme's `windowBackground` remained set, so this test does **not** rule out every Android system splash-screen or surface-handoff interaction.

### `EndDrawing()` stage trace and focus A/B

The stage trace was enabled in vendored raylib for the first 12 frames. In two slow baseline launches, the first frame reported:

| Baseline launch | Flush | Swap | Wait | Poll |
|---:|---:|---:|---:|---:|
| 2 | 0.1 ms | 2.5 ms | 0.0 ms | 4480.4 ms |
| 4 | 0.1 ms | 2.3 ms | 0.0 ms | 4521.1 ms |

This identifies `PollInputEvents()` as the blocker. In raylib's Android backend, when `platform.appEnabled` is false and `FLAG_WINDOW_ALWAYS_RUN` is unset, it calls `ALooper_pollOnce(-1)`, which blocks until a looper event arrives; it is not an EGL swap or rendering stall.

With `FLAG_WINDOW_ALWAYS_RUN` temporarily enabled, five cold launches produced first-frame poll times of **0.1, 0.0, 1.1, 0.0, and 0.0 ms**. First splash presentation was logged at startup **+255, +143, +149, +121, and +117 ms**. The change was retained under `#ifdef PLATFORM_ANDROID`; the temporary per-stage raylib instrumentation was removed.

After rebuilding and reinstalling that final version, five more cold launches presented the first splash frame at **+181, +133, +206, +121, and +170 ms**. `am start -W` reported `TotalTime` values from **359 to 542 ms**. No ~4.5-second first-frame stall appeared in these ten A/B/final launches. The flag means the Android render loop is allowed to continue while the app is unfocused, which may increase background battery use.

## Conclusions and next steps

- The debug optimization issue was real and is fixed at the target level.
- Reducing pre-warming substantially reduced splash time.
- The intermittent first-frame stall was caused by the Android input poll waiting for focus inside `PollInputEvents()`. The measured swap took only a few milliseconds on the slow launches.
- The `FLAG_WINDOW_ALWAYS_RUN` A/B removed the stall; it is now applied only to the Android client. Monitor background battery behavior as a trade-off.
- The explicit API 31+ splash background override did not correlate with the stall in the earlier A/B sample.
- `am start -W` remains useful, but the native startup timestamp is needed to measure first splash presentation directly.
- The temporary raylib timing patch is removed. Revisit Perfetto only if the stall recurs despite the Android flag.

## Reproduction commands

Build and install the debug APK:

```bash
cd android
./gradlew :app:assembleDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

Capture Android launch timings and native startup/frame timings:

```bash
adb logcat -c
adb shell am force-stop com.nepalimahra.game.debug
adb shell am start -W -n com.nepalimahra.game.debug/android.app.NativeActivity
adb logcat -s 10Mahra:I
```

For repeated cold launches, force-stop before each `am start -W` and allow several seconds afterward so slow splash frames can finish. The API 31+ theme was restored after the A/B test; the final build and install succeeded.
