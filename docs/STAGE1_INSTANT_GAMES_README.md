# Stage 1 — 10 Mahra as a Facebook / Messenger Instant Game (single-player, no server)

> Status: **built and smoke-tested in a desktop browser; not yet uploaded to Meta.**
> Built with Emscripten 7.0.5 (`em++`) from the repo at v1.1.3 (`c1612ed`).
> Headless-Chrome runs completed full matches on Easy, Normal and Hard,
> including trump picks, 2–2 card-count tiebreaks and the match-over modal, plus
> a landscape phone-viewport pass. Real-device and Facebook/Messenger testing
> are still pending. Every command below is a starting point; items marked
> **VERIFY** depend on Meta's current documentation, which changes often.

## 1. Goal

Ship 10 Mahra to Facebook and Messenger players as an **Instant Game** that:

- runs entirely in the player's browser (no backend you have to host or pay for),
- plays you + 3 AI seats (Easy / Normal / Hard), using the **same C++ rules engine**
  that powers the desktop, Android and server builds,
- is uploaded to Meta, which hosts the bundle for you.

Online play with friends is **Stage 2** (needs a server) and is only sketched in §13.

## 2. What Meta does and does not host

Meta hosts your **static game bundle** (you upload it in the App Dashboard under
*Instant Games → Web Hosting*). Meta does **not** host or run your game server and
does **not** synchronize multiplayer state for you.

- The Instant Games SDK has no built-in real-time multiplayer layer. Meta's docs say
  to use your own backend, or a third-party service such as Photon, Nakama or PlayFab.
- *Rooms Co-Play* puts everyone in a video-call room into the same game *context*,
  but you still implement the networking yourself.
- External network access (WebSockets/HTTP to your own server) requires the
  **Zero Permissions** networking mode, which is also now mandatory for new games.

Consequence: Stage 1 needs no server because the whole game runs locally. Stage 2 will.

## 3. Architecture

Your repo already has the right seam. `client_rl/net_link.hpp` contains `LocalLink`,
which creates a `GameRoom` over a `LoopbackTransport` and calls `pump()` each frame.
The browser build does exactly that, with JavaScript instead of raylib as the "client".

```
┌──────────────────────────── Facebook / Messenger in-app browser ───────────────────────────┐
│                                                                                            │
│  index.html (ui/game.html, adapted)                                                        │
│      │  net.send(obj) / onmessage(JSON)         FBInstant SDK (name, data, share)          │
│      ▼                                                │                                    │
│  local_socket.js  ── WebSocket-shaped shim ───────────┘                                    │
│      │  host_send(json) / host_next()                                                      │
│      ▼                                                                                     │
│  game.wasm  = core/game_core.cpp + net/game_room.cpp + LoopbackTransport + wasm_host.cpp   │
│      (rules, AI, scenes, settings, stats — all server-authoritative logic, in-process)     │
└────────────────────────────────────────────────────────────────────────────────────────────┘
```

Why this is the least-risk route:

- **No rules rewrite.** `core/` is ~1.6k lines of plain C++17 (`<random>`, `<vector>`,
  `nlohmann/json`), with no sockets or UI. `GameRoom` is driven by `pump()`, so it can
  run single-threaded.
- **The protocol is unchanged.** `game.html` already speaks the host's JSON messages
  (`welcome`, `scene`, `card_played`, `trump_picked`, `round_over`, ...). The shim only
  replaces the transport.
- **The same shim becomes the Stage 2 switch**: later it can return a real `WebSocket`
  instead of the local one.

## 4. Prerequisites

| Need | Notes |
|---|---|
| Emscripten SDK (emsdk) | Version 3.1.x or newer. Install from the official emsdk repo. |
| Facebook developer account + a Facebook App | Add the *Instant Games* product. No fee to publish. |
| A Facebook Page (recommended) | For the game's listing and support contact. |
| Privacy policy URL | Required for app settings/review. |
| Age rating (IARC certificate) | Required in the Instant Games *Audience details* step. |
| A modern browser + a phone with the Facebook/Messenger app | For testing. |

Build tooling already in your repo that still applies: `third_party/nlohmann`,
`tools/embed_html.py` (see §7 for whether you need it).

## 5. Proposed repository changes

