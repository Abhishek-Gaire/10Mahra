// core/deck.hpp — standard 52-card deck with seeded shuffle.
#pragma once

#include <algorithm>
#include <random>
#include <vector>

#include "card.hpp"

namespace nepali {

inline std::vector<Card> makeFullDeck() {
    std::vector<Card> deck;
    deck.reserve(52);
    for (int s = 0; s < 4; ++s)
        for (int r = 2; r <= 14; ++r)
            deck.emplace_back(static_cast<Suit>(s), static_cast<Rank>(r));
    return deck;
}

inline void shuffleDeck(std::vector<Card>& deck, std::mt19937& rng) {
    std::shuffle(deck.begin(), deck.end(), rng);
}

}  // namespace nepali
