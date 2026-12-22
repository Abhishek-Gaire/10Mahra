# Desktop packaging: 10 Mahra

Status: **applied in this repo, 2026-12-22.** The macOS and Windows changes
still need a real-machine/CI run; the portfolio download-card note (§6) lives
in another repository.

Scope: `.github/workflows/ci.yml`, `10Mahra/CMakeLists.txt`,
`10Mahra/tools/make_appimage.sh`, `10Mahra/cmake/Info.plist.in`,
`10Mahra/packaging/debian/`, `assets/icons/`.

Goal: each OS gets what its users expect: a dock/launcher icon, a
double-click launch, and an uninstaller. For macOS that means a real `.app`,
so the download-page instruction can be Typeshala's form:
`xattr -cr '/Applications/10 Mahra.app'`.

---

## 1. What ships now

| OS | CI produces | What the user gets |
|---|---|---|
| macOS | `cmake --install` into `stage/`, then `hdiutil` packs it into the dmg | `10 Mahra.app` with dock icon and double-click launch, plus an `Applications` symlink for drag-to-install |
| Windows | NSIS `.exe` + WiX `.msi` from the staged install tree | installer, Start Menu and optional desktop shortcut, icon in Add/Remove, exe icon + version resource, no console window |
| Linux | DEB, RPM, AppImage | `/usr/bin/nepali_rl_client`, `.desktop`, hicolor icons, AppStream metadata, cache refresh on install/remove |

Facts in the tree:

- The install layout is a macOS bundle on Apple, and
  `bin/nepali_rl_client` + `share/10mahra/client_rl/assets` elsewhere.
- `client_rl/app.cpp` searches, in order:
  1. `<exe dir>/client_rl/assets`
  2. `<exe dir>/../Resources/client_rl/assets`  ← **the macOS `.app` layout**
  3. `<exe dir>/../share/10mahra/client_rl/assets`
  and `chdir`s to the matching parent, so **no C++ change was needed**.
- `assets/icons/windows/app.rc.in` is configured by CMake and carries both the
  icon and a `VERSIONINFO` block.
- `assets/icons/macos/AppIcon.icns` is committed, like `windows/app.ico`.
- `LICENSE` at the repo root is **GPL-3.0**. The RPM license field already said
  `GPLv3` before this work (commit `a6b09f0`); the AppStream file says
  `GPL-3.0-only`.

---

## 2. Version and license groundwork (done)

`CMakeLists.txt` now declares the project version once:

```cmake
project(NepaliCardGame VERSION 1.1.1 LANGUAGES CXX)
```

CPack uses it, but a release can still override it at configure time:

```cmake
if(NOT CPACK_PACKAGE_VERSION)
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
endif()
```

```bash
cmake -S 10Mahra -B build -DCPACK_PACKAGE_VERSION="${GITHUB_REF_NAME#v}"
```

`ci.yml` does not pass that override: the release tag should match the project
version. Note that `android/app/build.gradle` and the AppStream `<releases>`
list carry their own copies of the version and must be bumped with it.

The RPM license is `GPLv3`, matching `LICENSE`.

---

## 3. macOS: a real `.app` (done)

In `CMakeLists.txt`, the install block now builds a bundle on Apple:

```cmake
set_target_properties(nepali_rl_client PROPERTIES
    MACOSX_BUNDLE TRUE
    OUTPUT_NAME "10 Mahra"
    MACOSX_BUNDLE_BUNDLE_NAME "10 Mahra"
    MACOSX_BUNDLE_GUI_IDENTIFIER "np.com.abhishekgaire.TenMahra"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_ICON_FILE "AppIcon"
    MACOSX_BUNDLE_COPYRIGHT "GPL-3.0-only"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in")
install(TARGETS nepali_rl_client BUNDLE DESTINATION .)
install(DIRECTORY client_rl/assets
        DESTINATION "10 Mahra.app/Contents/Resources/client_rl")
install(FILES "${NEPALI_ICON_ROOT}/macos/AppIcon.icns"
        DESTINATION "10 Mahra.app/Contents/Resources")
```