```
10Mahra/
├── web/                          # NEW
│   ├── wasm_host.cpp             # C ABI around GameRoom + LoopbackTransport
│   ├── build_wasm.sh             # emcc invocation
│   ├── local_socket.js           # WebSocket-shaped shim over the wasm host
│   ├── fb.js                     # FBInstant init, name, persistence, share
│   ├── make_index.py             # generates index.html from ui/game.html
│   └── fbapp-config.json         # Instant Games bundle config
└── dist/instant/                 # build output (git-ignored) → zipped and uploaded to Meta
```

Nothing in `core/` or `net/` has to change for a working build
(`std::random_device` now builds and runs under Emscripten, verified in the
browser smoke test). `10Mahra/dist/` is already in `.gitignore` with the other
generated outputs.

## 6. Step 1 — the WebAssembly host (`web/wasm_host.cpp`)

This mirrors `LocalLink::start/send/drain` from `client_rl/net_link.hpp`.

```cpp
// web/wasm_host.cpp — in-browser host for the Instant Games build.
#include <emscripten.h>

#include <deque>
#include <memory>
#include <string>
#include <utility>

#include "game_room.hpp"
#include "loopback_transport.hpp"

using namespace nepali;

namespace {
LoopbackTransport wire;
std::unique_ptr<GameRoom> room;
PeerId peer = kInvalidPeer;
std::deque<std::string> outbox;
std::string current;                 // keeps the returned c_str() alive

void collect() {
    for (const auto& s : wire.sent()) outbox.push_back(s.msg.dump());
    wire.clearSent();
}
}  // namespace

extern "C" {

// Call once, after saved files (if any) were written into the virtual FS.
EMSCRIPTEN_KEEPALIVE void host_start(int aiMinMs, int aiMaxMs) {
    // GameRoom registers its handler in its constructor, so create it BEFORE
    // connecting the loopback peer, otherwise `welcome` is lost (same as LocalLink).
    room = std::make_unique<GameRoom>(wire, "snapshot.json", "stats.json");
    room->setAiPacing(aiMinMs, aiMaxMs);          // e.g. 250, 2000
    peer = wire.connect();
    room->pump();
    collect();
}

EMSCRIPTEN_KEEPALIVE void host_send(const char* json) {
    if (!room) return;
    wire.deliverText(peer, json);
    room->pump();
    collect();
}

// Call every animation frame / 50 ms so paced AI deadlines fire.
EMSCRIPTEN_KEEPALIVE void host_pump() {
    if (!room) return;
    room->pump();
    collect();
}

// Returns the next outbound JSON message, or "" when the queue is empty.
EMSCRIPTEN_KEEPALIVE const char* host_next() {
    if (outbox.empty()) { current.clear(); return current.c_str(); }
    current = std::move(outbox.front());
    outbox.pop_front();
    return current.c_str();
}

EMSCRIPTEN_KEEPALIVE void host_stop() {
    if (room) {
        wire.disconnect(peer);
        wire.setHandler({});   // room is about to die; drop the dangling handler
    }
    room.reset();
}

}  // extern "C"
```

Notes:

- `GameRoom` uses `std::mutex`. That is fine single-threaded in WebAssembly; you do
  **not** need Emscripten pthreads (which require SharedArrayBuffer and may be
  unavailable in in-app browsers).
- `LoopbackTransport::heartbeatEnabled()` is `false`, so no ping/pong is needed.
- Human-turn timeouts are **on by default**: 20 s response + 20 s grace. If you do
  nothing, an idle player's seat goes to the AI after ~40 s. Decide explicitly:
  keep the defaults, or pass a large value to disable. `(0, 0)` is not "off" — it
  hands the turn over almost immediately.
- `std::random_device` is constructed by `GameRoom`, `GameSession` and the core
  shuffle. Confirm it works in your Emscripten version; if it aborts or fails to
  link, seed those RNGs from JS or a fixed value. **VERIFY**

## 7. Step 2 — build (`web/build_wasm.sh`)

```bash
#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."            # -> 10Mahra/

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
```

Important flags:

- **`em++`, not `emcc`**: `emcc` is the C driver and does not link the C++
  runtime, so the link fails on `operator new`, `std::random_device` and
  `__resumeException`. The script checks for `em++`.
