// tests/test_game_core.cpp — unit tests for the rules, linked only to core (#40).
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include <algorithm>

#include "game_core.hpp"
#include "simulator.hpp"

using namespace nepali;

namespace {

Suit ledSuit(const std::vector<nlohmann::json>& events) {
    // Scan back to the start of the current trick, keeping the earliest
    // card_played: that one led the trick. (The latest card is only the led
    // suit when exactly one card has been played.)
    Suit led = Suit::Spades;
    for (auto it = events.rbegin(); it != events.rend(); ++it) {
        const std::string type = (*it).value("type", "");
        if (type == "trick_clear" || type == "trick_complete") break;
        if (type == "card_played")
            led = Card::fromId((*it)["card"]["id"].get<std::string>()).suit;
    }
    return led;  // caller guarantees a partial trick
}

bool handHasFaceCard(const nlohmann::json& cards) {
    for (const auto& c : cards) {
        const std::string rank = c.value("rank", std::string());
        if (rank == "J" || rank == "Q" || rank == "K" || rank == "A") return true;
    }
    return false;
}

std::vector<Card> handOf(std::initializer_list<const char*> ids) {
    std::vector<Card> hand;
    for (const char* id : ids) hand.push_back(Card::fromId(id));
    return hand;
}

// A valid mid-trick Playing snapshot: seat 0 holds `seat0`, `trick` is on the
// table, and the rest of the deck is distributed among the other three seats.
nlohmann::json playSnapshot(const Rules& rules, int turn, Suit trump,
                            const std::vector<Card>& seat0,
                            const std::vector<std::pair<int, Card>>& trick,
                            bool seat0Human = false) {
    auto used = [&](const Card& c) {
        for (const auto& p : trick) if (p.second == c) return true;
        for (const auto& c0 : seat0) if (c0 == c) return true;
        return false;
    };
    std::vector<Card> rest;
    for (const Card& c : makeFullDeck()) if (!used(c)) rest.push_back(c);
    std::vector<Card> hands[4] = {seat0, {}, {}, {}};
    for (std::size_t i = 0; i < rest.size(); ++i)
        hands[1 + (i % 3)].push_back(rest[i]);

    nlohmann::json h = nlohmann::json::array();
    for (int s = 0; s < 4; ++s) {
        nlohmann::json a = nlohmann::json::array();
        for (const Card& c : hands[s]) a.push_back(c.id());
        h.push_back(a);
    }
    nlohmann::json tr = nlohmann::json::array();
    for (const auto& p : trick)
        tr.push_back({{"seat", p.first}, {"card", p.second.id()}});
    return {{"version", GameSession::kSnapshotVersion}, {"phase", "playing"},
            {"round", 1}, {"dealer", 3}, {"picker", 0}, {"leader", turn},
            {"turn", turn}, {"trump", std::string(1, "SHDC"[static_cast<int>(trump)])},
            {"trumpChosen", true}, {"trickNumber", 0},
            {"tens", {0, 0}}, {"cardsWon", {0, 0}},
            {"hands", h}, {"deck", nlohmann::json::array()}, {"trick", tr},
            // Only seat 0 is AI: one playAiTurn() observes one pick and stops
            // at the next (human) seat, even with these deliberately tiny hands.
            {"humanSeats", {seat0Human, true, true, true}},
            {"rules", rules.toJson()},
            {"matchWins", {0, 0}}, {"matchOver", false},
            {"history", nlohmann::json::array()}};
}

Card firstAiPlay(const nlohmann::json& snap, unsigned seed = 0) {
    GameSession g;
    REQUIRE(g.fromJson(snap));
    if (seed) g.setAiSeed(seed);
    std::vector<nlohmann::json> events;
    REQUIRE(g.playAiTurn(events));
    for (const auto& e : events)
        if (e["type"] == "card_played" && e["seat"] == 0)
            return Card::fromId(e["card"]["id"].get<std::string>());
    return Card();
}

// #41: one trick left, already 2–2 on tens. `cards` sums to 48 (12 tricks).
// Every remaining card is a spade and `winnerSeat` holds the ace, so the last
// trick — and therefore the card-count verdict — is fully deterministic.
nlohmann::json tiebreakSnapshot(const Rules& rules, std::array<int, 2> cards,
                                int winnerSeat) {
    nlohmann::json hands = nlohmann::json::array();
    const Rank low[] = {Rank::Two, Rank::Three, Rank::Four};
    int k = 0;
    for (int seat = 0; seat < 4; ++seat) {
        const Card c = (seat == winnerSeat)
            ? Card(Suit::Spades, Rank::Ace) : Card(Suit::Spades, low[k++]);
        hands.push_back(nlohmann::json::array({c.id()}));
    }
    return {{"version", GameSession::kSnapshotVersion}, {"phase", "playing"},
            {"round", 1}, {"dealer", 3}, {"picker", 0}, {"leader", 0},
            {"turn", 0}, {"trump", "H"}, {"trumpChosen", true},
            {"trickNumber", 12}, {"tens", {2, 2}}, {"cardsWon", cards},
            {"hands", hands}, {"deck", nlohmann::json::array()},
            {"trick", nlohmann::json::array()},
            {"humanSeats", {false, false, false, false}},
            {"rules", rules.toJson()}, {"matchWins", {0, 0}},
            {"matchOver", false}, {"history", nlohmann::json::array()}};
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
    Rules rules;
    rules.requireFaceCard = false;   // this test is about the pick, not redeals
    GameSession g;
    g.setRules(rules);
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
    Rules rules;
    rules.requireFaceCard = false;   // keep this test's single deal deterministic
    GameSession g;
    g.setRules(rules);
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

TEST_CASE("#41 a 2–2 ten split is won by the team holding more cards") {
    Rules rules;
    GameSession g;
    // 36:12 after 12 tricks; seat 0 (South) wins the last trick → 40:12.
    REQUIRE(g.fromJson(tiebreakSnapshot(rules, {36, 12}, 0)));
    std::vector<nlohmann::json> events;
    REQUIRE(g.playAiTurn(events));
    CHECK(g.phase() == Phase::RoundOver);

    nlohmann::json over;
    for (const auto& ev : events)
        if (ev["type"] == "round_over") over = ev;
    REQUIRE(over.is_object());
    CHECK_FALSE(over["tie"].get<bool>());
    CHECK(over["winnerTeam"].get<int>() == 0);
    CHECK(over["reason"].get<std::string>() == "card_count");
    CHECK(over["tens"].get<std::array<int, 2>>() == std::array<int, 2>{2, 2});
    CHECK(over["teamCards"].get<std::array<int, 2>>() == std::array<int, 2>{40, 12});
    CHECK(g.matchWins(0) == 1);              // one match win, like any round win
    CHECK(g.matchWins(1) == 0);
    CHECK(over["dealer"].get<int>() == 0);   // House rotation: decided → +1
    CHECK(over["picker"].get<int>() == 1);

    // A reconnect must see the same verdict from the authoritative snapshot.
    GameSession reconnect;
    REQUIRE(reconnect.fromJson(g.toJson()));
    const auto st = reconnect.stateEvent(0);
    CHECK_FALSE(st["tie"].get<bool>());
    CHECK(st["winnerTeam"].get<int>() == 0);
    CHECK(st["reason"].get<std::string>() == "card_count");
    CHECK(st["teamCards"].get<std::array<int, 2>>() == std::array<int, 2>{40, 12});
    REQUIRE(reconnect.history().size() == 1);
    CHECK(reconnect.history()[0].cards == std::array<int, 2>{40, 12});
}

TEST_CASE("#41 the card-count winner is the side with more cards, not the trick winner") {
    GameSession g;
    // Team 1 leads 36:12; seat 2 (team 0) wins the last trick but ends 16:36.
    REQUIRE(g.fromJson(tiebreakSnapshot(Rules{}, {12, 36}, 2)));
    std::vector<nlohmann::json> events;
    REQUIRE(g.playAiTurn(events));

    nlohmann::json over;
    for (const auto& ev : events)
        if (ev["type"] == "round_over") over = ev;
    REQUIRE(over.is_object());
    CHECK_FALSE(over["tie"].get<bool>());
    CHECK(over["winnerTeam"].get<int>() == 1);
    CHECK(over["reason"].get<std::string>() == "card_count");
    CHECK(over["teamCards"].get<std::array<int, 2>>() == std::array<int, 2>{16, 36});
    CHECK(g.matchWins(0) == 0);
    CHECK(g.matchWins(1) == 1);
}

TEST_CASE("#41 a card-count win counts toward a first-to-N match") {
    Rules rules;
    rules.matchTarget = 1;
    GameSession g;
    REQUIRE(g.fromJson(tiebreakSnapshot(rules, {36, 12}, 0)));
    std::vector<nlohmann::json> events;
    REQUIRE(g.playAiTurn(events));
    CHECK(g.matchOver());
    CHECK(g.matchWins(0) == 1);

    bool sawMatchOver = false;
    for (const auto& ev : events)
        if (ev["type"] == "match_over") {
            sawMatchOver = true;
            CHECK(ev["winnerTeam"].get<int>() == 0);
        }
    CHECK(sawMatchOver);
}

TEST_CASE("simulator fuzzes 200 rounds without breaking an invariant") {
    const auto st = sim::run(200, "unit-fuzz");
    CHECK(st.games == 200);
    CHECK(st.teamWins[0] + st.teamWins[1] + st.ties == 200);
    CHECK(st.sweeps + st.threeTens + st.cardWins + st.ties == 200);
}

TEST_CASE("#17 worked examples pick the specified suit") {
    struct Row { std::vector<Card> hand; Suit pick; };
    const std::vector<Row> rows = {
        {handOf({"H13", "H10", "S14", "S13", "D3"}),  Suit::Spades},
        {handOf({"S10", "S14", "H13", "H7",  "D3"}),  Suit::Spades},
        {handOf({"H14", "H10", "H5",  "S13", "D12"}), Suit::Hearts},
        {handOf({"C7",  "D4",  "H9",  "S3",  "S2"}),  Suit::Spades},
        {handOf({"H13", "H3",  "C12", "C11", "D4"}),  Suit::Hearts},
    };
    for (const auto& row : rows) CHECK(chooseAiTrump(row.hand) == row.pick);
}

TEST_CASE("#17 scoreSuit and highCardPoints match the spec table") {
    CHECK(highCardPoints(Rank::Ace) == 4.0);
    CHECK(highCardPoints(Rank::King) == 3.0);
    CHECK(highCardPoints(Rank::Queen) == 2.0);
    CHECK(highCardPoints(Rank::Jack) == 1.0);
    CHECK(highCardPoints(Rank::Nine) == 0.5);
    CHECK(highCardPoints(Rank::Six) == 0.5);
    CHECK(highCardPoints(Rank::Ten) == 0.0);   // paid by the tens bonus only
    CHECK(highCardPoints(Rank::Five) == 0.0);
    CHECK(highCardPoints(Rank::Two) == 0.0);

    const auto row1 = handOf({"H13", "H10", "S14", "S13", "D3"});
    CHECK(scoreSuit(row1, Suit::Spades)   == 13.0);
    CHECK(scoreSuit(row1, Suit::Hearts)   == 11.5);
    CHECK(scoreSuit(row1, Suit::Diamonds) == 3.0);
    CHECK(scoreSuit(row1, Suit::Clubs)    == 0.0);

    const auto row2 = handOf({"S10", "S14", "H13", "H7", "D3"});
    CHECK(scoreSuit(row2, Suit::Spades) == 12.5);
    CHECK(scoreSuit(row2, Suit::Hearts) == 9.5);

    const auto row3 = handOf({"H14", "H10", "H5", "S13", "D12"});
    CHECK(scoreSuit(row3, Suit::Hearts)   == 15.5);
    CHECK(scoreSuit(row3, Suit::Spades)   == 6.0);
    CHECK(scoreSuit(row3, Suit::Diamonds) == 5.0);

    const auto row4 = handOf({"C7", "D4", "H9", "S3", "S2"});
    CHECK(scoreSuit(row4, Suit::Spades)   == 6.0);
    CHECK(scoreSuit(row4, Suit::Hearts)   == 3.5);
    CHECK(scoreSuit(row4, Suit::Diamonds) == 3.0);
    CHECK(scoreSuit(row4, Suit::Clubs)    == 3.5);

    const auto row5 = handOf({"H13", "H3", "C12", "C11", "D4"});
    CHECK(scoreSuit(row5, Suit::Hearts) == 9.0);
    CHECK(scoreSuit(row5, Suit::Clubs)  == 9.0);
    CHECK(scoreSuit(row5, Suit::Diamonds) == 3.0);
}

TEST_CASE("#17 exact ties use tens, then top card, then suit order") {
    // Tens win the tie even though ♥'s top card (Q) outranks ♠'s 10.
    const auto tens = handOf({"S10", "S2", "H12", "H7", "D3"});
    CHECK(scoreSuit(tens, Suit::Spades) == scoreSuit(tens, Suit::Hearts));
    CHECK(chooseAiTrump(tens) == Suit::Spades);

    // Top card breaks the tie when neither suit holds a ten (worked row 5).
    const auto top = handOf({"H13", "H3", "C12", "C11", "D4"});
    CHECK(scoreSuit(top, Suit::Hearts) == scoreSuit(top, Suit::Clubs));
    CHECK(chooseAiTrump(top) == Suit::Hearts);

    // Last resort: equal score, equal top card, later suit wins (♠ > ♥).
    const auto order = handOf({"S5", "S4", "H5", "H4", "D2"});
    CHECK(scoreSuit(order, Suit::Spades) == scoreSuit(order, Suit::Hearts));
    CHECK(chooseAiTrump(order) == Suit::Spades);
}

TEST_CASE("#17 weak hands pick a held suit and void suits score zero") {
    const auto weak = handOf({"C7", "D4", "H9", "S3", "S2"});
    const Suit pick = chooseAiTrump(weak);
    CHECK(pick == Suit::Spades);
    CHECK(std::any_of(weak.begin(), weak.end(),
                      [&](const Card& c) { return c.suit == pick; }));

    const auto voidClubs = handOf({"S14", "S13", "S12", "H14", "H13"});
    CHECK(scoreSuit(voidClubs, Suit::Clubs) == 0.0);
    CHECK(chooseAiTrump(voidClubs) == Suit::Spades);  // held suit scores >= 3
}

TEST_CASE("#17 the same five cards always give the same suit") {
    const auto hand = handOf({"H13", "H10", "S14", "S13", "D3"});
    for (int i = 0; i < 50; ++i)
        CHECK(chooseAiTrump(hand) == Suit::Spades);
}

TEST_CASE("#17 paired seeded comparison keeps both pickers on the same deals") {
    const auto cmp = sim::compareTrumpPickers(200, 17u);
    CHECK(cmp.games == 200);
    CHECK(cmp.bothWon + cmp.onlyNewWon + cmp.onlyLegacyWon + cmp.neitherWon == 200);
    CHECK(cmp.newPickerTens >= 0);
    CHECK(cmp.legacyPickerTens >= 0);

    // Same seed → same deals → identical results (no hidden randomness).
    const auto again = sim::compareTrumpPickers(200, 17u);
    CHECK(again.newPickerWins == cmp.newPickerWins);
    CHECK(again.legacyPickerWins == cmp.legacyPickerWins);
    CHECK(again.newPickerTens == cmp.newPickerTens);
    CHECK(again.legacyPickerTens == cmp.legacyPickerTens);
}

TEST_CASE("#16 difficulty defaults to Normal and rejects bad values") {
    Rules r;
    CHECK(r.aiDifficulty == AiDifficulty::Normal);
    const nlohmann::json j = r.toJson();
    CHECK(j["aiDifficulty"] == 1);
    CHECK(Rules::fromJson(j).aiDifficulty == AiDifficulty::Normal);

    nlohmann::json bad = j;
    bad["aiDifficulty"] = 9;
    CHECK(Rules::fromJson(bad).aiDifficulty == AiDifficulty::Normal);
    bad["aiDifficulty"] = "hard";
    CHECK(Rules::fromJson(bad).aiDifficulty == AiDifficulty::Normal);
    bad.erase("aiDifficulty");                        // old saves stay Normal
    CHECK(Rules::fromJson(bad).aiDifficulty == AiDifficulty::Normal);
}

TEST_CASE("#16 Easy plays a legal random card, reproducible from a seed") {
    Rules r;
    r.aiDifficulty = AiDifficulty::Easy;
    // An opponent is already winning with trump, so any of the four spades is
    // a legal, losing pick — exactly what "random legal" should choose from.
    const std::vector<std::pair<int, Card>> trick = {
        {1, Card(Suit::Spades, Rank::Ace)}, {2, Card(Suit::Hearts, Rank::Two)},
        {3, Card(Suit::Hearts, Rank::King)}};
    const auto snap = playSnapshot(r, 0, Suit::Spades,
                                   handOf({"S2", "S3", "S4", "S5"}), trick);
    const Card first = firstAiPlay(snap, 7u);
    CHECK(first == firstAiPlay(snap, 7u));            // same seed → same pick

    const auto held = handOf({"S2", "S3", "S4", "S5"});
    bool sawOtherThanNormalLead = false;
    for (unsigned seed = 1; seed <= 40; ++seed) {
        const Card c = firstAiPlay(snap, seed);
        CHECK(std::any_of(held.begin(), held.end(),
                          [&](const Card& h) { return h == c; }));
        if (!(c == Card(Suit::Spades, Rank::Five))) sawOtherThanNormalLead = true;
    }
    CHECK(sawOtherThanNormalLead);                    // not just the top card
}

TEST_CASE("Every AI difficulty refuses to lead a ten while holding another card") {
    for (AiDifficulty d : {AiDifficulty::Easy, AiDifficulty::Normal, AiDifficulty::Hard}) {
        Rules r;
        r.aiDifficulty = d;
        // Empty trick => the AI is leading. It holds two tens plus other cards.
        const auto snap = playSnapshot(r, 0, Suit::Clubs,
                                       handOf({"S10", "H10", "D4", "C7"}), {});
        for (unsigned seed = 1; seed <= 40; ++seed)   // Easy picks randomly
            CHECK(firstAiPlay(snap, seed).rank != Rank::Ten);
    }
}

TEST_CASE("An AI may lead its ten only when no other card can be led") {
    for (AiDifficulty d : {AiDifficulty::Easy, AiDifficulty::Normal, AiDifficulty::Hard}) {
        Rules r;
        r.aiDifficulty = d;
        CHECK(firstAiPlay(playSnapshot(r, 0, Suit::Clubs, handOf({"H10"}), {})) ==
              Card(Suit::Hearts, Rank::Ten));          // last card
        const auto allTens = playSnapshot(r, 0, Suit::Clubs,
                                          handOf({"S10", "H10", "D10"}), {});
        CHECK(firstAiPlay(allTens).rank == Rank::Ten); // unavoidable
    }
}

TEST_CASE("The lead guard does not forbid a ten in a non-lead trick") {
    Rules r;
    r.aiDifficulty = AiDifficulty::Hard;
    // Void in hearts, last to play, partner takes the trick with no opponent
    // trump: Hard banks its spade ten even though it could not lead it.
    const auto snap = playSnapshot(r, 0, Suit::Clubs, handOf({"S10", "D4"}),
                                   {{2, Card(Suit::Hearts, Rank::Ace)},
                                    {1, Card(Suit::Hearts, Rank::King)},
                                    {3, Card(Suit::Diamonds, Rank::Two)}});
    CHECK(firstAiPlay(snap) == Card(Suit::Spades, Rank::Ten));
}

TEST_CASE("Normal and Hard randomise a lead holding A K Q J of one suit") {
    const auto held = handOf({"S14", "S13", "S12", "S11", "D2"});
    for (AiDifficulty d : {AiDifficulty::Normal, AiDifficulty::Hard}) {
        Rules r;
        r.aiDifficulty = d;
        const auto snap = playSnapshot(r, 0, Suit::Clubs, held, {});
        bool sawAce = false, sawKing = false, sawQueen = false, sawJack = false;
        for (unsigned seed = 1; seed <= 60; ++seed) {
            const Card c = firstAiPlay(snap, seed);
            CHECK(c.suit == Suit::Spades);
            CHECK(c.rank >= Rank::Jack);
            if (c.rank == Rank::Ace) sawAce = true;
            if (c.rank == Rank::King) sawKing = true;
            if (c.rank == Rank::Queen) sawQueen = true;
            if (c.rank == Rank::Jack) sawJack = true;
        }
        CHECK(sawAce);
        CHECK(sawKing);
        CHECK(sawQueen);
        CHECK(sawJack);
    }
}

TEST_CASE("Lead randomisation needs all four ranks of one non-trump suit") {
    for (AiDifficulty d : {AiDifficulty::Normal, AiDifficulty::Hard}) {
        Rules r;
        r.aiDifficulty = d;
        const auto three = playSnapshot(r, 0, Suit::Clubs,
                                        handOf({"S14", "S13", "S12", "D2"}), {});
        CHECK(firstAiPlay(three) == Card(Suit::Spades, Rank::Ace));
        const auto split = playSnapshot(r, 0, Suit::Clubs,
                                        handOf({"S14", "S13", "S12", "H14", "D2"}), {});
        CHECK(firstAiPlay(split) == Card(Suit::Spades, Rank::Ace));
        const auto trumpQuartet = playSnapshot(r, 0, Suit::Spades,
                                               handOf({"S14", "S13", "S12", "S11", "D2"}), {});
        CHECK(firstAiPlay(trumpQuartet) == Card(Suit::Diamonds, Rank::Two));
    }
}

TEST_CASE("Easy lead stays random over all legal cards despite a quartet") {
    Rules r;
    r.aiDifficulty = AiDifficulty::Easy;
    const auto snap = playSnapshot(r, 0, Suit::Clubs,
                                   handOf({"S14", "S13", "S12", "S11", "D2"}), {});
    bool sawDeuce = false;
    for (unsigned seed = 1; seed <= 60; ++seed)
        if (firstAiPlay(snap, seed) == Card(Suit::Diamonds, Rank::Two)) sawDeuce = true;
    CHECK(sawDeuce);
}

TEST_CASE("#16 Normal keeps the conservative cheapest-winner policy") {
    Rules r;
    r.aiDifficulty = AiDifficulty::Normal;
    // Partner (seat 2) is already taking the trick; Normal still takes with ♠2.
    const auto snap = playSnapshot(r, 0, Suit::Spades, handOf({"S2", "C3"}),
                                   {{2, Card(Suit::Hearts, Rank::Ace)},
                                    {1, Card(Suit::Hearts, Rank::King)}});
    CHECK(firstAiPlay(snap) == Card(Suit::Spades, Rank::Two));
}

TEST_CASE("#16 Hard never overtakes a winning partner") {
    Rules r;
    r.aiDifficulty = AiDifficulty::Hard;
    const auto snap = playSnapshot(r, 0, Suit::Spades, handOf({"S2", "C3"}),
                                   {{2, Card(Suit::Hearts, Rank::Ace)},
                                    {1, Card(Suit::Hearts, Rank::King)}});
    CHECK(firstAiPlay(snap) == Card(Suit::Clubs, Rank::Three));
}

TEST_CASE("F2 Hard banks a ten when last and partner is winning despite an enemy trump") {
    // Trump is Hearts. Seat 1 (opponent) trumps with H7; partner (seat 2)
    // overtrumps with HK, so partner is winning. Seat 0 is last, void in
    // Hearts, holding S10 + C2: the ten is safe and must be banked.
    const std::vector<std::pair<int, Card>> trick = {
        {1, Card(Suit::Hearts, Rank::Seven)},
        {2, Card(Suit::Hearts, Rank::King)},
        {3, Card(Suit::Spades, Rank::Two)},
    };
    Rules r;
    r.aiDifficulty = AiDifficulty::Hard;
    const auto hard = playSnapshot(r, 0, Suit::Hearts, handOf({"S10", "C2"}), trick);
    CHECK(firstAiPlay(hard) == Card(Suit::Spades, Rank::Ten));

    // F2 is Hard-only: Normal still dumps its cheapest card.
    r.aiDifficulty = AiDifficulty::Normal;
    const auto normal = playSnapshot(r, 0, Suit::Hearts, handOf({"S10", "C2"}), trick);
    CHECK(firstAiPlay(normal) == Card(Suit::Clubs, Rank::Two));
}

TEST_CASE("F3 Hard never dumps a ten while another card is available") {
    // Trump is Clubs; the opponents lead Hearts A/K/Q, so seat 0 cannot win.
    // Holding S10 + C2 (void in Hearts) both are legal. The old rule dumped
    // S10 because the opponents had no captured tens; F3 keeps the star.
    const std::vector<std::pair<int, Card>> trick = {
        {1, Card(Suit::Hearts, Rank::Ace)},
        {2, Card(Suit::Hearts, Rank::King)},
        {3, Card(Suit::Hearts, Rank::Queen)},
    };
    Rules r;
    r.aiDifficulty = AiDifficulty::Hard;
    const auto snap = playSnapshot(r, 0, Suit::Clubs, handOf({"S10", "C2"}), trick);
    CHECK(firstAiPlay(snap) == Card(Suit::Clubs, Rank::Two));

    // A lone ten is unavoidable and may still be dumped.
    const auto last = playSnapshot(r, 0, Suit::Clubs, handOf({"S10"}), trick);
    CHECK(firstAiPlay(last) == Card(Suit::Spades, Rank::Ten));
}

TEST_CASE("F5 Hard leads a master ten unless an opponent is known void") {
    Rules r;
    r.aiDifficulty = AiDifficulty::Hard;

    // S10 is the boss of spades: S-J/Q/K/A are all remembered as played.
    // Trump is Clubs and neither opponent is known void in spades, so the
    // ten is safe to lead (they must follow suit).
    auto snap = playSnapshot(r, 0, Suit::Clubs, handOf({"S10", "H2"}), {});
    nlohmann::json recent = nlohmann::json::array();
    for (const char* id : {"S11", "S12", "S13", "S14"})
        recent.push_back({{"seat", 1}, {"card", id}, {"trick", 1}});
    snap["aiMemory"] = {{"recent", recent}, {"window", 13}};
    CHECK(firstAiPlay(snap) == Card::fromId("S10"));

    // A hint must read memory without mutating it (or consuming the RNG).
    GameSession g;
    REQUIRE(g.fromJson(snap));
    const auto before = g.aiMemory().toJson();
    CHECK(g.hintCard(0) == Card::fromId("S10"));
    CHECK(g.aiMemory().toJson() == before);

    // A known void opponent could trump it, so the ordinary lead rule wins:
    // the ten is filtered out and H2 is led instead.
    snap["aiMemory"]["voids1"] = nlohmann::json::array({true, false, false, false});
    CHECK(firstAiPlay(snap) == Card::fromId("H2"));

    // Hard-only: Normal and Easy never lead a ten, even a master one.
    for (AiDifficulty d : {AiDifficulty::Normal, AiDifficulty::Easy}) {
        auto other = snap;
        other["rules"]["aiDifficulty"] = static_cast<int>(d);
        CHECK(firstAiPlay(other) == Card::fromId("H2"));
    }
}

TEST_CASE("H6 Hard leads the highest master card, not the highest card") {
    Rules r;
    r.aiDifficulty = AiDifficulty::Hard;

    // Trump is Clubs. ♠K is the highest non-trump but ♠A is still out there,
    // so it is not a master. ♥Q is a master: ♥A and ♥K were already played.
    auto snap = playSnapshot(r, 0, Suit::Clubs, handOf({"S13", "H12"}), {});
    nlohmann::json recent = nlohmann::json::array();
    for (const char* id : {"H13", "H14"})
        recent.push_back({{"seat", 1}, {"card", id}, {"trick", 1}});
    snap["aiMemory"] = {{"recent", recent}, {"window", 13}};
    CHECK(firstAiPlay(snap) == Card::fromId("H12"));

    // No remembered plays: neither card is a master, so the old rule stands.
    const auto plain = playSnapshot(r, 0, Suit::Clubs, handOf({"S13", "H12"}), {});
    CHECK(firstAiPlay(plain) == Card::fromId("S13"));
}

TEST_CASE("#16 Hard keeps trumps when it cannot win the trick") {
    const std::vector<std::pair<int, Card>> trick = {
        {3, Card(Suit::Hearts, Rank::King)},
        {2, Card(Suit::Hearts, Rank::Two)},
        {1, Card(Suit::Spades, Rank::Ace)},           // opponent wins with trump
    };
    Rules r;
    r.aiDifficulty = AiDifficulty::Hard;
    const auto hard = playSnapshot(r, 0, Suit::Spades, handOf({"S2", "C3"}), trick);
    CHECK(firstAiPlay(hard) == Card(Suit::Clubs, Rank::Three));

    r.aiDifficulty = AiDifficulty::Normal;
    const auto normal = playSnapshot(r, 0, Suit::Spades, handOf({"S2", "C3"}), trick);
    CHECK(firstAiPlay(normal) == Card(Suit::Spades, Rank::Two));
}

TEST_CASE("#16 every difficulty completes invariant-checked rounds") {
    for (AiDifficulty d : {AiDifficulty::Easy, AiDifficulty::Normal, AiDifficulty::Hard}) {
        Rules r;
        r.aiDifficulty = d;
        const auto st = sim::runWithRules(120, r, "difficulty-unit", 17u);
        CHECK(st.games == 120);
        CHECK(st.teamWins[0] + st.teamWins[1] + st.ties == 120);
        CHECK(st.sweeps + st.threeTens + st.cardWins + st.ties == 120);
    }
}

TEST_CASE("#10 hint suggests a legal card only on your turn") {
    Rules r;                                  // Normal policy
    const auto snap = playSnapshot(r, 0, Suit::Spades, handOf({"S2", "C3"}),
                                   {{2, Card(Suit::Hearts, Rank::Ace)},
                                    {1, Card(Suit::Hearts, Rank::King)}}, true);
    GameSession g;
    REQUIRE(g.fromJson(snap));
    CHECK_FALSE(g.hintCard(1).valid());       // not that seat's turn
    const Card hint = g.hintCard(0);
    REQUIRE(hint.valid());
    CHECK(g.cardPlayable(0, hint));
    CHECK(hint == Card(Suit::Spades, Rank::Two));  // Normal's cheapest winner
    CHECK(g.hand(0).size() == 2);             // asking never mutates state
    CHECK(g.turn() == 0);

    GameSession fresh;
    std::vector<nlohmann::json> events;
    fresh.newGame(events);                    // still at the trump pause
    CHECK_FALSE(fresh.hintCard(0).valid());
}

TEST_CASE("#10 hint uses a copy of the AI RNG and stays deterministic") {
    Rules r;
    r.aiDifficulty = AiDifficulty::Easy;
    const auto snap = playSnapshot(r, 0, Suit::Spades, handOf({"S2", "S3", "S4", "S5"}),
                                   {{1, Card(Suit::Spades, Rank::Ace)},
                                    {2, Card(Suit::Hearts, Rank::Two)},
                                    {3, Card(Suit::Hearts, Rank::King)}}, true);
    GameSession g;
    REQUIRE(g.fromJson(snap));
    g.setAiSeed(7u);
    const Card first = g.hintCard(0);
    CHECK(first == g.hintCard(0));            // repeated hints are stable

    // One of two identical games asks for a hint first; neither may change
    // what the AI subsequently plays.
    GameSession a, b;
    REQUIRE(a.fromJson(snap));
    REQUIRE(b.fromJson(snap));
    a.setAiSeed(7u);
    b.setAiSeed(7u);
    CHECK(a.hintCard(0).valid());
    a.setHumanSeats({false, true, true, true});
    b.setHumanSeats({false, true, true, true});
    std::vector<nlohmann::json> ea, eb;
    REQUIRE(a.playAiTurn(ea));
    REQUIRE(b.playAiTurn(eb));
    auto firstPlay = [](const std::vector<nlohmann::json>& ev) {
        for (const auto& e : ev)
            if (e["type"] == "card_played" && e["seat"] == 0)
                return Card::fromId(e["card"]["id"].get<std::string>());
        return Card();
    };
    CHECK(firstPlay(ea) == firstPlay(eb));
}

TEST_CASE("#16 difficulty survives a snapshot round-trip") {
    Rules r;
    r.aiDifficulty = AiDifficulty::Hard;
    GameSession g;
    g.setRules(r);
    std::vector<nlohmann::json> events;
    g.newGame(events);
    GameSession restored;
    REQUIRE(restored.fromJson(g.toJson()));
    CHECK(restored.rules().aiDifficulty == AiDifficulty::Hard);
}

TEST_CASE("snapshot round-trips through deal, trump pick and mid-trick") {
    Rules rules;
    rules.requireFaceCard = false;   // a redeal would change the deal under test
    GameSession g;
    g.setRules(rules);
    std::vector<nlohmann::json> events;
    g.newGame(events);

    auto checkSame = [&](const GameSession& a, const GameSession& b) {
        CHECK(a.phase() == b.phase());
        CHECK(a.roundNumber() == b.roundNumber());
        CHECK(a.dealer() == b.dealer());
        CHECK(a.picker() == b.picker());
        CHECK(a.trump() == b.trump());
        CHECK(a.trumpChosen() == b.trumpChosen());
        CHECK(a.turn() == b.turn());
        CHECK(a.teamTens(0) == b.teamTens(0));
        CHECK(a.teamTens(1) == b.teamTens(1));
        CHECK(a.teamCardsWon(0) == b.teamCardsWon(0));
        CHECK(a.teamCardsWon(1) == b.teamCardsWon(1));
        CHECK(a.rules().toJson() == b.rules().toJson());
        CHECK(a.matchWins(0) == b.matchWins(0));
        CHECK(a.matchWins(1) == b.matchWins(1));
        CHECK(a.matchOver() == b.matchOver());
        CHECK(a.aiMemory().toJson() == b.aiMemory().toJson());  // #39
        for (int s = 0; s < 4; ++s) CHECK(a.hand(s) == b.hand(s));
        CHECK(sim::totalCards(b) == 52);
    };
    auto roundTrip = [&]() {
        GameSession restored;
        REQUIRE(restored.fromJson(g.toJson()));
        checkSame(g, restored);
        return restored;
    };

    roundTrip();                                        // 5-card first deal
    REQUIRE(g.pickTrump(0, Suit::Hearts, events) == GameSession::PickResult::Ok);
    roundTrip();                                        // 13 cards, playing

    auto firstPlayable = [](GameSession& s) {
        for (const auto& c : s.hand(0))
            if (s.cardPlayable(0, c)) return c;
        return Card();
    };
    const Card card = firstPlayable(g);
    REQUIRE(g.playSeatCard(0, card, events) == GameSession::PlayResult::Ok);
    auto restored = roundTrip();                        // mid-trick
    CHECK(restored.trickCards() == g.trickCards());

    if (g.phase() == Phase::Playing && g.turn() == 0) {
        const Card a = firstPlayable(g), b = firstPlayable(restored);
        CHECK(a == b);
        std::vector<nlohmann::json> ea, eb;
        REQUIRE(g.playSeatCard(0, a, ea) == GameSession::PlayResult::Ok);
        REQUIRE(restored.playSeatCard(0, b, eb) == GameSession::PlayResult::Ok);
        CHECK(ea == eb);                                // identical continuation
        checkSame(g, restored);
    }
}

// Plays up to `n` single AI steps (one trump pick or one card each).
static void aiSteps(GameSession& s, int n, std::vector<nlohmann::json>& events) {
    for (int i = 0; i < n && s.playAiTurn(events); ++i) {}
}

TEST_CASE("#15 snapshot carries the AI RNG: a restored game plays on identically") {
    Rules rules;
    rules.aiDifficulty = AiDifficulty::Easy;      // Easy consumes the RNG on every pick
    rules.requireFaceCard = false;                // a redeal would change the deal under test
    GameSession g;
    g.setRules(rules);
    g.setHumanSeats({false, false, false, false});
    g.setAiAutoRun(false);
    g.setAiSeed(12345u);
    std::vector<nlohmann::json> events;
    g.newGame(events);
    aiSteps(g, 20, events);                       // N moves in: past the trump pick, mid-round
    // A random deal can end the round early (three tens): start the next one.
    while (g.phase() == Phase::RoundOver) {
        events.clear();
        g.startRound(events);
        aiSteps(g, 5, events);
    }
    REQUIRE(g.phase() == Phase::Playing);

    const nlohmann::json snap = g.toJson();
    CHECK(snap["version"] == GameSession::kSnapshotVersion);
    REQUIRE(snap.contains("aiRng"));
    CHECK(snap["aiRng"].is_string());

    GameSession restored;                         // starts with its own random generator
    REQUIRE(restored.fromJson(snap));
    restored.setAiAutoRun(false);
    std::vector<nlohmann::json> ea, eb;
    aiSteps(g, 20, ea);                           // N more moves on each
    aiSteps(restored, 20, eb);
    CHECK_FALSE(ea.empty());
    CHECK(ea == eb);                              // identical moves
    CHECK(g.toJson() == restored.toJson());       // and identical state, RNG included
}

TEST_CASE("#15 older or unreadable RNG state loads without losing the game") {
    Rules rules;
    rules.aiDifficulty = AiDifficulty::Easy;
    rules.requireFaceCard = false;
    GameSession g;
    g.setRules(rules);
    g.setHumanSeats({false, false, false, false});
    g.setAiAutoRun(false);
    std::vector<nlohmann::json> events;
    g.newGame(events);
    aiSteps(g, 12, events);
    while (g.phase() == Phase::RoundOver) {       // see the snapshot test above
        events.clear();
        g.startRound(events);
        aiSteps(g, 5, events);
    }
    const nlohmann::json snap = g.toJson();

    // A version-1 save has no "aiRng": it must load, keeping the generator the
    // session already had (here an explicit seed, so both copies stay in step).
    nlohmann::json v1 = snap;
    v1["version"] = 1;
    v1.erase("aiRng");
    GameSession a, b;
    a.setAiSeed(99u);
    b.setAiSeed(99u);
    REQUIRE(a.fromJson(v1));
    REQUIRE(b.fromJson(v1));
    a.setAiAutoRun(false);
    b.setAiAutoRun(false);
    std::vector<nlohmann::json> ea, eb;
    aiSteps(a, 10, ea);
    aiSteps(b, 10, eb);
    CHECK_FALSE(ea.empty());
    CHECK(ea == eb);
    CHECK(a.phase() == b.phase());  // still in lockstep, even if the round ended

    // Garbage in the field is ignored (the game itself is fine), never fatal.
    for (const nlohmann::json& junk : {nlohmann::json("not a generator"),
                                       nlohmann::json("1 2 3"), nlohmann::json(5),
                                       nlohmann::json(snap["aiRng"].get<std::string>() + " 7")}) {
        nlohmann::json bad = snap;
        bad["aiRng"] = junk;
        GameSession c;
        INFO("junk aiRng value: ", junk.dump().substr(0, 40));
        REQUIRE(c.fromJson(bad));
        for (int s = 0; s < 4; ++s) CHECK(c.hand(s) == g.hand(s));
    }

    nlohmann::json future = snap;  future["version"] = GameSession::kSnapshotVersion + 1;
    nlohmann::json zero = snap;    zero["version"] = 0;
    GameSession r;
    CHECK_FALSE(r.fromJson(future));              // newer than this build understands
    CHECK_FALSE(r.fromJson(zero));
}

TEST_CASE("snapshot rejects corrupt or incompatible saves without touching state") {
    GameSession g;
    std::vector<nlohmann::json> events;
    g.newGame(events);
    const nlohmann::json good = g.toJson();

    nlohmann::json bad = good;  bad["version"] = 99;
    GameSession r;
    CHECK_FALSE(r.fromJson(bad));
    bad = good;  bad["phase"] = "nonsense";       CHECK_FALSE(r.fromJson(bad));
    bad = good;  bad["hands"][0][0] = "S99";      CHECK_FALSE(r.fromJson(bad));
    bad = good;  bad["hands"][0] = nlohmann::json::array(); CHECK_FALSE(r.fromJson(bad));
    bad = good;  bad["tens"] = {9, 0};            CHECK_FALSE(r.fromJson(bad));
    bad = nlohmann::json::object();               CHECK_FALSE(r.fromJson(bad));
    CHECK(r.phase() == Phase::Idle);              // every failure left it alone
}

TEST_CASE("rules defaults keep the original house game and reject bad values") {
    Rules r;
    CHECK(r.startingDealer == 3);
    CHECK(r.rotation == DealerRotation::House);
    CHECK_FALSE(r.mustHoldTrumpSuit);
    CHECK(r.tie == TieRule::SameDealer);
    CHECK(r.matchTarget == 4);
    CHECK(r.requireFaceCard);            // on by default
    const nlohmann::json j = r.toJson();
    CHECK(Rules::fromJson(j).toJson() == j);

    nlohmann::json bad = j;
    bad["startingDealer"] = 9;
    bad["rotation"] = -2;
    bad["matchTarget"] = -5;
    bad["mustHoldTrumpSuit"] = "yes";
    const Rules fixed = Rules::fromJson(bad);
    CHECK(fixed.startingDealer == 3);
    CHECK(fixed.rotation == DealerRotation::House);
    CHECK(fixed.matchTarget == 4);
    CHECK_FALSE(fixed.mustHoldTrumpSuit);
}

TEST_CASE("configurable dealer and hold-suit trump rule") {
    Rules r;
    r.startingDealer = 1;
    r.mustHoldTrumpSuit = true;
    GameSession g;
    g.setRules(r);
    g.setHumanSeats({false, false, true, false});  // seat 2 (picker) is human
    std::vector<nlohmann::json> events;
    g.newGame(events);
    CHECK(g.dealer() == 1);
    CHECK(g.picker() == 2);                 // always dealer + 1

    Suit missing = Suit::Spades;
    bool foundMissing = false;
    for (int s = 0; s < 4; ++s) {
        const bool held = std::any_of(g.hand(2).begin(), g.hand(2).end(),
            [&](const Card& c) { return c.suit == static_cast<Suit>(s); });
        if (!held) { missing = static_cast<Suit>(s); foundMissing = true; break; }
    }
    if (foundMissing) {
        CHECK(g.pickTrump(2, missing, events) == GameSession::PickResult::InvalidSuit);
        CHECK(g.phase() == Phase::TrumpSelection);
    }
    CHECK(g.pickTrump(2, g.hand(2).front().suit, events) == GameSession::PickResult::Ok);
}

TEST_CASE("dealer rotation modes are configurable") {
    struct Result { int before, after; std::string reason; bool tie; };
    // Ties are common (~1/3 of rounds); retry until a decided round so the
    // direction assertions are deterministic.
    auto playOne = [](DealerRotation rotation) {
        for (int attempt = 0; attempt < 20; ++attempt) {
            Result res{};
            Rules r;
            r.rotation = rotation;
            GameSession g;
            g.setRules(r);
            g.setHumanSeats({false, false, false, false});
            std::vector<nlohmann::json> events;
            g.newGame(events);           // all AI: newGame can finish round 1
            for (const auto& ev : events)
                if (ev["type"] == "deal_part" && ev["phase"] == "trump_pick")
                    res.before = ev["dealer"].get<int>();
            sim::playRound(g, events, "rotation");
            for (const auto& ev : events)
                if (ev["type"] == "round_over") {
                    res.after = ev["dealer"].get<int>();
                    res.reason = ev["reason"].get<std::string>();
                    res.tie = ev["tie"].get<bool>();
                }
            if (!res.tie) return res;
        }
        return Result{};                 // 20 ties in a row: effectively impossible
    };

    const auto clockwise = playOne(DealerRotation::Clockwise);
    CHECK_FALSE(clockwise.tie);
    CHECK(clockwise.after == (clockwise.before + 1) % 4);

    const auto anti = playOne(DealerRotation::AntiClockwise);
    CHECK_FALSE(anti.tie);
    CHECK(anti.after == (anti.before + 3) % 4);

    const auto none = playOne(DealerRotation::None);
    CHECK(none.after == none.before);

    const auto house = playOne(DealerRotation::House);
    const int step = house.reason == "four_tens" ? 3 : 1;
    CHECK(house.after == (house.before + step) % 4);
}

TEST_CASE("first-to-N match ends at the target and a sweep counts as one win") {
    Rules r;
    r.matchTarget = 2;
    GameSession g;
    g.setRules(r);
    g.setHumanSeats({false, false, false, false});
    std::vector<nlohmann::json> events;

    int decided = 0, sweeps = 0;
    // With all seats on AI, startRound() can finish a whole round by itself,
    // so count its events too — but keep one round per vector, since the
    // simulator expects a single round_over per batch.
    auto countAll = [&]() {
        for (const auto& ev : events)
            if (ev["type"] == "round_over" && !ev["tie"].get<bool>()) {
                ++decided;
                if (ev["reason"] == "four_tens") ++sweeps;
            }
        events.clear();
    };
    g.newGame(events);
    countAll();
    while (!g.matchOver() && decided < 20) {
        g.startRound(events);
        sim::playRound(g, events, "match");
        countAll();
    }
    CHECK(g.matchOver());
    CHECK(decided >= 2);
    CHECK(g.matchWins(0) + g.matchWins(1) == decided);  // sweep is still one
    CHECK(std::max(g.matchWins(0), g.matchWins(1)) == 2);
    CHECK(std::min(g.matchWins(0), g.matchWins(1)) == decided - 2);
    CHECK(sweeps >= 0);                                 // documented, not forced

    g.setHumanSeats({true, false, false, false});       // stop AI auto-play
    events.clear();
    g.newGame(events);                                  // new match clears it
    CHECK_FALSE(g.matchOver());
    CHECK(g.matchWins(0) == 0);
    CHECK(g.matchWins(1) == 0);
}

TEST_CASE("round history is recorded, bounded and carried by snapshots") {
    GameSession g;
    Rules unlimited;
    unlimited.matchTarget = 0;
    g.setRules(unlimited);
    g.setHumanSeats({false, false, false, false});
    std::vector<nlohmann::json> events;
    g.newGame(events);                       // all AI finishes round 1 at once
    REQUIRE(g.history().size() == 1);
    CHECK(g.history().back().round == 1);

    for (int i = 0; i < 25; ++i) {
        events.clear();
        g.startRound(events);
    }
    CHECK(g.history().size() == GameSession::kMaxHistory);
    CHECK(g.history().back().round == g.roundNumber());

    GameSession restored;
    REQUIRE(restored.fromJson(g.toJson()));
    REQUIRE(restored.history().size() == g.history().size());
    CHECK(restored.history().back().round == g.history().back().round);
    CHECK(g.stateEvent(0)["history"].size() == g.history().size());

    g.setHumanSeats({true, false, false, false});
    events.clear();
    g.newGame(events);                       // a new match clears history
    CHECK(g.history().empty());
}

TEST_CASE("face-card rule redeals hands with no J/Q/K/A, AI seats included") {
    Rules on;
    on.requireFaceCard = true;         // the default
    GameSession g;
    g.setRules(on);
    g.setHumanSeats({false, false, false, false});
    for (int round = 0; round < 200; ++round) {
        std::vector<nlohmann::json> events;
        if (round == 0) g.newGame(events);
        else            g.startRound(events);

        int fullDeals = 0;
        int redealDealer = -1;
        for (const auto& ev : events) {
            if (ev["type"] == "deal_part" && ev["phase"] == "trump_pick") {
                const int dealer = ev["dealer"].get<int>();
                if (redealDealer == -1) redealDealer = dealer;
                CHECK(redealDealer == dealer);          // same dealer across redeals
                CHECK(ev["round"] == g.roundNumber());  // same round number
            }
            if (ev["type"] == "deal_part" && ev["phase"] == "playing") {
                ++fullDeals;
                CHECK(handHasFaceCard(ev["you"]));      // all 4 seats, AI included
            }
        }
        CHECK(fullDeals == 4);
    }
}

TEST_CASE("the face-card rule can be turned off") {
    Rules off;
    off.requireFaceCard = false;
    GameSession g;
    g.setRules(off);
    g.setHumanSeats({false, false, false, false});
    int faceLessHands = 0;
    // A face-less 13-card hand is ~0.36% likely, so 300 rounds failed ~1% of
    // runs. 1000 rounds makes this robust without changing what it asserts.
    for (int round = 0; round < 1000; ++round) {
        std::vector<nlohmann::json> events;
        if (round == 0) g.newGame(events);
        else            g.startRound(events);
        for (const auto& ev : events)
            if (ev["type"] == "deal_part" && ev["phase"] == "playing" &&
                !handHasFaceCard(ev["you"]))
                ++faceLessHands;
    }
    CHECK(faceLessHands > 0);   // without the rule, face-less hands are allowed
}

TEST_CASE("old snapshots load with house rules and an empty match") {
    GameSession g;
    std::vector<nlohmann::json> events;
    g.newGame(events);
    nlohmann::json old = g.toJson();
    old.erase("rules");
    old.erase("matchWins");
    old.erase("matchOver");
    old.erase("history");
    GameSession restored;
    REQUIRE(restored.fromJson(old));
    CHECK(restored.history().empty());
    CHECK(restored.rules().startingDealer == 3);
    CHECK(restored.rules().matchTarget == 4);
    CHECK(restored.matchWins(0) == 0);
    CHECK_FALSE(restored.matchOver());
}

TEST_CASE("reconnect state event exposes only the receiving seat's hand") {
    Rules rules;
    rules.requireFaceCard = false;   // this test needs the picked deal to stick
    GameSession g;
    g.setRules(rules);
    std::vector<nlohmann::json> events;
    g.newGame(events);
    REQUIRE(g.pickTrump(0, Suit::Spades, events) == GameSession::PickResult::Ok);
    const Card card = g.hand(0).front();
    REQUIRE(g.playSeatCard(0, card, events) == GameSession::PlayResult::Ok);

    const nlohmann::json st = g.stateEvent(0);
    CHECK(st["type"] == "state");
    CHECK(st["seat"] == 0);
    CHECK(st["phase"] == "playing");
    CHECK(st["you"].size() == g.hand(0).size());
    CHECK(st["counts"].get<std::vector<int>>().size() == 4);
    CHECK(st["turn"] == g.turn());
    CHECK(st["trickNumber"] == g.trickNumber());
    CHECK(st["tens"].get<std::vector<int>>() ==
          std::vector<int>({g.teamTens(0), g.teamTens(1)}));
    CHECK(st["trick"].size() == g.trickCards());

    const std::string yours = st["you"].dump();
    for (int seat = 1; seat < 4; ++seat)
        for (const auto& c : g.hand(seat))
            CHECK(yours.find("\"" + c.id() + "\"") == std::string::npos);
}

TEST_CASE("#39 AI memory window defaults to 13 tricks and rejects bad values") {
    Rules r;
    CHECK(r.aiMemoryTricks == 13);
    nlohmann::json j = r.toJson();
    CHECK(j["aiMemoryTricks"] == 13);
    j["aiMemoryTricks"] = 5;
    CHECK(Rules::fromJson(j).aiMemoryTricks == 5);
    j["aiMemoryTricks"] = 99;
    CHECK(Rules::fromJson(j).aiMemoryTricks == 13);
    j["aiMemoryTricks"] = "5";
    CHECK(Rules::fromJson(j).aiMemoryTricks == 13);
}

TEST_CASE("#39 Hard banks a ten under a partner's top remaining card") {
    Rules r;
    r.aiDifficulty = AiDifficulty::Hard;
    const auto played = [](std::initializer_list<const char*> ids) {
        nlohmann::json a = nlohmann::json::array();
        int trick = 1;
        for (const char* id : ids)
            a.push_back({{"seat", 1}, {"card", id}, {"trick", trick++}});
        return a;
    };
    const auto pick = [&](const char* partnerCard, const nlohmann::json& recent,
                          bool lastHasNoTrump) {
        auto snap = playSnapshot(r, 0, Suit::Clubs,
                                 handOf({"H10", "H5", "D7", "C3"}),
                                 {{2, Card::fromId(partnerCard)},
                                  {1, Card::fromId("D4")}});
        snap["aiMemory"] = {
            {"tricks", 5}, {"window", 13},
            {"recent", recent},
            {"shown0", {0, 0, 0, 0}}, {"shown1", {0, 0, 0, 0}},
            {"shown2", {0, 0, 0, 0}}, {"shown3", {6, 0, 0, 0}},
            {"voids0", {false, false, false, false}},
            {"voids1", {false, false, false, false}},
            {"voids2", {false, false, false, false}},
            {"voids3", nlohmann::json::array({false, false, false, lastHasNoTrump})}};
        GameSession g;
        REQUIRE(g.fromJson(snap));
        return g.hintCard(0);  // public wrapper over the same Hard chooser
    };

    // K needs the Ace gone; Q needs A+K; J needs A+K+Q.
    CHECK(pick("H13", played({"H14"}), true) == Card::fromId("H10"));
    CHECK(pick("H12", played({"H14", "H13"}), true) == Card::fromId("H10"));
    CHECK(pick("H11", played({"H14", "H13", "H12"}), true) == Card::fromId("H10"));
    // Unknown higher card, or a last opponent who can trump: keep the cheap dump.
    CHECK_FALSE(pick("H13", nlohmann::json::array(), true) == Card::fromId("H10"));
    CHECK_FALSE(pick("H13", played({"H14"}), false) == Card::fromId("H10"));
}

TEST_CASE("F3 ten memory: a ten is withheld regardless of the captured-ten tally") {
    Rules r;
    r.aiDifficulty = AiDifficulty::Hard;
    const auto pick = [&](bool opponentsAtTwo) {
        auto snap = playSnapshot(r, 0, Suit::Clubs, handOf({"S10", "D2"}),
                                 {{3, Card::fromId("H5")}});
        nlohmann::json tens = nlohmann::json::array();
        tens.push_back({{"played", false}, {"seat", -1}, {"captor", -1}, {"trick", 0}});
        tens.push_back({{"played", true}, {"seat", 3},
                        {"captor", opponentsAtTwo ? 1 : -1}, {"trick", 1}});
        tens.push_back({{"played", opponentsAtTwo}, {"seat", 1},
                        {"captor", opponentsAtTwo ? 1 : -1}, {"trick", 2}});
        tens.push_back({{"played", false}, {"seat", -1}, {"captor", -1}, {"trick", 0}});
        snap["aiMemory"] = {{"tricks", 3}, {"window", 13}, {"tens", tens},
                            {"shown3", {4, 0, 0, 0}}};  // spades mostly seen
        GameSession g;
        REQUIRE(g.fromJson(snap));
        return g.hintCard(0);
    };
    // F3 keeps the ten in both cases: the old guard only withheld it when the
    // opponents already had two, which could still gift them a deciding ten.
    CHECK(pick(false) == Card::fromId("D2"));
    CHECK(pick(true) == Card::fromId("D2"));
}

TEST_CASE("aiAutoRun off: playAiTurn plays exactly one AI step") {
    GameSession s;
    s.setAiAutoRun(false);
    s.setHumanSeats({false, false, false, false});
    std::vector<nlohmann::json> ev;
    s.newGame(ev);
    int guard = 0;
    while (s.phase() == Phase::TrumpSelection && guard++ < 25) {
        ev.clear();
        s.playAiTurn(ev);
    }
    REQUIRE(s.phase() == Phase::Playing);
    REQUIRE(s.aiTurnPending());
    ev.clear();
    REQUIRE(s.playAiTurn(ev));
    int cards = 0;
    for (const auto& e : ev) if (e.value("type", "") == "card_played") ++cards;
    CHECK(cards == 1);
}
