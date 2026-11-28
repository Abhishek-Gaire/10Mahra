#!/usr/bin/env bash
# build.sh — compile the game server, simulator and core unit tests.
set -euo pipefail
cd "$(dirname "$0")"

mkdir -p build

# Optional: embed the UI for single-binary distribution.
if command -v python3 >/dev/null 2>&1 && [ -f ui/game.html ]; then
    python3 tools/embed_html.py ui/game.html net/embedded_ui.h
fi

# Embed all 21 effects + the music loop so the sounds work in the single
# binary and on Linux / Windows / macOS / Android without external files.
if command -v python3 >/dev/null 2>&1 && [ -d ui/sounds ]; then
    python3 tools/embed_sounds.py ui/sounds net/embedded_sounds.h
fi

# Layering (roadmap #27): client -> net -> core. #40 adds sim/tests on core.
CXXFLAGS="-std=c++17 -O2 -Wall -Wextra -pthread -Ithird_party -Icore -Inet -Iclient -Iclient_rl -Isim"

# Game server / browser UI client (#36: GameServer is a Transport adapter).
g++ $CXXFLAGS -o build/nepali_card_game \
    client/main.cpp core/game_core.cpp net/settings_store.cpp \
    net/game_room.cpp net/tcp_transport.cpp net/game_server.cpp net/host_address.cpp

# Headless AI-vs-AI simulator: ./build/nepali_sim [games]
g++ $CXXFLAGS -o build/nepali_sim \
    sim/sim_main.cpp core/game_core.cpp

# Core unit tests: ./build/nepali_core_tests   (or ctest via CMake)
g++ $CXXFLAGS -o build/nepali_core_tests \
    tests/test_game_core.cpp core/game_core.cpp

# #36: transport/host tests (loopback, room privacy, framing, Bluetooth relay).
g++ $CXXFLAGS -o build/nepali_net_tests \
    tests/test_transport.cpp core/game_core.cpp net/settings_store.cpp \
    net/game_room.cpp net/tcp_transport.cpp net/host_address.cpp

# #12: host address discovery + QR encoder (no raylib / sockets in the QR part).
g++ $CXXFLAGS -o build/nepali_host_qr_tests \
    tests/test_host_qr.cpp net/host_address.cpp

# #29: tiny console native client (length-prefixed JSON over TCP).
g++ $CXXFLAGS -o build/nepali_tcp_client \
    client/tcp_client_main.cpp net/client_transport.cpp

# #29: native TCP client end-to-end tests.
g++ $CXXFLAGS -o build/nepali_client_transport_tests \
    tests/test_client_transport.cpp net/client_transport.cpp net/tcp_transport.cpp

echo "Built build/nepali_card_game, build/nepali_sim, build/nepali_core_tests, build/nepali_net_tests, build/nepali_host_qr_tests, build/nepali_tcp_client, build/nepali_client_transport_tests"