- **`--no-entry`**: `wasm_host.cpp` defines no `main`; without this the link fails.
- **`-fexceptions`**: `nlohmann/json` throws on bad input. Emscripten disables
  exception catching by default, which would turn a malformed message into a crash.
  If catch blocks are still dropped, add `-sDISABLE_EXCEPTION_CATCHING=0`.
- **No `-pthread`** (see §6).
- Pin the emsdk version: `await createHost()` relies on MODULARIZE returning a
  promise, which differs between Emscripten releases. Built and tested with
  **Emscripten 7.0.5**. **VERIFY**
- Add **`-Oz`** later if bundle size matters (see §11).
- If the link step complains about missing symbols, add whichever `net/*.cpp` the
  error names. The CMake `nepali_net` target shows the full list, but
  `game_server.cpp`, `tcp_transport.cpp`, `client_transport.cpp` and `host_address.cpp`
  are socket code and should **not** be compiled for the web.

Do you need `tools/embed_html.py`? No. That script embeds `ui/game.html` into the
native server binary. The Instant Games bundle ships `index.html` as a normal file.

## 8. Step 3 — adapt the HTML (`web/index.html`)

Start from `ui/game.html` (82 KB, single file). Keep it as the single source and
generate `web/index.html` from it (the same file also feeds the native server's
`net/embedded_ui.h`); a hand-maintained fork will drift. Edits:

1. **Include the SDK and glue before the game script** (see §9 for the SDK URL):
   ```html
   <script src="https://connect.facebook.net/en_US/fbinstant.8.0.js"></script>
   <script src="game.js"></script>
   <script src="local_socket.js"></script>
   <script src="fb.js"></script>
   ```
2. **Use the socket factory when present.** `game.html` now does
   `this.ws = local ? window.makeSocket() : new WebSocket(...)`, so the native
   server keeps its WebSocket and the bundle gets `LocalSocket`; Stage 2 can
   make `makeSocket()` return a real WebSocket. Keep
   `onopen/onmessage/onclose/onerror`; the shim implements them.
3. **Delay start until Facebook is ready.** The boot section calls
   `bootFacebook()` when `makeSocket` exists; `fb.js` connects only after
   `FBInstant.startGameAsync()` resolves (§9). The native server still calls
   `net.connect()` directly.
4. **Remove anything that navigates away or opens external URLs.** Instant Games
   cannot send players to outside pages. Use `FBInstant.shareAsync()` for sharing.
   (As of this review there are no such links in `game.html`, so this is a rule to
   keep, not a change to make.)
5. **Asset paths (done in `game.html`).** Card and sound URLs are relative
   (`cards/...`, `sounds/...`); keep them that way so the bundle works under
   Meta's CDN subpath. `make_index.py` drops the favicon links it does not ship.
6. **Resume (done in `game.html`).** A `welcome.resume` opens the Continue /
   New Game modal; Continue sends `resume_game`, and New Game sends
   `start_game` (which discards the snapshot).

Then bring the HTML up to date with the native client (see §12). Do that **after** the
local-host build works, so you can test each change.

### `web/local_socket.js`

```js
// A tiny stand-in for WebSocket that talks to the wasm host.
let hostPromise = null;

// Start (or reuse) the wasm module early, while Facebook's loading screen is up.
window.prewarmHost = () => hostPromise || (hostPromise = createHost());

class LocalSocket {
  constructor() {
    this.readyState = 0;                 // 0 connecting, 1 open, 3 closed
    this.onopen = this.onmessage = this.onclose = this.onerror = null;
    this._api = null;
    this._host = null;
    this._timer = null;
    this._boot();
  }

  async _boot() {
    try {
      this._host = await window.prewarmHost();           // from game.js
      const api = {
        start: this._host.cwrap('host_start', null, ['number', 'number']),
        send:  this._host.cwrap('host_send',  null, ['string']),
        pump:  this._host.cwrap('host_pump',  null, []),
        next:  this._host.cwrap('host_next',  'string', []),
        stop:  this._host.cwrap('host_stop',  null, []),
      };
      this._api = api;
      await window.fbRestoreFiles(this._host.FS);        // saved settings/stats/game
      api.start(250, 2000);
      this.readyState = 1;
      this.onopen && this.onopen({});
      this._drain();
      this._timer = setInterval(() => {
        api.pump(); this._drain(); this._maybeSave();
      }, 50);
    } catch (e) {
      console.error('host failed to start', e);
      this.onerror && this.onerror(e);
    }
  }

  _drain() {
    for (let m = this._api.next(); m; m = this._api.next())
      this.onmessage && this.onmessage({ data: m });
  }

  _maybeSave() { window.fbScheduleSave && window.fbScheduleSave(this._host.FS); }

  send(text) {
    if (this.readyState !== 1) return;
    this._api.send(text);
    this._drain();
  }

  close() {
    clearInterval(this._timer);
    this._api && this._api.stop();
    this.readyState = 3;
    this.onclose && this.onclose({});
  }
}

window.makeSocket = () => new LocalSocket();
```

