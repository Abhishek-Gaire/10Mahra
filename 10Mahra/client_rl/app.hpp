// client_rl/app.hpp — window, fixed-canvas renderer, scene switcher and
// the animated event queue that makes the host's batches play out on screen.
// The pixel-faithful px renderer is the only UI (#28).
#pragma once

#include <array>
#include <chrono>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>
#include <raylib.h>

#include "anim.hpp"
#include "client_state.hpp"
#include "discovery.hpp"
#include "input.hpp"
#include "net_link.hpp"
#include "px/fx.hpp"
#include "coach.hpp"
#include "px_bridge.hpp"
#include "px_hits.hpp"

// Android has no mouse cursor; raylib would log a warning every frame.
inline void SetCursorIfSupported(int cursor) {
#if defined(PLATFORM_ANDROID) || defined(__ANDROID__)
    (void)cursor;
#else
    SetMouseCursor(cursor);
#endif
}

namespace nepali {
namespace rl {

class App {
public:
    struct Options {
        std::string host = "127.0.0.1";
        int port = 8081;
        int httpPort = 8080;         // #12: browser join URL printed on Home
        bool local = false;
        bool verbose = false;
        int windowWidth = 1280;
        int windowHeight = 720;
    };

    explicit App(Options options);
    ~App();

    int run();

private:
    void pumpNetwork(float dt);
    void applyQueued(float dt);
    void update(float dt);
    void render();
    void drawPxScene(const Pointer& p, const char* prewarmTag = nullptr);
    void handlePxInput(const Pointer& p);

    void enqueue(const nlohmann::json& ev);
    float speedFactor() const;
    double delayFor(const nlohmann::json& ev) const;
    void send(const nlohmann::json& msg);
    void showToast(const std::string& text);
    bool copyHostText(const std::string& id);
    void connectToHost();      // #24: switch link_ to a typed TCP target
    void pasteJoinText();      // #24: paste/sanitise a clipboard address into the field
    void scanJoinQr();         // Join screen: open the camera QR scanner
    void joinFromScan(const std::string& text);  // scanned host QR -> connect
    void connectToTable(const std::string& host, int port);  // #33: discovered table
#ifdef PLATFORM_ANDROID
    void hostBluetooth();                       // #35: RFCOMM host
    void joinBluetooth(const std::string& address);  // #35: join a paired host
#endif

    Options options_;
    std::unique_ptr<NetLink> link_;
    ClientState state_;
    px::Ui pxUi_{};                    // #28: the one UI, driven by ClientState
    PxUiOverrides pxOverrides_{};
    std::array<std::string, 4> pxNames_{};
    std::optional<float> pxMusic_, pxSfx_;
    std::string pxSlider_;             // slider captured by the current drag
    int pxFocusName_ = -1;
    float pxScroll_ = 0.0f;
    bool resetConfirm_ = false;     // Settings: reset-to-defaults confirmation showing
    bool resumeOpen_ = false;       // Home: "Continue previous game / New game" modal showing
    bool mpOpen_ = false;           // Home: Local Multiplayer menu showing
    // First-game coach: shown only in a new player's first game (and when replayed
    // from How To Play). `seen` is remembered in a small local flag file.
    CoachState coach_;
    CoachTip coachTip_;             // advice for this frame (empty situation = hide the panel)
    bool coachSawGameplay_ = false; // the coached game has actually started
    std::string coachHintKey_;      // one auto-hint per turn
    bool coachSaved_ = false;       // the flag file already says "seen"
    void loadCoachFlag();
    void saveCoachFlag();
    void updateCoach();
    bool scrollDrag_ = false;       // drag-to-scroll on the Settings list
    float scrollDragY_ = 0.0f, scrollDragFrom_ = 0.0f;
    std::string pxFocusKey_;           // #6: keyboard/gamepad focused px widget
    float pxFocusUntil_ = 0.0f;        // #6: focus ring fades 3.5 s after the last nav input
    RenderTexture target_{};

