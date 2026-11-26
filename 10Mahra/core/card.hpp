// core/card.hpp — port of CardData.cs ("Placeholder data model for a card").
#pragma once

#include <cstdlib>
#include <string>

#include <nlohmann/json.hpp>

namespace nepali {

enum class Suit : int { Spades = 0, Hearts = 1, Diamonds = 2, Clubs = 3 };
enum class Rank : int { Two = 2, Three = 3, Four = 4, Five = 5, Six = 6, Seven = 7,
                        Eight = 8, Nine = 9, Ten = 10, Jack = 11, Queen = 12,
                        King = 13, Ace = 14 };

struct Card {
    Suit suit = Suit::Spades;
    Rank rank = Rank::Two;

    Card() = default;
    Card(Suit s, Rank r) : suit(s), rank(r) {}

    // Explicit "no card" answer (e.g. a hint outside your turn). The default
    // constructor is ♠2, which is a perfectly valid playable card.
    static Card invalid() { return Card(Suit::Spades, static_cast<Rank>(0)); }

    // Wire format: "S14" = ♠A. This is what the browser sends back on click.
    static Card fromId(const std::string& id) {
        Card c;
        if (id.size() < 2) return c;
        switch (id[0]) {
            case 'S': c.suit = Suit::Spades;   break;
            case 'H': c.suit = Suit::Hearts;   break;
            case 'D': c.suit = Suit::Diamonds; break;
            case 'C': c.suit = Suit::Clubs;    break;
            default:  return Card();           // invalid -> caller rejects
        }
        int r = std::atoi(id.c_str() + 1);
        if (r < 2 || r > 14) return Card();
        c.rank = static_cast<Rank>(r);
        return c;
    }

    bool valid() const { return rank >= Rank::Two && rank <= Rank::Ace; }

    std::string id() const {
        std::string s(1, "SHDC"[static_cast<int>(suit)]);
        s += std::to_string(static_cast<int>(rank));
        return s;
    }

    std::string rankString() const {
        int r = static_cast<int>(rank);
        if (r <= 10) return std::to_string(r);
        static const char* names[] = {"J", "Q", "K", "A"};
        return names[r - 11];
    }

    // UTF-8 suit glyphs, matching hand_layout_guide.html (♠ ♥ ♦ ♣).
    std::string suitSymbol() const {
        static const char* syms[] = {"\xE2\x99\xA0", "\xE2\x99\xA5",
                                     "\xE2\x99\xA6", "\xE2\x99\xA3"};
        return syms[static_cast<int>(suit)];
    }

    bool isRed() const { return suit == Suit::Hearts || suit == Suit::Diamonds; }
    int  strength() const { return static_cast<int>(rank); }

    nlohmann::json toJson() const {
        return {{"id", id()}, {"rank", rankString()},
                {"suit", suitSymbol()}, {"red", isRed()}};
    }
};

inline bool operator==(const Card& a, const Card& b) {
    return a.suit == b.suit && a.rank == b.rank;
}

// Parse the suit letter sent by `pick_trump` ("S"/"H"/"D"/"C").
inline bool suitFromChar(char ch, Suit& out) {
    switch (ch) {
        case 'S': out = Suit::Spades;   return true;
        case 'H': out = Suit::Hearts;   return true;
        case 'D': out = Suit::Diamonds; return true;
        case 'C': out = Suit::Clubs;    return true;
        default:  return false;
    }
}

}  // namespace nepali
