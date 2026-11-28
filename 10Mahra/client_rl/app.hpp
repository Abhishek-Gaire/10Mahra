// client_rl/app.hpp — #28: window, fixed-canvas renderer, scene switcher and
// the animated event queue that makes the host's batches play out on screen.
#pragma once

#include <array>
#include <deque>
#include <memory>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>
#include <raylib.h>

#include "anim.hpp"
#include "client_state.hpp"
#include "input.hpp"
#include "net_link.hpp"
#include "px_bridge.hpp"
#include "ui.hpp"

namespace nepali {
namespace rl {

class App {
public:
    struct Options {
        std::string host = "127.0.0.1";
        int port = 8081;
        bool local = false;
        std::string fontPath;
        bool verbose = false;
        bool pxUi = false;                  // opt-in pixel-faithful UI port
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

    void drawHome();
    void drawSettings();
    void drawStats();
    void drawGameplay();
    void drawPxScene(const Pointer& p);   // P2: static scenes from px::Ui
    void handlePxInput(const Pointer& p);
    void drawFade();

    void enqueue(const nlohmann::json& ev);
    float speedFactor() const;
    double delayFor(const nlohmann::json& ev) const;
    void send(const nlohmann::json& msg);
    void showToast(const std::string& text);
    void modalButton(Rectangle rec, const std::string& label,
                     const nlohmann::json& action);

    Options options_;
    std::unique_ptr<NetLink> link_;
    ClientState state_;
    Font font_{};
    std::unique_ptr<Ui> ui_;
    std::unique_ptr<px::Ui> pxUi_;         // P2+: pixel-faithful scene renderer
    PxUiOverrides pxOverrides_{};
    std::array<std::string, 4> pxNames_{};
    std::optional<float> pxMusic_, pxSfx_;
    int pxFocusName_ = -1;
    float pxScroll_ = 0.0f;
    std::string pxFocusKey_;             // #6: keyboard/gamepad focused px widget
    RenderTexture target_{};

    std::deque<nlohmann::json> queue_;
    Timeline timeline_;
    double wait_ = 0.0;
    float fade_ = 0.0f;
    float fadeTarget_ = 0.0f;
    float retryTimer_ = 0.0f;
    float toastTimer_ = 0.0f;
    std::string localToast_;
    std::string lastServerToast_;
    bool confirmLeave_ = false;
    bool leaving_ = false;

#ifdef PLATFORM_ANDROID
    bool wasFocused_ = true;  // #26: pause/resume transition tracking
    bool wakeHeld_ = false;   // #26: FLAG_KEEP_SCREEN_ON state
#endif

    Vector2 pointerScale_{1, 1};
    Vector2 pointerOffset_{0, 0};
    PointerTracker pointerTracker_;
    ActionTracker actionTracker_;
    Actions actions_;
    std::string draggingCard_;  // #21: card picked up by a tap/drag
    int handCursor_ = -1;        // #6: keyboard/gamepad card selection
};

}  // namespace rl
}  // namespace nepali
