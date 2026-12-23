#!/usr/bin/env bash
# Build the single-player Instant Games bundle: wasm host + HTML shell + assets.
set -euo pipefail
cd "$(dirname "$0")/.."            # -> 10Mahra/

if ! command -v em++ >/dev/null 2>&1; then
    echo "em++ not found: install the Emscripten SDK first (see docs/STAGE1_INSTANT_GAMES_README.md)" >&2
    exit 1
fi

OUT=dist/instant
mkdir -p "$OUT"

em++ -std=c++17 -O2 \
  -fexceptions \
  --no-entry \
  -Ithird_party -Icore -Inet \
  core/game_core.cpp \
  net/game_room.cpp \
  net/settings_store.cpp \
  web/wasm_host.cpp \
  -o "$OUT/game.js" \
  -sMODULARIZE=1 -sEXPORT_NAME=createHost \
  -sALLOW_MEMORY_GROWTH=1 \
  -sEXPORTED_RUNTIME_METHODS=cwrap,FS,UTF8ToString \
  -sEXPORTED_FUNCTIONS=_host_start,_host_send,_host_pump,_host_next,_host_stop,_malloc,_free \
  -sFILESYSTEM=1 \
  -sENVIRONMENT=web

python3 web/make_index.py --out "$OUT/index.html"
cp web/local_socket.js web/fb.js web/fbapp-config.json "$OUT/"
rm -rf "$OUT/cards" "$OUT/sounds"    # avoid stale assets between builds
cp -R ui/cards ui/sounds "$OUT/"     # game.html loads these at runtime
echo "built -> $OUT"
