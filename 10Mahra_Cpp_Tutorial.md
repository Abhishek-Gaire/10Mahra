# 🎴 "10" (दस / 10 Mahra) — Complete Rules & C++ Tutorial

This is the **single** tutorial for the game in [`10Mahra/`](10Mahra/): a
server-authoritative C++17 card game served over HTTP + WebSocket with an
inline HTML/JS client. It replaces the three older documents (general C++
tutorial, Callbreak rules, and the first "10" draft). Those older docs
contained an obsolete game (Callbreak) and three bugs; this file is the
authoritative description of the rules and the implementation.

> **Source of truth:** when this document and the code disagree, the code in
> `10Mahra/core/` wins. All rules below match the shipped implementation.

---

## Table of contents

1. [What this game is](#1-what-this-game-is)
2. [Rules (final)](#2-rules-final)
3. [Architecture & file map](#3-architecture--file-map)
4. [Protocol](#4-protocol)
5. [Core: game state, deal, trump, play](#5-core-game-state-deal-trump-play)
6. [Server routing](#6-server-routing)
7. [One addition to `card.hpp`](#7-one-addition-to-cardhpp)
8. [UI (`ui/game.html`)](#8-ui-uigamehtml)
9. [Build & test](#9-build--test)
10. [Customization points](#10-customization-points)
11. [Pitfalls & corrections to the old drafts](#11-pitfalls--corrections-to-the-old-drafts)

---

## 1. What this game is

**"10"** — called **दस** (*das*, "ten") or **10 Mahra** — is a Nepali village
trick-taking game played with a standard 52-card deck by four players in two
 partnerships. It is *not* Callbreak:

- there is **no bidding**, no fixed ♠ trump, no must-trump-when-void rule;
- there are **no points or bonuses** — a first-to-N **match** (#13) is opt-in
  and off by default; a four-ten sweep counts as **one** round win;
- by default every round is independent — "one deal, one win, next deal starts
  fresh". Setting a round target before the game adds a match score on top.

The whole round revolves around one thing: **the 10-cards**. The team that
captures **three tens** wins the round immediately, often before all 13 tricks
have been played. Trump is not fixed: after seeing only their first five cards,
the player to the dealer's right announces any suit as trump.

The human always sits **South (seat 0)**. The three other seats are AI.

### Vocabulary

| Term | Meaning |
|---|---|
| दस / 10 | The rank-10 card; capturing three wins the round |
| ट्रम्प (trump) | Suit chosen in the trump pause; beats every non-trump card |
| डिलर (dealer) | Deals the cards; rotates after each round |
| पिकर (picker) | Player to the dealer's right; chooses trump and leads trick 1 |
| टोली (team) | Two partners sitting opposite each other |

---

## 2. Rules (final)

### 2.1 Seats, order and teams

```
         North (2)            Team 0 = South (0) + North (2)
   West (1)     East (3)      Team 1 = West (1) + East (3)
         South (0)            teamOf(seat) = seat % 2
```

Turn order is **South → West → North → East → South** (seat index +1 mod 4).
Partners sit opposite. In round 1 the dealer is **East (seat 3)**, so the
picker is **South (seat 0)** — you pick trump in your very first round.

### 2.2 The deal — two stages with a trump pause

```
1. Shuffle the 52-card deck.
2. Deal 5 cards to each player (20 cards out; 32 remain).
3. TRUMP PAUSE: the picker = (dealer + 1) % 4 — the first player the dealer
   dealt to. The picker announces a SUIT (♠ ♥ ♦ ♣); no card is revealed.
   The choice is final. The picker may announce any of the four suits.
4. Deal 4 more to each player, then 4 more again (16 + 16 cards).
   Everyone now holds 5 + 4 + 4 = 13 cards.
5. Play begins. The picker leads the first trick.
```

Dealing order inside a stage is irrelevant to the outcome because the deck is
shuffled; hands are sorted for display as S, H, D, C, high card first.

### 2.3 Play

- **Follow suit** if you hold a card of the led suit.
- If you are **void** of the led suit you may play **anything** — trumping is
  **optional** ("only if I want"). Discarding an off-suit card is legal.
- **Trump may be led** at any time by whoever leads a trick.
- Trick winner leads the next trick.

### 2.4 Trick winner

1. Highest **trump** played wins (trump beats everything, including the led
   suit).
2. Otherwise, highest card of the **led suit** wins.
3. Off-suit, non-trump cards can never win a trick.

### 2.5 Tens — the only thing that matters

When a trick is resolved, all four cards go to the **winning player's team**.
For every **rank-10 card** in that trick, that team's ten count increases by
one. Tens belong to the team, not to the player who played the 10: if your
opponent leads a 10 and your partner wins the trick, *your* team scores the 10.

A team with **3 tens wins immediately**. The 4th ten cannot change the result,
so play stops the moment the third is captured — possibly in the middle of the
13 tricks. Capturing all **4 tens** is a sweep and also wins.

### 2.6 Round end & dealer rotation

The round ends when either team reaches 3+ tens, or after all 13 tricks.
With the default `House` rule, dealer rotation is based on **how the win was
made** (the other modes are in `core/rules.hpp`, #14):

| Outcome | Condition | Dealer for next round |
|---|---|---|
| Win by 3 tens | Winner has exactly 3 | `dealer + 1` (clockwise) |
| Sweep | Winner has all 4 | `dealer + 3` ≡ `dealer − 1` (anti-clockwise) |
| Win by cards (#41) | 2 tens each after 13 tricks, unequal card tallies | `dealer + 1` (clockwise) |
| Tie | 2 tens each, identical card tallies | unchanged — same dealer deals again |

Either winning direction hands the deal to the **losing team**; only which of
the two losers differs. The next picker is always `(dealer + 1) % 4`.

**#41 — 2–2 is decided on cards.** A team owns the cards of the tricks it wins,
so `teamCards` sums to 52 in multiples of 4. If the tens finish 2–2, the side with
the larger `teamCards` tally wins the round with `reason:"card_count"` and takes
one match win. Example: team A 40 cards / 2 tens against team B 12 cards / 2 tens
→ team A wins. Because 13 is odd, the two tallies can never be equal after a
full round, so in normal play every round now has a winner; the tie row above is
kept for defensive handling of older or crafted saves. `Rules.tie` still controls
dealer rotation for a genuine tie and is otherwise unused.

**Configurable (#14):** `Rules.rotation` can be `House` (default, table above),
`Clockwise` (`+1` for any decided round), `AntiClockwise` (`−1`), or `None`;
`Rules.tie` can be `SameDealer` (default) or `RotateDealer`.
**Starting dealer:** East (3) by default → South picks in round 1; change
`Rules.startingDealer` before `newGame()`. `Rules.mustHoldTrumpSuit` (default
`false`) restricts the picker to suits actually held in their five cards.

**Face-card rule (#14, on by default):** after the *full 13-card deal*, every
seat — including all three AI — must hold at least one **J/Q/K/A**. If any seat
has none, the whole deal is discarded and the round is redealt by the **same
dealer with the same round number**. `pickTrump()` retries at most 25 times so
this can never loop forever, and drops the failed `trump_picked`/deal events so
clients only ever see the successful deal. Set `Rules.requireFaceCard = false`
to disable it.

### 2.7 What does not exist

No bidding, no special hands, no point scores, no bonuses. By default there is
no memory between rounds. With `Rules.matchTarget > 0`, the only cross-round
memory is **round wins** (first to N, sweep = 1); the round number is otherwise
just orientation.

---

## 3. Architecture & file map

The binary serves the UI, owns the WebSocket connections, and runs the rules
authoritatively. The browser never sees AI hands — only card counts.

```
10Mahra/
├── build.sh / CMakeLists.txt          build (targets: core, net, client, sim, tests)
├── core/                              nepali_core: pure rules, no sockets/raylib
│   ├── card.hpp / deck.hpp            card model, 52-card deck, suitFromChar
│   └── game_core.hpp / .cpp           ALL rules: deal, trump, play, AI, events
├── net/                               nepali_net: links core
│   ├── transport.hpp                  Transport interface + length-prefix codec (#36)
│   ├── game_room.hpp / .cpp           host: seats, privacy routing, commands
│   ├── loopback_transport.hpp         in-process peers (single-player, tests)
│   ├── tcp_transport.hpp / .cpp       native TCP listener (--tcp-port)
│   ├── client_transport.hpp / .cpp    #29 native client: network thread + event queue
│   ├── bluetooth_relay_transport.hpp  JNI/RFCOMM byte seam (#35)
│   ├── game_server.hpp / .cpp         HTTP + WebSocket adapter over GameRoom
│   ├── settings_store.*               settings.json persistence
│   ├── audio_manager.hpp              volume state
│   ├── scene_manager.hpp              fade-out → scene → fade-in events
│   ├── net_util.hpp                   base64, SHA-1, WebSocket framing
│   └── embedded_ui.h                  generated from ui/game.html by build.sh
├── client/                            executable: links net
│   ├── main.cpp                       flags (--port, --tcp-port, --html, --simulate N)
│   ├── host_address.hpp/.cpp          #12: LAN IPs to share (Wi-Fi/hotspot first)
│   └── tcp_client_main.cpp            #29 tiny console native client
├── sim/                               header-only simulator + CLI (#40, links core)
│   ├── simulator.hpp                  4-AI driver + invariant checks
│   └── sim_main.cpp                   `nepali_sim [games]`
├── tests/                             doctest unit tests
│   ├── test_game_core.cpp             rules (#40, links core only)
│   ├── test_transport.cpp             transports + room privacy (#36, links net)
│   └── test_client_transport.cpp      #29 real TCP client↔server (links net)
├── third_party/                       nlohmann/json + doctest, both vendored
├── ui/game.html                       scenes, CSS, and the inlined JS client
├── tools/embed_html.py                generates embedded_ui.h
└── scripts/smoke_test.py              scripted player / integration test
```

Dependency direction is one-way: `client → net → core` (roadmap #27). Any file
in `core/` that includes a socket or raylib header is a layering violation.
`sim/` and `tests/` sit on top of `core` only — no UI or sockets (#40).

Key design ideas:

- **Transport vs. host (#36).** A `Transport` only moves framed JSON and
  reports peer lifecycle; `GameRoom` owns `GameSession`, the peer↔seat map and
  all event routing. `GameServer` is just the WebSocket/HTTP transport. Native
  TCP (`--tcp-port N`), the Bluetooth relay and the in-process loopback all
  feed the same room. Callbacks only enqueue; `pump()` processes one serial
  batch per tick, so rules are never touched from a socket/JNI thread.
- **Native client side (#29).** `ClientTransport` uses the same 4-byte-length
  codec at the other end of the wire. Its network thread owns a non-blocking
  socket, and the app/render loop calls `drainEvents()` once per frame and
  `send()` to the host — no socket call blocks the UI. `nepali_tcp_client` is a
  tiny console client for testing `./build/nepali_card_game --tcp-port N`.
- **Event batches.** A single client action can produce many server events
  (your card + three AI cards + trick result + next turn). They are broadcast
  in order; the browser queues them and applies them one at a time with
  animation-friendly delays.
- **The mid-deal pause is just a phase.** `Phase::TrumpSelection` gates
  `dealRestAndSort()`; no server or protocol timing changes are needed.
- **Reconnect.** A mid-round client reconnects to `welcome` plus its current
  `deal_part`: 5 cards during the trump pause, 13 cards during play.

---

## 4. Protocol

### Client → server

| `type` | fields | Meaning |
|---|---|---|
| `start_game` | — | New round 1: dealer = East, first 5 cards dealt |
| `pick_trump` | `suit`: `"S"`/`"H"`/`"D"`/`"C"` | Picker (South) chooses trump; only valid in the trump pause |
| `next_round` | — | Only valid after `round_over`; rotates/keeps the dealer |
| `play_card` | `card`: `"S10"` | Play a card when it is your turn |
| `goto_scene` (`home`/`lobby`/`settings`/`gameplay`/`stats`/`howto`), `confirm_leave`, `set_setting`, `reset_settings`, `set_rules`, `reset_stats` | — | Scene plumbing, settings, #14 rules, #20 stats reset |
| `join` | `seat` (0–3) | #23: take a free seat in the lobby; a taken seat is rejected |
| `set_player_name` | `seat` (0–3), `name` (string) | #4: rename a seat; blank/trimmed-to-empty restores that seat's default |

### Server → client

| `type` | fields | Meaning |
|---|---|---|
| `welcome` | `scene`, `settings`, `stats` | First event on connect; includes lifetime stats (#20) |
| `transition`, `scene` | `phase`/`duration`, `name` | Fade-through-black scene changes |
| `seats` | `seats` (4 booleans) | #23: lobby occupancy, broadcast whenever a seat is taken or freed |
| `deal_part` | `you`, `counts`, `phase`, `picker`, `dealer`, `round`, `tens`, `matchWins`, `matchTarget` | 5 cards with `phase:"trump_pick"`, or 13 cards with `phase:"playing"` |
| `trump_picked` | `picker`, `suit`, `symbol` | Trump announced; full deal follows in the same batch |
| `play_start` | `turn`, `trump`, `leader` | Play begins; picker leads |
| `card_played` | `seat`, `card`, `turn` | `turn` is `-1` on the 4th card of a trick |
| `trick_complete` | `winner`, `trickNumber`, `turn`, `tens`, `teamCards` | Per-team tens `[t0,t1]` and captured cards `[t0,t1]` |
| `trick_clear` | — | Clear the trick area |
| `round_over` | `tie`, `winnerTeam`, `reason`, `tens`, `teamCards`, `dealer`, `picker`, `round`, `matchWins`, `matchTarget`, `matchOver` | `winnerTeam` is `-1` only on a true tie; `reason` is `three_tens`, `four_tens`, `card_count` (#41) or `tie` |
| `match_over` | `winnerTeam`, `wins`, `target`, `round` | Sent after `round_over` when a team reaches the chosen round target (#13) |
| `state` | same public fields as `deal_part` + `trick`, `turn`, `rules`, `matchWins`, `history` | Reconnect catch-up (#15): only the receiver's hand, never another seat's; #5 history replaces (not appends to) the client list |
| `stats` | `stats` | Lifetime counters after every `round_over`/`match_over` and on `reset_stats` |
| `error` | `message` | Out-of-turn pick, invalid suit, illegal card |
| `settings` | `settings` (includes `rules` and `playerNames`) | Settings broadcast; `set_rules` changes rules before the game, `set_player_name` changes the four seat names (#4) |

### Timing details that matter

- When an **AI is the picker** (any round after a dealer rotation), the server
  emits `deal_part(5) → trump_picked → deal_part(13) → play_start →` AI lead
  cards **in one batch**. The client animates the whole sequence; no picker
  modal opens because `picker !== 0`.
- `round_over.dealer` and `round_over.picker` are **already rotated** — they
  describe the *next* round, not the one that just ended.
- On the final or deciding trick, `trick_complete.turn` can still be `0`
  because the trick winner leads next — but `round_over` follows immediately.
  Clients must not treat that `turn` as a new play turn (the smoke test waits
  for `round_over` when the hand is empty, trick 13 is done, or a team has 3+ tens).

---

## 5. Core: game state, deal, trump, play

All rules live in `core/game_core.hpp` / `.cpp`. The header's public surface:

```cpp
enum class Phase { Idle, TrumpSelection, Playing, RoundOver };

class GameSession {
public:
    enum class PlayResult { Ok, NotYourTurn, IllegalCard };
    enum class PickResult { Ok, NotSelecting, InvalidSuit };

    static constexpr int kCardsPerHand = 13;
    static constexpr int kFirstDeal    = 5;
    static int teamOf(int seat) { return seat % 2; }

    void newGame(std::vector<nlohmann::json>& events);    // dealer = East
    void startRound(std::vector<nlohmann::json>& events); // next deal
    void reset();
    Phase phase() const;  int turn() const;  int dealer() const;
    int picker() const;   Suit trump() const;  int roundNumber() const;
    int teamTens(int team) const;  int teamCardsWon(int team) const;

    // #25: seats without a client are played by the AI; others are human.
    void setHumanSeats(const std::array<bool, 4>& seats);
    bool isHumanSeat(int seat) const;

    PickResult pickTrump(int seat, Suit suit, std::vector<nlohmann::json>& events);
    PlayResult playSeatCard(int seat, const Card& card,
                            std::vector<nlohmann::json>& events);
    nlohmann::json dealPartEvent(int seat) const;   // only that seat's cards
};
```

State: `hands_[4]`, the undealt `deck_` (32 cards after stage 1), the current
`trick_`, `tens_[2]`, `cardsWon_[2]`, `trump_`, `dealer_`, `picker_`, `leader_`,
`turn_`, `trickNumber_`, `round_` and `phase_`.

### 5.1 Two-stage deal

```cpp
void GameSession::startRound(std::vector<nlohmann::json>& events) {
    ++round_;
    // clear hands, trick, tens, cardsWon, trickNumber; trumpChosen_ = false
    deck_ = makeFullDeck();
    std::mt19937 rng{std::random_device{}()};
    shuffleDeck(deck_, rng);
    dealFirstFive();                 // 20 out, 32 left

    picker_ = (dealer_ + 1) % 4;
    leader_ = picker_;               // picker leads trick 1
    turn_ = -1;
    phase_ = Phase::TrumpSelection;
    for (int s = 0; s < 4; ++s)      // #25: one private deal per seat
        events.push_back(dealPartEvent(s));

    if (!isHumanSeat(picker_)) {     // AI picker decides in this same batch
        std::vector<nlohmann::json> more;
        pickTrump(picker_, chooseAiTrump(picker_), more);
        events.insert(events.end(), more.begin(), more.end());
    }
}
```

`dealFirstFive()` pushes one card to each of seats 0,1,2,3, five times.
`dealRestAndSort()` does two further rounds of four cards each and sorts every
hand by suit then descending rank.

### 5.2 Trump selection (`pickTrump`)

```cpp
GameSession::PickResult GameSession::pickTrump(int seat, Suit suit,
                                               std::vector<nlohmann::json>& events) {
    if (phase_ != Phase::TrumpSelection || seat != picker_)
        return PickResult::NotSelecting;

    trump_ = suit;
    trumpChosen_ = true;
    events.push_back({{"type", "trump_picked"}, {"picker", seat},
                      {"suit", std::string(1, suitLetter(suit))},
                      {"symbol", suitSymbolStr(suit)}});

    dealRestAndSort();                 // 4 + 4 more → 13 each
    // Advance the phase BEFORE the 13-card deal_part, otherwise that event
    // is tagged "trump_pick" and reopens the picker modal in the UI.
    phase_ = Phase::Playing;
    for (int s = 0; s < 4; ++s)
        events.push_back(dealPartEvent(s));   // each seat sees only its 13
    beginPlay(events);                 // sets turn = leader, emits play_start,
    return PickResult::Ok;             //   then runs AI cards until next human
}
```

When the picker is an AI, `chooseAiTrump()` names the suit. It scores each suit
from the picker's five cards with a small formula (#17); see
[5.6 AI trump choice](#56-ai-trump-choice-17).

### 5.3 Legality and trick resolution

```cpp
bool GameSession::cardPlayable(int seat, const Card& card) const {
    if (trick_.empty()) return true;                    // lead: anything
    const Suit led = trick_.front().card.suit;
    if (hasSuit(seat, led)) return card.suit == led;    // must follow suit
    return true;                                        // void: anything goes
}

void GameSession::resolveTrick(std::vector<nlohmann::json>& events) {
    const Suit led = trick_.front().card.suit;
    int winner = -1, best = -1;
    for (const auto& pc : trick_) {
        int s = (pc.card.suit == trump_) ? 100 + pc.card.strength()
              : (pc.card.suit == led)   ? pc.card.strength() : 0;
        if (s > best) { best = s; winner = pc.seat; }
    }

    cardsWon_[teamOf(winner)] += 4;
    for (const auto& pc : trick_)
        if (pc.card.rank == Rank::Ten) ++tens_[teamOf(winner)];

    ++trickNumber_;
    leader_ = winner; turn_ = winner; trick_.clear();
    // emit trick_complete (with tens_, cardsWon_) and trick_clear
    if (roundDecided() || trickNumber_ == kCardsPerHand) finishRound(events);
}
```

**Note the credit rule:** tens go to `teamOf(winner)` — the team that *won the
trick*. The first draft of this project credited `teamOf(pc.seat)` (who played
the 10), which contradicts the locked rules and let a player score a ten for
the opposing team. That bug is fixed.

### 5.4 Round end

```cpp
void GameSession::finishRound(std::vector<nlohmann::json>& events) {
    const bool tie = !roundDecided();
    int winnerTeam = tie ? -1 : (tens_[0] >= 3 ? 0 : 1);
    std::string reason = tie ? "tie"
                      : (tens_[winnerTeam] == 4 ? "four_tens" : "three_tens");

    if (!tie)
        dealer_ = (reason == "four_tens") ? (dealer_ + 3) % 4 : (dealer_ + 1) % 4;
    picker_ = (dealer_ + 1) % 4;

    phase_ = Phase::RoundOver;
    turn_ = -1;
    // emit round_over with the NEW dealer/picker for the next round
}
```

`roundDecided()` is checked after **every** trick, which is what makes the
early stop at three tens work.

### 5.5 AI play (card play)

`chooseAiCard()` has three levels (#16), selected by `Rules.aiDifficulty`
(default `Normal`, so existing saves and games behave as before):

- **Easy** — a uniform random legal card. `GameSession::setAiSeed()` makes the
  picks repeatable for tests and the simulator.
- **Normal** — the original conservative policy: on lead it plays the highest
  non-trump card (trump only if that is all it has); when following, the cheapest
  card that wins the trick, otherwise its lowest legal card. When void it dumps
  a low card rather than trumping, since trumping is optional here.
- **Hard** — Normal plus public-information trick sense: never spend a winner
  to overtake a partner who is already taking the trick, and keep trumps when
  discarding a card you cannot win with. No memory or hidden-hand inference:
  that is #39.

`nepali_sim difficulty [games] [seed]` drives all three levels through the same
invariant-checked round loop. Trump choice is deliberately unaffected by the
level (#17's "one brain" decision).

**Hint button (#10).** `GameSession::hintCard(seat)` returns what the AI would
play for that seat right now, using the same `chooseAiCard()` policy. It is only
valid on that seat's turn during play, never mutates the session, and picks from
a *copy* of the AI RNG so asking for a hint cannot change what the AI does next.
The browser sends `{"type":"hint"}`; `GameRoom` replies with a `hint` event to
that seat alone (`card` id), and the client highlights the card. A new deal or a
played card clears the highlight.

### 5.6 AI trump choice (#17)

`chooseAiTrump()` runs **once per round**, at the trump pause, when the picker
is an AI. It sees only the picker's own **5 cards**, the same information a
human picker has. It never looks at other hands and never at the 8 cards that
arrive after the announcement. It returns one suit and does nothing else:
`chooseAiCard()` (card play, #39) is unchanged.

**The formula** — every suit gets a score, the highest score becomes trump:

```text
score(suit) = length × 3
            + highCardPoints
            + (holds the 10 of that suit ? 2.5 : 0)

highCardPoints (per card of the suit):
    A = 4   K = 3   Q = 2   J = 1   9, 8, 7, 6 = 0.5   5, 4, 3, 2 = 0
    (the 10 itself adds 0 here; it is paid by the tens bonus only)
```

**Ties** are broken deterministically, so the same hand always gives the same
suit:

1. the suit in which the picker holds the 10;
2. the suit with the higher top card (A > K > Q > J > 10 > 9 ...);
3. suit order ♠ > ♥ > ♦ > ♣ (the later suit in ♣ < ♦ < ♥ < ♠ wins).

**Worked examples** (weights as above)

| Hand | ♠ | ♥ | ♦ | ♣ | Pick |
|---|---|---|---|---|---|
| ♥K ♥10 ♠A ♠K ♦3 | 6 + 7 = **13** | 6 + 3 + 2.5 = 11.5 | 3 | 0 | **♠** |
| ♠10 ♠A ♥K ♥7 ♦3 | 6 + 4 + 2.5 = **12.5** | 6 + 3 + 0.5 = 9.5 | 3 | 0 | **♠** |
| ♥A ♥10 ♥5 ♠K ♦Q | 3 + 3 = 6 | 9 + 4 + 2.5 = **15.5** | 3 + 2 = 5 | 0 | **♥** |
| ♣7 ♦4 ♥9 ♠3 ♠2 (weak hand) | 6 + 0 = **6** | 3 + 0.5 = 3.5 | 3 | 3.5 | **♠** |
| ♥K ♥3 ♣Q ♣J ♦4 (tie) | 0 | 6 + 3 + 0 = 9 | 3 | 6 + 2 + 1 = 9 | **♥** (tiebreak 2: K beats Q) |

The first row is the main sanity check. The ♥10 is protected by only a K, and the
♠A ♠K pair owns the two highest trumps, so the formula picks ♠ even though ♥
holds a ten.

**Design decisions**

| Topic | Decision |
|---|---|
| Information | Own 5 cards only (hard rule). No peeking, no partner guessing |
| Weak hands | No special case. The same formula and tiebreaks apply to every hand |
| Randomness | None. Deterministic, so unit tests are exact |
| Difficulty (#16) | One brain for all levels. Easy/Normal/Hard differ in card play only |
| Card play | Unchanged. Trump-aware leading belongs to #39 |
| `Rules.mustHoldTrumpSuit` | Already satisfied: an unheld suit scores 0, any held suit scores at least 3 |

**Code shape** (`core/game_core.cpp`): `chooseAiTrump()` stays the single entry
point. It loops over the four suits and calls a helper `scoreSuit(hand, suit)`,
which uses named constants at the top of the file (`kLengthWeight`, `kTenBonus`,
and the high-card table). Tuning is a one-line edit. The tiebreak is a short
comparison inside the loop. The old heuristic is kept only as a test/simulator
baseline (see below), not used in the game.

**Tests**

- Unit tests (`nepali_core_tests`): fixed hand → expected suit, covering the rows
  in the table above, one test per tiebreak step, and `scoreSuit()` values
  checked directly.
- Simulator (#40): `nepali_sim compare [games] [seed]` runs the **same seeded
  deals** twice — once with the new picker, once with the old
  `chooseAiTrumpLegacy()` baseline — with card play identical in both runs, so
  any difference comes from the trump pick alone.

Measured over 20,000 paired deals (seed 17, face-card redeals off so both runs
keep the same 13 cards), picker-team round wins were **38.7% with the #17
heuristic vs 38.4% with the old heuristic** (tens 40,838 vs 40,679; sweeps 439
vs 418). The gap is small but consistently in the new heuristic's favour —
expected, since the old one already weighed suit length and raw strength.

The full specification is in `IDEA_17_Trump_Choice_Spec.md`.

### 5.1 Round history and lifetime stats (#5/#20)

`finishRound()` appends a `RoundRecord` (round, winner/dealer, tens, reason,
match wins after the round) to `GameSession::history_`, capped at 20 entries and
cleared by `newGame()`. It goes into the #15 snapshot and the reconnect `state`
event, so a client that reconnects **replaces** its list rather than appending
to it — otherwise a replayed `round_over` would double-count.

Cumulative counters live outside the session in `net/stats_store.hpp`:
`StatsStore` records one `round_over` or `match_over` at `GameRoom::emit()` (the
single authoritative routing point), persists to `stats.json` atomically, and
broadcasts a `stats` event. It survives new matches and app restarts; `reset_stats`
clears it. The Stats screen shows rounds, per-team wins, win rate, ties, sweeps,
matches won and the recent-round list. `--stats <path>` overrides the file.

---

## 6. Server routing

Inside `GameServer::onClientMessage` (`net/game_server.cpp`):

```cpp
if (type == "start_game") {
    std::vector<nlohmann::json> events;
    session_.newGame(events);                  // dealer = East, round 1
    scenes_.loadScene("gameplay");
    for (const auto& ev : events) sendEvent(ev);   // deal_part routed per seat
} else if (type == "next_round") {
    if (session_.phase() == Phase::RoundOver) {
        std::vector<nlohmann::json> events;
        session_.startRound(events);           // same dealer only on a true tie
        for (const auto& ev : events) sendEvent(ev);   // deal_part routed per seat
    }
} else if (type == "join") {
    // #25: bind this connection to a seat (the lobby sends this in #23).
    int seat = msg.value("seat", -1);
    // ... validate range + not taken, then:
    sender.seat = seat;
    auto hs = session_.humanSeats();
    hs[seat] = true;
    session_.setHumanSeats(hs);
} else if (type == "pick_trump") {
    if (sender.seat < 0 || sender.seat != session_.picker()) return;  // #25
    std::string s = msg.value("suit", std::string());
    Suit suit;
    std::vector<nlohmann::json> events;
    auto result = GameSession::PickResult::InvalidSuit;
    if (s.size() == 1 && suitFromChar(s[0], suit))
        result = session_.pickTrump(sender.seat, suit, events);
    if (result == GameSession::PickResult::Ok) {
        for (const auto& ev : events) sendEvent(ev);   // deal_part routed per seat
    } else {
        sendJson(sender, {{"type", "error"},
                          {"message", result == GameSession::PickResult::NotSelecting
                              ? "It is not your turn to pick trump."
                              : "Invalid suit — use S, H, D or C."}});
    }
} else if (type == "play_card") {
    if (sender.seat < 0 || sender.seat != session_.turn()) return;  // #25
    Card card = Card::fromId(msg.value("card", std::string()));
    std::vector<nlohmann::json> events;
    auto result = session_.playSeatCard(sender.seat, card, events);
    if (result == GameSession::PlayResult::Ok)
        for (const auto& ev : events) sendEvent(ev);   // deal_part routed per seat
    else
        sendJson(sender, {{"type", "error"},
                          {"message", result == GameSession::PlayResult::NotYourTurn
                              ? "It is not your turn."
                              : "You must follow suit if you can."}});
}
```

`goto_scene` away from gameplay still calls `session_.reset()`. On WebSocket
upgrade, a game in `TrumpSelection` or `Playing` counts as active; the new
client receives `welcome` followed by its current `deal_part`.

---

## 7. One addition to `card.hpp`

```cpp
inline bool suitFromChar(char ch, Suit& out) {
    switch (ch) {
        case 'S': out = Suit::Spades;   return true;
        case 'H': out = Suit::Hearts;   return true;
        case 'D': out = Suit::Diamonds; return true;
        case 'C': out = Suit::Clubs;    return true;
        default:  return false;
    }
}
```

---

## 8. UI (`ui/game.html`)

There is **no separate `ui/game.js`** — the client script is inlined in
`ui/game.html` for a single HTTP route. Everything below lives in that file.

### 8.1 Markup

```html
<div id="scoreboard">
  <div class="sb-title">ROUND <span id="sb-round">1</span></div>
  <div class="sb-tens"><span id="sb-t0">0</span> TENS <span id="sb-t1">0</span></div>
  <div id="sb-teams">Your Team vs Opponents · dealer: <span id="sb-dealer">–</span></div>
</div>
<div id="trump-badge">TRUMP <span id="trump-suit">?</span></div>

<div class="modal" id="trump-modal">
  <div class="modal-box">
    <h3 data-i18n="pickTrump">Pick Trump</h3>
    <p data-i18n="pickTrumpBody">Choose the trump suit from your 5 cards.</p>
    <div class="trump-buttons">
      <button class="trump-btn black" data-suit="S">♠</button>
      <button class="trump-btn red"   data-suit="H">♥</button>
      <button class="trump-btn red"   data-suit="D">♦</button>
      <button class="trump-btn black" data-suit="C">♣</button>
    </div>
  </div>
</div>
```

The round-over heading is `<h3 id="roundover-title">Round Over</h3>` so the
win/tie screen can rewrite it.

The settings scene has four text inputs (`#name-0` … `#name-3`, #4). On `change`
each sends `set_player_name`; the host answers with a `settings` broadcast.
`seatLabel(seat)` reads `settings.playerNames[seat]` and falls back to the
localized `you`/`p1`/`p2`/`p3` string, so seat chips and the dealer label use
the edited names. Names are host settings, not per-seat private data.

### 8.2 Client state

```js
const state = {
  phase: 'idle',            // idle | trump | playing | roundover
  hand: [], counts: [0,0,0,0], trick: {}, ledSuit: null,
  picker: 0, dealer: 3,
  tens: [0,0], teamCards: [0,0], round: 1,
  trump: null, turn: -1, trickNumber: 0,
};
const TRUMP_SYMBOL = { S:'♠', H:'♥', D:'♦', C:'♣' };
const myTeam = 0;           // South is always team 0
```

`apply()` handles `deal_part` (opens the picker only when `picker === 0` and
`phase === 'trump_pick'`), `trump_picked`, `play_start`, `card_played`,
`trick_complete`, `trick_clear`, `round_over` and `error`. Queue delays:
`deal_part` 500 ms, `trump_picked` 420 ms, `play_start` 300 ms,
`round_over` 500 ms (scaled by the speed setting).

### 8.3 Legality and round over

```js
function playableCards() {
  if (state.phase !== 'playing' || state.turn !== 0 || busy || !state.connected)
    return new Set();
  const led = state.ledSuit;
  if (!led) return new Set(state.hand.map((c) => c.id));   // lead: anything
  const followers = state.hand.filter((c) => c.suit === led);
  if (followers.length) return new Set(followers.map((c) => c.id)); // follow suit
  return new Set(state.hand.map((c) => c.id));             // void: anything
}
```

`showRoundOver(msg)` prints "Your team wins!" / "Opponents win" (or "Tie —
same dealer deals again"), the tens tally, and a sweep line when all four tens
were taken. `btn-again` always sends `next_round`.

The visible chip labels show each seat's team (`T0` / `T1`); the scoreboard
shows the round, per-team tens, trump badge and dealer.

---

## 9. Build & test

```bash
cd 10Mahra
./build.sh                       # regenerates embedded_ui.h, compiles 6 binaries
./build/nepali_card_game         # http://localhost:8080 (+ --tcp-port N for #29)
./build/nepali_core_tests        # rules
./build/nepali_net_tests         # transports + privacy routing
./build/nepali_client_transport_tests  # #29 native client round-trip
python3 scripts/smoke_test.py 8080
```

CMake is also supported (`cmake -S . -B build-cmake && cmake --build build-cmake`).
`curl http://localhost:8080/health` → `{"ok":true}`.

The server also prints `share http://<LAN-IP>:<port>/` lines (#12). The raylib
client's Home card draws the same URL as a scannable QR — `net/qr_code.hpp` is a
small header-only byte-mode encoder (ECC L, versions 1–4), and `--http-port`
lets you match a non-default server port.

The smoke test verifies: handshake + `Sec-WebSocket-Accept`, settings
round-trip, invalid suit / illegal card / out-of-turn pick rejection, the
5 → 13 card deal, trump picking by human and AI, follow-suit legality, tens and
captured-card accounting after every trick, immediate stop at three tens,
dealer rotation for 3-tens/sweep/tie, and that `next_round` is ignored mid-play.
It plays six consecutive rounds so dealer rotation and AI pickers are covered.

Manual checklist:

0. (After #17) An AI picker names the suit with the highest `scoreSuit()`; the same 5 cards always give the same suit.
1. PLAY deals **5** cards and opens the trump picker (you are round 1's picker).
2. Choosing a suit updates the badge, delivers the other 8 cards, and you lead.
3. Later rounds with an AI picker announce trump and deal in one animated batch.
4. Void of the led suit → all your cards remain playable.
5. Your team reaches 3 tens → the round ends immediately.
6. The dealer chip rotates on every win, including a 2–2 decided on cards.

---

## 10. Customization points

These are ordinary places to tweak, **not unresolved placeholders**. The
rules above are the ones currently in force. Most house rules are now values
in `core/rules.hpp` (`Rules`), set before `newGame()` and sent to clients in
`settings`; the defaults reproduce the original game.

| Want to change | Where |
|---|---|
| Starting dealer | `Rules.startingDealer` (default `3`) — applied by `newGame()` |
| Dealer rotation | `Rules.rotation`: `House` (default), `Clockwise`, `AntiClockwise`, `None`, used in `finishRound()` |
| Trump choice constraint | `Rules.mustHoldTrumpSuit` (default `false`); `pickTrump()` rejects unheld suits, the UI disables them |
| Face-card redeal | `Rules.requireFaceCard` (default `true`) + `faceCardInEveryHand()` in `pickTrump()` |
| Tie handling | `Rules.tie`: `SameDealer` (default) or `RotateDealer` |
| Match length / score | `Rules.matchTarget` (#13): choose before play; `matchWins_` and `matchOver_` live in `GameSession`, a sweep is one win |
| AI trump choice | `chooseAiTrump()` / `scoreSuit()` — weights `kLengthWeight` (3), `kTenBonus` (2.5) and the high-card table; see 5.6 |
| AI card play | `chooseAiCard()` — Easy (seeded random), Normal (conservative default), Hard (+ partner/trump sense, #16); #39 will add memory and trump-cuts |
| Hint button | `GameSession::hintCard()` (#10) reuses `chooseAiCard()` with a copied RNG; `hint` event routes only to the asking seat |
| Rule/save round-trip | `Rules::toJson()`/`fromJson()`, plus `GameSession::toJson()`/`fromJson()` (#15) |
| Language / labels | `I18N` object and `data-i18n` attributes in `ui/game.html` |

---

## 11. Pitfalls & corrections to the old drafts

| Symptom | Cause | Fix / status in this project |
|---|---|---|
| 13 cards dealt immediately | `dealRestAndSort()` called from `startRound()` | It is only called from `pickTrump()` |
| The picker modal reopens after choosing trump | Full 13-card `deal_part` emitted while phase was still `TrumpSelection` | `phase_ = Phase::Playing` is set **before** that event |
| A ten is credited to the wrong team | Tens credited to `teamOf(pc.seat)` (the player who played it) | Credit `teamOf(winner)` — the trick winner's team |
| Round does not stop at three tens | `roundDecided()` checked only after trick 13 | Checked after every `resolveTrick()` |
| Dealer label wrong after tie | Unconditional rotation | The `if (!tie)` guard keeps the dealer |
| Client tries to play after a deciding trick | `trick_complete.turn === 0` on the last/deciding trick | Wait for `round_over` when the hand is empty, trick 13 is done, or a team has 3+ tens |
| Smoke test hangs at `deal_part` | Test never sends `pick_trump` | Send a suit from the held cards when `phase === 'trump_pick' && picker === 0` |
| Old Callbreak behavior (bidding, fixed ♠ trump, must-trump, points) | Following a deleted Callbreak tutorial | Those documents are gone; this file describes the only supported game |

---

*Consolidated tutorial — one game, one ruleset, one source of truth.*
