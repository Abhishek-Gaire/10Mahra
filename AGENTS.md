# AGENTS.md — working in this repository

## What this is

A dependency-light C++17 implementation of **"10" / 10 Mahra (दस)**, a Nepali
four-player trick-taking game. One binary serves an HTML/JS client over plain
HTTP + a hand-rolled WebSocket and runs the game authoritatively on the server.

- Game-specific docs live in [`10Mahra_Cpp_Tutorial.md`](10Mahra_Cpp_Tutorial.md)
  (rules, protocol, code map, build/test, pitfalls). Project overview and layout
  live in [`10Mahra/README.md`](10Mahra/README.md).
- **When docs and code disagree, `10Mahra/core/` wins.** Update the tutorial if
  you change rules; do not change code to match stale prose.

## Layout and layering

`10Mahra/` keeps the dependency one-way; CMake also builds the opt-in raylib
client, tests, the simulator and demo targets:

```
client / client_rl → net → core
```

- `core/` — pure rules and AI (`card.hpp`, `deck.hpp`, `game_core.*`). No
  sockets, no raylib, no UI. Keep it that way; unit tests and the simulator
  link only this target.
- `net/` — `Transport` interface (#36) with TCP, Bluetooth-relay and loopback
  implementations, plus `GameRoom` (host/seat/privacy routing) and the
  HTTP/WebSocket bridge. Depends on `core`. Transport callbacks only enqueue;
  `GameRoom::pump()` processes them serially. `net/` also holds the small
  stores for settings, #15 snapshots and #20 lifetime stats.
- `client/` — HTTP/WS + TCP host bootstrap (`main.cpp`, `tcp_client_main.cpp`);
  the native raylib client and its scenes live in `client_rl/` (px renderer).
- `sim/` — header-only AI-vs-AI driver + CLI; links `core` only.
- `tests/` — `test_game_core.cpp` links `core` only; `test_transport.cpp` links
  `net` and covers framing, loopback and privacy routing.
- `third_party/` — vendored `nlohmann/json` and `doctest`. **Never download
  dependencies at build time.**
- `ui/game.html` — markup, styles and the browser game client. It mirrors
  legality locally for responsiveness, but the server is the authority.

## Rules to preserve

- Teams: South (0) + North (2) vs West (1) + East (3).
- Two-stage deal: 5 cards each → player to the dealer's right picks any trump
  suit → 8 more each (13 total). The picker leads trick 1.
- Follow suit if able; if void, **any** card may be played (trumping optional,
  trump may be led at any time). Highest trump wins, else highest of led suit.
- A team capturing **3 tens (10-cards)** wins immediately; 4 tens is a sweep;
  a **2–2 split after 13 tricks is decided by captured cards** (`teamCards`):
  e.g. 40 cards vs 12 wins for the 40-card side with reason `card_count`.
  13 whole tricks split as `4k` vs `4(13−k)` can never be equal, so normal play
  has no ties; `tie` is only a defensive fallback for crafted snapshots.
- House rules are values in `core/rules.hpp` (`Rules`), set before `newGame()`
  and delivered in `settings`. Defaults preserve the original game: starting
  dealer East (3), `House` rotation (3 tens → +1, sweep → −1), ties keep the
  dealer, and any suit may be named as trump. Don't change the defaults
  silently; opt-in alternatives are `Clockwise`/`AntiClockwise`/`None`
  rotation, `RotateDealer` on ties and `mustHoldTrumpSuit`.
- Face-card rule (`Rules.requireFaceCard`, **on by default**): after the full
  13-card deal every seat — AI included — must hold at least one J/Q/K/A;
  otherwise the same round is redealt by the same dealer (bounded retries).
- A **first-to-N match** is opt-in (#13): the player picks the round target
  before play (`Rules.matchTarget`, default `0` = independent rounds). Each
  round win adds **one** match win — a 4-ten sweep is still one, not two.
- There is **no bidding, no points, no fixed trump and no
  must-trump-when-void** — those were Callbreak and were removed. Do not
  reintroduce them.

## Privacy invariant (#25)

Each client receives **only its own seat's cards** (`deal_part.you`) and the
other seats' **counts**. Spectators receive no hand. `pick_trump` / `play_card`
must be rejected unless the sender owns the current picker/turn seat.
`GameRoom::emit()` is the single routing point (`deal_part` → one seat,
everything else → broadcast); all transports go through it.
`scripts/privacy_test.py` and `tests/test_transport.cpp` enforce this; never
broadcast another seat's hand, and never let an unregistered socket receive
events ahead of its `welcome`.

## Build and test

Run from `10Mahra/`:

```bash
./build.sh                            # g++ -std=c++17 -O2 -Wall -Wextra; no downloads
./build/nepali_card_game              # http://localhost:8080  (--port, --html, --simulate N)
./build/nepali_core_tests             # doctest cases (core only)
./build/nepali_net_tests              # transport/room tests (#36)
./build/nepali_sim 10000              # fuzz rounds + invariant checks
python3 scripts/smoke_test.py 8080    # needs a running server
python3 scripts/privacy_test.py 8080
```

`--tcp-port N` additionally starts the native length-prefixed-JSON listener
(#29) through the same `GameRoom`; `--port N` stays the browser/WebSocket side.

CMake equivalent: `cmake -S 10Mahra -B build-cmake && cmake --build build-cmake
&& ctest --test-dir build-cmake`. `build.sh` regenerates
`net/embedded_ui.h` from `ui/game.html`; if you edit the UI, rebuild before
testing the single-binary fallback.

## Conventions

- Keep changes small and scoped; prefer editing the existing files and seams
  (`pickTrump()`, `cardPlayable()`, `resolveTrick()`, `finishRound()`).
- Add or update tests in `tests/test_game_core.cpp` and invariants in
  `sim/simulator.hpp` when rules change; transport/host changes belong in
  `tests/test_transport.cpp`.
- New bearers (Bluetooth/JNI, raylib client) implement `Transport` and feed
  `GameRoom`; do not duplicate seat routing or session calls in the adapter.
- Generated/runtime files (`build/`, `net/embedded_ui.h`, `settings.json`) and
  `*.pdf` / design drafts are intentionally ignored — don't force-add them
  unless asked.
- Server binds `INADDR_ANY` and is meant for local/LAN play, not the public
  internet. Don't treat it as hardened against hostile clients.
