// client_rl/px_bridge.hpp — P1: map the authoritative ClientState view onto the
// px UI's draw-only UiState. No game logic lives here: every game field comes
// from ClientState, and only the purely local UI bits come from PxUiOverrides.
#pragma once

#include <array>
#include <optional>
#include <string>

#include "client_state.hpp"
#include "px/px_ui.hpp"

namespace nepali {
namespace rl {

// Fields owned by the app rather than by the host protocol. They were not in
// the old snapshot's state because the old client did not have them.
struct PxUiOverrides {
    int hoverIndex = -1;         // #21: card under the pointer during a decision
    float settingsScroll = 0.0f; // scroll offset of the settings panel
    int focusName = -1;          // #6/#4: name field with the caret
    float toastShow = 0.0f;      // 1 -> fully visible, fades to 0
    float fade = 0.0f;           // black transition overlay alpha
    std::string toast;           // local toast; wins over the host's toast
    std::optional<float> music;  // live slider positions before the host echoes
    std::optional<float> sfx;
    std::optional<std::array<std::string, 4>> names;  // live name-field text
    std::vector<px::CardPose> poses;  // #18: tween poses (empty = px layout)
    bool leaving = false;        // suppress modals while transitioning out
    bool confirmLeave = false;   // the leave-confirmation modal
    bool confirmReset = false;   // settings: reset-to-defaults confirmation step
    bool resumeModal = false;    // home: "Continue previous game / New game" modal
    bool tutorialModal = false;  // home / how to play: guided tutorial overlay
    int tutorialStep = 0;
    bool tutorialStartsGame = false;
    bool local = false;          // #23: in-process host; lobby seats stay AI
    bool logOpen = false;        // #19: local game-log overlay
    float logScroll = 0.0f;
    // #12: local host info; never comes from the server.
    bool hasHost = false;
    std::string hostIp, hostUrl;
    int hostTcpPort = 8081;
    // #34: hotspot detection, refreshed locally while Home is shown.
    bool hotspotActive = false;
    std::string hotspotIp;
    // #24: Join screen is local UI; the app fills these when it is open.
    std::string sceneOverride, joinText;
    bool joinFocus = false;
    // #33: LAN tables advertised by hosts, shown in the Join screen.
    std::vector<px::JoinTable> tables;
    // #35: Android-only Bluetooth host button + paired-device list.
    bool btAvailable = false;
    std::vector<px::JoinTable> btDevices;
    int turnSeconds = 0;  // #41: countdown on your turn (0 = none)
    float time = 0.0f;    // #1: wall-clock seconds for pulsing turn cues
    // #47: app-owned visual effects (public events only).
    std::vector<px::FxParticle> particles;
    float tenFlash = 0.0f;
    // Phase 8: winning card of the sweep in progress, and its 0..1 glow envelope.
    std::string highlightId;
    float highlightGlow = 0.0f;
};

px::UiState toPxState(const ClientState& state, const PxUiOverrides& o = {});
// UiState::scene tag for a client scene ("home", "lobby", ...). Exposed so the
// cold-scene veil can keep drawing the previous scene via sceneOverride.
const char* sceneName(Scene scene);

}  // namespace rl
}  // namespace nepali
