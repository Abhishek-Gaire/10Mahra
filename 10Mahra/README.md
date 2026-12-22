# 🎴 Nepali Card Game (C++) — "10" / 10 Mahra (दस)

A dependency-light C++17 implementation documented in the single consolidated
tutorial [`../docs/10Mahra_Cpp_Tutorial.md`](../docs/10Mahra_Cpp_Tutorial.md) (rules,
protocol, code map, build and test).

One binary serves the HTML UI over HTTP, drives it over a hand-rolled WebSocket,
and runs the game authoritatively on the server. Each client only ever sees
**its own seat's cards** and the other seats' card **counts** (#25) — never
another player's hand. Unclaimed seats are filled by the AI; extra connections
are spectators with public events only.

## The game: "10" (दस)

- **Teams:** South (0) + North (2) are Team 0; West (1) + East (3) are Team 1.
- **Two-stage deal:** 5 cards each → the player to the dealer's right (South in
  round 1) picks a trump **suit** → 4 + 4 more cards each (13 total). The picker
  leads the first trick.
- **Play:** follow suit if you can; if void you may play **anything** (trumping
  is optional, and trump may be led at any time). Highest trump wins, else
  highest card of the led suit.
- **Win:** a team that captures **3 tens (10-cards)** wins immediately — the
  round can end before all 13 tricks. All 4 tens is a sweep. A 2–2 split after 13
  tricks is decided by captured cards: the team with more cards (e.g. 40 vs 12)
  wins. With 13 whole tricks the card totals cannot be equal, so normal play
  has no ties (a tie is only a defensive fallback for crafted snapshots).
- **Dealer rotation:** by default 3-tens and card-count wins → clockwise;
  4-tens sweep → anti-clockwise; tie → unchanged. Other modes are selectable in
  Settings.
- **Face-card rule (on by default):** after all 13 cards are dealt, every seat
  — AI included — needs at least one **J/Q/K/A**; otherwise the same dealer
  redeals the round. Toggle it in Settings.
- **No bidding, no points.** The first-to-N **match** target is configurable
  in Settings: first to 4 (default), 8, 12, or unlimited rounds. Every round
  win counts once — a sweep is still one win.

