# AI rules and simulation — measured reference

This document describes **every AI decision rule** in the 10 Mahra (दस) game and
explains how the headless simulator exercises them, with **real measured data**
from the current build. Code is authoritative: `10Mahra/core/game_core.cpp`,
`10Mahra/core/ai_memory.hpp` and `10Mahra/sim/simulator.hpp`. The #39 Hard-AI
design narrative (formerly `AI_HARD_LEVEL.md`) is now §12 of this same file, so
there is one reference for the rules, the design rationale and the measurements.

All figures below were produced by a freshly built `nepali_sim` on 2026-11-29,
**after #41** (a 2–2 ten split is decided on captured cards) and **after the #42
Hard-AI optimization** (F2, F3, F5 and H6 baked in; analysis in
`HARD_AI_OPTIMIZATION.md`). Commands to reproduce them are in §10.

---

## 1. Where the AI lives

| Piece | Location | Notes |
|---|---|---|
| Difficulty setting | `core/rules.hpp` → `Rules::aiDifficulty` | `Easy=0`, `Normal=1` (default), `Hard=2`. Set before `newGame()`; delivered in `settings`; changed at runtime via `set_rules`. `GameSession::setSeatDifficulty(seat, level)` (#42) overrides one seat for paired matches. |
| Trump pick | `chooseAiTrump()` / `scoreSuit()` in `core/game_core.cpp` | One brain for **all** levels (#17). |
| Card play | `GameSession::chooseAiCardFor()` | Shared by real AI turns and `hintCard()`. Hints copy the RNG and never write memory. Hard's #42 rules (F2/F3/F5/H6) live here. |
| Round verdict | `GameSession::decideRound()` in `core/game_core.cpp` (#41) | One rule for all levels, shared by `finishRound()` and `stateEvent()`; a 2–2 ten split is decided on captured cards. |
| Memory | `core/ai_memory.hpp` → `AiMemory`, held as `GameSession::aiMemory_` | Per-round, public information only. Reset on `startRound()`/`reset()`; serialized in #15 snapshots. |
| Memory window | `Rules::aiMemoryTricks` (default 13, choices 5/8/13) | Exact played-card identities are forgotten after N tricks. |
| Driver | `sim/simulator.hpp`, `sim/sim_main.cpp` | Header-only, links `core` only; also used by CTest. `match` mode (#42) runs paired mixed-team comparisons. |

Seats 0 (South) + 2 (North) are one team; 1 (West) + 3 (East) are the other.
"Team 0" in the simulator means the South/North team.

---

## 2. Trump selection (all levels, #17)

The picker's five-card hand is scored per suit:

```
score(suit) = Σ over held cards of that suit [ 3.0 + highCardPoints(rank) ]
              + 2.5 if the suit's ten is held
```

`highCardPoints`: A=4, K=3, Q=2, J=1, 9/8/7/6=0.5, 10=0 (paid by the bonus),
5/4/3/2=0. Scores are exact multiples of 0.5.

**Tie-breaks, in order:** holds the ten → highest card held in the suit → suit
order ♠ (0) > ♥ (1) > ♦ (2) > ♣ (3). This is deterministic; no RNG is used.
The picker leads trick 1.

---

## 3. Rules shared by all card-play levels

- Legal moves obey the game rules: follow the led suit if able; if void, **any**
  card may be played (trumping is optional; trump may be led at any time).
- **Never lead a ten** while holding another card. The ten is removed from the
  lead pool. Two exceptions where it is unavoidable and therefore allowed: it
  is the last card in hand, or the whole hand consists of tens. Following to a
  trick with a ten is normal. **Hard-only exception (#42 F5):** a ten that is the
  master of its suit may be led when neither opponent is known void in that suit
  (§6.5).
- **Normal and Hard** randomise the lead among A/K/Q/J of one suit when all four
  are held (any wins unless trumped, so always burning the Ace adds nothing).
  A partial quartet or a split set falls back to the ordinary rule.
- Otherwise Normal/Easy lead the highest non-trump card; trump is led only when
  no non-trump card exists. **Hard** leads the highest *master* card instead and
  falls back to the highest card when no master exists (§6.5 H6).

---

## 4. Easy

After the universal filters above, Easy picks **uniformly at random** from the
remaining legal cards using the session RNG (`setAiSeed()` makes it reproducible).
No memory, no inference, no partner awareness.

---

## 5. Normal (default)

A simple greedy policy:

1. Play the **cheapest card that beats the current best score**, where trump =
   `100 + rank`, led suit = `rank`, anything else = 0.
2. If nothing can win, dump the **lowest-ranked legal card**.

It does not model partner strength, voids or tens. It can overtake a partner's
currently winning card if it holds a slightly higher one.

---

## 6. Hard (#39 public-information sense + #42 four baked rules)

Hard replaces the "cheapest winner / dump" tail with a public-information
policy. No hidden hand is ever read; everything comes from the visible trick and
`AiMemory`. #42 baked in four measured improvements — F2 (bank a ten when last
with partner winning), F3 (never dump a ten while another card exists), F5
(lead a safe master ten) and H6 (lead the highest master card) — and deleted the
redundant trump-cut branch (§6.4).

### 6.1 Counting unseen cards
`unseen(seat, suit, hand) = 13 − cards of that suit shown by all seats − cards
of that suit in this seat's own hand`. A small count means the suit is used up
and its remaining cards have little future value; this drives dumping.

### 6.2 Void inference
- **Certain void** (`knownVoid`): a seat played off-suit when not leading — it
  failed to follow the led suit, so it is void and can never gain that suit.
- **Soft void** (`likelyVoid`): certain void, or the seat has played ≥5 cards and
  has never shown that suit. Used as a probability hint in safety checks.

### 6.3 Ten memory
`TenMemory` records, per suit: `played`, `playedSeat`, `trick`, `captorTeam`.
`liveTen(suit)` is true until that ten appears and is used to prefer dumping
cards from suits whose ten is already spent. #42 removed the old "refuse to
dump a ten when the opponents have two" guard (F3 is unconditional) and the
early trump-cut that read `playedSeat` plus a `captured[]` tally. `playedSeat`
and `captorTeam` are still serialized in #15 snapshots but no longer drive a
decision. `observeTrick()` uses `trick` to assign the captor team.

### 6.4 Partner protection (the trump-cut branch was removed in #42)
- **No trump-cut / early cut.** The old "cut with the cheapest trump" branch was
  deleted: it always picked the same card as the fall-through cheapest-winner
  loop (`legal` is sorted low→high and only trumps can win where it applied).
  A 60,000-game probe found 0 differing cards; disabling it changed no wins or
  tens. See `HARD_AI_OPTIMIZATION.md` §6.
- **Partner winning, last (F2):** bank our own ten if legal, even when an
  opponent trumped earlier — being last means partner's card is already the
  best and the trick is decided; do not overtake.
- **Partner winning, 3rd place:** bank a ten under partner's card when that card
  is the **highest remaining card of its suit** — an Ace always, a King once the
  Ace is remembered as played, a Queen once A+K are remembered, a Jack once
  A+K+Q are remembered (`wasPlayed()` over the last N tricks). Safe when the last
  opponent must follow suit, is known void in trump, or the suit itself is trump.
  Hard-only; it ignores the current ten counts. The original last-place rule is
  unchanged.

### 6.5 Dumping and master-card leads (#42)
- **F3:** never dump a ten while another card is legal; fall back to the lowest
  non-ten. A lone ten is unavoidable and is still dumped.
- Otherwise dump the lowest legal non-trump card from the **most used-up suit**
  (fewest unseen cards), preferring spent suits.
- **F5:** on lead, a ten that is the master of its suit (every higher rank is in
  hand or remembered played) may be led when neither opponent is known void in
  that suit. With `aiMemoryTricks=5` this fires less often but stays safe.
- **H6:** on lead, play the highest **master** card of any rank; when no master
  exists, keep the old highest-non-trump rule. The A-K-Q-J quartet randomisation
  (§3) runs first and still takes priority.

### 6.6 Memory lifetime and hints
Played-card identities are kept for the last `Rules.aiMemoryTricks` tricks
(default 13; Settings offers 5 / 8 / 13). `AiMemory` is serialized into #15
snapshots. `hintCard()` calls the same chooser with a copied RNG and only reads
memory, so asking for a hint cannot change play.

---

## 7. Round outcome (#41) — 2–2 decided on cards

All three levels play by the same round-end rule, implemented once in
`GameSession::decideRound()` and reused by `finishRound()` and `stateEvent()`:

1. **3 tens** captured in won tricks → immediate win (`reason:"three_tens"`);
   **4 tens** → sweep (`reason:"four_tens"`). Either can end the round before
   trick 13.
2. **2–2 after all 13 tricks** → compare the teams' captured cards
   (`teamCards` / `cardsWon_`). The larger tally wins with
   `reason:"card_count"` and scores one match win, exactly like a tens win.
   Example: team A 40 cards / 2 tens beats team B 12 cards / 2 tens.
3. Only an exactly equal card tally stays a draw (`tie:true`,
   `winnerTeam:-1`) and keeps the dealer for the next round. Since each team
   wins whole tricks and 13 is odd, this cannot occur in a normal round — it is
   a defensive fallback for older or crafted snapshots. `Rules.tie` therefore
   only affects that rare fallback.

A `card_count` win uses the ordinary `Rules.rotation` step (House: `+1`, same as
a three-tens win; only a sweep uses `+3`) and counts as one win toward a
first-to-N match. `round_over` carries the deciding tallies in `tens` and
`teamCards`; saved history entries add `cards`.

---

## 8. How the simulator validates this

`nepali_sim` drives `GameSession` with **all four seats played by AI**
(`setHumanSeats({false,false,false,false})`), checking every emitted event batch
before applying the next AI move. A round must terminate in <200 moves.

Invariants asserted on every round (`SIM_ASSERT` in `simulator.hpp`):

- 52 cards conserved across hands, undealt deck, current trick and captured piles;
- `deal_part` hand sizes are 5 then 13, with four seat counts each;
- picker = dealer + 1; picker leads trick 1; trump and turn fields valid;
- every `card_played` has a valid card and seat; tricks resolve after exactly 4 cards;
- recomputed winner, tens credit (+4 cards to the winner), `tens[0]+tens[1] ≤ 4`,
  and `cardsWon[0]+cardsWon[1] == 4 × trickNumber`;
- round-over agrees with the trick tally, including `teamCards`; sweep is
  exactly `four_tens`, a 2–2 finish must be `card_count` with a strictly larger
  `teamCards` for the winner, and a true tie needs equal tallies;
- dealer rotation and next picker match the configured rules (`card_count`
  counts as a decided round, not a tie);
- no `error` events, and no unexpected event types.

Outcome counters: `teamWins[0/1]` (all decided rounds), `ties`, `sweeps` (all four
tens), `threeTens` wins, `cardWins` (#41 card-count wins), and
`avg tricks/round`. A round often ends before 13 tricks because three tens wins
immediately, hence averages below 13. With #41, `ties` is always 0 in normal
play.

### Unit tests added for #41

`tests/test_game_core.cpp` adds three deterministic cases driven from crafted
"one trick left" snapshots (`tens 2–2`, `cardsWon 36:12` or `12:36`, with the ace
fixed to a chosen seat): a 40:12 finish wins for team 0 with `card_count`, a
`+1` dealer step and exactly one match win; a 16:36 finish wins for team 1 even
though team 0 won the last trick (the winner is the bigger tally, not the trick
winner); and a `matchTarget=1` match ends on a card-count win. They also assert
the reconnect `state` event and the saved history carry the same verdict. Run
only these with `./build/nepali_core_tests -tc='#41*'` (3 cases pass here).

### Paired comparisons
- `compare` (#17): same seeded deals played twice, once with the current trump
  heuristic and once with the legacy "most-held suit" baseline; the trump is the
  only changed variable.
- `smart` (#39): same seeded deals played twice under Hard and Normal. Both use
  the same trump pick and `requireFaceCard=false` (no redeals), so the cards are
  identical. It reports team-0 wins, team-0 tens, and how often each variant was
  the sole winner. It is a same-policy-both-sides comparison, so it cannot show
  relative strength — use `match` for that.
- `match` (#42): `nepali_sim match <games> <seed> <candDiff> <candFlags>
  <baseDiff> <baseFlags>` plays every seeded deal twice with the candidate and
  baseline pairs swapped, so seat, picker and dealer advantage cancel out.
  `requireFaceCard=false`, one trump pick per deal, and a per-deal AI RNG seed
  make each run exactly repeatable. Score = 1 per win, 0.5 per tie (none occur
  under #41); the ± is a 95% CI over deals. Per-seat difficulty is set through
  `GameSession::setSeatDifficulty(seat, level)`. Normal vs Normal is exactly 50%.
  The flag arguments are retired but still parsed so older reproduce commands
  work; they no longer change behaviour.

---

## 9. Real measured data (current build, 2026-11-29, after #42)

### 9.1 Default rules (Normal), 10,000 rounds, random deals

| Metric | Value |
|---|---|
| Games | 10,000 |
| Team 0 wins | 5,038 (50.38%) |
| Team 1 wins | 4,962 (49.62%) |
| Ties | 0 (0%) |
| Sweeps (4 tens) | 1,268 |
| Three-tens wins | 5,819 |
| Card-count wins (#41) | 2,913 |
| Avg tricks/round | 12.4103 |

### 9.2 Difficulty comparison, seed 17, 10,000 rounds each

| Level | Team 0 | Team 1 | Ties | Sweeps | 3-ten wins | Card wins | Avg tricks |
|---|---:|---:|---:|---:|---:|---:|---:|
| Easy | 5,000 (50.00%) | 5,000 (50.00%) | 0 | 449 | 6,309 | 3,242 | 11.6208 |
| Normal | 5,069 (50.69%) | 4,931 (49.31%) | 0 | 1,272 | 5,783 | 2,945 | 12.3806 |
| Hard | 4,985 (49.85%) | 5,015 (50.15%) | 0 | 417 | 6,075 | 3,508 | 11.7054 |

Easy ends rounds early and rarely sweeps. Hard sweeps least often (417) but
wins the most rounds on three tens (6,075) and on cards (3,508). All three
levels land near 50% in symmetric AI-vs-AI runs with the same policy on both
teams — that says nothing about relative strength; §9.3 uses paired mixed teams.

### 9.3 Paired mixed-team match: Hard (#42) vs Normal

`nepali_sim match 30000 <seed> 2 0 1 0` — 30,000 deals = 60,000 games per row.

| Seed | Candidate score (95% CI) | Wins (Hard vs Normal) | Tens (Hard vs Normal) |
|---|---:|---:|---:|
| 1 | 65.8833% ±0.292 | 39,530 vs 20,470 | 142,291 vs 84,185 |
| 2 | 66.095% ±0.293 | 39,657 vs 20,343 | 142,736 vs 83,563 |

Sanity checks: Normal vs Normal and Hard vs Hard are both exactly 50% (±0).
The four #42 rules were measured one at a time against the pre-#42 Hard on
three seeds: F2 ≈50.25%, F3 ≈50.95%, F5 ≈50.10–50.20%, H6 ≈50.21–50.26%
(30k deals; F5/H6 were rechecked at 100k because their margins are small).
Together they scored 51.57% ±0.21 against the old Hard on seed 1. Hard is now
clearly the stronger policy in a true mixed-team match — the old "defensive,
not stronger" conclusion came from same-policy symmetric runs.

### 9.4 Trump heuristic vs legacy baseline, seed 17, 10,000 paired deals

| Metric | #17 heuristic | Legacy baseline |
|---|---:|---:|
| Picker-team wins | 5,922 (59.22%) | 5,910 (59.10%) |
| Picker-team tens | 21,350 | 21,331 |
| Sweeps | 799 | 809 |
| Both / only #17 / only legacy / neither (counts) | 5,699 / 223 / 211 / 3,867 | same pairs |

The heuristic's advantage is small but consistent (12 more wins, 19 more tens);
it is a deterministic tie-break improvement rather than a large strategic gain.
The jump from ~43% in the pre-#41 run to ~59% here is largely former 2–2 draws
now being awarded on captured cards, which tend to favour the picker who leads
and wins more tricks.

---

## 10. Reproducing the numbers

From `10Mahra/` after a build (`./build.sh` or CMake with any options):

```bash
./build/nepali_sim 10000                          # §9.1 default (Normal)
./build/nepali_sim difficulty 10000 17            # §9.2 all three levels
./build/nepali_sim match 30000 1 2 0 1 0          # §9.3 Hard vs Normal, seed 1
./build/nepali_sim match 30000 2 2 0 1 0          # §9.3 seed 2
./build/nepali_sim match 10000 1 1 0 1 0          # sanity: Normal vs Normal = 50%
./build/nepali_sim match 10000 1 2 0 2 0          # sanity: Hard vs Hard = 50%
./build/nepali_sim compare 10000 17                # §9.4 trump heuristic vs legacy
./build/nepali_core_tests -tc='#41*'              # the three #41 verdict tests
./build/nepali_core_tests -tc='F2*'               # the four #42 rule tests
./build/nepali_core_tests -tc='F3*'
./build/nepali_core_tests -tc='F5*'
./build/nepali_core_tests -tc='H6*'
```

CTest also runs a 200-game smoke simulation (`simulate_smoke`) and the #39
memory/decision tests. All 10 registered suites pass in the current build.

---

## 11. Limitations / honest caveats

- Difficulty is global for play, but `setSeatDifficulty()` and the `match`
  runner allow paired mixed-team comparisons (#42); see §8 and §9.3.
- The simulator uses uniformly shuffled deals. It is **not** trained on or
  calibrated against recorded human games; "real data" above means real output
  from large seeded simulations of the actual game core, not player telemetry.
- Symmetric AI-vs-AI runs put the same policy on both teams, so they land near
  50% and cannot measure relative strength. Hard's 2–2 rounds are decided on
  cards (3,508 for Hard vs 2,945 for Normal in §9.2); the paired mixed-team
  match in §9.3 is the meaningful strength comparison.
- `Rules.tie` (`SameDealer` / `RotateDealer`) is effectively inert under #41:
  exactly equal card tallies cannot arise from 13 whole-trick rounds. It is kept
  for older saves and defensive handling of crafted states.
- The played-card window is a deliberate human-like limit: cards older than
  `aiMemoryTricks` tricks are forgotten, so "highest remaining card" checks can
  be false negatives when set to 5.
- `Easy` seeded runs are reproducible; Normal/Hard are deterministic aside from
  the lead quartet randomisation, which uses the session RNG.

---

## 12. Hard AI design notes (#39)

This section preserves the design narrative that used to live in
`AI_HARD_LEVEL.md`, now merged here so there is a single AI reference. The live
rules are in §3–§7 and the current measurements are in §9; figures quoted in the
old narrative were taken before #41 and are superseded by §9.

### 12.1 Guiding principle

> The AI learns from what everybody can see. It never peeks at hidden hands.

Allowed: its own hand, every played card and who played it, public counts, the
current trick, trump, trick number, and the tens captured by each team. Not
allowed: another seat's actual hand. The memory is host-only and never sent to
clients, so this also preserves the #25 privacy rule.

### 12.2 Memory layout

`core/ai_memory.hpp` defines `AiMemory`, held as `GameSession::aiMemory_`:

```text
AiMemory
├── shown[seat][suit]   how many cards of each suit a seat has played
├── voids[seat][suit]   true when a seat failed to follow that suit
├── tens[4]             one record per ten-card (indexed by suit)
│   ├── played          has this ten appeared?
│   ├── playedSeat      who played it
│   ├── captorTeam      which team won the trick that captured it
│   └── trick           which trick number
├── recent[]            exact public cards of the last N tricks (seat/card/trick)
├── window_             N, from Rules.aiMemoryTricks (default 13)
└── tricks              tricks completed this round
```

Facts derived from a seat's own hand stay with that seat: `unseen(seat, suit,
hand)` subtracts that seat's own cards, so two AI partners can share public
history without one learning the other's hand. `playCard()` → `observePlay()`
records suits, certain voids and tens; `resolveTrick()` → `observeTrick()`
assigns the captor team, then forgets identities older than the window. The
snapshot stores it under `"aiMemory"` (older saves start empty), and
`hintCard()` only reads it with a copied RNG.

### 12.3 Decisions made during planning

- Upgrade Hard; do not add a fourth difficulty (that would need UI work).
- No-leading-tens is universal (Easy/Normal/Hard); **#42 F5 adds one Hard-only
  exception** for a safe master ten, which needs memory but no hidden hands.
- Randomised A-K-Q-J lead for Normal/Hard only; Easy is already random. Restrict
  it to a complete, single-suit quartet in the non-trump lead pool.
- Wire counting, void inference, ten memory, partner protection and master-card
  leads. The old trump-cut behaviour was deleted in #42 as behaviour-identical.
- Public information only, plus the seat's own hand: one `AiMemory` per game,
  per-seat views, public facts shared.
- Save it in the snapshot; hints read but never write it.
- Bank a ten whenever last with partner winning, even if an opponent trumped
  earlier (F2); also in 3rd place when partner's card is the highest remaining
  card of its suit and the last opponent cannot trump. Remember exact cards for
  the last N tricks (default 13) so "highest remaining" can be verified.
- Never dump a ten while another card is legal (F3); otherwise dump the lowest
  card from the most used-up suit.
- On lead, prefer the highest master card (H6) and a safe master ten (F5); both
  fall back to the old highest-card / no-ten rules when their conditions fail.
- Protect a partner's ten exactly like your own.
- Verify with inference unit tests plus a paired seeded simulator.

### 12.4 File map

| File | Role |
|---|---|
| `10Mahra/core/ai_memory.hpp` | memory state, inference helpers, JSON |
| `10Mahra/core/game_core.hpp/.cpp` | memory member, observation hooks, chooser, `decideRound()` (#41) |
| `10Mahra/core/rules.hpp` | `aiDifficulty` and `aiMemoryTricks` settings |
| `10Mahra/sim/simulator.hpp`, `sim/sim_main.cpp` | invariant checks and paired seeded comparisons |
| `10Mahra/tests/test_ai_memory.cpp` | inference + serialisation tests (`ai_memory_tests`) |
| `10Mahra/tests/test_game_core.cpp` | lead rules, memory round-trip and the #41 round-verdict tests |
