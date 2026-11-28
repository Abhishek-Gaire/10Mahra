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

## Pixel-faithful UI port (px, opt-in)

`--px-ui` switches every scene to the pixel-faithful renderer ported from
`ui/game.html`. The game logic, host protocol, privacy routing, sounds,
animations, keyboard/gamepad input and themes are unchanged — only drawing and
hit rectangles come from `px/`.

- `px/px_core.*` — CPU rasteriser (gradients, shadows, SVG paths, `stb_truetype`
  text, texture cache). Needs the pinned TTFs in `assets/fonts/`.
- `px/px_cards.*` — procedural card faces/backs from the same SVG data as the
  browser (dark navy black suits, cream red suits, striped backs).
- `px/px_ui.*` — all scenes, modals, toast, status dot and the `hits` list.
- `px_bridge.*` — maps `ClientState` + app-owned fields onto `px::UiState`,
  including the `#18` card-pose seam so tweens keep running.
- `px_hits.*` — maps px hit IDs to the same host commands as the legacy widgets.
- `px_text_bridge.*` — routes Devanagari through the `#38` RAQM text atlas so
  Nepali stays correctly shaped; Latin keeps stb's pixel-exact metrics.

Assets: `assets/fonts/` (8 TTFs, 4.1 MB) and `assets/emoji_*.png`. Gradle packs
the whole `client_rl/assets/` tree into the APK; the phone always uses the px UI.
Desktop keeps the legacy UI by default and requires `--px-ui` to opt in.

Verification utilities (both built with `-DNEPALI_BUILD_RAYLIB=ON`):

```bash
./build-rl/nepali_pixel_demo out client_rl/assets/fonts client_rl/assets
./build-rl/nepali_px_i18n_demo out.png client_rl/assets/fonts [midnight]
ctest --test-dir build-rl                  # px bridge + hits tests included
```

Known limits: the modal backdrop is dimmed but not blurred (`px::Ui::draw()`
is used instead of the shader-based `render()`), a few wood-button colours are
themeable but the wood grain itself is fixed, and the Android build is wired but
not compiled without the NDK.

## Layering

- `client_state.hpp/.cpp` — pure port of the browser client's `state` +
  `apply()`. No raylib, no sockets: the tests replay real `GameRoom` events
  through it (`tests/test_client_state.cpp`). Privacy is enforced by checking
  the `seat` on private events before applying them.
- `net_link.hpp` — `TcpLink` wraps `ClientTransport`; `LocalLink` owns an
  in-process `GameRoom` over `LoopbackTransport`. Both expose
  `start/stop/connected/send/drain`, so scenes never know where the host lives.
- `app.hpp/.cpp` — window, fixed 1280×720 `RenderTexture`, pointer mapping,
  timed event queue (`delayFor()` mirrors the HTML delays), fade transitions,
  scene switcher and modals. It captures table poses before each event and
  hands them to the tween planner. Only the network thread touches a socket.
- `anim.hpp` — #18: GL-free tween/timeline (easing, shortest-path rotation,
  face-up/down flip). Headless maths tests live in `tests/test_anim.cpp`.
- `card_view.hpp/.cpp` — procedural card faces/backs, overlap fan, and the
  rotated four-seat trick area. Also owns `tablePoses()`, `planAnimations()`
  (deal, card play, trick sweep) and `drawAnimated()`. No image assets to pack
  for Android.
- `ui.hpp/.cpp` — one small widget layer with #6 keyboard/gamepad focus rings;
  `input.hpp` is the single input seam (`PointerTracker` for mouse/touch press
  and drag, `ActionTracker` for arrows/WASD/D-pad/stick + Enter/A/Esc/B).
  `card_view` adds rotation-aware, padded card hit-testing (#21) and the card
  focus outline (#6). `theme.hpp` holds the #7 palettes (Emerald / Midnight /
  Crimson) applied to the shared `color::` values; Settings cycles them locally.
  `i18n.hpp/.cpp` holds the string table.
- `sound.hpp/.cpp` — #8: four generated WAVs (`assets/sounds/`) loaded by
  raylib `LoadSound`, played on card play / trick win / ten / round win and
  scaled by the SFX volume. `tools/gen_sounds.py` regenerates them.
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
- **#22 layout:** the 1280×720 virtual canvas is letterboxed to the window;
  safe areas and a landscape lock are deferred until the Android client (#30).
- **#30:** the Android/NDK build is a separate milestone. Cards are shapes and
  sounds are four small generated WAVs, so there are no art assets to pack.
