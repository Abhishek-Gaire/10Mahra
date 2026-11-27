// tests/test_card_atlas.cpp — GL-free check of the card-art filename mapping.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include "card_atlas.hpp"

using nepali::Card;
using nepali::Rank;
using nepali::rl::cardFileName;
using nepali::Suit;

TEST_CASE("card atlas: filename matches suit and rank") {
    CHECK(cardFileName(Card(Suit::Spades, Rank::Two)) == "S_2.png");
    CHECK(cardFileName(Card(Suit::Spades, Rank::Ace)) == "S_A.png");
    CHECK(cardFileName(Card(Suit::Hearts, Rank::Ten)) == "H_10.png");
    CHECK(cardFileName(Card(Suit::Diamonds, Rank::Queen)) == "D_Q.png");
    CHECK(cardFileName(Card(Suit::Clubs, Rank::Jack)) == "C_J.png");
}

TEST_CASE("card atlas: invalid cards have no filename") {
    CHECK(cardFileName(Card::invalid()).empty());
}
