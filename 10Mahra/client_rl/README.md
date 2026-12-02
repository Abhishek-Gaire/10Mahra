# client_rl — native raylib client (roadmap #28)

This folder is the native client. It talks to the same authoritative host as
`ui/game.html`, using the length-prefixed JSON protocol from #29. Nothing here
decides rules: `GameRoom` in `net/` still owns the session, seats, privacy
routing, settings and stats.

## Build / run

```bash
cmake -S .. -B ../build-rl -DNEPALI_BUILD_RAYLIB=ON
cmake --build ../build-rl -j4
ctest --test-dir ../build-rl --output-on-failure

../build-rl/nepali_rl_client --local          # in-process host (single player)
../build-rl/nepali_rl_client --host IP --port 8081   # host started with --tcp-port 8081
```

Raylib 6.2 is vendored in `../third_party/raylib` and built by the top-level
CMake only when `NEPALI_BUILD_RAYLIB=ON`. The default `build.sh` build has no GL
dependency and does not change.

## UI: the px renderer

All scenes are drawn by the pixel-faithful renderer ported from
`ui/game.html`. It is the only raylib UI — there is no legacy widget UI and no
`--px-ui` flag. The game logic, host protocol, privacy routing, sounds,
animations, keyboard/gamepad input and themes are unchanged; drawing and hit
rectangles come entirely from `px/`.

- `px/px_core.*` — CPU rasteriser (gradients, shadows, SVG paths, `stb_truetype`
  text, texture cache). Needs the pinned TTFs in `assets/fonts/`.
- `px/px_cards.*` — loads the supplied PNG faces/backs from `assets/cards/`
  and rasterizes them into the existing cached card canvases.
- `px/px_ui.*` — all scenes (including #9's bilingual `howto` rules scene),
  modals, toast, status dot and the `hits` list.
- `px_bridge.*` — maps `ClientState` + app-owned fields onto `px::UiState`,
  including the `#18` card-pose seam so tweens keep running.
- `px_hits.*` — maps px hit IDs to host commands; no game rules live here.
- `px_text_bridge.*` — routes Devanagari through the `#38` RAQM text atlas so
  Nepali stays correctly shaped; Latin keeps stb's pixel-exact metrics.

Assets: `assets/cards/` (52 faces plus the back), `assets/fonts/` (8 TTFs,
4.1 MB) and `assets/emoji_*.png`. Gradle packs
the whole `client_rl/assets/` tree into the APK; desktop and phone both use the
same px UI.

Verification utilities (both built with `-DNEPALI_BUILD_RAYLIB=ON`):

```bash
./build-rl/nepali_pixel_demo out client_rl/assets/fonts client_rl/assets
./build-rl/nepali_px_i18n_demo out.png client_rl/assets/fonts [midnight]
./build-rl/nepali_px_howto_demo out client_rl/assets/fonts   # #9: howto_en.png + howto_ne.png
ctest --test-dir build-rl                  # px bridge + hits tests included
```

Known limits: the modal backdrop is dimmed but not blurred (`px::Ui::draw()`
is used instead of the shader-based `render()`), and a few wood-button colours
are themeable but the wood grain itself is fixed. Android build steps live in
`../../android/README.md`.

## Layering

- `client_state.hpp/.cpp` — pure port of the browser client's `state` +
  `apply()`. No raylib, no sockets: the tests replay real `GameRoom` events
  through it (`tests/test_client_state.cpp`). Privacy is enforced by checking
  the `seat` on private events before applying them.
- `net_link.hpp` — `TcpLink` wraps `ClientTransport`; `LocalLink` owns an
  in-process `GameRoom` over `LoopbackTransport`. Both expose
  `start/stop/connected/send/drain`, so scenes never know where the host lives.
- `app.hpp/.cpp` — window, fixed 1280×720 `RenderTexture`, pointer mapping,
  timed event queue (`delayFor()` mirrors the HTML delays) and one px scene
  draw/input call per frame. It captures table poses before each event and
  hands them to the tween planner. Only the network thread touches a socket.
- `anim.hpp` — #18: GL-free tween/timeline (easing, shortest-path rotation,
  face-up/down flip). Headless maths tests live in `tests/test_anim.cpp`.
