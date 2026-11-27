// client_rl/app.cpp — window loop, fixed virtual canvas, event timing, scenes.
#include "app.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>  // std::move

#ifdef PLATFORM_ANDROID
#include <android/log.h>
#include <unistd.h>  // chdir()

#include "android_jni.hpp"
#endif

#include <nlohmann/json.hpp>
#include <rlgl.h>

#include "card_atlas.hpp"
#include "card_view.hpp"
#include "i18n.hpp"
#include "input.hpp"
#include "layout.hpp"
#include "sound.hpp"
#include "text_atlas.hpp"
#include "theme.hpp"

namespace nepali {
namespace rl {
namespace {

std::string lang(const ClientState& s) { return s.settings().language; }
const std::string& txt(const ClientState& s, const char* key) {
    return tr(lang(s), key);
}

Rectangle centered(float width, float height, float y) {
    return {kVirtualWidth / 2.0f - width / 2.0f, y, width, height};
}

void heading(Font font, const char* text, float y) {
    drawText(font, text, {kVirtualWidth / 2.0f, y}, 46, color::gold, true);
}

}  // namespace

App::App(Options options) : options_(std::move(options)) {
    if (options_.local)
        link_ = std::make_unique<LocalLink>();
    else
        link_ = std::make_unique<TcpLink>(options_.host, options_.port);
}

App::~App() = default;

int App::run() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(options_.windowWidth, options_.windowHeight, "10 Mahra");
    if (!IsWindowReady()) {
        std::fprintf(stderr, "raylib could not open a window\n");
        return 1;
    }
#ifndef PLATFORM_ANDROID
    // Window icon from the canonical brand assets; harmless if not installed.
    for (const char* path : {"../assets/icons/raylib/window_icon_256.png",
                             "assets/icons/raylib/window_icon_256.png"}) {
        if (!FileExists(path)) continue;
        Image icon = LoadImage(path);
        if (icon.data != nullptr) {
            SetWindowIcon(icon);
            UnloadImage(icon);
        }
        break;
    }
#endif
#ifdef PLATFORM_ANDROID
    nepali::rl::android::installLifecycleHooks();  // #26
    // #30: net/ opens settings.json / snapshot.json / stats.json by relative
    // path. fopen() is wrapped to internalDataPath by raylib, but std::rename()
    // is not — so chdir there too. NOTE: GetApplicationDirectory() is not the
    // answer on Android: it resolves /proc/self/exe (the APK's lib/ directory).
    if (struct android_app* app = GetAndroidApp()) {
        const char* dir = app->activity->internalDataPath;
        __android_log_print(ANDROID_LOG_INFO, "10Mahra", "internal data dir: %s", dir);
        if (dir) chdir(dir);
    }
#endif
    SetTargetFPS(60);
    if (!IsAudioDeviceReady()) InitAudioDevice();
    if (IsAudioDeviceReady()) soundBank().load();
    if (!cardAtlas().load())
        std::fprintf(stderr, "card art not found — using procedural cards\n");

    font_ = GetFontDefault();
    if (!options_.fontPath.empty()) {
        std::vector<int> codepoints;
        for (int cp = 32; cp <= 126; ++cp) codepoints.push_back(cp);
        for (int cp = 0x0900; cp <= 0x097F; ++cp) codepoints.push_back(cp);
        Font loaded = LoadFontEx(options_.fontPath.c_str(), 32,
                                 codepoints.data(), static_cast<int>(codepoints.size()));
        if (loaded.texture.id != 0) font_ = loaded;
        else std::fprintf(stderr, "could not load font '%s'; using the default\n",
                          options_.fontPath.c_str());
    }
    ui_ = std::make_unique<Ui>(font_);
    applyTheme(themeIndex(state_.settings().theme.c_str()));
    if (!textAtlas().load())
        std::fprintf(stderr,
                     "text atlas not found — falling back to raylib's font "
                     "(Nepali text will not be shaped)\n");
    target_ = LoadRenderTexture(canvasWidth(), kVirtualHeight);
    link_->start();

