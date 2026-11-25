// tests/test_game_core.cpp — unit tests for the rules, linked only to core (#40).
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include <algorithm>

#include "game_core.hpp"
#include "simulator.hpp"

using namespace nepali;

namespace {

Suit ledSuit(const std::vector<nlohmann::json>& events) {
    for (auto it = events.rbegin(); it != events.rend(); ++it) {
        const std::string type = (*it).value("type", "");
        if (type == "trick_clear" || type == "trick_complete") break;
        if (type == "card_played")
            return Card::fromId((*it)["card"]["id"].get<std::string>()).suit;
    }
    return Suit::Spades;  // caller guarantees a partial trick
}

}  // namespace

TEST_CASE("two-stage deal conserves all 52 cards") {
    GameSession g;
    std::vector<nlohmann::json> events;
    g.newGame(events);

    CHECK(g.phase() == Phase::TrumpSelection);
    CHECK(g.roundNumber() == 1);
    CHECK(g.dealer() == 3);              // East deals first
    CHECK(g.picker() == 0);              // so South picks trump in round 1
    for (int seat = 0; seat < 4; ++seat)
        CHECK(g.hand(seat).size() == 5);
    CHECK(g.undealtCount() == 32);
    CHECK(g.trickCards() == 0);
    CHECK(sim::totalCards(g) == 52);

    const auto& deal = events.front();
    CHECK(deal["type"] == "deal_part");
    CHECK(deal["phase"] == "trump_pick");
    CHECK(deal["you"].size() == 5);
    CHECK(deal["picker"] == 0);
    CHECK(deal["dealer"] == 3);
}

TEST_CASE("trump pick completes the deal and the picker leads") {
    GameSession g;
    std::vector<nlohmann::json> events;
    g.newGame(events);

    CHECK(g.pickTrump(1, Suit::Hearts, events) == GameSession::PickResult::NotSelecting);
    CHECK(g.playSeatCard(0, Card(Suit::Spades, Rank::Two), events) ==
          GameSession::PlayResult::NotYourTurn);
    CHECK(g.pickTrump(0, Suit::Hearts, events) == GameSession::PickResult::Ok);

    CHECK(g.phase() == Phase::Playing);
    CHECK(g.trump() == Suit::Hearts);
    CHECK(g.trumpChosen());
    CHECK(g.turn() == 0);                // picker leads trick 1
    for (int seat = 0; seat < 4; ++seat)
        CHECK(g.hand(seat).size() == 13);
    CHECK(g.undealtCount() == 0);
    CHECK(sim::totalCards(g) == 52);

    bool sawPlayStart = false;
    for (const auto& j : events)
        if (j["type"] == "play_start") {
            sawPlayStart = true;
            CHECK(j["turn"] == 0);
            CHECK(j["trump"] == "H");
        }
    CHECK(sawPlayStart);
}

TEST_CASE("illegal cards and follow-suit violations are rejected") {
    GameSession g;
    std::vector<nlohmann::json> events;
    g.newGame(events);
    g.pickTrump(0, Suit::Clubs, events);

    // After the full deal every real card is in some hand, so use an invalid
    // rank to exercise the card.valid() rejection path.
    const Card bad(Suit::Spades, static_cast<Rank>(1));
    CHECK(g.playSeatCard(0, bad, events) == GameSession::PlayResult::IllegalCard);

    // Play seat 0 like a client would, until an AI won the previous trick and
    // leaves a partial trick where follow-suit actually applies.
    bool found = false;
    for (int step = 0; step < 400 && !found; ++step) {
        if (g.phase() == Phase::RoundOver) {
            events.clear();
            g.startRound(events);
            continue;
        }
        if (g.phase() == Phase::Playing && g.turn() == 0) {
            if (g.trickCards() > 0) { found = true; break; }
            const auto& hand = g.hand(0);
            const auto legal = std::find_if(hand.begin(), hand.end(),
                [&](const Card& c) { return g.cardPlayable(0, c); });
            REQUIRE(legal != hand.end());
            REQUIRE(g.playSeatCard(0, *legal, events) == GameSession::PlayResult::Ok);
        }
    }
    REQUIRE(found);

    const Suit led = ledSuit(events);
    const auto& hand = g.hand(0);
    const bool hasLed = std::any_of(hand.begin(), hand.end(),
                                    [&](const Card& c) { return c.suit == led; });
    for (const Card& c : hand)
        CHECK(g.cardPlayable(0, c) == (hasLed ? (c.suit == led) : true));

    if (hasLed) {
        const auto it = std::find_if(hand.begin(), hand.end(),
                                     [&](const Card& c) { return c.suit != led; });
        REQUIRE(it != hand.end());
        CHECK(g.playSeatCard(0, *it, events) == GameSession::PlayResult::IllegalCard);
    }
}

TEST_CASE("a full round satisfies every invariant") {
    GameSession g;
    g.setHumanSeats({false, false, false, false});
    std::vector<nlohmann::json> events;
    g.newGame(events);
    const auto rs = sim::playRound(g, events, "unit");

    CHECK(rs.roundOver);
    CHECK(rs.tricks >= 1);
    CHECK(rs.tricks <= 13);
    CHECK(rs.tens[0] + rs.tens[1] >= 3);
    CHECK(rs.tens[0] + rs.tens[1] <= 4);
    CHECK(rs.cardsWon[0] + rs.cardsWon[1] == 4 * rs.tricks);
    CHECK(sim::totalCards(g) == 52);
}

TEST_CASE("simulator fuzzes 200 rounds without breaking an invariant") {
    const auto st = sim::run(200, "unit-fuzz");
    CHECK(st.games == 200);
    CHECK(st.teamWins[0] + st.teamWins[1] + st.ties == 200);
    CHECK(st.sweeps + st.threeTens + st.ties == 200);
}
