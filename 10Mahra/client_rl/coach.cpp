// client_rl/coach.cpp — see coach.hpp.
#include "coach.hpp"

#include <algorithm>

#include "i18n.hpp"

namespace nepali {
namespace rl {
namespace {

const char* idFor(CoachSituation s) {
    switch (s) {
        case CoachSituation::PickTrump:  return "trump";
        case CoachSituation::WaitTrump:  return "wait";
        case CoachSituation::Lead:       return "lead";
        case CoachSituation::Follow:     return "follow";
        case CoachSituation::Void:       return "void";
        case CoachSituation::TenOnTable: return "ten";
        case CoachSituation::Watch:      return "watch";
        case CoachSituation::TrickWon:   return "won";
        case CoachSituation::TrickLost:  return "lost";
        case CoachSituation::None:       break;
    }
    return "";
}

}  // namespace

CoachSituation coachSituation(const ClientState& state) {
    if (state.scene() != Scene::Gameplay) return CoachSituation::None;
    const int me = state.mySeat();
    if (state.phase() == Phase::Trump)
        return state.picker() == me ? CoachSituation::PickTrump : CoachSituation::WaitTrump;
    if (state.phase() != Phase::Playing) return CoachSituation::None;

    const auto trick = state.trick();
    const bool full = std::all_of(trick.begin(), trick.end(),
                                  [](const std::optional<Card>& c) { return c.has_value(); });
    if (full && state.trickWinner() >= 0)
        return state.trickWinner() % 2 == me % 2 ? CoachSituation::TrickWon
                                                 : CoachSituation::TrickLost;
    if (state.turn() != me) return CoachSituation::Watch;

    const bool tenOnTable = std::any_of(trick.begin(), trick.end(), [](const std::optional<Card>& c) {
        return c && c->rank == Rank::Ten;
    });
    if (tenOnTable) return CoachSituation::TenOnTable;
    const auto led = state.ledSuit();
    if (!led) return CoachSituation::Lead;
    const auto& hand = state.hand();
    const bool hasLed = std::any_of(hand.begin(), hand.end(),
                                    [&](const Card& c) { return c.suit == *led; });
    return hasLed ? CoachSituation::Follow : CoachSituation::Void;
}

CoachTip coachTip(const ClientState& state, const std::string& language) {
    CoachTip tip;
    tip.situation = coachSituation(state);
    if (tip.situation == CoachSituation::None) return tip;
    const std::string id = idFor(tip.situation);
    tip.title = tr(language, "coachT_" + id);
    tip.doText = tr(language, "coachDo_" + id);
    tip.dontText = tr(language, "coachDont_" + id);
    const auto tens = state.tens();
    const int mine = state.mySeat() % 2;
    tip.stats = tr(language, "coachGoal") + "  |  " + tr(language, "coachTens") + " " +
                std::to_string(tens[mine]) + " : " + std::to_string(tens[1 - mine]);
    tip.wantsHint = state.phase() == Phase::Playing && state.turn() == state.mySeat() &&
                    (tip.situation == CoachSituation::Lead || tip.situation == CoachSituation::Follow ||
                     tip.situation == CoachSituation::Void || tip.situation == CoachSituation::TenOnTable);
    return tip;
}

}  // namespace rl
}  // namespace nepali
