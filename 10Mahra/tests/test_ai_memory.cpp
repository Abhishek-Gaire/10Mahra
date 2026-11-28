// tests/test_ai_memory.cpp — #39: public-play memory and inference.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include "ai_memory.hpp"

using nepali::AiMemory;
using nepali::Card;
using nepali::Rank;
using nepali::Suit;

TEST_CASE("ai memory: shown cards and void evidence come from public play") {
    AiMemory m;
    m.observePlay(1, Card(Suit::Hearts, Rank::Ace), Suit::Hearts, true, 1);
    m.observePlay(1, Card(Suit::Clubs, Rank::Five), Suit::Hearts, false, 1);

    CHECK(m.shown[1][static_cast<int>(Suit::Hearts)] == 1);
    CHECK(m.shown[1][static_cast<int>(Suit::Clubs)] == 1);
    CHECK(m.knownVoid(1, Suit::Hearts));       // failed to follow a heart lead
    CHECK_FALSE(m.knownVoid(1, Suit::Clubs));
    CHECK_FALSE(m.knownVoid(2, Suit::Hearts));

    // Soft evidence: five+ cards played without ever showing a suit.
    for (Rank r : {Rank::Two, Rank::Three, Rank::Four, Rank::Five, Rank::Six})
        m.observePlay(2, Card(Suit::Diamonds, r), Suit::Diamonds, true, 1);
    CHECK(m.likelyVoid(2, Suit::Spades));
    CHECK_FALSE(m.likelyVoid(2, Suit::Diamonds));
}

TEST_CASE("ai memory: tens remember player, trick and captor") {
    AiMemory m;
    m.observePlay(3, Card(Suit::Spades, Rank::Ten), Suit::Spades, true, 2);
    CHECK_FALSE(m.liveTen(Suit::Spades));
    CHECK(m.tens[0].playedSeat == 3);
    CHECK(m.tens[0].trick == 2);
    CHECK(m.tens[0].captorTeam < 0);

    m.observeTrick(1, 2);                       // West won that trick
    CHECK(m.tens[0].captorTeam == 1);
    CHECK(m.tricks == 2);
    CHECK(m.liveTen(Suit::Hearts));             // other tens still unseen
}

TEST_CASE("ai memory: unseen counts use only public play plus own hand") {
    AiMemory m;
    m.observePlay(1, Card(Suit::Hearts, Rank::Two), Suit::Hearts, true, 1);
    m.observePlay(2, Card(Suit::Hearts, Rank::Three), Suit::Hearts, true, 1);
    const std::vector<Card> hand = {Card(Suit::Hearts, Rank::Ace),
                                    Card(Suit::Hearts, Rank::King)};
    CHECK(m.unseen(0, Suit::Hearts, hand) == 9);   // 13 - 2 played - 2 held
    CHECK(m.unseen(1, Suit::Hearts, hand) == 9);   // own hand differs by seat
    CHECK(m.unseen(0, Suit::Clubs, hand) == 13);
}

TEST_CASE("ai memory: snapshot round-trips and old snapshots default empty") {
    AiMemory m;
    m.observePlay(2, Card(Suit::Clubs, Rank::Ten), Suit::Clubs, true, 3);
    m.observeTrick(0, 3);
    const nlohmann::json j = m.toJson();

    const AiMemory copy = AiMemory::fromJson(j);
    CHECK(copy.tricks == 3);
    CHECK(copy.tens[3].played);
    CHECK(copy.tens[3].playedSeat == 2);
    CHECK(copy.tens[3].captorTeam == 0);
    CHECK(copy.shown == m.shown);
    CHECK(copy.voids == m.voids);

    const AiMemory empty = AiMemory::fromJson(nlohmann::json::object());
    CHECK(empty.tricks == 0);
    CHECK(empty.liveTen(Suit::Spades));  // default: still unseen
}

TEST_CASE("ai memory: card identities are capped to the configured trick window") {
    AiMemory m;
    m.setWindow(2);
    m.observePlay(2, Card(Suit::Hearts, Rank::Ace), Suit::Hearts, true, 1);
    m.observeTrick(2, 1);
    m.observePlay(1, Card(Suit::Hearts, Rank::King), Suit::Hearts, true, 2);
    m.observeTrick(0, 2);
    CHECK(m.wasPlayed(Card(Suit::Hearts, Rank::Ace)));
    CHECK(m.wasPlayed(Card(Suit::Hearts, Rank::King)));

    m.observePlay(3, Card(Suit::Spades, Rank::Two), Suit::Spades, true, 3);
    m.observeTrick(3, 3);
    CHECK_FALSE(m.wasPlayed(Card(Suit::Hearts, Rank::Ace)));   // trick 1 forgotten
    CHECK(m.wasPlayed(Card(Suit::Hearts, Rank::King)));        // trick 2 kept
    CHECK(m.wasPlayed(Card(Suit::Spades, Rank::Two)));
    CHECK(m.window() == 2);

    m.reset();                       // window is a rule, not per-round state
    CHECK(m.window() == 2);
    CHECK_FALSE(m.wasPlayed(Card(Suit::Hearts, Rank::King)));

    AiMemory off;
    off.setWindow(0);
    off.observePlay(0, Card(Suit::Hearts, Rank::Ace), Suit::Hearts, true, 1);
    off.observeTrick(0, 1);
    CHECK_FALSE(off.wasPlayed(Card(Suit::Hearts, Rank::Ace)));
}

TEST_CASE("ai memory: card identities and window survive a snapshot") {
    AiMemory m;
    m.setWindow(13);
    m.observePlay(2, Card(Suit::Hearts, Rank::Ace), Suit::Hearts, true, 2);
    m.observeTrick(2, 2);
    const AiMemory copy = AiMemory::fromJson(m.toJson());
    CHECK(copy.window() == 13);
    CHECK(copy.wasPlayed(Card(Suit::Hearts, Rank::Ace)));
    CHECK_FALSE(copy.wasPlayed(Card(Suit::Hearts, Rank::King)));
}