- `card_view.hpp/.cpp` — draw-free geometry: overlap fan, rotated trick slots,
  `tablePoses()` and `planAnimations()` (deal, card play, trick sweep), plus
  rotation-aware padded hit-testing (#21) and the keyboard card focus outline
  (#6). The px renderer draws those poses and cards.
- `anim.hpp` also carries #47's `flipScale()`: a card changing face during a
  tween is squashed to edge-on at the halfway point, which `px_ui.cpp` draws as
  a 3D-style flip. `px/fx.hpp` is the GL-free emitter/integrator for sweep dust,
  captured-ten sparks and round-win confetti; `App` spawns bursts from the same
  public events that drive sounds and ticks them alongside the tween timeline.
  `px_ui.cpp` turns live particles into additive quads, runs a shader halo for
  the active turn / ten flash and a soft shader shadow under lifted cards (both
  fall back to the CPU-rasterised versions when GLSL cannot compile), and draws
  a card-back wipe for scene transitions. Headless maths tests live in
  `tests/test_fx.cpp` and `tests/test_anim.cpp`.
- The LAN address and join QR (#12) live on their own `host` scene, reached by
  the Home button `btn-host`; `hostPanel()` is shared by that screen only.
- `input.hpp` — the single input seam (`PointerTracker` for mouse/touch press
  and drag, `ActionTracker` for arrows/WASD/D-pad/stick + Enter/A/Esc/B).
  `theme.hpp` holds the #7 palettes (Emerald / Midnight / Crimson) applied to
  the px renderer; Settings cycles them locally. `i18n.hpp/.cpp` holds the
  bilingual string table.
- `sound.hpp/.cpp` — #8: the 21-effect bank and looping music from
  `../net/embedded_sounds.h` (baked from `../ui/sounds/` by
  `tools/embed_sounds.py`), loaded from memory through raylib's `*FromMemory`
  APIs; the four WAVs in `assets/sounds/` are a fallback. Music tries the
  embedded OGG first and falls back to the embedded WAV. Effects scale with the
  SFX setting and music with the music setting. `tick()` runs every frame to
  stream music and fire delayed sounds; the browser and native event maps match
  (per-card deal flicks, trick sound + delayed ten blip, ±5% card-play pitch, and
  UI click/back/toggle via the `PxHitContext::uiSound` callback).
- `text_atlas.hpp/.cpp` — #38: draws UI text from `assets/text_atlas.png`, a
  sheet shaped offline by Pillow/RAQM (HarfBuzz). `text_atlas_data.hpp` maps a
  string to its sprite rect; greedy longest-match handles dynamic phrases, with
  all ASCII baked in so no runtime font fallback is needed for normal UI text.
- `names.txt` — 145 player-name candidates from the Nepal stats page,
  transliterated into Devanagari and baked into the same atlas, so suggested
  names render with correctly shaped glyphs. Add a line and regenerate.

## Text atlas (#38)

Devanagari needs conjunct and matra shaping that raylib's `stb_truetype` does
not provide. The fix is offline: `tools/gen_text_atlas.py` renders every string
from `i18n.cpp` and every name in `names.txt` with Pillow's RAQM engine into
`assets/text_atlas.png` and generates `text_atlas_data.hpp`. The client then
only draws textured quads.

```bash
# Only when strings change (requires Pillow with raqm and a bilingual font):
python3 tools/gen_text_atlas.py --font /usr/share/fonts/gnu-free/FreeSans.otf
```

Both generated files are committed, so ordinary builds need no Python, font or
HarfBuzz. `--atlas PATH` overrides the sheet location; without an atlas the
client still runs but Nepali text falls back to raylib's unshaped font.

Known follow-ups:

- **#38 dynamic Nepali input:** user-typed Nepali names are not in the fixed
  vocabulary. A shaped-syllable atlas or runtime shaper would be needed for
  arbitrary text entry; numbers and Latin names work today.
- **#22 layout:** the 1280×720 virtual canvas is letterboxed to the window (on
  Android it is widened to the display aspect and centred); gesture-bar safe
  areas are still not inset. Landscape is locked in the Android manifest.
- **#30:** the Android/NDK build lives in `../../android/` and produces a debug
  APK for `arm64-v8a` and `x86_64`; the atlas, fonts and embedded sound bank are
  packed into it.
