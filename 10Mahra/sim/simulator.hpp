// sim/simulator.hpp — headless AI-vs-AI driver + invariant checks (#40).
// Header-only so both the tests and the CLI can use it without extra targets.
#pragma once

#include <array>
#include <cstddef>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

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
            if (first) {
                rs.dealer = j.at("dealer").get<int>();
                SIM_ASSERT(0 <= rs.dealer && rs.dealer <= 3, "dealer out of range");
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

            if (rs.tie) {
                SIM_ASSERT((rs.reason == "tie" && rs.winnerTeam == -1 &&
                            finalTens == (std::array<int, 2>{2, 2}) && rs.tricks == 13),
                           "bad tie round");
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

inline Stats run(int games, const char* ctx = "simulate") {
    if (games <= 0) throw std::runtime_error("simulator: games must be positive");
    Stats st;
    GameSession s;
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
            if (rs.reason == "four_tens") ++st.sweeps;
            else ++st.threeTens;
        }
    }
    return st;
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
        << "   avg tricks/round: "
        << (static_cast<double>(st.tricks) / static_cast<double>(st.games));
    return out.str();
}

#undef SIM_ASSERT

}  // namespace sim
}  // namespace nepali