    std::deque<nlohmann::json> queue_;
    Timeline timeline_;
    px::FxSystem fx_;                 // #47: particles from public game events
    float tenFlash_ = 0.0f;           // #47: captured-ten glow, decays to 0
    // Phase 8: winning card of the trick being swept, and the clock driving its glow.
    std::string winnerId_;
    float winnerClock_ = 0.0f, winnerSpan_ = 0.0f;
    double wait_ = 0.0;
    float fade_ = 0.0f;
    float fadeTarget_ = 0.0f;
    // ── Cold-scene veil + splash pre-warm ─────────────────────────────────
    // px rasterises widgets on first draw (CPU, hundreds of ms on phones), so
    // a scene whose textures are not cached yet is covered by an opaque veil
    // before it is drawn for the first time; the stall then happens hidden.
    // Warm scenes swap instantly. The splash pre-warms Home, Lobby, Settings,
    // Stats and How To Play; Host/Join warm while Home is idle, and the veil
    // hides first-visit rasterisation for anything left.
    int drawSceneKeyOf(Scene s) const { return static_cast<int>(s) * 2 + (joinOpen_ ? 1 : 0); }
    Scene drawnScene_ = Scene::Home;  // scene actually drawn this frame (may lag state during cover)
    int drawnKey_ = 0;                // scene key of drawnScene_ (+join); init: Home, join closed
    int curKey_ = -1;                 // scene key of state_.scene() (+join) last seen
    bool coverActive_ = false;        // veil rising / fully covering; old scene still drawn
    std::vector<int> warmScenes_;     // scene keys drawn at least once since warmGen_
    unsigned warmGen_ = 0;            // px::cacheGeneration() the warm marks are valid for
    bool sceneWarm(int key) const;
    void markSceneWarm(int key);
    // Splash: brand screen that draws one cold menu scene per frame (pre-warm).
    bool splashActive_ = true;
    float splashClock_ = 0.0f;
    int splashFrames_ = 0;         // number of splash frames painted before pre-warm
    int prewarmIndex_ = 0;
    float idleWarmClock_ = 0.0f;   // calm-Home time before Host/Join are warmed
    float splashShown_ = 0.0f;     // smoothed progress 0..1 (bar + percentage)
    int splashTipSeed_ = -1;       // random first tip, set on the first splash frame
    bool splashLeaving_ = false;   // fading the splash out over (warm) Home
    bool splashSkipRequested_ = false; // leave after the menu prewarm queue completes
    float splashLeave_ = 0.0f;     // 0..1 fade-out progress
    void renderSplash(float dt);
    float retryTimer_ = 0.0f;
    float toastTimer_ = 0.0f;
    std::string localToast_;
    std::string lastServerToast_;
    bool confirmLeave_ = false;
    bool leaving_ = false;
    bool logOpen_ = false;       // #19: local game-log overlay
    float logScroll_ = 0.0f;
    // #24: local-only Join screen; not a host scene.
    bool joinOpen_ = false;
    bool joinFocus_ = false;
    bool keyboardShown_ = false;  // Android soft keyboard state
    float kbLift_ = 0.0f;         // screen pixels the canvas is shifted above the IME
    bool pendingLobby_ = false;  // send goto_scene lobby after `welcome`
    std::string joinText_;
    // #33: UDP discovery runs only while the Join screen is open.
    DiscoveryListener discovery_;
    std::vector<px::JoinTable> joinTables_;
    float discoveryRefresh_ = 0.0f;
    bool discoveryActive_ = false;
    // #41: client-side turn countdown (informational only, never auto-plays).
    std::chrono::steady_clock::time_point turnDeadline_{};
    bool turnTimerActive_ = false;
    // #35: paired-device list and availability, refreshed on the Join screen
    // (only populated on Android, but harmless as fields on desktop).
    std::vector<px::JoinTable> joinBt_;
    float btRefresh_ = 0.0f;
    bool btAvailable_ = false;
    float logDragY_ = 0.0f;
    // #12: address + QR shown on Home for friends on the same Wi-Fi/hotspot.
    bool hasHost_ = false;
    std::string hostIp_, hostUrl_;
    int hostTcpPort_ = 8081;
    // #34: hotspot may be toggled while the app is open, so recheck locally.
    bool hotspotActive_ = false;
    std::string hotspotIp_;
    float hotspotTimer_ = 0.0f;

#ifdef PLATFORM_ANDROID
    bool wasFocused_ = true;  // #26: pause/resume transition tracking
    bool wakeHeld_ = false;   // #26: FLAG_KEEP_SCREEN_ON state
    bool multicastHeld_ = false;  // #32: MulticastLock for UDP discovery
    bool tcpFailToasted_ = false; // bind failure already shown for this attempt
    bool hostIntent_ = false;     // user opened Host (hosting with friends); cleared on Home
    bool hostServiceOn_ = false;  // HostService (notification) currently running
#endif

    Vector2 pointerScale_{1, 1};
    Vector2 pointerOffset_{0, 0};
    PointerTracker pointerTracker_;
    ActionTracker actionTracker_;
    Actions actions_;
    std::string draggingCard_;  // #21: card picked up by a tap/drag
    int handCursor_ = -1;       // #6: keyboard/gamepad card selection
};

}  // namespace rl
}  // namespace nepali
