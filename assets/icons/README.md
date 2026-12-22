# 10 Mahra app icons

Crimson background, cream ring/disc with Devanagari "१०" and "Mahra", and four suits around it (♠ ♣ black, ♥ ♦ red). The "Mahra" text is converted to outlines (Noto Sans Devanagari, SIL OFL); the digits are plain vector strokes, so no fonts are needed.

| Platform | Files | How to use |
|---|---|---|
| Linux | `linux/icons/hicolor/*`, `np.com.abhishekgaire.TenMahra.desktop` | Copy `icons/` to `/usr/share/icons` (or `~/.local/share/icons`), the `.desktop` to `~/.local/share/applications`, run `gtk-update-icon-cache`. |
| Windows | `windows/app.ico`, `app.rc.in` | CMake configures `app.rc.in` (it fills in the project version) and adds the result to the exe target under `if(WIN32)`. ICO has 16-256 px. |
| macOS | `macos/AppIcon.icns` | Installed into `10 Mahra.app/Contents/Resources`; the bundle's `CFBundleIconFile` is `AppIcon`. |
| iOS | `ios/AppIcon.appiconset` | Drop into `Assets.xcassets`. Opaque square 1024 master + legacy sizes; iOS applies the rounded mask itself. |
| Android | `android/res/*` | Merge into `app/src/main/res`; set `android:icon="@mipmap/ic_launcher"` and `android:roundIcon="@mipmap/ic_launcher_round"`. Adaptive (API 26+) + themed monochrome (API 33+). `play_store_512.png` is for the Play listing. |
| raylib window | `raylib/window_icon_256.png` | `Image i = LoadImage("window_icon_256.png"); SetWindowIcon(i); UnloadImage(i);` after `InitWindow`. |
| Web UI | `web/*` | `<link rel="icon" href="favicon.svg">`, `apple-touch-icon.png`. |

Masters: `icon_master.svg`, `icon_1024_square.png` (opaque), `icon_1024_rounded.png`.

## Wired up in this repo

- **Android** — `android/app/build.gradle` adds `android/res` via `res.srcDirs`;
  the manifest sets `android:icon` / `android:roundIcon`.
- **Desktop raylib** — `client_rl/app.cpp` loads `raylib/window_icon_256.png`
  after `InitWindow`.
- **Web UI** — `ui/game.html` links `/favicon.svg`, `/favicon-32.png` and
  `/apple-touch-icon.png`; `net/game_server.cpp` serves those from `web/`.
- **Windows** — the raylib CMake target configures and compiles
  `windows/app.rc.in` (with `app.ico`) on WIN32, and builds the client as a
  GUI executable so no console window appears.
- **macOS** — the raylib client is installed as `10 Mahra.app`, with
  `macos/AppIcon.icns` in `Contents/Resources`.
- **Linux** — `cmake --install` installs the hicolor icons and the `.desktop`
  file into `share/icons` and `share/applications`.
- **iOS** — assets are kept here for a future iOS build (#48); there is no
  Xcode target in the repo yet.

Regenerate: `cd source && python3 make_svg.py && python3 export.py` (needs `fonttools`, `cairosvg`, `pillow`, `numpy`). It writes the platform icons (including `macos/AppIcon.icns`) to the output directory; the Windows `app.rc.in` resource template is maintained in the repo. If you change the web icons, no HTML edit is needed — the server reads the files at request time.