For local play, suppress the client's 2 s auto-reconnect on `onclose`; otherwise a
normal shutdown immediately restarts the host. Keep one socket per page and do not
call `stop()` until teardown.

## 9. Step 4 — Facebook integration (`web/fb.js`)

Lifecycle (the SDK must be initialized before the game starts):

```js
async function bootFacebook() {
  // The SDK script defines window.FBInstant even in a plain browser, where
  // initializeAsync() never settles. Only trust it when getPlatform() is set;
  // ?local=1 forces desktop mode.
  if (!FBInstant.getPlatform()) { net.connect(); return; }
  await FBInstant.initializeAsync();
  // Start loading the wasm host now, while the loading screen is up, so
  // setLoadingProgress() reports real progress instead of jumping to 100.
  const hostReady = window.prewarmHost();
  FBInstant.setLoadingProgress(100);    // replace with real load progress
  await FBInstant.startGameAsync();
  await hostReady;
  net.connect();                       // host is ready; open the shim
}
bootFacebook();
```

`web/fb.js` wraps that check in `fbPlatform()` and uses it for every SDK call
(boot, `fbRestoreFiles`, `flushSave`), so a desktop browser never waits on
`initializeAsync()` or `player.getDataAsync()`.

Persistence: the C++ stores use `fstream` with fixed names (`settings.json`,
`snapshot.json`, `stats.json`). In the browser those files live in an in-memory
virtual file system that disappears on reload, so mirror them into the player's
Facebook data:

```js
const FILES = [
  { file: 'settings.json', key: 'settings' },
  { file: 'snapshot.json', key: 'snapshot' },
  { file: 'stats.json',    key: 'stats' },
];
const lastSaved = {};
let saveTimer = null;
let lastFS = null;

window.fbRestoreFiles = async (FS) => {
  const data = await FBInstant.player.getDataAsync(FILES.map((f) => f.key));
  for (const { file, key } of FILES) {
    if (data[key]) {
      FS.writeFile(file, data[key], { encoding: 'utf8' });
      lastSaved[key] = data[key];
    }
  }
};

// The wasm host writes whole files; upload only what changed.
window.fbScheduleSave = (FS) => {
  lastFS = FS;
  if (saveTimer) return;
  saveTimer = setTimeout(async () => {
    saveTimer = null;
    const out = {};
    for (const { file, key } of FILES) {
      try {
        const text = lastFS.readFile(file, { encoding: 'utf8' });
        if (text !== lastSaved[key]) out[key] = text;
      } catch { /* not created yet */ }
    }
    if (!Object.keys(out).length) return;
    try {
      await FBInstant.player.setDataAsync(out);
      Object.assign(lastSaved, out);
    } catch (e) { console.warn('save failed', e); }
  }, 2000);
};
```

`web/fb.js` maps the files to dot-free keys (`settings`, `snapshot`, `stats`) and
flushes pending saves on `FBInstant.onPause` and when the page becomes hidden.
**VERIFY** the per-player data size limit and any rate limits for `setDataAsync`,
and whether `localStorage` is available in the Facebook app webview (the SDK data
API is the documented route, so prefer it).

Nice extras once it works (all through the SDK, never custom login):

- **Player name** → `FBInstant.player.getName()` as the default for the editable name.
- **Share / invite** → `FBInstant.shareAsync()` or `updateAsync()` for "challenge a
  friend" posts (async, e.g. "beat my win streak"). This does not need a server.
- **Pause / quit** handling and the loading-progress callbacks.

### `web/fbapp-config.json`

