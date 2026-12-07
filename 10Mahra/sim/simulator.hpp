// sim/simulator.hpp — headless AI-vs-AI driver + invariant checks (#40).
// Header-only so both the tests and the CLI can use it without extra targets.
#pragma once

#include <array>
#include <cstddef>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "deck.hpp"
#include "game_core.hpp"

namespace nepali {
namespace sim {

#define SIM_ASSERT(cond, what)                                                  \
    do {                                                                        \
        if (!(cond))                                                            \
            throw std::runtime_error(std::string("simulator (") + ctx + "): " + \
                                     (what));                                   \
    } while (false)

struct Stats {
    long long games = 0;
    long long teamWins[2] = {0, 0};
    long long ties = 0;
    long long sweeps = 0;       // four_tens
    long long threeTens = 0;
    long long cardWins = 0;     // #41: 2–2 on tens, won on card count
    long long tricks = 0;
};

struct RoundState {
    int dealer = -1;
    Suit trump = Suit::Spades;
    std::vector<std::pair<int, Card>> trick;
    std::array<int, 2> tens{0, 0};
    std::array<int, 2> cardsWon{0, 0};
    int tricks = 0;
    bool roundOver = false;
    bool tie = false;
    int winnerTeam = -1;
    std::string reason;
};

inline bool validSuitLetter(char ch) {
    return ch == 'S' || ch == 'H' || ch == 'D' || ch == 'C';
}

inline int totalCards(const GameSession& s) {
    // Played cards leave hands and the current trick after each resolveTrick();
    // cardsWon_ is the captured pile that keeps the accounting at 52.
    int n = s.undealtCount() + s.trickCards()
          + s.teamCardsWon(0) + s.teamCardsWon(1);
    for (int seat = 0; seat < 4; ++seat)
        n += static_cast<int>(s.hand(seat).size());
    return n;
}

inline void checkConservation(const GameSession& s, const char* ctx) {
    SIM_ASSERT(totalCards(s) == 52, "cards are not conserved (got " +
               std::to_string(totalCards(s)) + ", expected 52)");
}

// Validate one event batch from GameSession and fold it into `rs`.
inline void checkEvents(const GameSession& s,
                        const std::vector<nlohmann::json>& batch,
                        RoundState& rs, const char* ctx) {
    for (const auto& j : batch) {
        const std::string type = j.at("type").get<std::string>();

        if (type == "deal_part") {
            const auto counts = j.at("counts").get<std::vector<int>>();
            SIM_ASSERT(counts.size() == 4, "deal_part counts must have 4 entries");
            // #25: one deal_part per seat now; distinguish stages by phase.
            const bool first = (j.at("phase").get<std::string>() == "trump_pick");
            const int expected = first ? 5 : 13;
            for (int c : counts)
                SIM_ASSERT(c == expected, "deal_part hand size is not 5/13 (got " +
                           std::to_string(c) + ", expected " +
                           std::to_string(expected) + ")");
            SIM_ASSERT(j.at("you").size() == static_cast<size_t>(expected),
                       "South's deal_part hand has the wrong size");
            // Set the dealer on either stage: a validation batch may start at
            // the trump pick (so this is the first deal_part it sees).
            rs.dealer = j.at("dealer").get<int>();
            SIM_ASSERT(0 <= rs.dealer && rs.dealer <= 3, "dealer out of range");
            if (first) {
                rs.tens = {0, 0};
                rs.cardsWon = {0, 0};
                rs.tricks = 0;
                rs.trick.clear();
            }
            SIM_ASSERT(j.at("picker").get<int>() == (rs.dealer + 1) % 4,
                       "picker must be dealer + 1");
        } else if (type == "trump_picked") {
            const std::string letter = j.at("suit").get<std::string>();
            SIM_ASSERT(letter.size() == 1 && validSuitLetter(letter[0]),
                       "bad trump suit in trump_picked");
        } else if (type == "play_start") {
            const std::string letter = j.at("trump").get<std::string>();
            SIM_ASSERT(letter.size() == 1 && validSuitLetter(letter[0]),
                       "bad trump suit in play_start");
            rs.trump = static_cast<Suit>(std::string("SHDC").find(letter[0]));
            SIM_ASSERT(j.at("turn").get<int>() == (rs.dealer + 1) % 4,
                       "picker must lead the first trick");
        } else if (type == "card_played") {
            const Card c = Card::fromId(j.at("card").at("id").get<std::string>());
            SIM_ASSERT(c.valid(), "invalid card id played");
            const int seat = j.at("seat").get<int>();
            SIM_ASSERT(0 <= seat && seat <= 3, "seat out of range");
            rs.trick.emplace_back(seat, c);
        } else if (type == "trick_complete") {
            SIM_ASSERT(rs.trick.size() == 4, "trick_complete without 4 cards");
            const Suit led = rs.trick.front().second.suit;
            int best = -1, winner = -1;
            for (const auto& pc : rs.trick) {
                const int score = pc.second.suit == rs.trump
                    ? 100 + pc.second.strength()
                    : (pc.second.suit == led ? pc.second.strength() : 0);
                if (score > best) { best = score; winner = pc.first; }
            }
            SIM_ASSERT(j.at("winner").get<int>() == winner,
                       "trick winner is not the highest trump/led card");

            auto afterTens = j.at("tens").get<std::array<int, 2>>();
            auto afterCards = j.at("teamCards").get<std::array<int, 2>>();
            int capturedTens = 0;
            for (const auto& pc : rs.trick)
                if (pc.second.rank == Rank::Ten) ++capturedTens;
            const int wt = GameSession::teamOf(winner);
            SIM_ASSERT(afterTens[wt] == rs.tens[wt] + capturedTens &&
                       afterTens[1 - wt] == rs.tens[1 - wt],
                       "tens were not credited to the trick winner's team");
            SIM_ASSERT(afterCards[wt] == rs.cardsWon[wt] + 4 &&
                       afterCards[1 - wt] == rs.cardsWon[1 - wt],
                       "captured cards were not credited correctly");
            rs.tens = afterTens;
            rs.cardsWon = afterCards;

            SIM_ASSERT(rs.tens[0] + rs.tens[1] <= 4, "more than four tens captured");
            ++rs.tricks;
            SIM_ASSERT(j.at("trickNumber").get<int>() == rs.tricks,
                       "trickNumber does not match the card stream");
            SIM_ASSERT(j.at("turn").get<int>() == winner, "next leader is not the winner");
            SIM_ASSERT(rs.cardsWon[0] + rs.cardsWon[1] == 4 * rs.tricks,
                       "captured card total does not match trick count");
        } else if (type == "trick_clear") {
            rs.trick.clear();
        } else if (type == "round_over") {
            SIM_ASSERT(!rs.roundOver, "two round_over events in one round");
            SIM_ASSERT(s.phase() == Phase::RoundOver, "round_over before phase changed");
            rs.reason = j.at("reason").get<std::string>();
            rs.tie = j.at("tie").get<bool>();
            rs.winnerTeam = j.at("winnerTeam").get<int>();
            auto finalTens = j.at("tens").get<std::array<int, 2>>();
            SIM_ASSERT(finalTens == rs.tens, "round_over tens disagree with tricks");
            auto finalCards = j.at("teamCards").get<std::array<int, 2>>();
            SIM_ASSERT(finalCards == rs.cardsWon, "round_over card tally disagrees with tricks");
            SIM_ASSERT(finalCards[0] + finalCards[1] == 4 * rs.tricks,
                       "round_over card tally does not match trick count");

            if (rs.tie) {
                SIM_ASSERT((rs.reason == "tie" && rs.winnerTeam == -1 &&
                            finalTens == (std::array<int, 2>{2, 2}) &&
                            finalCards[0] == finalCards[1] && rs.tricks == 13),
                           "bad tie round");
            } else if (rs.reason == "card_count") {
                SIM_ASSERT(rs.winnerTeam == 0 || rs.winnerTeam == 1, "bad winner team");
                SIM_ASSERT(finalTens == (std::array<int, 2>{2, 2}) && rs.tricks == 13 &&
                           finalCards[rs.winnerTeam] > finalCards[1 - rs.winnerTeam],
                           "card-count win without more cards");
            } else {
                SIM_ASSERT(rs.winnerTeam == 0 || rs.winnerTeam == 1, "bad winner team");
                SIM_ASSERT(finalTens[rs.winnerTeam] >= 3 &&
                           finalTens[1 - rs.winnerTeam] <= 1,
                           "round ended without 3+ tens");
                SIM_ASSERT(rs.reason == (finalTens[rs.winnerTeam] == 4
                                             ? "four_tens" : "three_tens"),
                           "wrong round-over reason");
            }

            // #14: verify the configured rotation/tie rules, not just the
            // original house rule.
            const int nextDealer = j.at("dealer").get<int>();
            const Rules& rules = s.rules();
            int expected = rs.dealer;
            if (!rs.tie || rules.tie == TieRule::RotateDealer) {
                int step = 0;
                switch (rules.rotation) {
                    case DealerRotation::House:
                        step = (!rs.tie && rs.reason == "four_tens") ? 3 : 1; break;
                    case DealerRotation::Clockwise:     step = 1; break;
                    case DealerRotation::AntiClockwise: step = 3; break;
                    case DealerRotation::None:          step = 0; break;
                }
                expected = (rs.dealer + step) % 4;
            }
            SIM_ASSERT(nextDealer == expected, "dealer rotation is wrong");
            SIM_ASSERT(j.at("picker").get<int>() == (nextDealer + 1) % 4,
                       "next picker must be next dealer + 1");
            rs.roundOver = true;
        } else if (type == "error") {
            SIM_ASSERT(false, "unexpected error event: " +
                              j.at("message").get<std::string>());
        }
    }
    checkConservation(s, ctx);
}

// Drive one full round to round_over, validating every event batch.
inline RoundState playRound(GameSession& s, std::vector<nlohmann::json>& events,
                            const char* ctx = "round") {
    RoundState rs;
    size_t checked = 0;   // only validate newly produced events, not the whole log
    int steps = 0;
    while (true) {
        std::vector<nlohmann::json> batch(
            events.begin() + static_cast<std::ptrdiff_t>(checked), events.end());
        checkEvents(s, batch, rs, ctx);
        checked = events.size();
        if (rs.roundOver) return rs;
        SIM_ASSERT(s.playAiTurn(events), "no legal AI move while round is active");
        SIM_ASSERT(++steps < 200, "round did not terminate within 200 moves");
    }
}

// #16: same driver with explicit rules (and an optional seed for Easy AI).
inline Stats runWithRules(int games, const Rules& rules,
                          const char* ctx = "simulate", unsigned aiSeed = 0) {
    if (games <= 0) throw std::runtime_error("simulator: games must be positive");
    Stats st;
    GameSession s;
    s.setRules(rules);
    if (aiSeed) s.setAiSeed(aiSeed);
    s.setHumanSeats({false, false, false, false});  // all four seats played by AI
    std::vector<nlohmann::json> events;
    for (int i = 0; i < games; ++i) {
        events.clear();
        if (i == 0) s.newGame(events);
        else        s.startRound(events);
        const RoundState rs = playRound(s, events, ctx);
        ++st.games;
        st.tricks += rs.tricks;
        if (rs.tie) ++st.ties;
        else {
            ++st.teamWins[rs.winnerTeam];
            if (rs.reason == "card_count") ++st.cardWins;
            else if (rs.reason == "four_tens") ++st.sweeps;
            else ++st.threeTens;
        }
    }
    return st;
}

inline Stats run(int games, const char* ctx = "simulate") {
    return runWithRules(games, Rules{}, ctx);
}

inline std::string format(const Stats& st) {
    std::ostringstream out;
    const auto pct = [&](long long n) {
        return 100.0 * static_cast<double>(n) / static_cast<double>(st.games);
    };
    out << "games: " << st.games
        << "   team0 wins: " << st.teamWins[0] << " (" << pct(st.teamWins[0]) << "%)"
        << "   team1 wins: " << st.teamWins[1] << " (" << pct(st.teamWins[1]) << "%)"
        << "   ties: " << st.ties << " (" << pct(st.ties) << "%)"
        << "\nsweeps: " << st.sweeps
        << "   three-tens wins: " << st.threeTens
        << "   card-count wins: " << st.cardWins
        << "   avg tricks/round: "
        << (static_cast<double>(st.tricks) / static_cast<double>(st.games));
    return out.str();
}

// ------------------------------------------------------------ #17: trump comparison
// The pre-#17 placeholder: most-held suit, ties broken by total rank weight.
// Kept here (test/simulator code only) as the baseline. The game never calls it.
inline Suit chooseAiTrumpLegacy(const std::vector<Card>& hand) {
    std::array<int, 4> count{0, 0, 0, 0}, weight{0, 0, 0, 0};
    for (const Card& c : hand) {
        ++count[static_cast<int>(c.suit)];
        weight[static_cast<int>(c.suit)] += c.strength();
    }
    int best = 0;
    for (int s = 1; s < 4; ++s)
        if (count[s] > count[best] ||
            (count[s] == count[best] && weight[s] > weight[best]))
            best = s;
    return static_cast<Suit>(best);
}

struct TrumpComparison {
    long long games = 0;
    long long newPickerWins = 0;      // picker team won with the #17 heuristic
    long long legacyPickerWins = 0;   // picker team won with the old heuristic
    long long newPickerTens = 0;      // tens captured by the picker team
    long long legacyPickerTens = 0;
    long long newSweeps = 0;          // picker team took all four tens
    long long legacySweeps = 0;
    long long bothWon = 0;            // paired outcomes (same deal, both pickers)
    long long onlyNewWon = 0;
    long long onlyLegacyWon = 0;
    long long neitherWon = 0;
};

inline nlohmann::json cardIdArray(const std::vector<Card>& cards) {
    nlohmann::json out = nlohmann::json::array();
    for (const Card& c : cards) out.push_back(c.id());
    return out;
}

// A valid trump-pause snapshot built from a seeded deal. Using fromJson()
// keeps the comparison honest: both pickers get byte-identical state.
inline nlohmann::json dealSnapshot(const std::vector<Card> hands[4],
                                   const std::vector<Card>& deck,
                                   int dealer, int picker, const Rules& rules) {
    nlohmann::json h = nlohmann::json::array();
    for (int s = 0; s < 4; ++s) h.push_back(cardIdArray(hands[s]));
    return {{"version", GameSession::kSnapshotVersion}, {"phase", "trump_pick"},
            {"round", 1}, {"dealer", dealer}, {"picker", picker},
            {"leader", picker}, {"turn", -1}, {"trump", "S"},
            {"trumpChosen", false}, {"trickNumber", 0},
            {"tens", {0, 0}}, {"cardsWon", {0, 0}},
            {"hands", h}, {"deck", cardIdArray(deck)},
            {"trick", nlohmann::json::array()},
            {"humanSeats", {true, true, true, true}},  // no auto-play before pick
            {"rules", rules.toJson()},
            {"matchWins", {0, 0}}, {"matchOver", false},
            {"history", nlohmann::json::array()}};
}

// Play one seeded deal twice — only the trump suit differs. Card play is the
// same chooseAiCard() in both runs, so any gap is due to the trump pick alone.
inline TrumpComparison compareTrumpPickers(int games, unsigned seed = 17u) {
    const char* ctx = "trump-compare";   // SIM_ASSERT's message context
    if (games <= 0) throw std::runtime_error("trump comparison: games must be positive");
    TrumpComparison cmp;
    Rules rules;
    rules.requireFaceCard = false;   // no redeals: both runs keep the same 13 cards
    rules.matchTarget = 0;
    std::mt19937 rng{seed};

    for (int i = 0; i < games; ++i) {
        std::vector<Card> deck = makeFullDeck();
        shuffleDeck(deck, rng);
        std::vector<Card> hands[4];
        for (int n = 0; n < GameSession::kFirstDeal; ++n)
            for (int seat = 0; seat < 4; ++seat) {
                hands[seat].push_back(deck.front());
                deck.erase(deck.begin());
            }
        const int dealer = i % 4;
        const int picker = (dealer + 1) % 4;
        const nlohmann::json deal = dealSnapshot(hands, deck, dealer, picker, rules);

        auto playVariant = [&](Suit suit) {
            GameSession g;
            g.setRules(rules);
            // The deal snapshot carries no AI generator, so without this the
            // session would seed itself from std::random_device and any random
            // AI choice would differ between the two variants and between runs.
            g.setAiSeed(seed * 2654435761u + static_cast<unsigned>(i) + 1u);
            SIM_ASSERT(g.fromJson(deal), "comparison deal snapshot was rejected");
            std::vector<nlohmann::json> ev;
            SIM_ASSERT(g.pickTrump(picker, suit, ev) == GameSession::PickResult::Ok,
                       "comparison trump pick failed");
            g.setHumanSeats({false, false, false, false});  // now drive all seats
            return playRound(g, ev, "trump-compare");
        };

        const RoundState fresh = playVariant(::nepali::chooseAiTrump(hands[picker]));
        const RoundState legacy = playVariant(chooseAiTrumpLegacy(hands[picker]));
        const int pickerTeam = GameSession::teamOf(picker);
        const bool freshWon = !fresh.tie && fresh.winnerTeam == pickerTeam;
        const bool legacyWon = !legacy.tie && legacy.winnerTeam == pickerTeam;

        ++cmp.games;
        if (freshWon)  ++cmp.newPickerWins;
        if (legacyWon) ++cmp.legacyPickerWins;
        cmp.newPickerTens  += fresh.tens[pickerTeam];
        cmp.legacyPickerTens += legacy.tens[pickerTeam];
        cmp.newSweeps  += (!fresh.tie && fresh.tens[pickerTeam] == 4);
        cmp.legacySweeps += (!legacy.tie && legacy.tens[pickerTeam] == 4);
        if (freshWon && legacyWon) ++cmp.bothWon;
        else if (freshWon)         ++cmp.onlyNewWon;
        else if (legacyWon)        ++cmp.onlyLegacyWon;
        else                       ++cmp.neitherWon;
    }
    return cmp;
}

// #39: paired seeded deals for the upgraded Hard policy vs stateless Normal.
// Everything except aiDifficulty is byte-identical, so the gap is due to the
// smart choices alone.
struct SmartComparison {
    long long games = 0;
    long long hardWins = 0;
    long long normalWins = 0;
    long long hardTens = 0;
    long long normalTens = 0;
    long long bothWon = 0;
    long long onlyHard = 0;
    long long onlyNormal = 0;
    long long neither = 0;
};

inline SmartComparison compareSmartAi(int games, unsigned seed = 39u) {
    const char* ctx = "smart-compare";   // SIM_ASSERT's message context
    if (games <= 0) throw std::runtime_error("smart comparison: games must be positive");
    SmartComparison cmp;
    std::mt19937 rng{seed};
    Rules base;
    base.requireFaceCard = false;   // no redeals: both variants get identical cards
    base.matchTarget = 0;

    for (int i = 0; i < games; ++i) {
        std::vector<Card> deck = makeFullDeck();
        shuffleDeck(deck, rng);
        std::vector<Card> hands[4];
        for (int n = 0; n < GameSession::kFirstDeal; ++n)
            for (int seat = 0; seat < 4; ++seat) {
                hands[seat].push_back(deck.front());
                deck.erase(deck.begin());
            }
        const int dealer = i % 4;
        const int picker = (dealer + 1) % 4;
        const Suit trump = ::nepali::chooseAiTrump(hands[picker]);   // same in both

        auto playVariant = [&](AiDifficulty level) {
            Rules rules = base;
            rules.aiDifficulty = level;
            GameSession g;
            g.setRules(rules);
            // Same per-deal AI seed for both difficulty variants (see above).
            g.setAiSeed(seed * 2654435761u + static_cast<unsigned>(i) + 1u);
            const nlohmann::json deal = dealSnapshot(hands, deck, dealer, picker, rules);
            SIM_ASSERT(g.fromJson(deal), "smart comparison snapshot rejected");
            std::vector<nlohmann::json> ev;
            SIM_ASSERT(g.pickTrump(picker, trump, ev) == GameSession::PickResult::Ok,
                       "smart comparison trump pick failed");
            g.setHumanSeats({false, false, false, false});
            return playRound(g, ev, "smart-compare");
        };

        const RoundState hard = playVariant(AiDifficulty::Hard);
        const RoundState normal = playVariant(AiDifficulty::Normal);
        const bool hardWon = !hard.tie && hard.winnerTeam == 0;
        const bool normalWon = !normal.tie && normal.winnerTeam == 0;
        ++cmp.games;
        if (hardWon) ++cmp.hardWins;
        if (normalWon) ++cmp.normalWins;
        cmp.hardTens += hard.tens[0];
        cmp.normalTens += normal.tens[0];
        if (hardWon && normalWon) ++cmp.bothWon;
        else if (hardWon) ++cmp.onlyHard;
        else if (normalWon) ++cmp.onlyNormal;
        else ++cmp.neither;
    }
    return cmp;
}

inline std::string format(const TrumpComparison& cmp) {
    std::ostringstream out;
    const auto pct = [&](long long n) {
        return 100.0 * static_cast<double>(n) / static_cast<double>(cmp.games);
    };
    out << "paired deals: " << cmp.games
        << "\n#17 picker team wins: " << cmp.newPickerWins << " (" << pct(cmp.newPickerWins) << "%)"
        << "\nlegacy picker team wins: " << cmp.legacyPickerWins << " (" << pct(cmp.legacyPickerWins) << "%)"
        << "\npicker-team tens: #17 " << cmp.newPickerTens << " vs legacy " << cmp.legacyPickerTens
        << "\nsweeps: #17 " << cmp.newSweeps << " vs legacy " << cmp.legacySweeps
        << "\npairs: both " << cmp.bothWon << ", only #17 " << cmp.onlyNewWon
        << ", only legacy " << cmp.onlyLegacyWon << ", neither " << cmp.neitherWon;
    return out.str();
}

inline std::string format(const SmartComparison& cmp) {
    std::ostringstream out;
    const auto pct = [&](long long n) {
        return 100.0 * static_cast<double>(n) / static_cast<double>(cmp.games);
    };
    out << "paired deals: " << cmp.games
        << "\n#39 Hard team0 wins: " << cmp.hardWins << " (" << pct(cmp.hardWins) << "%)"
        << "\nNormal team0 wins: " << cmp.normalWins << " (" << pct(cmp.normalWins) << "%)"
        << "\nteam0 tens: #39 " << cmp.hardTens << " vs Normal " << cmp.normalTens
        << "\npairs: both " << cmp.bothWon << ", only #39 " << cmp.onlyHard
        << ", only Normal " << cmp.onlyNormal << ", neither " << cmp.neither;
    return out.str();
}

// ---- experiment (#42): mixed-team paired match. Candidate (diff,flags) vs
// baseline. Each deal is played twice with the pairs swapped, so seat, picker
// and dealer advantage cancel out. The AI RNG is seeded per deal, so a run is
// exactly repeatable. Flags were Hard-AI feature bits (F2/F3/F5/H6); they were
// retired after the winning rules were baked in.
struct MixedResult {
    long long games = 0;
    double score = 0, score2 = 0;      // per-deal score and its square (for CI)
    long long candTens = 0, baseTens = 0;
    long long candWins = 0, baseWins = 0;
};

inline MixedResult mixedMatch(int games, unsigned seed, AiDifficulty cd, unsigned cf,
                              AiDifficulty bd, unsigned bf) {
    if (games <= 0) throw std::runtime_error("mixed match: games must be positive");
    // Flag arguments are kept so the documented `match` commands still parse,
    // but the Hard feature flags were retired in Phase 5.
    (void)cf;
    (void)bf;
    const char* ctx = "mixed";
    MixedResult res;
    std::mt19937 rng{seed};
    Rules base;
    base.requireFaceCard = false;      // no redeals: both runs keep the same cards
    base.matchTarget = 0;
    for (int i = 0; i < games; ++i) {
        std::vector<Card> deck = makeFullDeck();
        shuffleDeck(deck, rng);
        std::vector<Card> hands[4];
        for (int n = 0; n < GameSession::kFirstDeal; ++n)
            for (int seat = 0; seat < 4; ++seat) {
                hands[seat].push_back(deck.front());
                deck.erase(deck.begin());
            }
        const int dealer = i % 4, picker = (dealer + 1) % 4;
        const Suit trump = ::nepali::chooseAiTrump(hands[picker]);   // same in both
        double dealScore = 0;
        for (int candTeam = 0; candTeam < 2; ++candTeam) {
            GameSession g;
            g.setRules(base);
            // Same AI RNG seed for both seat assignments of a deal: repeatable.
            g.setAiSeed(seed * 2654435761u + static_cast<unsigned>(i) + 1u);
            SIM_ASSERT(g.fromJson(dealSnapshot(hands, deck, dealer, picker, base)),
                       "snapshot rejected");
            for (int seat = 0; seat < 4; ++seat)
                if (seat % 2 == candTeam) g.setSeatDifficulty(seat, cd);
                else                      g.setSeatDifficulty(seat, bd);
            std::vector<nlohmann::json> ev;
            SIM_ASSERT(g.pickTrump(picker, trump, ev) == GameSession::PickResult::Ok,
                       "trump pick failed");
            g.setHumanSeats({false, false, false, false});
            const RoundState r = playRound(g, ev, ctx);
            const bool w = !r.tie && r.winnerTeam == candTeam;
            const bool l = !r.tie && r.winnerTeam != candTeam;
            dealScore += w ? 1.0 : (l ? 0.0 : 0.5);
            if (w) ++res.candWins;
            if (l) ++res.baseWins;
            res.candTens += r.tens[candTeam];
            res.baseTens += r.tens[1 - candTeam];
            ++res.games;
        }
        res.score += dealScore;
        res.score2 += dealScore * dealScore;
    }
    return res;
}

#undef SIM_ASSERT

}  // namespace sim
}  // namespace nepali
