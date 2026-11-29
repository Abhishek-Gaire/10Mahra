# Nepali Card Game — "10" (दस / 10 Mahra)

A dependency-light, server-authoritative C++17 implementation of the Nepali
trick-taking game **10 Mahra**. One binary serves an HTML/JS client over HTTP
and a small WebSocket protocol; the server owns all game rules and each client
sees only its own hand.

## Quick start

```bash
cd 10Mahra
./build.sh                      # no downloads; dependencies are vendored
./build/nepali_card_game        # open http://localhost:8080
curl http://localhost:8080/health   # {"ok":true}
```

Options: `--port 9000`, `--tcp-port 9001` (native length-prefixed JSON clients),
`--html ui/game.html`, `--simulate N`.

## The game in brief

- Four players in two partnerships: South(0)+North(2) vs West(1)+East(3).
- Two-stage deal: 5 cards each → the player to the dealer's right chooses a
  trump suit → 8 more cards each (13 total); the picker leads trick 1.
- Follow suit if you can; if void, play anything. Highest trump wins, else
  highest card of the led suit.
- The first team to capture **three tens (10-cards)** wins immediately; four
  is a sweep. A 2–2 split after 13 tricks is always decided by captured cards
  (`card_count`) — with an odd number of whole tricks, the card totals can never
  be equal, so normal play has no ties.
- No bidding, no points, no fixed trump — rounds are independent.

## Repository layout

```
.
├── AGENTS.md                       # guidance for AI agents / contributors
├── LICENSE                         # GNU GPL v3
├── 10Mahra_Cpp_Tutorial.md         # authoritative rules + implementation tour
├── IDEAS_ROADMAP.md                # design notes and roadmap (untracked draft)
└── 10Mahra/
    ├── README.md                   # detailed project overview
    ├── core/                       # pure rules + AI (no sockets/UI)
    ├── net/                        # Transport interface + TCP/Bluetooth/loopback,
    │                               #   GameRoom host, HTTP/WebSocket bridge
    ├── client/                     # binary entry point
    ├── sim/                        # headless AI-vs-AI simulator
    ├── tests/                      # core rules + transport/privacy tests
    ├── ui/game.html                # browser client
    ├── third_party/                # vendored nlohmann/json + doctest
    └── scripts/                    # smoke and privacy integration tests
```

Layering is one-way: `client → net → core`. `core` has no socket or UI
dependency, so it can be tested and simulated headlessly.

## Tests

```bash
cd 10Mahra
./build/nepali_core_tests                # doctest rules tests
./build/nepali_net_tests                 # transport + seat-privacy tests
./build/nepali_sim 10000                 # fuzz rounds + invariant checks
./build/nepali_card_game --simulate 500  # simulator via main binary
python3 scripts/smoke_test.py 8080       # needs a running server
python3 scripts/privacy_test.py 8080     # per-seat hand privacy
```

CMake is also supported: `cmake -S 10Mahra -B build-cmake && cmake --build
build-cmake && ctest --test-dir build-cmake`.

## Documentation

- [`10Mahra_Cpp_Tutorial.md`](10Mahra_Cpp_Tutorial.md) — rules, protocol, code
  map, build/test, customization points and pitfalls. It is the single source
  of truth for the game; where docs and code disagree, `10Mahra/core/` wins.
- [`10Mahra/README.md`](10Mahra/README.md) — architecture, features, protocol
  and detailed test coverage.
- [`AI_RULES_AND_SIMULATION.md`](AI_RULES_AND_SIMULATION.md) — all AI rules for
  Easy/Normal/Hard, the #39 Hard-AI design narrative, simulator invariants and
  measured results from real runs.
- [`AGENTS.md`](AGENTS.md) — conventions and invariants to preserve.

## License

This project is free software released under the **GNU General Public License
v3.0** — see [`LICENSE`](LICENSE). The server is intended for local/LAN play;
it is not hardened for public internet exposure.