```json
{
  "instant_games": {
    "platform_version": "RICH_GAMEPLAY",
    "orientation": "LANDSCAPE"
  }
}
```

**VERIFY** the exact accepted fields and values in Meta's *Bundle Configuration* page.
Orientation depends on how you want the table laid out on phones; the native client
rotates the gameplay view (`2c5961c`), which is a hint that portrait needs thought.

## 10. Step 5 — package, test, upload

1. `./web/build_wasm.sh`
2. **Local test first** (before Facebook):
   ```bash
   cd dist/instant && python3 -m http.server 8000
   ```
   Open it in a desktop browser. `fb.js` detects that `FBInstant.getPlatform()`
   is empty outside Facebook and falls back to the in-process host, so no stub is
   needed (`?local=1` forces that mode, `?fast=1` removes AI pacing for automated
   tests). Meta's local test option from the Dashboard is an alternative
   (**VERIFY** current method).
3. **Zip the bundle** with `index.html` and `fbapp-config.json` at the zip root:
   ```bash
   cd dist/instant && zip -r ../10mahra-instant.zip .
   ```
4. In the App Dashboard: *Instant Games → Web Hosting → upload the zip*.
5. Use *Play* / *Share to Messenger* in the Dashboard to test on a real phone, in both
   the Facebook and Messenger apps.
6. Complete the launch checklist in *Instant Games → Launch Status*: details, audience
   (age confirmation + IARC certificate), icons, health-check items.
7. Submit for review.

## 11. Bundle size and performance budget

Instant Games are judged on load time (Meta's docs say top games load in about 2
seconds). Budget accordingly:

| Part | Measured | Action |
|---|---|---|
| `index.html` | 93 KB | Fine. Minify later. |
| `game.wasm` + `game.js` | 630 KB + 69 KB | Built with `-O2`; try `-Oz` if load time suffers. |
| Card art (`ui/cards/`) | 3.5 MB PNG | Required: `game.html` loads `cards/*.png`; resize/compress if load time suffers. |
| Audio (`ui/sounds/`) | 4.1 MB WAV/OGG | Required: 21 effects + music loop. Convert WAVs to OGG/MP3 and lazy-load music after first paint. |
| `dist/10mahra-instant.zip` | 7.1 MB | Everything above, zipped. |
| raylib `client_rl/assets` | 9.7 MB | **Do not** bring these; the HTML has its own assets. |

**VERIFY** Meta's current maximum bundle size and the guidance in their *Game
Performance* page, then measure on a mid-range Android phone over a slow connection.

Call `FBInstant.setLoadingProgress()` honestly during load; fake progress is against
the quality guidelines.

## 12. Bringing `game.html` up to date

`game.html` was last changed on **2026-12-02** before the Instant Games pass; the
native client and server have moved on since. Current status:

