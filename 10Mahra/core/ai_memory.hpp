// core/ai_memory.hpp — #39: per-round AI memory built only from public play.
//
// The AI never peeks at hidden hands. It records which cards each seat has
// shown, which suits they are void in, and where the four tens went. Facts
// derived from a seat's own hand stay with that seat through `unseen()`.
#pragma once

#include <algorithm>
#include <array>
#include <string>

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

struct AiMemory {
    // [seat][suit]: cards that seat has actually played, and known voids.
    std::array<std::array<int, 4>, 4> shown{};
    std::array<std::array<bool, 4>, 4> voids{};
    std::array<TenMemory, 4> tens{};        // indexed by suit
    int tricks = 0;                         // tricks completed this round

    void reset() {
        shown = {};
        voids = {};
        tens = {};
        tricks = 0;
    }

    void observePlay(int seat, const Card& card, Suit led, bool leading, int trickNumber) {
        if (seat < 0 || seat > 3 || !card.valid()) return;
        const int s = static_cast<int>(card.suit);
        ++shown[seat][s];
        if (!leading && card.suit != led) voids[seat][static_cast<int>(led)] = true;
        if (card.rank == Rank::Ten && !tens[s].played) {
            tens[s] = {true, seat, -1, trickNumber};
        }
    }

    void observeTrick(int winner, int trickNumber) {
        tricks = trickNumber;
        if (winner < 0 || winner > 3) return;
        for (TenMemory& t : tens)
            if (t.played && t.captorTeam < 0 && t.trick == trickNumber)
                t.captorTeam = winner % 2;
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
        nlohmann::json j = {{"tricks", tricks}, {"tens", nlohmann::json::array()}};
        for (const TenMemory& t : tens) j["tens"].push_back(t.toJson());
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