House rules (starting dealer, rotation, tie handling, "hold the suit to name
trump", match target) live in `core/rules.hpp` and are sent to clients in
`settings`; see the tutorial's Customization points section.

## Quick start

```bash
./build.sh                 # downloads nothing; nlohmann/json is vendored
./build/nepali_card_game   # then open http://localhost:8080
```

Options:

```bash
./build/nepali_card_game --port 9000
./build/nepali_card_game --html ui/game.html   # explicit UI path
./build/nepali_card_game --tcp-port 9001        # native TCP link (#29)
./build/nepali_card_game --tcp-port 9001 --table-name "Hari's table"  # #33 UDP discovery
./build/nepali_card_game --snapshot /path/save.json   # #15 save/resume file
./build/nepali_card_game --stats /path/stats.json     # #20 lifetime stats file
```

`curl http://localhost:8080/health` → `{"ok":true}`.

The host prints one `share http://<LAN-IP>:<port>/` line per usable interface
(#12); friends on the same Wi-Fi or hotspot can open that URL or scan the QR
shown on the raylib client's Home screen (`--http-port` sets that URL's port).

### Native raylib client (#28)

The native client is opt-in so the default build stays GL-free:

```bash
cmake -S . -B build-rl -DNEPALI_BUILD_RAYLIB=ON
cmake --build build-rl -j4
ctest --test-dir build-rl --output-on-failure

# Single player — an in-process GameRoom over the loopback transport:
./build-rl/nepali_rl_client --local

# Two devices — start the host's native TCP listener, then connect:
./build-rl/nepali_card_game --tcp-port 8081
./build-rl/nepali_rl_client --host <host-ip> --port 8081
```

raylib **6.2** is vendored in `third_party/raylib` (pinned tag, see
`VENDORED.md`); CMake builds it locally through our own `CMakeLists.txt`, with
no download at configure/build time. That option needs CMake ≥ 3.22 (raylib's
own minimum) and the usual X11/OpenGL dev packages on Linux. `build.sh` and the
default CMake build do not touch raylib, so CI and the simulator remain
dependency-light.

The client renders into a fixed 1280×720 virtual canvas that is scaled and
letterboxed to the window (#22; Android widens it to the display aspect and
centres it, with gesture-bar safe areas still not inset); mouse and touch share
one inverse-transformed pointer mapping with tap/drag-to-play gestures (#21),
and landscape is locked in the Android manifest. It draws cards procedurally —
no image assets — and
mirrors the HTML client's fan, rotated trick area, trump badge, scoreboard and
modal scenes. Host events drive a small tween system (#18): deals, card plays
and trick sweeps fly between poses with easing, all capped to the event's pacing
window and scaled by the speed setting. The full 21-effect sound pack and a
looping 27 s music bed play from assets embedded in the binary (#8), so they
work on Linux, Windows, macOS and Android with no external files; effects scale
with the SFX setting and music with the music setting. The host remains
authoritative: the client only applies the events it receives and sends
commands back.

Nepali text (#38) is drawn from a **pre-rendered atlas** baked offline by
`tools/gen_text_atlas.py` (Pillow/RAQM shaping); the client draws textured quads
and needs no font or shaping engine at runtime. `--atlas PATH` overrides the
sheet location. `--verbose` traces sent commands and applied events.

The browser/WebSocket side (`--port`) and the native TCP side (`--tcp-port`) run
together by default — both feed the same `GameRoom`, so privacy and rules are
identical on both.

## What you get

- Home / Settings / Gameplay scenes with fade-through-black transitions.
- A responsive **fan** for your hand, three hidden AI stacks, and a rotated
  4-seat trick area (North 180°, East −90°, West +90°, South 0°).
- Server-authoritative "10": two-stage deal, trump picker, team tens scoreboard
  and trump badge, instant team-win round-over screen.
- Greedy AI opponents for trump choice and card play.
- Persistent settings (`settings.json` next to the binary): music, SFX,
  speed, language (English / नेपाली).
- Full 21-effect sound pack + looping music, embedded in the binary and
  honoured by both the music and SFX volume settings on every client.
- LAN table discovery (#33): hosts broadcast name + TCP port over UDP; the
  native Join screen lists heard tables and joins one with a tap.
- Heartbeat (#41): proactive WS/TCP ping/pong, 20 s stale-peer timeout handing
  the seat to AI, "Reconnecting…" banners and an informational turn countdown.
- Bluetooth Classic (#35) on Android: host via a fixed RFCOMM UUID or join a
  paired device; the same framed JSON flows through `BluetoothRelayTransport`.
- Reconnect handling: mid-round clients get a redacted state snapshot back;
  a finished or abandoned round normalizes the table back to Home.
- **Round history** (#5) on the Stats screen: the last 20 rounds with winner,
  tens and reason, carried in saves and the reconnect snapshot.
- **Lifetime stats** (#20) in `stats.json`: rounds, team wins, win rate, ties,
  sweeps and match wins, counted by the host and resettable from the UI.
- Optional single-binary mode: `build.sh` embeds the UI into
  `net/embedded_ui.h` and the whole sound pack into `net/embedded_sounds.h`;
  the server falls back to both when `ui/game.html` / `ui/sounds/` are missing.
- Core unit tests and a headless AI-vs-AI simulator (#40) — rules can be
  checked and thousands of games fuzzed without a browser or server.

## Layout

Split into three CMake targets (roadmap #27), with a one-way dependency:
`client → net → core`. `core` has no socket or raylib dependency.

```
10Mahra/
├── build.sh / CMakeLists.txt
├── core/                         lib nepali_core — pure rules, no sockets/raylib
│   ├── card.hpp / deck.hpp       card model + 52-card deck (+ suitFromChar)
│   ├── ai_memory.hpp             #39 public-play memory, inference, snapshots
│   └── game_core.hpp / .cpp      rules, two-stage deal, AI, event batches
├── net/                          lib nepali_net — links core
│   ├── transport.hpp             #36 Transport interface + length-prefix codec
│   ├── game_room.*               host layer: seats, privacy routing, commands
│   ├── loopback_transport.hpp    in-process peers (single-player, tests)
│   ├── tcp_transport.*           native TCP listener (--tcp-port)
│   ├── client_transport.*        #29 native client: network thread + event queue
│   ├── bluetooth_relay_transport.hpp  JNI/RFCOMM byte seam (#35)
│   ├── game_server.*             HTTP + WebSocket adapter over GameRoom
│   ├── net_util.hpp              base64, SHA-1, WebSocket framing
│   ├── discovery.hpp             #33: UDP LAN table discovery (header-only)
│   ├── settings_store.*          settings.json persistence
│   ├── audio_manager.hpp         volume state
│   ├── scene_manager.hpp         fade-out → scene → fade-in events
│   ├── embedded_ui.h             generated by build.sh
│   ├── embedded_sounds.hpp       cross-platform loader for the embedded pack
│   └── embedded_sounds.h         generated by tools/embed_sounds.py
├── client/                       executable — links net (HTTP/WS host binary)
│   ├── main.cpp                  entry point (--port, --tcp-port, --html, --simulate N)
│   └── tcp_client_main.cpp       #29 tiny console native client
├── client_rl/                    #28 native raylib client (GL-free state + renderer)
│   ├── client_state.hpp/.cpp     port of the HTML client's state + apply()
│   ├── net_link.hpp              TCP / loopback / Bluetooth (#35) link seam
│   ├── bluetooth_bridge.hpp      #35: JNI connection-id -> PeerId bridge
│   ├── android_bluetooth.cpp     #35: JNI callbacks from BtHelper.java
│   ├── app.hpp/.cpp              window, virtual canvas, event queue, scenes
│   ├── anim.hpp                  #18 GL-free tween/timeline + easing
│   ├── card_view.hpp/.cpp        fan geometry, hit tests, animation planning
│   ├── px/px_ui.*                the one UI: all scenes, widgets, modals, cards
│   ├── px/px_core.* / px_cards.* CPU rasteriser behind px::Ui
│   ├── i18n.hpp/.cpp             English + Nepali string table
│   ├── input.hpp                 mouse/touch pointer seam (#21)
│   ├── theme.hpp                 palette + virtual resolution
│   ├── text_atlas.hpp/.cpp       #38 shaped-text renderer (sprite atlas)
│   ├── text_atlas_data.hpp       generated string→sprite table
│   ├── sound.hpp/.cpp            #8 full bank, loaded from embedded memory
│   ├── assets/sounds/            legacy four-WAV fallback for no-Python builds
│   ├── names.txt                 name candidates baked into the atlas
│   ├── assets/text_atlas.png     generated shaped glyph sheet
│   └── main.cpp                  CLI (--local, --host, --port, --atlas, --verbose)
├── sim/                          header-only simulator + CLI (links core only)
│   ├── simulator.hpp             headless 4-AI driver, invariants, #17/#39 comparisons
│   └── sim_main.cpp              `nepali_sim [games]`
├── tests/                        doctest unit tests
│   ├── test_game_core.cpp        rules (links core only)
│   ├── test_transport.cpp        #36 transports + room privacy (links net)
│   ├── test_client_transport.cpp #29 client<->server framing, privacy (links net)
│   ├── test_client_state.cpp     #28 client state port + real-host replay (links net)
│   ├── test_anim.cpp             #18 easing / tween maths (header-only)
│   └── test_ai_memory.cpp        #39 void/tens/inference + snapshot round-trip
├── third_party/                  nlohmann/json + doctest + raylib 6.2 (vendored)
│   └── raylib/                   tag-6.2 sources, built only by -DNEPALI_BUILD_RAYLIB=ON
├── ui/game.html                  scenes, CSS, hand layout, game client
├── ui/sounds/                    21 effects + music loop (sfx/, music/)
├── tools/embed_html.py / embed_sounds.py / gen_text_atlas.py / gen_sounds.py
│                                 # UI/sounds embedding + #38 + #8 generators
└── scripts/ smoke_test.py, privacy_test.py   # integration / privacy checks
```

> `settings_store`, `audio_manager` and `scene_manager` stay owned by `GameRoom`
> (in `net/`) — the host still owns the rules, settings and fade events. The
> raylib client keeps only a read-only `ClientState` view of those events in
> `client_rl/client_state.hpp`.

## Transports (#36)

`Transport` is the only seam that knows how bytes arrive. `GameRoom` owns the
`GameSession`, peer↔seat mapping and all event routing; a transport just moves
JSON and reports peer lifecycle. Callbacks only enqueue events — the host
thread drains them in `GameRoom::pump()`, so `GameSession` is never touched
from a socket/JNI thread.

| Transport | Wire format | Role |
|---|---|---|
| `GameServer` (WebSocket) | RFC 6455 text frames | browser clients, `/health` and static UI |
| `TcpTransport` | 4-byte length + UTF-8 JSON | server-side native TCP listener, `--tcp-port N` (#29) |
| `ClientTransport` | same framing, client side | native client: network thread → thread-safe event queue (#29) |
| `BluetoothRelayTransport` | same framing over a byte sink | JNI/RFCOMM bridge for Android (#35) |
| `LoopbackTransport` | in-process | single-player host and unit tests |

Every private event (`deal_part`) is routed by `GameRoom::emit()` to exactly
the peer bound to that seat; spectators get none. A socket that has upgraded
but whose `welcome` is still queued receives no broadcasts.

### Native TCP client (#29)

`ClientTransport` is the client half of the framing codec. It connects in a
background thread using a non-blocking socket, parses length-prefixed JSON and
pushes `Connected` / `Message` / `Disconnected` events into a queue. The app
(or future raylib render loop) calls `drainEvents()` once per frame and `send()`
to talk to the host — no socket call ever blocks the UI thread. It deliberately
has no peer ids or `broadcast` (a client has one peer: the host); both sides
share `encodeFrame` / `decodeFrames` from `transport.hpp`.

To try it without a UI, start a host with `--tcp-port` and run the console
client. Type one JSON message per line; received events are printed as-is:

```bash
./build/nepali_card_game --tcp-port 9001
# in another terminal:
./build/nepali_tcp_client --port 9001
{"type":"start_game"}
```

## Protocol (client ↔ server)

Client → server: `join` (`seat: 0..3`), `start_game`, `pick_trump`
(`suit: "S"|"H"|"D"|"C"`), `next_round`, `play_card`, `goto_scene`,
`confirm_leave`, `set_setting`, `reset_settings`.

Server → client: `welcome` (with your `seat`, `-1` = spectator), `joined`,
`seats` (who holds each seat), **`deal_part` (5 or 13 cards — only that
seat's, routed privately; `counts` for everyone else)**, `trump_picked`,
`play_start`, `card_played`, `trick_complete` (with per-team tens and captured
cards), `trick_clear`, `round_over`, `error`, plus the scene, settings and
transition events. `pick_trump`/`play_card` are rejected unless the sender's
seat is the current picker/turn.

## Tests

`./build.sh` produces seven binaries: `nepali_card_game`, `nepali_sim`,
`nepali_core_tests`, `nepali_net_tests`, `nepali_host_qr_tests`,
`nepali_tcp_client` and `nepali_client_transport_tests`. CMake registers ten
`ctest` suites; headless extras include `client_state_tests` (GL-free protocol
port), `host_qr_tests` (#12 address discovery + QR), `anim_tests` (#18 easing)
and `ai_memory_tests` (#39 inference).

```bash
./build.sh
./build/nepali_core_tests            # doctest: rules, snapshots, reconnect privacy
./build/nepali_net_tests             # doctest: framing, loopback, routing, save/resume
./build/nepali_host_qr_tests         # doctest: LAN address discovery + QR encoder
./build/nepali_client_transport_tests # 4 cases: real TCP client<->server round-trip
cmake -S . -B build-rl -DNEPALI_BUILD_RAYLIB=ON && ctest --test-dir build-rl
./build/nepali_sim 10000             # fuzz 10,000 rounds, print win rates
./build/nepali_card_game --simulate 500   # same simulator via the main binary
```

### IDE / clangd

The repo-root `compile_flags.txt` carries the include paths for every source
tree, including `client_rl/` and the vendored `third_party/raylib/src`, so
clangd (VS Code's C/C++ language server) resolves nlohmann/json, doctest,
`raylib.h` and the generated `text_atlas_data.hpp` with no extra configuration.
If your editor prefers a `compile_commands.json` from a CMake build, generate
one with `cmake -S 10Mahra -B build-cmake -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
-DNEPALI_BUILD_RAYLIB=ON` — the raylib include dir is only present when that
option is on. Restart/reindex clangd after changing either config.

The simulator drives seat 0 with the AI too (`GameSession::playAiTurn`), and
checks after every event: 52 cards conserved (hands + deck + trick + captured
pile), legal cards, deterministic trick winners, tens credited to the winner's
team, `tens ≤ 4`, trick/capture totals, round-over reason and dealer rotation.
It is a baseline for the AI changes in #16/#17/#39.

With the server running, the original integration test still works:

```bash
./build/nepali_card_game
python3 scripts/smoke_test.py 8080     # one client (auto-seat 0), 6 rounds
python3 scripts/privacy_test.py 8080   # 4 players + spectator, no hand leaks
```

The privacy test joins four clients, starts a game, and asserts each `deal_part`
contains only that seat's cards (5 then 13), that the four hands are disjoint
and cover all 52 cards, that the spectator receives no hand, and that a client
cannot pick or play for another seat.

`smoke_test.py` performs the WebSocket handshake (and verifies `Sec-WebSocket-Accept`),
checks the settings round-trip, rejects an invalid trump suit, an illegal card
and an out-of-turn pick, then plays 6 rounds — verifying the 5→13 card deal,
trump picking (human and AI), follow-suit legality, tens accounting, captured
card totals, immediate round stop at 3 tens, dealer rotation and tie rules.

## Where the rules live

All "10" decisions are in `core/game_core.cpp`, in three seams:

- `pickTrump()` / `cardPlayable()` — trump selection, follow suit, void → any
- `resolveTrick()` — highest trump, else highest of the led suit; tens to the
  trick winner's **team**
- `decideRound()` / `finishRound()` — 3/4 tens win, 2–2 card-count tiebreak,
  tie handling, dealer rotation, match wins

Configurable values (not hardcoded decisions) live in `core/rules.hpp` and are
applied to `GameSession` before `newGame()`; the first-to-N match state
(`matchWins_`, `matchOver_`) also lives in `GameSession` and is saved in the
#15 snapshot.

The UI mirrors legality in `playableCards()` inside `ui/game.html` for instant
feedback (the server remains the authority). All three seams are covered by
`tests/test_game_core.cpp` and fuzzed by `sim/simulator.hpp`.

## Notes

- Dealer-rotation direction and the starting dealer are configurable in
  Settings (`Rules`); the defaults reproduce the original village rule.
- Server is bound to `INADDR_ANY`; it is a local/LAN game, not hardened for the
  public internet.
- `settings.json` is written next to the working directory by design (the
  `PlayerPrefs` analogue).