| Priority | Item | Where it comes from |
|---|---|---|
| Done | **In-game coach** for first-time players | `client_rl/coach.cpp` behaviour in `game.html`: contextual tips, one auto-hint per decision, End tutorial persisted in `localStorage`, and a guided replay from How to Play. |
| Done | **How to play** scene (#9) | Bilingual six-rule panel plus "Play a guided game", ported from `client_rl/px/px_ui.cpp`. |
| Done | **Game log** modal (#19) | Public events only (trump, plays, trick and round summaries), newest first, bounded to 200. |
| Done | **Themes** (#7): Emerald / Midnight / Crimson | CSS variables mirror `client_rl/theme.hpp`; client-local, never sent to the host. |
| Done | Resume a saved round: `welcome.resume` modal sends `resume_game` | Implemented in `game.html` (see §8). |
| Done | Asset paths: `/cards/` → `cards/`, `SOUND_ROOT` → `sounds/` | Implemented in `game.html`; favicons are stripped by `make_index.py`. |
| Done | Card-count tiebreak in the round modal | Already in `game.html`; `457de66` only changed `client_rl/`. |
| Done | Handle `seats` (lobby occupancy) | Stored in client state; there is no lobby UI yet (needed for Stage 2). |
| Medium | **UI polish for host-side changes**: idle-turn takeover notice, sanitized names | `2c5961c`, `0830a7e` added no new message types; names arrive sanitized in `settings`. |
| Low | **Home screen redesign** | Native-client feature (`d320bbf`); themes are ported, the redesign is not. |
| Skip | QR join, deep links, LAN discovery, Bluetooth, Android safe-area insets, installers | Not applicable to Instant Games. |

The **protocol diff** is done: the HTML handles every type a solo game emits
(`seats` is stored in state; `joined` and `pong` are only replies to messages it
never sends), and `welcome.resume` opens the Continue / New Game modal. The
handled set is `welcome, scene, state, settings, stats, seats, transition,
deal_part, trump_picked, play_start, card_played, trick_complete, trick_clear,
round_over, match_over, hint, error`.

Also remove or hide UI that does not apply: "Host a game / Join by IP", QR screens,
Bluetooth, and anything that links outside Facebook.

## 13. Stage 2 preview — online with friends (needs a server)

When you are ready:

1. Host the existing C++ server (`nepali_card_game`, ~one binary) on a VPS or a platform
   that supports long-lived WebSockets, behind HTTPS (`wss://`).
2. Enable **Zero Permissions** for the app and allow your domain.
3. Make `window.makeSocket()` return `new WebSocket('wss://your-domain/ws')` for
   online play and `LocalSocket` for single-player.
4. Use `FBInstant.player.getSignedPlayerInfoAsync()` to authenticate players to your
   server, and the SDK context/invite features for room links.
5. Harden the server: origin check, rate limits, message size caps, unguessable
   room/seat tokens (your README already says it is not hardened for public exposure).

Your server-authoritative design and per-seat privacy routing already fit this model.

## 14. Risks and open questions

- **Meta policy churn.** Instant Games and the Canvas→Zero Permissions migration are
  actively changing. Re-read Meta's *What's New* page and the quality guidelines before
  submitting.
- **WebAssembly in Meta's webview.** Expected to work (it is a modern WebView), but
  confirm on real iOS and Android devices.
- **Emscripten C++ support.** `std::random_device` and exception catching now build
  and run in the wasm host (verified); `std::mutex` and `fstream` are expected to
  work single-threaded.
- **`setDataAsync` limits** (§9) may constrain how much of `snapshot.json` you can store.
- **Audio autoplay rules.** Start sound after a user tap.
- **Touch UX.** The HTML client has only basic touch handling; test tap targets,
  scrolling and the hint/undo buttons on a phone.
- **Devanagari text.** The HTML uses the browser's own text shaping, which is a point in
  its favor over the raylib atlas. Test both languages.
- **Review and content rules.** No real-money gambling, and the game must meet the
  platform policies and community standards. 10 Mahra, with no betting, should be fine.
- **Licensing.** The repo is GPL-3.0. Shipping a compiled build means you must also
  offer the corresponding source, and your bundle becomes a GPL distribution. Confirm
  this is what you intend before publishing.

## 15. Task checklist

- [x] Install emsdk (Emscripten 7.0.5); compile `core/game_core.cpp` as part of the wasm link
- [x] Smoke-test `std::random_device` and exceptions in wasm
- [x] Add `web/wasm_host.cpp`, `web/build_wasm.sh`, `web/local_socket.js`, `web/fb.js`, `web/make_index.py`
- [x] Get `game.wasm` building with `--no-entry` (needs emsdk)
- [x] Run `game.html` locally against the wasm host in a desktop browser
- [x] Copy `ui/cards` + `ui/sounds` into the bundle and make asset paths relative
- [ ] Decide human-turn timeout behavior (defaults are on)
- [x] Play a full match (Easy / Normal / Hard), including trump pick, tiebreak, match over
- [x] Add `fb.js`: init, start, name, dirty-aware persistence + flush on pause
- [ ] Wire real loading progress into `FBInstant.setLoadingProgress()`
- [x] Handle `welcome.resume` + `resume_game`
- [x] Port the contextual coach tips into the HTML (guided step-through still pending)
- [ ] Mobile pass: audio start still open (landscape 844×390 layout and tap targets verified headless)
- [ ] Measure load time on a mid-range phone (bundle size measured: 7.1 MB zipped)
- [ ] Create the Facebook App, add Instant Games, enable Zero Permissions
- [ ] Upload bundle, test in Facebook and Messenger apps
- [ ] Fill launch checklist (icons, audience / IARC, privacy URL) and submit for review
- [ ] Decide on Stage 2 hosting
