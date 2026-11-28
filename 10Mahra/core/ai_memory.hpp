// core/ai_memory.hpp — #39: per-round AI memory built only from public play.
//
// The AI never peeks at hidden hands. It records which cards each seat has
// shown, which suits they are void in, and where the four tens went. Facts
// derived from a seat's own hand stay with that seat through `unseen()`.
#pragma once

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "card.hpp"

namespace nepali {

struct TenMemory {
    bool played = false;
    int playedSeat = -1;
    int captorTeam = -1;
    int trick = 0;

    nlohmann::json toJson() const {
        return {{"played", played}, {"seat", playedSeat},
                {"captor", captorTeam}, {"trick", trick}};
    }
    static TenMemory fromJson(const nlohmann::json& j) {
        TenMemory t;
        if (!j.is_object()) return t;
        t.played = j.value("played", false);
        t.playedSeat = j.value("seat", -1);
        t.captorTeam = j.value("captor", -1);
        t.trick = j.value("trick", 0);
        return t;
    }
};

// #39: rank-level memory of public plays, kept only for the last N tricks
// (default 13 = the whole round). Older cards are deliberately forgotten.
struct ObservedCard {
    int seat = -1;
    Card card;
    int trick = 0;

    nlohmann::json toJson() const {
        return {{"seat", seat}, {"card", card.id()}, {"trick", trick}};
    }
    static ObservedCard fromJson(const nlohmann::json& j) {
        ObservedCard p;
        if (!j.is_object()) return p;
        p.seat = j.value("seat", -1);
        p.trick = j.value("trick", 0);
        if (j.contains("card") && j["card"].is_string())
            p.card = Card::fromId(j["card"].get<std::string>());
        return p;
    }
};

struct AiMemory {
    // [seat][suit]: cards that seat has actually played, and known voids.
    std::array<std::array<int, 4>, 4> shown{};
    std::array<std::array<bool, 4>, 4> voids{};
    std::array<TenMemory, 4> tens{};        // indexed by suit
    int tricks = 0;                         // tricks completed this round
    std::vector<ObservedCard> recent_;        // played-card identities, last N tricks
    int window_ = 13;                       // configurable via Rules::aiMemoryTricks

    void setWindow(int n) { window_ = std::clamp(n, 0, 13); }
    int window() const { return window_; }

    // True when this exact card was seen within the remembered tricks.
    bool wasPlayed(const Card& c) const {
        for (const auto& p : recent_)
            if (p.card == c) return true;
        return false;
    }

    void reset() {
        shown = {};
        voids = {};
        tens = {};
        tricks = 0;
        recent_.clear();                    // window_ is a rule, not round state
    }

    void observePlay(int seat, const Card& card, Suit led, bool leading, int trickNumber) {
        if (seat < 0 || seat > 3 || !card.valid()) return;
        const int s = static_cast<int>(card.suit);
        ++shown[seat][s];
        if (!leading && card.suit != led) voids[seat][static_cast<int>(led)] = true;
        if (card.rank == Rank::Ten && !tens[s].played) {
            tens[s] = {true, seat, -1, trickNumber};
        }
        recent_.push_back({seat, card, trickNumber});
    }

    void observeTrick(int winner, int trickNumber) {
        tricks = trickNumber;
        if (winner >= 0 && winner <= 3)
            for (TenMemory& t : tens)
                if (t.played && t.captorTeam < 0 && t.trick == trickNumber)
                    t.captorTeam = winner % 2;
        if (window_ <= 0) { recent_.clear(); return; }
        const int first = trickNumber - window_ + 1;
        recent_.erase(std::remove_if(recent_.begin(), recent_.end(),
                                     [first](const ObservedCard& p) { return p.trick < first; }),
                      recent_.end());
    }

    // Cards of `suit` still unseen from `seat`'s point of view.
    int unseen(int seat, Suit suit, const std::vector<Card>& hand) const {
        const int s = static_cast<int>(suit);
        int played = 0;
        for (int p = 0; p < 4; ++p) played += shown[p][s];
        int held = 0;
        if (seat >= 0 && seat < 4)
            for (const Card& c : hand) if (c.suit == suit) ++held;
        return std::max(0, 13 - played - held);
    }

    bool knownVoid(int seat, Suit suit) const {
        if (seat < 0 || seat > 3) return false;
        return voids[seat][static_cast<int>(suit)];
    }

    // Certain voids plus soft evidence: a seat that has played several cards
    // without ever showing the suit is probably void in it.
    bool likelyVoid(int seat, Suit suit) const {
        if (knownVoid(seat, suit)) return true;
        if (seat < 0 || seat > 3) return false;
        const int s = static_cast<int>(suit);
        int played = 0;
        for (int i = 0; i < 4; ++i) played += shown[seat][i];
        return played >= 5 && shown[seat][s] == 0;
    }

    bool liveTen(Suit suit) const { return !tens[static_cast<int>(suit)].played; }

    nlohmann::json toJson() const {
        nlohmann::json j = {{"tricks", tricks}, {"window", window_},
                            {"tens", nlohmann::json::array()},
                            {"recent", nlohmann::json::array()}};
        for (const TenMemory& t : tens) j["tens"].push_back(t.toJson());
        for (const ObservedCard& p : recent_) j["recent"].push_back(p.toJson());
        for (int s = 0; s < 4; ++s) {
            j["shown" + std::to_string(s)] = shown[s];
            j["voids" + std::to_string(s)] = voids[s];
        }
        return j;
    }

    static AiMemory fromJson(const nlohmann::json& j) {
        AiMemory m;
        if (!j.is_object()) return m;
        m.tricks = j.value("tricks", 0);
        m.setWindow(j.value("window", 13));
        if (j.contains("recent") && j["recent"].is_array())
            for (const auto& r : j["recent"]) m.recent_.push_back(ObservedCard::fromJson(r));
        if (j.contains("tens") && j["tens"].is_array()) {
            for (std::size_t i = 0; i < m.tens.size() && i < j["tens"].size(); ++i)
                m.tens[i] = TenMemory::fromJson(j["tens"][i]);
        }
        for (int s = 0; s < 4; ++s) {
            const std::string sk = "shown" + std::to_string(s);
            const std::string vk = "voids" + std::to_string(s);
            if (j.contains(sk) && j[sk].is_array() && j[sk].size() == 4)
                for (int i = 0; i < 4; ++i) m.shown[s][i] = j[sk][i].get<int>();
            if (j.contains(vk) && j[vk].is_array() && j[vk].size() == 4)
                for (int i = 0; i < 4; ++i) m.voids[s][i] = j[vk][i].get<bool>();
        }
        return m;
    }
};

}  // namespace nepali