With `CMAKE_INSTALL_PREFIX=$PWD/stage`, `cmake --install` now produces
`stage/10 Mahra.app` instead of `stage/bin` + `stage/share`.

`10Mahra/cmake/Info.plist.in` declares `LSMinimumSystemVersion` 11.0 and
`NSHighResolutionCapable`. CMake substitutes the `${MACOSX_BUNDLE_*}` variables
(the same syntax as CMake's own default template).

### Icon

`assets/icons/macos/AppIcon.icns` is generated once from
`assets/icons/icon_1024_rounded.png` with Pillow and committed:

```python
from PIL import Image
Image.open("assets/icons/icon_1024_rounded.png").convert("RGBA").save(
    "assets/icons/macos/AppIcon.icns")
```

The rounded master is deliberate: macOS does not mask app icons, unlike iOS
(which uses `icon_1024_square.png`). `export.py` regenerates the file with the
other platform icons.

### CI (`ci.yml`, macos job)

The `Package` step now stages a drag-to-install dmg and signs the bundle
ad-hoc:

```yaml
- name: Package
  run: |
    # cmake --install put "10 Mahra.app" in stage/
    ln -sfn /Applications stage/Applications
    # arm64 binaries must be signed; ad-hoc is enough for a direct
    # download. Replace with a Developer ID identity for notarization.
    codesign --force --deep --sign - "stage/10 Mahra.app"
    hdiutil create -volname "10 Mahra" -srcfolder stage \
      -ov -format UDZO "10mahra-macos-${{ matrix.arch }}.dmg"
```

### Result for users

1. Open the dmg, drag **10 Mahra** into Applications.
2. Launch from Launchpad/Finder. If Gatekeeper blocks it:
   `xattr -cr '/Applications/10 Mahra.app'` (or right-click → Open once).

The asset lookup already handles `Contents/Resources`, so fonts, cards and
sounds are found with no code change.

---

## 4. Windows (done)

### Exe as an app

`nepali_rl_client` is now a GUI executable and the `.rc` carries version info:

```cmake
if(NEPALI_WINDOWS_ICON)
    configure_file("${NEPALI_ICON_ROOT}/windows/app.ico"
                   "${CMAKE_CURRENT_BINARY_DIR}/app.ico" COPYONLY)
    configure_file("${NEPALI_ICON_ROOT}/windows/app.rc.in"
                   "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
    target_sources(nepali_rl_client PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
endif()
set_target_properties(nepali_rl_client PROPERTIES WIN32_EXECUTABLE TRUE)
if(MSVC)
    set_property(TARGET nepali_rl_client APPEND_STRING
                 PROPERTY LINK_FLAGS " /ENTRY:mainCRTStartup")
endif()
```

`WIN32_EXECUTABLE` switches MSVC to `/SUBSYSTEM:WINDOWS`, whose default entry
point is `WinMain`; the app defines `main()`, so the CRT entry is kept
explicitly. `LINK_FLAGS` is used because the project still supports CMake 3.10
(`target_link_options` arrived in 3.13). Both Release and Debug lose the
console window; Debug output is visible in a debugger, not in a terminal.

`app.rc.in` contains the icon plus `VERSIONINFO`; the numbers come from
`PROJECT_VERSION`, so they cannot drift:

```rc
#include <windows.h>
IDI_ICON1 ICON "app.ico"

VS_VERSION_INFO VERSIONINFO
 FILEVERSION @PROJECT_VERSION_MAJOR@,@PROJECT_VERSION_MINOR@,@PROJECT_VERSION_PATCH@,0
 ...
```

### Installer polish

NSIS and WiX are configured as before, plus:

```cmake
set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
set(CPACK_CREATE_DESKTOP_LINKS "10 Mahra")
set(CPACK_WIX_ARCHITECTURE "x64")
```

`CPACK_WIX_ARCHITECTURE` needs CMake 3.24+; older CMake ignores it. The exe and
both installers are Authenticode-signed in CI with the shared key described in
`docs/SIGNING.md`; the version resource is compiled into the exe before that
signing step.

Optional, not wired: a portable zip via `cpack -G ZIP -C Release`.

---

## 5. Linux (done)

1. **Version** comes from `PROJECT_VERSION`, not a hardcoded string.
2. **License**: RPM metadata says `GPLv3`.
3. **Cache refresh**: `CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA` installs
   `10Mahra/packaging/debian/postinst` and `postrm`, which run
   `update-desktop-database` and `gtk-update-icon-cache` when available.
4. **AppImage Exec**: `make_appimage.sh` no longer rewrites `Exec=` to
   `nepali-10mahra` (a name that exists nowhere inside the image). The embedded
   desktop file keeps `Exec=nepali_rl_client --local`; AppImage integration
   rewrites it to the AppImage path, and `AppRun` already defaults to
   `--local`.

---

## 6. Downstream effect on the portfolio download cards (pending)

`types/mahra.ts` lives in the portfolio repository, not this one. Its artifact
patterns already match every name this CI produces (`.apk`, `macos-arm64`,
`macos-x64`, `.exe`, `.msi`, `.appimage`, `.deb`, `.rpm`), and wrapping macOS in
an `.app` does not change the dmg name.

Once the `.app` ships, the macOS install note can become:

```ts
installInstructions: "xattr -cr '/Applications/10 Mahra.app'",
```

and the comment explaining the old folder workaround can be deleted.

---

## 7. What was applied, what is left

Applied:

1. Version + license groundwork (§2).
2. macOS `.app`, icon, Info.plist and dmg staging (§3).
3. Windows subsystem, icon/version resource and installer polish (§4).
4. Linux cache scripts and AppImage `Exec` fix (§5).
5. `assets/icons/README.md` and this document updated.

Left:

1. Run the CI workflow on macOS and Windows and verify the artifacts (§8).
2. Update the portfolio's macOS instruction (§6) after that release.
3. Developer ID signing/notarization, if a paid Apple account is ever added.

---

## 8. Verification

Already checked locally on Linux:

- CMake configure + build with raylib off, and `ctest` (9/9 passed).
- CMake configure + build + install of the raylib client.
- CPack generated `10mahra_1.1.1_amd64.deb` (postinst/postrm present in the
  control archive) and `10mahra-1.1.1-Linux.rpm` (`License: GPLv3`).
- `Info.plist.in` substitutes and parses as a plist; `app.rc.in` substitutes
  `1.2.3` into `FILEVERSION` and the version strings.
- `ci.yml` parses as YAML; the maintainer scripts and `make_appimage.sh` pass
  `sh -n` / `bash -n`.

Still to check on real machines:

- **macOS**: mount the dmg → drag to Applications → launch from Finder.
  `codesign -dv --verbose=4 "/Applications/10 Mahra.app"` shows a signature;
  `plutil -lint` on Info.plist; assets load (no missing text/cards); the app
  runs from the mounted dmg (quarantine case).
- **Windows**: NSIS and MSI both install, no console flash, exe icon and
  version in Properties, uninstall removes everything, desktop shortcut works.
- **Linux**: `dpkg -i` shows a menu entry with the right icon; AppImage runs
  from a clean VM; rpm installs on Fedora.
- **CI**: artifact names still match what the website expects.

---

## 9. Risks

- An unsigned `.app` downloaded from the internet is still quarantined;
  `xattr` (or right-click → Open) is required until it is notarized. That is
  the same situation Typeshala is in.
- Notarization requires a paid Apple Developer account and CI secrets.
- Spaces in the bundle path (`10 Mahra.app`) must be quoted in every shell
  step and CMake `install` command.
- WiX only accepts an RTF license; the existing `LICENSE.txt` copy workaround
  stays.