    while (!WindowShouldClose()) {
        const float dt = std::min(GetFrameTime(), 0.1f);
        update(dt);
        render();
    }

    link_->stop();
#ifdef PLATFORM_ANDROID
    nepali::rl::android::setKeepScreenOn(false);  // #26: never leak a wake flag
#endif
    soundBank().unload();
    cardAtlas().unload();
    if (IsAudioDeviceReady()) CloseAudioDevice();
    UnloadRenderTexture(target_);
    if (font_.texture.id != GetFontDefault().texture.id) UnloadFont(font_);
    CloseWindow();
    return 0;
}

void App::enqueue(const nlohmann::json& ev) { queue_.push_back(ev); }

void App::send(const nlohmann::json& msg) {
    if (options_.verbose) std::fprintf(stderr, "SEND %s\n", msg.dump().c_str());
    link_->send(msg);
}

void App::showToast(const std::string& text) {
    localToast_ = text;
    toastTimer_ = 2.2f;
}

float App::speedFactor() const {
    const std::string speed = state_.settings().speed;
    return (speed == "Slow") ? 1.6f : (speed == "Fast") ? 0.55f : 1.0f;
}

double App::delayFor(const nlohmann::json& ev) const {
    const double f = speedFactor();
    const std::string type = ev.value("type", std::string());
    if (type == "card_played")
        return (ev.value("seat", -1) == state_.mySeat() ? 0.32 : 0.56) * f;
    if (type == "trick_complete") return 1.15 * f;
    if (type == "trick_clear") return 0.26;
    if (type == "transition") return ev.value("duration", 350) / 1000.0 + 0.03;
    if (type == "scene") return 0.06;
    if (type == "deal_part") return 0.5 * f;
    if (type == "trump_picked") return 0.42 * f;
    if (type == "round_over" || type == "match_over") return 0.5 * f;
    if (type == "play_start") return 0.3 * f;
    return 0.0;
}

void App::pumpNetwork(float dt) {
    for (const auto& event : link_->drain()) {
        if (event.kind == TransportEventKind::Message) {
            try {
                enqueue(nlohmann::json::parse(event.text));
            } catch (const std::exception&) {
                // Bad frames are ignored, just like the browser client.
            }
        } else if (event.kind == TransportEventKind::Disconnected) {
            retryTimer_ = 1.5f;
        }
    }
    state_.setConnected(link_->connected());

    // TCP has no automatic reconnect in ClientTransport; retry in the app so
    // a Wi-Fi flap or a restarted host heals without restarting the client.
    if (!options_.local && !link_->connected()) {
        retryTimer_ -= dt;
        if (retryTimer_ <= 0.0f) {
            link_->stop();
            link_->start();
            retryTimer_ = 1.5f;
        }
    }
}

void App::applyQueued(float dt) {
    if (wait_ > 0.0) {
        wait_ -= dt;
        return;
    }
    if (queue_.empty()) {
        state_.setUiBusy(false);
        return;
    }
    const nlohmann::json ev = queue_.front();
    queue_.pop_front();

    const std::string type = ev.value("type", std::string());
    if (type == "welcome" || type == "state" || type == "scene") timeline_.clear();
    // Capture the settled table *before* this event so tweens can interpolate
    // from the old card positions to the ones in the newly applied state.
    const std::vector<Pose> before = tablePoses(state_);
    const auto tensBefore = state_.tens();
    state_.apply(ev);

    if (options_.verbose) std::fprintf(stderr, "EV %s\n", type.c_str());
    if (type == "welcome" || type == "settings")
        applyTheme(themeIndex(state_.settings().theme.c_str()));
    if (type == "welcome" || type == "deal_part") leaving_ = false;
    if (type == "transition")
        fadeTarget_ = (ev.value("phase", std::string()) == "out") ? 1.0f : 0.0f;
    if (!state_.toast().empty() && state_.toast() != lastServerToast_) {
        showToast(state_.toast());
        lastServerToast_ = state_.toast();
    }
    // #8: one distinct sound per moment, scaled by the host's SFX setting.
    const float sfx = static_cast<float>(state_.settings().sfx);
    if (type == "card_played") {
        soundBank().play(SoundKind::CardPlay, sfx * 0.6f);
    } else if (type == "trick_complete") {
        const int winner = ev.value("winner", -1);
        const bool ours = winner >= 0 && winner % 2 == state_.mySeat() % 2;
        const auto tens = state_.tens();
        const bool ten = tens[0] != tensBefore[0] || tens[1] != tensBefore[1];
        if (ten) soundBank().play(SoundKind::TenCaptured, sfx * 0.85f);
        else if (ours) soundBank().play(SoundKind::TrickWin, sfx * 0.7f);
    } else if (type == "round_over" &&
               ev.value("winnerTeam", -1) == state_.mySeat() % 2) {
        soundBank().play(SoundKind::RoundWin, sfx);
    }

    wait_ = delayFor(ev);
    // Each tween is capped to this event's pacing window (#18), so a burst of
    // host events never leaves cards hanging mid-flight at the next event.
    planAnimations(timeline_, ev, state_, before, speedFactor(), wait_);
    state_.setUiBusy(!queue_.empty() || wait_ > 0.0);
}

void App::update(float dt) {
    actions_ = actionTracker_.sample();
    pumpNetwork(dt);
    applyQueued(dt);
    timeline_.update(dt);
    fade_ += (fadeTarget_ - fade_) * std::min(1.0f, dt * 9.0f);
    if (toastTimer_ > 0.0f) {
        toastTimer_ -= dt;
        if (toastTimer_ <= 0.0f) {
            localToast_.clear();
            state_.clearToast();
            lastServerToast_.clear();
        }
    }
    if (actions_.cancel) confirmLeave_ = false;  // #6: Esc or gamepad B

#ifdef PLATFORM_ANDROID
    // #26: raylib blocks its event loop while the Activity is paused and
    // rebinds the EGL context on resume (textures/shaders survive). Recreate
    // our render target in case the panel geometry changed, and make sure the
    // audio device is live again.
    const bool focused = IsWindowFocused();
    if (focused != wasFocused_) {
        wasFocused_ = focused;
        if (focused) {
            UnloadRenderTexture(target_);
            target_ = LoadRenderTexture(canvasWidth(), kVirtualHeight);
            if (!IsAudioDeviceReady()) {
                InitAudioDevice();
                soundBank().unload();
                soundBank().load();
            }
        }
    }
    const bool keepAwake = focused && state_.scene() == Scene::Gameplay;
    if (keepAwake != wakeHeld_) {
        wakeHeld_ = keepAwake;
        nepali::rl::android::setKeepScreenOn(keepAwake);
    }
#endif
}

void App::render() {
    if (IsWindowResized()) {
        UnloadRenderTexture(target_);
        target_ = LoadRenderTexture(canvasWidth(), kVirtualHeight);
    }
    const float canvasW = static_cast<float>(canvasWidth());
    const float scale = std::min(static_cast<float>(GetScreenWidth()) / canvasW,
                                 static_cast<float>(GetScreenHeight()) / kVirtualHeight);
    const float w = canvasW * scale;
    const float h = kVirtualHeight * scale;
    pointerScale_ = {1.0f / scale, 1.0f / scale};
    // The design space is drawn offset inside a wider canvas; compensate so
    // pointer/touch coordinates still land on the same widgets (#22/#30).
    pointerOffset_ = {-(GetScreenWidth() - w) / (2.0f * scale) - canvasOffsetX(),
                      -(GetScreenHeight() - h) / (2.0f * scale)};
    const Pointer p = pointerTracker_.sample(pointerScale_, pointerOffset_);
    const bool playingTurn = state_.scene() == Scene::Gameplay &&
                             state_.phase() == Phase::Playing &&
                             state_.turn() == state_.mySeat() &&
                             !state_.uiBusy() && state_.connected();
    Actions uiActions = actions_;
    if (playingTurn) uiActions.confirm = false;  // Enter plays the selected card
    ui_->begin(p, uiActions);

    BeginTextureMode(target_);
    rlPushMatrix();
    rlTranslatef(canvasOffsetX(), 0, 0);
    switch (state_.scene()) {
        case Scene::Home:     drawHome(); break;
        case Scene::Settings: drawSettings(); break;
        case Scene::Stats:    drawStats(); break;
        case Scene::Gameplay: drawGameplay(); break;
    }
    ui_->endFrame();
    drawFade();
    rlPopMatrix();
    EndTextureMode();

    BeginDrawing();
    ClearBackground(BLACK);
    DrawTexturePro(target_.texture,
                   {0, 0, canvasW, static_cast<float>(-kVirtualHeight)},
                   {(GetScreenWidth() - w) / 2.0f, (GetScreenHeight() - h) / 2.0f,
                    w, h}, {0, 0}, 0.0f, WHITE);
    EndDrawing();
}

void App::drawFade() {
    if (fade_ > 0.01f)
        DrawRectangleRec(canvasRect(), Fade(color::fade, fade_));
}

void App::drawHome() {
    ClearBackground(color::feltDark);
    DrawEllipse(640, 300, 430, 200, color::felt);
    heading(font_, "10 MAHRA", 92);
    ui_->label({640, 152}, "A Nepali trick-taking game", 22, color::muted, true);

    drawCard(font_, Card(Suit::Hearts, Rank::Ace),
             {562, 205, 156, 224}, -8.0f, false, false);

    const float x = 470.0f;
    if (ui_->button({x, 452, 340, 56}, txt(state_, "play")))
        send({{"type", "start_game"}});
    if (ui_->button({x, 520, 340, 52}, txt(state_, "settings")))
        send({{"type", "goto_scene"}, {"scene", "settings"}});
    if (ui_->button({x, 584, 340, 52}, txt(state_, "stats")))
        send({{"type", "goto_scene"}, {"scene", "stats"}});

    ui_->label({640, 664},
              state_.connected() ? txt(state_, "connected") : txt(state_, "disconnected"),
              16, state_.connected() ? color::green : color::muted, true);
}

void App::drawSettings() {
    ClearBackground(color::feltDark);
    heading(font_, txt(state_, "settings").c_str(), 40);

    ui_->panel({50, 118, 540, 560}, color::panel);
    ui_->panel({610, 118, 620, 560}, color::panel);
    ClientSettings s = state_.settings();

    // Audio + presentation.
    float y = 140.0f;
    ui_->label({70, y}, txt(state_, "music"), 18, color::gold);
    s.music = ui_->slider({250, y + 2, 250, 20}, s.music);
    ui_->label({70, y + 46}, txt(state_, "sfx"), 18, color::gold);
    s.sfx = ui_->slider({250, y + 48, 250, 20}, s.sfx);
    y += 100;
    ui_->label({70, y}, txt(state_, "speed"), 18, color::gold);
    for (int i = 0; i < 3; ++i) {
        const std::string speed[3] = {"Slow", "Normal", "Fast"};
        if (ui_->button({70.0f + i * 118.0f, y + 28, 108, 38}, speed[i])) {
            s.speed = speed[i];
            send({{"type", "set_setting"}, {"key", "speed"}, {"value", s.speed}});
        }
    }
    y += 86;
    ui_->label({70, y}, txt(state_, "language"), 18, color::gold);
    if (ui_->button({70, y + 28, 118, 38}, "English"))
        send({{"type", "set_setting"}, {"key", "language"}, {"value", "English"}});
    if (ui_->button({198, y + 28, 118, 38}, "नेपाली"))
        send({{"type", "set_setting"}, {"key", "language"}, {"value", "Nepali"}});
    y += 86;
    ui_->label({70, y}, txt(state_, "yourName"), 18, color::gold);
    for (int i = 0; i < 4; ++i) {
        const std::string directions[4] = {"South", "West", "North", "East"};
        ui_->label({70, y + 34 + i * 44}, directions[i], 15, color::muted);
        if (ui_->textField({170, y + 28 + i * 44, 380, 34}, s.playerNames[i], i))
            send({{"type", "set_player_name"}, {"seat", i}, {"name", s.playerNames[i]}});
    }
    if (ui_->button({70, 626, 460, 38}, txt(state_, "reset")))
        send({{"type", "reset_settings"}});

    // Rules.
    y = 140.0f;
    Rules& r = s.rules;
    const std::string dealer[4] = {"South", "West", "North", "East"};
    const std::string rotation[4] = {"House", "Clockwise", "Anti-clockwise", "None"};
    const std::string tie[2] = {"Same dealer", "Rotate dealer"};
    const std::string ai[3] = {"Easy", "Normal", "Hard"};

    if (ui_->button({630, y, 570, 38}, txt(state_, "startingDealer") + ": " +
                    dealer[r.startingDealer])) {
        r.startingDealer = (r.startingDealer + 1) % 4;
        send({{"type", "set_rules"}, {"rules", r.toJson()}});
    }
    y += 48;
    if (ui_->button({630, y, 570, 38}, txt(state_, "dealerRotation") + ": " +
                    rotation[static_cast<int>(r.rotation)])) {
        r.rotation = static_cast<DealerRotation>((static_cast<int>(r.rotation) + 1) % 4);
        send({{"type", "set_rules"}, {"rules", r.toJson()}});
    }
    y += 48;
    if (ui_->button({630, y, 570, 38}, txt(state_, "tieRule") + ": " +
                    tie[static_cast<int>(r.tie)])) {
        r.tie = static_cast<TieRule>((static_cast<int>(r.tie) + 1) % 2);
        send({{"type", "set_rules"}, {"rules", r.toJson()}});
    }
    y += 48;
    if (ui_->button({630, y, 570, 38}, txt(state_, "aiDifficulty") + ": " +
                    ai[static_cast<int>(r.aiDifficulty)])) {
        r.aiDifficulty = static_cast<AiDifficulty>((static_cast<int>(r.aiDifficulty) + 1) % 3);
        send({{"type", "set_rules"}, {"rules", r.toJson()}});
    }
    y += 52;
    const int targets[4] = {0, 3, 5, 7};
    std::string targetLabel = txt(state_, "matchLength") + ": ";
    targetLabel += (r.matchTarget == 0) ? txt(state_, "unlimited")
                                        : std::to_string(r.matchTarget);
    if (ui_->button({630, y, 570, 38}, targetLabel)) {
        int idx = 0;
        for (int i = 0; i < 4; ++i) if (targets[i] == r.matchTarget) idx = i;
        r.matchTarget = targets[(idx + 1) % 4];
        send({{"type", "set_rules"}, {"rules", r.toJson()}});
    }
    y += 52;
    if (ui_->checkBox({630, y + 4, 24, 24}, r.mustHoldTrumpSuit, txt(state_, "holdTrump")))
        send({{"type", "set_rules"}, {"rules", r.toJson()}});
    y += 44;
    if (ui_->checkBox({630, y + 4, 24, 24}, r.requireFaceCard, txt(state_, "requireFace")))
        send({{"type", "set_rules"}, {"rules", r.toJson()}});

    // #7: presentation-only theme switch (no host event, no rules change).
    y += 50;
    ui_->label({630, y}, txt(state_, "theme"), 18, color::gold);
    const int currentTheme = themeIndex(state_.settings().theme.c_str());
    if (ui_->button({630, y + 28, 570, 38}, txt(state_, kPalettes[currentTheme].labelKey))) {
        const int nextTheme = (currentTheme + 1) % themeCount();
        state_.setTheme(kPalettes[nextTheme].key);
        applyTheme(nextTheme);
    }

    // Slider changes are sent on release of the pointer for debouncing.
    if (!ui_->pointer().down) {
        if (std::abs(state_.settings().music - s.music) > 0.001)
            send({{"type", "set_setting"}, {"key", "music"}, {"value", s.music}});
        if (std::abs(state_.settings().sfx - s.sfx) > 0.001)
            send({{"type", "set_setting"}, {"key", "sfx"}, {"value", s.sfx}});
    }
    if (ui_->button({1000, 626, 220, 38}, txt(state_, "back")))
        send({{"type", "goto_scene"}, {"scene", "home"}});
}

void App::drawStats() {
    ClearBackground(color::feltDark);
    heading(font_, txt(state_, "statsTitle").c_str(), 40);
    const ClientStats& s = state_.stats();
    ui_->panel({100, 120, 1080, 220}, color::panel);

    struct Cell { const char* key; std::string value; };
    const Cell cells[6] = {
        {"roundsPlayed", std::to_string(s.rounds)},
        {"yourWins", std::to_string(s.teamWins[0])},
        {"opponentWins", std::to_string(s.teamWins[1])},
        {"winRate", s.teamWins[0] + s.teamWins[1] > 0
                       ? std::to_string(100 * s.teamWins[0] /
                                        (s.teamWins[0] + s.teamWins[1])) + "%" : "-"},
        {"ties", std::to_string(s.ties)}, {"sweeps", std::to_string(s.sweeps)},
    };
    for (int i = 0; i < 6; ++i) {
        const int column = i % 3;
        const int row = i / 3;  // integer row index, not a fractional ratio
        const float x = 130.0f + column * 350.0f;
        const float y = 150.0f + row * 88.0f;
        ui_->label({x, y}, txt(state_, cells[i].key), 17, color::muted);
        ui_->label({x, y + 26}, cells[i].value, 30, color::gold);
    }
    ui_->label({130, 306}, txt(state_, "matchesWon") + ": " +
                 std::to_string(s.matchWins[0]) + " : " + std::to_string(s.matchWins[1]),
             17, color::paper);

    ui_->panel({100, 360, 1080, 270}, color::panel);
    ui_->label({130, 376}, txt(state_, "recentRounds"), 18, color::gold);
    const auto& history = state_.history();
    const int shown = std::min<int>(8, static_cast<int>(history.size()));
    for (int i = 0; i < shown; ++i) {
        const RoundRow& row = history[history.size() - 1 - i];
        const std::string label = row.winnerTeam < 0 ? txt(state_, "tie")
                                  : row.winnerTeam == 0 ? txt(state_, "yourTeam")
                                                        : txt(state_, "opponents");
        const std::string text = "R" + std::to_string(row.round) + "  " + label +
                                 "   " + txt(state_, "tens") + " " +
                                 std::to_string(row.tens[0]) + ":" +
                                 std::to_string(row.tens[1]) +
                                 (row.reason == "four_tens" ? "  " + txt(state_, "sweepShort") : "");
        ui_->label({140, 412.0f + i * 25.0f}, text, 17,
                  row.winnerTeam == 0 ? color::cyan : color::muted);
    }

    if (ui_->button({130, 650, 240, 42}, txt(state_, "resetStats")))
        send({{"type", "reset_stats"}});
    if (ui_->button({940, 650, 240, 42}, txt(state_, "back")))
        send({{"type", "goto_scene"}, {"scene", "home"}});
}

void App::modalButton(Rectangle rec, const std::string& label,
                      const nlohmann::json& action) {
    if (!ui_->button(rec, label)) return;
    const std::string type = action.value("type", std::string());
    if (type == "goto_scene" || type == "start_game") leaving_ = true;
    state_.dismissModals();
    confirmLeave_ = false;
    send(action);
}

void App::drawGameplay() {
    drawTable(font_, state_, timeline_);
    drawAnimated(font_, timeline_);

    // #21: the picked-up card follows the finger/pointer, with a guide line
    // toward the table so the drag target is obvious.
    const Pointer& ptr = ui_->pointer();
    if (!draggingCard_.empty() && ptr.down && ptr.dragging) {
        DrawLineEx(ptr.start, ptr.pos, 3.0f, Fade(color::gold, 0.35f));
        const Card card = Card::fromId(draggingCard_);
        if (card.valid())
            drawCard(font_, card, {ptr.pos.x - 43, ptr.pos.y - 62, 86, 124},
                     -3.0f, false, true);
        if (ptr.pos.y < 520.0f)
            DrawEllipseLines(640, 350, 190, 120, Fade(color::cyan, 0.5f));
    }

    const bool myTurn = state_.phase() == Phase::Playing && state_.turn() == state_.mySeat();
    if (myTurn && !state_.uiBusy() && state_.connected()) {
        drawText(font_, txt(state_, "yourTurn"), {640, 516}, 30,
                 Fade(color::cyan, 0.65f + 0.35f * turnPulse()), true);
    }

    if (ui_->button({20, 606, 150, 44}, txt(state_, "hint"))) {
        if (myTurn && !state_.uiBusy()) {
            state_.dismissModals();
            send({{"type", "hint"}});
        } else {
            showToast(txt(state_, "notTurn"));
        }
    }
    if (ui_->button({1110, 606, 150, 44}, txt(state_, "leave")))
        confirmLeave_ = true;

    // #21: tap picks a card up, dragging it onto the table (or a quick tap)
    // plays it. Topmost overlapping card wins, with a bigger touch target.
    const float pad = ptr.touch ? 12.0f : 0.0f;
    if (myTurn && !state_.uiBusy() && state_.connected() && ptr.pressed) {
        const auto hits = handHits(state_);
        for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
            if (!cardHitTest(*it, ptr.pos, pad)) continue;
            if (it->playable)
                draggingCard_ = it->card.id();
            else
                showToast(txt(state_, "mustFollow"));
            break;
        }
    }
    const bool interactive = myTurn && !state_.uiBusy() && state_.connected() &&
                             !state_.roundOverVisible() && !state_.matchOverVisible() &&
                             !confirmLeave_;
    if (!draggingCard_.empty() && ptr.released) {
        const bool liftedToTable = ptr.pos.y < 520.0f;
        const bool quickTap = ptr.dragDistance < 18.0f;
        if (interactive && (quickTap || liftedToTable)) {
            const Card card = Card::fromId(draggingCard_);
            if (card.valid()) send(ClientState::playCard(card));
        }
        draggingCard_.clear();
    }
    if (!interactive) draggingCard_.clear();

