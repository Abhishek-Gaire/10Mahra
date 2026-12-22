#!/usr/bin/env bash
# tools/make_appimage.sh — package the raylib client as an AppImage (#48).
#
# Usage: tools/make_appimage.sh [cmake-build-dir] [output.AppImage]
# Needs appimagetool on PATH (or APPIMAGETOOL=/path/to/appimagetool).
# The build dir must contain the raylib client (NEPALI_BUILD_RAYLIB=ON).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD="${1:-${ROOT}/10Mahra/build-rl}"
OUT="${2:-${ROOT}/10mahra-x86_64.AppImage}"
TOOL="${APPIMAGETOOL:-appimagetool}"

if [ ! -x "${BUILD}/nepali_rl_client" ]; then
    echo "missing ${BUILD}/nepali_rl_client (configure with -DNEPALI_BUILD_RAYLIB=ON)" >&2
    exit 1
fi
if ! command -v "${TOOL}" >/dev/null 2>&1; then
    echo "appimagetool not found; set APPIMAGETOOL=/path/to/appimagetool" >&2
    exit 1
fi

APPDIR="$(mktemp -d)"
chmod 755 "${APPDIR}"
trap 'rm -rf "${APPDIR}"' EXIT

install -Dm755 "${BUILD}/nepali_rl_client" "${APPDIR}/usr/bin/nepali_rl_client"
install -d "${APPDIR}/usr/share/10mahra/client_rl"
cp -a "${ROOT}/10Mahra/client_rl/assets" "${APPDIR}/usr/share/10mahra/client_rl/"

install -Dm644 "${ROOT}/assets/icons/linux/icons/hicolor/512x512/apps/nepali-10mahra.png" \
    "${APPDIR}/nepali-10mahra.png"
install -Dm644 "${ROOT}/assets/icons/linux/np.com.abhishekgaire.TenMahra.desktop" \
    "${APPDIR}/usr/share/applications/np.com.abhishekgaire.TenMahra.desktop"
# Leave Exec=nepali_rl_client alone: AppImage integration rewrites it to the
# AppImage path, and AppRun already defaults to --local.
cp "${APPDIR}/usr/share/applications/np.com.abhishekgaire.TenMahra.desktop" "${APPDIR}/np.com.abhishekgaire.TenMahra.desktop"
install -Dm644 "${ROOT}/assets/icons/linux/np.com.abhishekgaire.TenMahra.appdata.xml" \
    "${APPDIR}/usr/share/metainfo/np.com.abhishekgaire.TenMahra.appdata.xml"

cat > "${APPDIR}/AppRun" <<'SH'
#!/bin/sh
HERE="$(dirname "$(readlink -f "$0")")"
if [ "$#" -eq 0 ]; then
    set -- --local
fi
exec "$HERE/usr/bin/nepali_rl_client" "$@"
SH
chmod +x "${APPDIR}/AppRun"

ARCH=x86_64 "${TOOL}" "${APPDIR}" "${OUT}"
echo "wrote ${OUT}"
