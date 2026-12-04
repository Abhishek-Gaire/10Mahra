// core/rules.hpp — configurable house rules (#14) + first-to-N match (#13).
// Defaults deliberately reproduce the original hardcoded behaviour: East
// deals, house rotations, any suit may be named as trump, ties keep the
// dealer, and first-to-4 matches.
#pragma once

#include <nlohmann/json.hpp>

namespace nepali {

// House = original seam (3-tens → +1, sweep → −1); the other values apply
// the same step to every decided round. None keeps the dealer.
enum class DealerRotation : int { House = 0, Clockwise = 1, AntiClockwise = 2, None = 3 };
enum class TieRule : int { SameDealer = 0, RotateDealer = 1 };
// #16: card-play strength only — trump choice has one brain for all levels
// (#17). Hard adds public-information trick sense: ten/void memory, partner
// protection, master-card leads, and never gifts a ten (#39, #42).
enum class AiDifficulty : int { Easy = 0, Normal = 1, Hard = 2 };

struct Rules {
    int startingDealer = 3;                              // 0=South … 3=East
    DealerRotation rotation = DealerRotation::House;
    bool mustHoldTrumpSuit = false;
    TieRule tie = TieRule::SameDealer;
    int matchTarget = 4;                                 // rounds to win: 4 (default), 8, 12; 0 = unlimited
    bool requireFaceCard = true;                         // redeal if a seat has no J/Q/K/A
    AiDifficulty aiDifficulty = AiDifficulty::Normal;    // #16: default = today's AI
    int aiMemoryTricks = 13;                             // #39: played-card memory window

    nlohmann::json toJson() const {
        return {{"startingDealer", startingDealer},
                {"rotation", static_cast<int>(rotation)},
                {"mustHoldTrumpSuit", mustHoldTrumpSuit},
                {"tie", static_cast<int>(tie)},
                {"matchTarget", matchTarget},
                {"requireFaceCard", requireFaceCard},
                {"aiDifficulty", static_cast<int>(aiDifficulty)},
                {"aiMemoryTricks", aiMemoryTricks}};
    }

    // Unknown/badly typed fields are ignored, so a client can never inject
    // an invalid rule through settings or an old save.
    static Rules fromJson(const nlohmann::json& j) {
        Rules defaults;
        return fromJson(j, defaults);
    }

    static Rules fromJson(const nlohmann::json& j, const Rules& fallback) {
        Rules r = fallback;
        if (!j.is_object()) return r;
        try {
            if (j.contains("startingDealer") && j["startingDealer"].is_number_integer()) {
                const int v = j["startingDealer"].get<int>();
                if (v >= 0 && v <= 3) r.startingDealer = v;
            }
            if (j.contains("rotation") && j["rotation"].is_number_integer()) {
                const int v = j["rotation"].get<int>();
                if (v >= 0 && v <= 3) r.rotation = static_cast<DealerRotation>(v);
            }
            if (j.contains("mustHoldTrumpSuit") && j["mustHoldTrumpSuit"].is_boolean())
                r.mustHoldTrumpSuit = j["mustHoldTrumpSuit"].get<bool>();
            if (j.contains("requireFaceCard") && j["requireFaceCard"].is_boolean())
                r.requireFaceCard = j["requireFaceCard"].get<bool>();
            if (j.contains("tie") && j["tie"].is_number_integer()) {
                const int v = j["tie"].get<int>();
                if (v >= 0 && v <= 1) r.tie = static_cast<TieRule>(v);
            }
            if (j.contains("matchTarget") && j["matchTarget"].is_number_integer()) {
                const int v = j["matchTarget"].get<int>();
                if (v >= 0 && v <= 99) r.matchTarget = v;
            }
            if (j.contains("aiDifficulty") && j["aiDifficulty"].is_number_integer()) {
                const int v = j["aiDifficulty"].get<int>();
                if (v >= 0 && v <= 2) r.aiDifficulty = static_cast<AiDifficulty>(v);
            }
            if (j.contains("aiMemoryTricks") && j["aiMemoryTricks"].is_number_integer()) {
                const int v = j["aiMemoryTricks"].get<int>();
                if (v >= 0 && v <= 13) r.aiMemoryTricks = v;
            }
        } catch (const std::exception&) {
            return fallback;
        }
        return r;
    }
};

}  // namespace nepali