    // #6: arrows / D-pad walk the legal cards, Enter / A plays the chosen one.
    if (interactive) {
        const auto hits = handHits(state_);
        std::vector<int> legal;
        for (int i = 0; i < static_cast<int>(hits.size()); ++i)
            if (hits[i].playable) legal.push_back(i);
        if (!legal.empty()) {
            if (handCursor_ < 0) handCursor_ = 0;
            const int n = static_cast<int>(legal.size());
            if (actions_.left) handCursor_ = (handCursor_ - 1 + n) % n;
            if (actions_.right) handCursor_ = (handCursor_ + 1) % n;
            handCursor_ = std::clamp(handCursor_, 0, n - 1);
            const CardHit& selected = hits[legal[handCursor_]];
            drawCardFocus(selected, color::gold);
            if (actions_.confirm) {
                send(ClientState::playCard(selected.card));
                draggingCard_.clear();
            }
        }
    } else {
        handCursor_ = -1;
    }

    // Trump picker (only the picker sees this).
    if (state_.phase() == Phase::Trump && state_.picker() == state_.mySeat() &&
        !leaving_) {
        DrawRectangleRec(canvasRect(), Fade(BLACK, 0.68f));
        ui_->panel(centered(620, 360, 180), color::panel);
        heading(font_, txt(state_, "pickTrump").c_str(), 200);
        ui_->label({640, 258}, txt(state_, "pickTrumpBody"), 18, color::muted, true);
        const Suit suits[4] = {Suit::Spades, Suit::Hearts, Suit::Diamonds, Suit::Clubs};
        const char* letters[4] = {"S", "H", "D", "C"};
        const bool mustHold = state_.settings().rules.mustHoldTrumpSuit;
        for (int i = 0; i < 4; ++i) {
            bool held = false;
            for (const Card& c : state_.hand()) if (c.suit == suits[i]) held = true;
            const Rectangle rec{425.0f + i * 115.0f, 320, 95, 95};
            const bool enabled = !mustHold || held;
            if (ui_->button(rec, letters[i], enabled))
                send(ClientState::pickTrump(suits[i]));
            drawSuit({rec.x + rec.width / 2, rec.y + rec.height - 18}, 22,
                     suits[i], suitColor(suits[i]), 0);
        }
    }

