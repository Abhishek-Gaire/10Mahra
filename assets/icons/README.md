# 10 Mahra app icons

Crimson background, cream ring/disc with Devanagari "१०" and "Mahra", and four suits around it (♠ ♣ black, ♥ ♦ red). The "Mahra" text is converted to outlines (Noto Sans Devanagari, SIL OFL); the digits are plain vector strokes, so no fonts are needed.

| Platform | Files | How to use |
|---|---|---|
| Linux | `linux/icons/hicolor/*`, `nepali-10mahra.desktop` | Copy `icons/` to `/usr/share/icons` (or `~/.local/share/icons`), the `.desktop` to `~/.local/share/applications`, run `gtk-update-icon-cache`. |
| Windows | `windows/app.ico`, `app.rc` | Add `app.rc` to the exe target in CMake (`target_sources(nepali_rl_client PRIVATE app.rc)` under `if(WIN32)`). ICO has 16-256 px. |
| iOS | `ios/AppIcon.appiconset` | Drop into `Assets.xcassets`. Opaque square 1024 master + legacy sizes; iOS applies the rounded mask itself. |
| Android | `android/res/*` | Merge into `app/src/main/res`; set `android:icon="@mipmap/ic_launcher"` and `android:roundIcon="@mipmap/ic_launcher_round"`. Adaptive (API 26+) + themed monochrome (API 33+). `play_store_512.png` is for the Play listing. |
| raylib window | `raylib/window_icon_256.png` | `Image i = LoadImage("window_icon_256.png"); SetWindowIcon(i); UnloadImage(i);` after `InitWindow`. |
| Web UI | `web/*` | `<link rel="icon" href="favicon.svg">`, `apple-touch-icon.png`. |

Masters: `icon_master.svg`, `icon_1024_square.png` (opaque), `icon_1024_rounded.png`.
Regenerate: `cd source && python3 make_svg.py && python3 export.py` (needs `fonttools`, `cairosvg`, `pillow`, `numpy`).
