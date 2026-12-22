# AGENTS.md — working in this repository

## What this is

A dependency-light C++17 implementation of **"10" / 10 Mahra (दस)**, a Nepali
four-player trick-taking game. One binary serves an HTML/JS client over plain
HTTP + a hand-rolled WebSocket and runs the game authoritatively on the server.

- Game-specific docs live in [`docs/10Mahra_Cpp_Tutorial.md`](docs/10Mahra_Cpp_Tutorial.md)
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
- The first-to-N match target (#13) is selected in Settings
  (`Rules.matchTarget`, default `4`; presets `4`, `8`, `12`, and `0` =
  unlimited rounds). Each round win adds **one** match win — a 4-ten sweep is
  still one, not two.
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

The native raylib client is opt-in:

```bash
cmake -S . -B build-rl -DNEPALI_BUILD_RAYLIB=ON      # from 10Mahra/; raylib 6.2 is vendored
cmake --build build-rl -j"$(nproc)"
ctest --test-dir build-rl --output-on-failure
```

If a very new CMake (4.x) rejects the vendored projects with a "compatibility
with CMake < 3.5 has been removed" error, add `-DCMAKE_POLICY_VERSION_MINIMUM=3.5`.
Rebuild `build-rl` after any change under `core/` or `net/`: `--local` links
them in-process, so a stale binary tests the old rules.

## Driving the native raylib client (GUI verification)

Use this to check that a change works in the real client, not just in unit
tests. It runs the client in a **private, invisible X display**, so the agent
never touches the developer's real mouse or desktop.

### Dev machine notes (Arch Linux, KDE Plasma on Wayland)

- `xdotool` only controls X11 windows. On the real Wayland session it cannot
  click native windows, so **never aim `xdotool` or screenshots at the real
  desktop**. Always use the `Xvfb` display from `scripts/rl_drive.sh`.
- Needed packages: `xorg-server-xvfb`, `mesa` (software OpenGL), `xdotool`,
  `imagemagick` (`import` for screenshots), `tesseract` (optional OCR).
  `sudo pacman -S --needed xorg-server-xvfb mesa xdotool imagemagick tesseract`.
  The raylib client is vendored, so the `raylib` package is not needed.
- Not installed and not needed: `ydotool`, `wtype`, `maim`, `grim`, `Xephyr`.
- `tesseract` has no `eng.traineddata` on the dev machine, so `rl_ocr` does not
  work yet. Fix with `sudo pacman -S --needed tesseract-data-eng`. Until then, read
  screenshots directly with a vision-capable model.
- Port `9001` may already be taken by another process; use a different
  `--tcp-port` (for example `9002`) for any test server. The client's own
  `--local` mode needs no port.
- The Python `websockets` module is not installed. Check whether a script really
  needs it before installing (`grep -n "^import\|^from" scripts/*.py`).
- Models available through opencode: `opencode/nemotron-3.5-super-vl-free` is
  the only vision-capable one; `ollama/glm-ocr` reads text only; the DeepSeek
  models are text-only, so pair them with `rl_ocr` and the event log. The
  opencode config is `~/.config/opencode/opencode.jsonc` (default permissions).

### Helper script

`scripts/rl_drive.sh` provides these shell functions (source it, don't execute):

| Function | Purpose |
|---|---|
| `rl_start` | start `Xvfb :99` (1280×720×24) and symlink `client_rl/` into the scratch dir (the client loads fonts relative to its cwd) |
| `rl_launch [args]` | run `build-rl/nepali_rl_client --local --verbose` in the scratch dir, wait for the window |
| `rl_shot [file]` | screenshot the whole display (default `/tmp/rl_run/frame.png`) |
| `rl_click X Y` | move, then press, hold 0.12 s, release at pixel X,Y (an instant click is dropped, see below) |
| `rl_key KEY…` | `xdotool key` |
| `rl_win` | print the client window geometry |
| `rl_ocr` | screenshot, then OCR the text (needs `tesseract-data-eng`) |
| `rl_events [N]` | last N `SEND`/`EV` lines from the client log |
| `rl_count TYPE` | how many `EV TYPE` events were logged |
| `rl_verify` | PASS/FAIL from the event log |
| `rl_stop` | kill the client and Xvfb; the fallback `pkill` is anchored (`^Xvfb :99`) |

Status: run end to end on the dev machine. The first run found three bugs, now
fixed in the live file (see the next list). `scripts/rl_drive.sh` was untracked
at that point, so those fixes are not in `git diff`: `git add scripts/rl_drive.sh`
and commit it so the fixes are not lost.

Bugs found by the first run, and why they matter when you change the helper:

- **Fonts load relative to the current directory.** Launching from an empty
  scratch dir left the font table empty and `px::shape()` asserted
  (`stl_vector.h:1253`). `rl_start` therefore symlinks `client_rl/` into the
  scratch dir. Don't launch the client from a directory without it.
- **A press must last several frames.** `PointerTracker` derives "pressed" from
  the button-down transition between frames, so an instantaneous press+release
  (`xdotool click 1`) is silently dropped. `rl_click` holds the button for
  0.12 s.
- **Never use an unanchored `pkill -f`.** `pkill -f "Xvfb :99"` matched the
  calling shell's own command line (which mentioned the display) and killed the
  agent's shell. `rl_stop` anchors the pattern with `^Xvfb :99`.

```bash
cd 10Mahra
source scripts/rl_drive.sh
rl_start && rl_launch && sleep 2
rl_win; rl_shot; rl_ocr | head -20; rl_events
rl_stop
```

### Facts about the client that matter for driving it

- Window title is `10 Mahra`. Default window is 1280×720 and the UI is authored
  in a fixed 1280×720 design space (`theme.hpp`). With the display and window
  both 1280×720 and no window manager, window origin is 0,0 and **screenshot
  pixels equal click coordinates**. A wider window grows the canvas and centres
  the design space (`layout.hpp`), so keep the size fixed for scripted runs.
- `--local` runs an in-process `GameRoom` with the AI on the other seats.
  `--host H --port N` connects to a server started with `--tcp-port N`.
- `--verbose` prints `SEND {json}` (commands) and `EV <type>` (applied events) to
  stderr. **Verify behaviour from this log, not from pixels.** Events appear after
  the client's animation delays (`delayFor()`), so wait or poll rather than read
  the log immediately after a click.
- `--local` writes `snapshot.json`, `stats.json` (and settings) into the current
  directory, and loads fonts/assets relative to it. `rl_launch` runs from
  `/tmp/rl_run` (with `client_rl/` symlinked in by `rl_start`) so the repo stays
  clean and the assets still resolve.
- The pointer's "pressed" state is the button-down transition between frames, so
  a click must be held for several frames (`rl_click` does this).
- Click targets are px hit ids handled in `px_hits.cpp`: `btn-play`,
  `btn-start` (lobby), `btn-lobby-back`, `btn-settings`, `btn-stats`,
  `btn-howto`, `btn-host` (LAN address / QR screen), `btn-back`,
  `btn-stats-back`, `btn-howto-back`, `btn-hint`,
  `btn-leave` (then `btn-leave-yes` / `btn-leave-no`), `btn-log`,
  `btn-log-close`, `trump-btn` (four suit buttons), `btn-again`, `btn-home`,
  `btn-match-home`, `btn-newmatch`, `btn-reset`, `btn-reset-stats`. Cards in the
  hand fan are hit-tested separately in `card_view.cpp` (rotation-aware, padded).
- Keyboard and gamepad navigation exist (#6: focus outline, `activatePxHit`), and
  Backspace edits text fields. Read `client_rl/input.hpp` for the bindings; prefer
  keys over pixel clicks where they cover the action.
- The modal log (#19) captures input while open: close it (`btn-log-close`)
  before clicking cards underneath.

### Pass criteria for a scripted run

`rl_verify` reports PASS only if the log contains at least one each of
`deal_part`, `trump_picked`, `play_start`, `card_played` and `trick_complete`,
and none of `EV error`, `Assertion`, `Segmentation`, `terminate called`. For a
rule change, also run `nepali_sim 10000` and `nepali_core_tests`: a GUI run
proves the client path works, not that the rules are right.

### Running it with opencode

```bash
opencode run -m opencode/nemotron-3.5-super-vl-free \
 "Read AGENTS.md and scripts/rl_drive.sh, then source the script. Run rl_start, rl_launch, rl_shot, and find the Play button. Use rl_click, then rl_shot and rl_events after every action. Goal: start a game, pick trump, and play until 3 tricks are complete. Finish with rl_verify and rl_stop. Do not edit source files. Report PASS or FAIL with the rl_verify output."
```

Always end with `rl_stop` so no `Xvfb` or client process is left running. Pixel
guessing by a vision model is unreliable; if clicks miss, read the hit
rectangles from `px/px_ui.cpp` or add a `--verbose` line that prints each hit
id with its rectangle, and click by those coordinates.

## Measuring AI changes

Any change to `chooseAiCardFor()`, `chooseAiTrump()` or `AiMemory` needs data,
not intuition.

- Run `./build/nepali_sim 10000` for the invariants, and add tests in
  `tests/test_game_core.cpp` for each new decision rule.
- `nepali_sim difficulty` and `nepali_sim smart` use one global difficulty, so
  both teams play the same policy and cannot show which level is stronger.
  Strength needs a **mixed-team paired match**: Hard on one pair, the baseline on
  the other, the same deals replayed with the pairs swapped.
- Such a runner (`nepali_sim match <games> <seed> <candDiff> <candFlags>
  <baseDiff> <baseFlags>`, per-seat difficulty, deterministic AI seed) is
  described and supplied as a patch in `HARD_AI_OPTIMIZATION.md`. It is **not
  merged yet**. Until it is, say so rather than quoting its numbers.
- Report win rate with a 95% interval; at about 35–50% win rate and 10,000 games
  the standard error is roughly 0.5 points, so a 1-point gain needs tens of
  thousands of paired games.
- Remember the 2–2 rule above: a trick with no ten in it is still worth 4 cards,
  so rules that avoid winning tricks can lose strength.

## Conventions

- Keep changes small and scoped; prefer editing the existing files and seams
  (`pickTrump()`, `cardPlayable()`, `resolveTrick()`, `finishRound()`).
- Add or update tests in `tests/test_game_core.cpp` and invariants in
  `sim/simulator.hpp` when rules change; transport/host changes belong in
  `tests/test_transport.cpp`.
- New bearers (Bluetooth/JNI, raylib client) implement `Transport` and feed
  `GameRoom`; do not duplicate seat routing or session calls in the adapter.
- Generated/runtime files (`build/`, `build-rl/`, `net/embedded_ui.h`,
  `settings.json`) and `*.pdf` / design drafts are intentionally ignored — don't
  force-add them unless asked.
- Server binds `INADDR_ANY` and is meant for local/LAN play, not the public
  internet. Don't treat it as hardened against hostile clients.
