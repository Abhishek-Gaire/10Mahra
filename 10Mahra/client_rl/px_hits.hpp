// client_rl/px_hits.hpp — P2: translate px UI hit rectangles into the same
// host commands the legacy widgets send. Game rules stay on the server; this
// is only input routing plus local UI state (focus, scroll, slider positions).
#pragma once

#include <array>
#include <functional>
#include <optional>
#include <string>

#include "client_state.hpp"
#include "input.hpp"
#include "px/px_ui.hpp"

namespace nepali {
namespace rl {

using PxSend = std::function<void(const nlohmann::json&)>;

// First-game coach state (client-local, never sent to the host). App owns one
// and persists `seen`; px_hits only flips it.
struct CoachState {
    bool active = false;  // coach panel is showing in the current game
    bool seen = true;     // false only for a brand-new player, until their first game starts
};

struct PxHitContext {
    ClientState& state;
    const Pointer& pointer;
    bool& leaving;
    bool& confirmLeave;
    bool& logOpen;                       // #19: local overlay, not a host command
    int& focusName;
    float& settingsScroll;
    std::optional<float>& music;
    std::optional<float>& sfx;
    std::string& sliderDrag;              // slider captured by the current drag
    std::array<std::string, 4>& names;
    bool canAct = false;                       // our turn, idle and connected
    std::function<void(const std::string&)> toast;
    // #8: UI feedback, supplied by App so this headless hit mapper has no audio
    // dependency. Receives an embedded asset name, e.g. "sfx/ui_click.wav".
    std::function<void(const char*)> uiSound;
    // Settings: when set, "btn-reset" only arms the confirmation step; the host
    // is told after "btn-reset-yes". Null = old behaviour (reset immediately).
    bool* confirmReset = nullptr;
    // Home: when the host reports a saved game, PLAY opens the Continue / New
    // game modal (this flag) instead of going straight to the lobby. Null =
    // old behaviour (PLAY always goes to the lobby).
    bool* resumeOpen = nullptr;
    // Home: Local Multiplayer menu is a local overlay, not a host scene.
    bool* multiOpen = nullptr;
    // First-game coach: the first PLAY of a new player starts a coached game.
    CoachState* coach = nullptr;
};

// Handle one hit. Returns true when it consumed the input so the caller can
// stop walking the (possibly overlapping) hit list.
bool handlePxHit(const px::HitRect& hit, PxHitContext& ctx, const PxSend& send);
// #6: keyboard/gamepad activation of the focused widget (no pointer checks).
bool activatePxHit(const px::HitRect& hit, PxHitContext& ctx, const PxSend& send);

// Name fields need keystrokes, which px::Ui does not read itself (#4/#6).
void handlePxNameInput(PxHitContext& ctx, const PxSend& send);

}  // namespace rl
}  // namespace nepali
