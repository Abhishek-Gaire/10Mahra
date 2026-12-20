# Desktop packaging plan: 10 Mahra

Status: **proposal, not applied.** Nothing in this document has been committed
yet.
Scope: `.github/workflows/ci.yml`, `10Mahra/CMakeLists.txt`,
`10Mahra/tools/make_appimage.sh`, `assets/icons/`.

The goal is that each OS gets what its users expect: a dock/launcher icon, a
double-click launch, and an uninstaller. After this, the macOS instruction on
the download page becomes exactly Typeshala's form:
`xattr -cr '/Applications/10 Mahra.app'`.

---

## 1. What ships today

| OS | CI produces | What the user gets | Gap |
|---|---|---|---|
| macOS | `cmake --install` into `stage/`, then `hdiutil` packs that tree into the dmg | `bin/nepali_rl_client` + `share/10mahra/...` on a mounted volume | No `.app`, no dock icon, no double-click, no drag-to-Applications |
| Windows | NSIS `.exe` + WiX `.msi` from the staged install tree | Real installer, Start Menu shortcut, icon in Add/Remove | The client exe itself has no icon/version resource, and it opens with a console window |
| Linux | DEB, RPM, AppImage | `/usr/bin/nepali_rl_client`, `.desktop`, hicolor icons, AppStream metadata | Mostly fine. Version is hardcoded, RPM license contradicts `LICENSE` |

Relevant facts already in the tree:

- The install layout is `bin/nepali_rl_client` + `share/10mahra/client_rl/assets`
  (`CMakeLists.txt:325-332`).
- `app.cpp:118-130` already searches, in order:
  1. `<exe dir>/client_rl/assets`
  2. `<exe dir>/../Resources/client_rl/assets`  ← **the macOS `.app` layout**
  3. `<exe dir>/../share/10mahra/client_rl/assets`
  and `chdir`s to the matching parent, so **no C++ change is needed** for an
  `.app` bundle.
- `assets/icons/windows/app.rc` currently contains only
  `IDI_ICON1 ICON "app.ico"` (no `VERSIONINFO`).
- There is **no macOS icon** in `assets/icons/` (no `.icns`, no `.iconset`).
- `LICENSE` at the repo root is **GPL-3.0**, while
  `CPACK_RPM_PACKAGE_LICENSE` says `MIT` (`CMakeLists.txt:354`). The AppStream
  file correctly says `GPL-3.0-only`.

---

## 2. Shared CMake groundwork

`CMakeLists.txt:2` has no project version, and `CMakeLists.txt:339` hardcodes
`1.1.1`, so every release edits a number by hand.

```cmake
# line 2
project(NepaliCardGame VERSION 1.1.1 LANGUAGES CXX)
```

```cmake
# line 339
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
```

CI can override it from the tag without editing the file:

```yaml
-DCPACK_PACKAGE_VERSION="${GITHUB_REF_NAME#v}"
```

Fix the license field while here:

```cmake
set(CPACK_RPM_PACKAGE_LICENSE "GPL-3.0-only")
```

---

## 3. macOS: wrap the build in a real `.app`

### 3.1 CMake

Replace the install block (`CMakeLists.txt:325-332`) with:

```cmake
# #48: installable desktop client.
if(NEPALI_BUILD_RAYLIB)
    include(GNUInstallDirs)
    if(APPLE)
        # A real .app so Finder, Dock and Launchpad treat it as an app. The
        # bundle name (OUTPUT_NAME) is what the user sees; the executable
        # inside Contents/MacOS carries the same name.
        set_target_properties(nepali_rl_client PROPERTIES
            MACOSX_BUNDLE TRUE
            OUTPUT_NAME "10 Mahra"
            MACOSX_BUNDLE_BUNDLE_NAME "10 Mahra"
            MACOSX_BUNDLE_GUI_IDENTIFIER "np.com.abhishekgaire.TenMahra"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
            MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
            MACOSX_BUNDLE_ICON_FILE "AppIcon"
            MACOSX_BUNDLE_COPYRIGHT "GPL-3.0-only")
        install(TARGETS nepali_rl_client BUNDLE DESTINATION .)
        # app.cpp looks in Contents/Resources first (see useInstalledAssetsDir).
        install(DIRECTORY client_rl/assets
                DESTINATION "10 Mahra.app/Contents/Resources/client_rl")
        install(FILES "${NEPALI_ICON_ROOT}/macos/AppIcon.icns"
                DESTINATION "10 Mahra.app/Contents/Resources")
    else()
        install(TARGETS nepali_rl_client RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
        install(DIRECTORY client_rl/assets
                DESTINATION ${CMAKE_INSTALL_DATADIR}/10mahra/client_rl)
    endif()
endif()
```