    if (state_.roundOverVisible() && !leaving_) {
        DrawRectangleRec(canvasRect(), Fade(BLACK, 0.72f));
        ui_->panel(centered(560, 300, 210), color::panel);
        std::string title = state_.tie() ? txt(state_, "tie")
                            : state_.winnerTeam() == 0 ? txt(state_, "yourTeamWins")
                                                       : txt(state_, "opponentsWin");
        heading(font_, title.c_str(), 232);
        const std::string detail = txt(state_, "tensResult") + " " +
                                   std::to_string(state_.tens()[0]) + " : " +
                                   std::to_string(state_.tens()[1]);
        ui_->label({640, 306}, detail, 21, color::paper, true);
        if (state_.reason() == "four_tens")
            ui_->label({640, 338}, txt(state_, "sweep"), 19, color::gold, true);
        else if (state_.tie())
            ui_->label({640, 338}, txt(state_, "sameDealer"), 18, color::muted, true);
        modalButton({480, 420, 300, 48}, txt(state_, "nextRound"),
                    {{"type", "next_round"}});
        modalButton({480, 474, 300, 44}, txt(state_, "home"),
                    {{"type", "goto_scene"}, {"scene", "home"}});
    }

    if (state_.matchOverVisible() && !leaving_) {
        DrawRectangleRec(canvasRect(), Fade(BLACK, 0.75f));
        ui_->panel(centered(620, 320, 200), color::panel);
        const std::string title = state_.matchWins()[0] >= state_.matchTarget()
                                  ? txt(state_, "youWonMatch")
                                  : txt(state_, "opponentsWonMatch");
        heading(font_, title.c_str(), 224);
        const std::string body = txt(state_, "matchResult") + " " +
                                 std::to_string(state_.matchWins()[0]) + " : " +
                                 std::to_string(state_.matchWins()[1]) + "  " +
                                 txt(state_, "firstTo") + " " +
                                 std::to_string(state_.matchTarget());
        ui_->label({640, 306}, body, 18, color::paper, true);
        modalButton({490, 400, 300, 52}, txt(state_, "newMatch"),
                    {{"type", "start_game"}});
        modalButton({490, 460, 300, 44}, txt(state_, "home"),
                    {{"type", "goto_scene"}, {"scene", "home"}});
    }

    if (confirmLeave_) {
        DrawRectangleRec(canvasRect(), Fade(BLACK, 0.7f));
        ui_->panel(centered(520, 240, 240), color::panel);
        heading(font_, txt(state_, "leaveTitle").c_str(), 262);
        ui_->label({640, 324}, txt(state_, "leaveBody"), 18, color::muted, true);
        if (ui_->button({475, 380, 150, 46}, txt(state_, "yes"))) {
            confirmLeave_ = false;
            leaving_ = true;
            send({{"type", "confirm_leave"}});
        }
        if (ui_->button({655, 380, 150, 46}, txt(state_, "no"))) confirmLeave_ = false;
    }

    const std::string& toast = !localToast_.empty() ? localToast_ : state_.toast();
    if (!toast.empty() && toastTimer_ > 0.0f) {
        const int size = 18;
        const float tw = textWidth(font_, toast, size);
        ui_->panel({640 - tw / 2 - 18, 560, tw + 36, 38}, color::panelLight);
        ui_->label({640, 570}, toast, size, color::gold, true);
    }
}

}  // namespace rl
}  // namespace nepali
