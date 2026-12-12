// client_rl/coach.hpp — in-game coach for a player's first game.
//
// Pure view logic: given the live ClientState it decides what advice to show
// (what to do, what not to do, which cards are allowed). It never sends
// anything and never decides rules — playableCards() and the host stay the
// authority. Texts come from the i18n table (coachT_/coachDo_/coachDont_<id>).
#pragma once

#include <string>

#include "client_state.hpp"

namespace nepali {
namespace rl {

enum class CoachSituation {
    None,       // nothing to say (no game running)
    PickTrump,  // it is my job to name trump
    WaitTrump,  // someone else names trump
    Lead,       // my turn, I lead the trick
    Follow,     // my turn, I hold the led suit and must follow it
    Void,       // my turn, I hold none of the led suit
    TenOnTable, // my turn and a 10 is already in the trick
    Watch,      // another player's turn
    TrickWon,   // trick finished, my team took it
    TrickLost,  // trick finished, opponents took it
};

CoachSituation coachSituation(const ClientState& state);

struct CoachTip {
    CoachSituation situation = CoachSituation::None;
    std::string title, doText, dontText, stats;
    bool wantsHint = false;  // my turn to play: ask the host for a suggested card
};

CoachTip coachTip(const ClientState& state, const std::string& language);

}  // namespace rl
}  // namespace nepali