With `CMAKE_INSTALL_PREFIX=$PWD/stage`, `cmake --install` now produces
`stage/10 Mahra.app`, not `stage/bin` + `stage/share`.

Optional but recommended: a small `cmake/Info.plist.in` template (CMake
substitutes the `MACOSX_BUNDLE_*` variables) so the bundle declares a minimum OS
and high-DPI support:

```xml
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleDevelopmentRegion</key><string>en</string>
  <key>CFBundleExecutable</key><string>${MACOSX_BUNDLE_EXECUTABLE_NAME}</string>
  <key>CFBundleIdentifier</key><string>${MACOSX_BUNDLE_GUI_IDENTIFIER}</string>
  <key>CFBundleName</key><string>${MACOSX_BUNDLE_BUNDLE_NAME}</string>
  <key>CFBundleDisplayName</key><string>${MACOSX_BUNDLE_BUNDLE_NAME}</string>
  <key>CFBundleIconFile</key><string>${MACOSX_BUNDLE_ICON_FILE}</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>${MACOSX_BUNDLE_SHORT_VERSION_STRING}</string>
  <key>CFBundleVersion</key><string>${MACOSX_BUNDLE_BUNDLE_VERSION}</string>
  <key>LSMinimumSystemVersion</key><string>11.0</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>NSPrincipalClass</key><string>NSApplication</string>
</dict>
</plist>
```

```cmake
set_target_properties(nepali_rl_client PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in")
```

### 3.2 Icon

There is no macOS icon yet. Generate it **once** from
`assets/icons/icon_1024_square.png` (needs a Mac, or the macOS CI runner) and
commit it next to the other platform icons:

```bash
mkdir AppIcon.iconset
for s in 16 32 128 256 512; do
  sips -z $s $s icon_1024_square.png --out AppIcon.iconset/icon_${s}x${s}.png
  sips -z $((s*2)) $((s*2)) icon_1024_square.png --out AppIcon.iconset/icon_${s}x${s}@2x.png
done
iconutil -c icns AppIcon.iconset -o assets/icons/macos/AppIcon.icns
```

Commit `assets/icons/macos/AppIcon.icns`, the same way `windows/app.ico` is
committed. Do not generate it in every CI run.

### 3.3 CI (`ci.yml`, macos job)

Replace the `Package` step (line 116) with:

```yaml
      - name: Package
        run: |
          # cmake --install put "10 Mahra.app" in stage/
          ln -sf /Applications stage/Applications
          # arm64 binaries must be signed; ad-hoc is enough for a direct
          # download. Replace with a Developer ID identity for notarization.
          codesign --force --deep --sign - "stage/10 Mahra.app"
          hdiutil create -volname "10 Mahra" -srcfolder stage \
            -ov -format UDZO "10mahra-macos-${{ matrix.arch }}.dmg"
```

The `Applications` symlink is what gives the familiar drag-to-install window.

If a Developer ID certificate and notarization secrets are ever added, sign
with that identity instead and run `xcrun notarytool submit ... --wait` +
`xcrun stapler staple`. Without it, Gatekeeper still warns on first launch,
which is exactly the case Typeshala documents with `xattr`.

### 3.4 Result for users

1. Open the dmg, drag **10 Mahra** into Applications.
2. Launch from Launchpad/Finder. If Gatekeeper blocks it:
   `xattr -cr '/Applications/10 Mahra.app'` (or right-click → Open once).

The asset lookup already handles `Contents/Resources`, so the game finds its
fonts, cards and sounds with no code change.

---

## 4. Windows

### 4.1 Make the exe look like an app

Today `nepali_rl_client.exe` has no icon of its own and opens a console window
behind the game.

```cmake
if(WIN32)
    target_sources(nepali_rl_client PRIVATE
        "${NEPALI_ICON_ROOT}/windows/app.rc")
    set_target_properties(nepali_rl_client PROPERTIES WIN32_EXECUTABLE TRUE)
    # WIN32_EXECUTABLE switches MSVC to /SUBSYSTEM:WINDOWS, whose default
    # entry point is WinMain. The app defines main(), so keep the CRT entry.
    target_link_options(nepali_rl_client PRIVATE
        "$<$<CONFIG:Release>:/ENTRY:mainCRTStartup>")
endif()
```

The `$<CONFIG:Release>` guard keeps the console (and its log output) in Debug.

Extend `assets/icons/windows/app.rc` with version info so Properties shows the
product name and version:

```rc
#include <windows.h>
IDI_ICON1 ICON "app.ico"

VS_VERSION_INFO VERSIONINFO
 FILEVERSION 1,1,1,0
 PRODUCTVERSION 1,1,1,0
 FILEOS VOS_NT_WINDOWS32
 FILETYPE VFT_APP
BEGIN
  BLOCK "StringFileInfo"
  BEGIN
    BLOCK "040904b0"
    BEGIN
      VALUE "CompanyName", "Abhishek Gaire"
      VALUE "FileDescription", "10 Mahra"
      VALUE "FileVersion", "1.1.1"
      VALUE "ProductName", "10 Mahra"
      VALUE "ProductVersion", "1.1.1"
      VALUE "LegalCopyright", "GPL-3.0-only"
    END
  END
  BLOCK "VarFileInfo"
  BEGIN
    VALUE "Translation", 0x409, 1200
  END
END
```

Keep the numbers in sync with `PROJECT_VERSION` (or generate the `.rc` with
`configure_file`).

### 4.2 Installer polish

NSIS and WiX are already configured (`CMakeLists.txt:356-371`). Add:

```cmake
set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
set(CPACK_CREATE_DESKTOP_LINKS "10 Mahra")   # optional desktop shortcut
set(CPACK_WIX_ARCHITECTURE "x64")
```

Optional: also emit a portable zip for people who do not want an installer:

```yaml
cpack -G ZIP -C Release
```

---

## 5. Linux

The DEB/RPM/AppImage pipeline is in good shape. Tighten it:

1. **Version** comes from `PROJECT_VERSION` after section 2, not a hardcoded
   string.
2. **License** in the RPM changes from `MIT` to `GPL-3.0-only` to match
   `LICENSE` and the AppStream metadata.
3. **Cache refresh** after install/removal (optional but nice):

   ```cmake
   set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
       "${CMAKE_CURRENT_SOURCE_DIR}/packaging/debian/postinst;${CMAKE_CURRENT_SOURCE_DIR}/packaging/debian/postrm")
   ```

   ```sh
   # postinst
   #!/bin/sh
   set -e
   command -v update-desktop-database >/dev/null && update-desktop-database -q || true
   command -v gtk-update-icon-cache >/dev/null && gtk-update-icon-cache -q -t -f /usr/share/icons/hicolor || true
   ```

4. **AppImage Exec check**: `make_appimage.sh:35` rewrites the desktop
   `Exec=` to `nepali-10mahra`, a name that exists nowhere inside the image
   (`AppRun` → `usr/bin/nepali_rl_client`). Leave `Exec=nepali_rl_client` in the
   embedded desktop file, or point it at the AppImage integration name and
   verify it launches after double-click. Test on a clean VM before changing.

---

## 6. Downstream effect on the portfolio download cards

`types/mahra.ts` in the portfolio already matches every artifact name:
`.apk`, `macos-arm64`, `macos-x64`, `.exe`, `.msi`, `.appimage`, `.deb`, `.rpm`.
Wrapping the macOS build in an `.app` keeps the dmg name unchanged, so no
pattern changes are needed.

Once the `.app` ships, the macOS install note can go back to the plain
Typeshala form:

```ts
installInstructions: "xattr -cr '/Applications/10 Mahra.app'",
```

and the comment explaining the current folder workaround can be deleted.

---

## 7. Suggested order

1. Version + license groundwork (section 2).
2. macOS `.app`, icon and dmg staging (section 3) — biggest user-visible win.
3. Windows subsystem/icon/version (section 4).
4. Linux polish (section 5).
5. Cut a release tag, verify every artifact on a clean machine.
6. Update the portfolio's macOS instruction (section 6).

## 8. Verification checklist

- **macOS**: mount the dmg → drag to Applications → launch from Finder.
  `codesign -dv --verbose=4 "/Applications/10 Mahra.app"` shows a signature;
  `plutil -lint` on Info.plist; assets load (no missing text/cards); app still
  runs from the mounted dmg (quarantine case).
- **Windows**: NSIS and MSI both install, no console flash, exe icon and
  version in Properties, uninstall removes everything.
- **Linux**: `dpkg -i` shows a menu entry with the right icon; AppImage runs
  from a clean VM; rpm installs on Fedora.
- **CI**: artifact names still match what the website expects.

## 9. Risks

- An unsigned `.app` downloaded from the internet is still quarantined;
  `xattr` (or right-click → Open) is required until it is notarized. That is
  the same situation Typeshala is in.
- Notarization requires a paid Apple Developer account and CI secrets.
- Spaces in the bundle path (`10 Mahra.app`) must be quoted in every shell
  step and CMake `install` command.
- WiX only accepts an RTF license; the existing `LICENSE.txt` copy workaround
  (`CMakeLists.txt:359-362`) stays.
