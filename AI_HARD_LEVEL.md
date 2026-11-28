# 🧠 Hard AI (roadmap #39) — how it works

This document explains the upgraded **Hard** AI in `10Mahra/`. It is intended to be
committed (unlike `IDEAS_ROADMAP.md`, which is gitignored).

Hard is the only level whose **trick-following** decisions #39 changed. **Easy**
(random legal card) and **Normal** (cheapest winner, else lowest dump) keep their
policies except for the two **lead** conventions in §4: the no-leading-tens rule
(shared by all three levels) and the randomised A-K-Q-J lead (Normal/Hard only).
`Rules.aiDifficulty` is one global setting for every AI seat; there is no
per-seat difficulty yet.

## 1. Guiding principle

> The AI learns from what everybody can see. It never peeks at hidden hands.

Allowed information:
- its own hand (same as any player),
- every played card and who played it,
- public card counts, the current trick, trump, trick number,
- tens already captured by each team.

Not allowed: another seat's actual hand. This keeps the simulator honest and
preserves the #25 privacy rule — the memory is host-only and never sent to clients.

## 2. Where the memory lives

`core/ai_memory.hpp` defines `AiMemory`, held as `GameSession::aiMemory_`.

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
hand)` subtracts the cards that seat holds, so two AI partners can share public
history without one learning the other's hand.

The memory is:
- **reset** at the start of every round (`startRound()` and `reset()`),
- **updated** from the same public events clients receive:
  - `playCard()` → `observePlay()` (records suit shown, a certain void when the
    card does not follow the led suit, and tens played),
  - `resolveTrick()` → `observeTrick()` (sets the captor team for tens in that
    trick, then forgets card identities older than the window),
- **sized** by `Rules.aiMemoryTricks` (default 13, Settings offers 5/8/13),
- **serialized** in the #15 snapshot under `"aiMemory"`. Older snapshots without
  the field simply start with empty memory.

`hintCard()` calls the same chooser but only **reads** memory; it copies the RNG
and never mutates memory or live state, so asking for a hint cannot change play.

## 3. Inference rules

### Counting unseen cards

```text
unseen(seat, suit) = 13 − (cards of suit played by all four seats)
                         − (cards of suit in that seat's own hand)
```

Used to judge how much future value a card has: a suit with few unseen cards is
"used up" and its remaining cards cannot win much.

### Void inference

- **Certain void:** a seat played a card of a different suit when it was not
  leading and did not follow the led suit.
- **Soft void:** a seat has played **5 or more** cards and has never shown the
  suit. This is a probability hint, not a fact, and is used only to shape the
  dump choice.

### Ten memory

Each ten records who played it, which trick it appeared in and which team
captured it. `liveTen(suit)` is true until that ten has been played. The chooser
uses all of it: spent suits are preferred when dumping (`liveTen`), a ten is
never dumped while the opponents are one captured ten from winning
(`captorTeam`), and a ten played by an opponent in the current trick can justify
an early trump-cut when the next opponent is known void in trump (`playedSeat`).
`trick` is used when `observeTrick()` assigns the captor.

## 4. Card-play decisions

The chooser is `GameSession::chooseAiCardFor()`, shared by normal play and hints.
After building the legal cards and finding the current winning seat/score:

### Leading a trick

**Shared by Easy, Normal and Hard:** never lead a ten while holding another
card. Leading has no follow-suit constraint, so every held card is legal; the
ten is simply removed from the candidate pool. Two exceptions where a ten is
unavoidable and is played: it is the **last card** in hand, or the **entire
hand is tens**. A ten can still be played normally when *following* to a trick.

**Normal and Hard only:** if the lead pool holds **A K Q J of one suit**, the
lead is random among just those four instead of always the Ace — any of them
wins the trick unless an opponent trumps, so always spending the Ace adds
nothing. The quartet must be complete and in one suit; a partial set, a set
split across suits, or a trump-suit quartet with other cards in hand falls back
to the ordinary rule. Easy already chooses randomly over all legal cards and is
untouched.

Otherwise (Normal and Hard): prefer the highest non-trump card; lead trump only
if nothing else.

### Partner is winning the trick

The team already holds the high card. Two cases:

1. **Safe to bank a ten:** the AI is **last to play**, its team holds the high
   card, and **no opponent has played a trump** in this trick. Play a ten if one
   is legal — the team keeps the trick either way, so this adds a ten for free.
2. **Otherwise:** discard cheaply. Pick the lowest legal **non-trump** card from
   the suit with the fewest unseen cards. If only one card is legal, play it.

The partner's played card is treated as the "signal": a high lead (J/Q/K/A)
reinforces holding back; there is no extra message on the wire.

**Third-place banking (#39):** when the AI is 3rd and its partner is winning, a
ten can also be banked if partner's card is the **highest remaining card of its
suit**. That is true for an Ace always, for a King once the Ace is remembered as
played, a Queen once A+K are remembered, and a Jack once A+K+Q are remembered
(`wasPlayed()` over the last N tricks). The one opponent still to play must not
be able to trump: either it is not projected void in that suit (so it must follow
suit), or it is **known void in trump**. If the suit itself is trump, a top card
cannot be beaten at all. This applies to Hard only, regardless of the current
ten counts; the original last-to-play rule above is unchanged.

### Opponent is winning the trick

1. **Trump-cut:** if a ten is in the trick, the AI is last, no opponent has
   played a trump, and it holds a trump that beats the current winner, play the
   **lowest sufficient trump**. This also rescues a partner's ten — any ten in
   the trick is worth saving for the team.
2. Otherwise play the cheapest card that wins the trick.
3. If nothing can win, dump from the most used-up suit as above.

The conditions are deliberately narrow: trumping is optional in this game, and
burning a trump on an ordinary trick is usually a loss.

## 5. Design decisions made during planning

These were settled one question at a time before implementation:

- Upgrade **Hard**; do not add a fourth difficulty (that would need UI work).
- Make the no-leading-tens rule **universal** (Easy/Normal/Hard): giving away a
  ten as a lead is never good, and it needs no memory or inference.
- Randomise an A-K-Q-J lead for **Normal/Hard** only; Easy is already random.
  Restrict it to a complete, single-suit quartet in the non-trump lead pool.
- Implement all six behaviours: counting, void inference, ten memory,
  trump-cut, partner protection, partner signalling — all wired into the chooser.
- Public information only, plus the seat's own hand.
- One `AiMemory` per game, per-seat views, public facts shared.
- Save it in the snapshot; hints read it but never write it.
- Bank a ten when last, team high card, no opponent trump; also in 3rd place
  when partner's card is the highest remaining card of its suit and the last
  opponent cannot trump (see §4). Remember exact cards for the last N tricks
  (default 13) so "highest remaining" can be verified.
- When not last, dump the lowest card but choose it using the counted suits.
- Protect a partner's ten exactly like your own.
- Verify with inference unit tests plus a paired seeded simulator.

## 6. Tests and measurements

- `tests/test_ai_memory.cpp` — unit tests for shown cards, certain/soft voids,
  ten records, unseen counts and JSON round-trip. Seventh CTest suite
  (`ai_memory_tests`).
- `tests/test_game_core.cpp` — snapshot round-trip now compares `aiMemory`, and
  covers the lead rules: no ten led while another card is held, the
  last-card/all-tens exceptions, a ten still playable mid-trick, randomised
  A-K-Q-J leads for Normal/Hard, the partial/split/trump fallbacks, and Easy
  remaining random over all legal cards.
- `sim/simulator.hpp` + `sim/sim_main.cpp` — `nepali_sim smart [games] [seed]`
  runs the **same seeded deals** under Hard and Normal and reports paired wins.
- `nepali_sim 10000` still checks all invariants (52 cards conserved, legality,
  tens <= 4, no illegal moves).

Measured result after the lead-rule changes (10,000 games, seed 39,
`nepali_sim smart 10000 39`): Hard team0 wins **33.51%** vs Normal **36.02%**;
team0 tens **19,218** vs **19,484**. Hard produces **3.96 percentage points more
ties** (33.89% vs 29.93%) and fewer team0 sweeps (4,844 vs 5,422), because it
avoids overtaking and dumps safer cards. It is a more defensive policy, not a
stronger winning policy in these symmetric AI-vs-AI runs. (The earlier 1.8 pp
figure predates the lead rules.)

After the 3rd-place banking and ten-memory decisions (`nepali_sim smart 5000`,
default seed): Hard team0 wins **32.00%** vs Normal **35.52%**, team0 tens
**9,496** vs **9,662** (up from 9,454 before the ten-memory wiring). The paired
comparison still shows the defensive policy trading wins for ties; the new
decisions recover some tens but do not remove that gap.

A true head-to-head (team 0 = Hard, team 1 = Normal) is not yet possible:
`Rules.aiDifficulty` is global. That would be a useful follow-up.

## 7. File map

| File | Role |
|---|---|
| `10Mahra/core/ai_memory.hpp` | memory state, inference helpers, JSON |
| `10Mahra/core/game_core.hpp/.cpp` | memory member, observation hooks, chooser |
| `10Mahra/core/rules.hpp` | `aiMemoryTricks` window setting (default 13) |
| `10Mahra/sim/simulator.hpp`, `sim_main.cpp` | paired seeded comparison |
| `10Mahra/tests/test_ai_memory.cpp` | inference + serialisation tests |
| `10Mahra/tests/test_game_core.cpp` | snapshot includes the memory |
| `IDEAS_ROADMAP.md` | item #39 status (gitignored draft) |
