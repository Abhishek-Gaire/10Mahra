// px_ui.hpp — pixel-faithful raylib port of ui/game.html (1280x720 reference layout).
// Call Ui::draw() inside BeginTextureMode(virtualRT). It only draws and records hit rects;
// input handling / networking stay in your existing client code.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <raylib.h>

#include "fx.hpp"

namespace px {

struct UiCard { char suit = 'S'; int rank = 14; };              // suit S/H/D/C, rank 2..14
struct HitRect { std::string id; Rectangle r; int index = -1; bool enabled = true; };

struct RoundOverInfo { bool tie = false; bool mine = true; int tens[2] = {3, 1}; bool sweep = false; bool cardCount = false; int cards[2] = {0, 0}; };

// #19: draw-only copy of one ClientState log line. Kind matches
// GameLogEntry::Kind; the renderer formats the bilingual text.
struct LogRow {
    int kind = 1;                 // 0 trump, 1 play, 2 trick, 3 round
    int seat = -1;
    std::string card;
    int round = 0, trick = 0;
    int winnerTeam = -1;
    int tens[2] = {0, 0};
};

// Animation seam (#18): when `poses` is non-empty the gameplay scene draws
// every card from these transforms instead of its own settled fan/slots. The
// client fills it from Timeline so tweens keep running under the px UI.
struct CardPose {
    std::string id;                 // card id ("S14") or "back:seat:index"
    float x = 0, y = 0;             // centre in virtual pixels
    float w = 0, h = 0;
    float rotation = 0;
    bool faceDown = false;
    float flipScale = 1.0f;         // #47: 0..1 horizontal squash of a flipping card
    float scale = 1.0f;             // draw-size multiplier (texture stays w x h)
};

// #33: a table heard over UDP discovery; tap it to join host:port directly.
struct JoinTable {
    std::string label;
    std::string host;
    int port = 0;
    float age = 0;   // seconds since the discovery packet; drives the signal dot
};

// First-run / on-demand tutorial: a short, illustrated walk-through shown as a
// modal over Home (first PLAY) or How To Play (the "Watch the tutorial" button).
constexpr int kTutorialSteps = 7;

struct UiState {
    std::string scene = "home";                                  // home | lobby | settings | stats | howto | gameplay
    bool nepali = false, connected = true;
    // lobby (#23): occupancy from GameRoom's `seats` event; `local` means the
    // in-process host, where the other seats stay AI and cannot be joined.
    bool seats[4] = {false, false, false, false};
    int mySeat = 0;
    bool local = false;
    // gameplay
    std::string phase = "idle";                                  // idle | trump | playing | roundover
    int turn = -1; bool busy = false;
    int turnSeconds = 0;  // #41: informational countdown on your turn
    float time = 0;       // #1: seconds, drives the pulsing turn indicators
    std::vector<UiCard> hand; int counts[4] = {13, 13, 13, 13};
    bool trickHas[4] = {false, false, false, false}; UiCard trick[4]; int winnerSeat = -1;   // seats: 0 S, 1 W, 2 N, 3 E
    char trump = 0; int round = 1, tens[2] = {0, 0}, matchWins[2] = {0, 0}, matchTarget = 0, dealer = 3;
    std::string names[4] = {"You", "Hari", "Sita", "Ram"};
    char ledSuit = 0; int hintIndex = -1; int hoverIndex = -1; bool mustHoldTrump = false;
    bool trumpModal = false, leaveModal = false, roundOverModal = false, matchOverModal = false;
    RoundOverInfo ro; bool matchOverMine = true;
    // settings
    float music = .8f, sfx = 1.f; int speed = 1, startDealer = 3, rotation = 0, tie = 0, difficulty = 1, matchSelect = 4;
    int aiMemoryTricks = 13;  // #39: played-card memory window
    bool requireFace = true; float settingsScroll = 0; int focusName = -1;
    // stats
    int stRounds = 0, stWin0 = 0, stWin1 = 0, stTies = 0, stSweeps = 0, stMatch0 = 0, stMatch1 = 0;
    struct Hist { int round; int winnerTeam; int tens0, tens1; bool sweep; };
    std::vector<Hist> history;
    // overlays
    std::string toast; float toastShow = 0;                      // 0..1
    float fade = 0;                                              // transition wipe coverage
    bool confirmReset = false;                                   // settings: "reset to defaults?" step is showing
    bool resumeModal = false;                                    // home: Continue previous game / New game
    bool tutorialModal = false;                                  // home / howto: step-by-step tutorial
    int tutorialStep = 0;                                        // 0 .. kTutorialSteps-1
    bool tutorialStartsGame = false;                             // last button reads "Start playing" instead of "Done"
    // #47: purely local effects from public host events (no hands).
    std::vector<FxParticle> particles;
    float tenFlash = 0;                                          // 1 at a captured ten, decays to 0
    // Phase 8: winning card of the trick being swept; glow is a 0..1 envelope.
    std::string highlightId; float highlightGlow = 0;
    // #19: game log (opened locally, never sent to the host)
    bool logOpen = false; float logScroll = 0;
    std::vector<LogRow> log;
    // #12: host IP + join QR (app-local, drawn only on Home).
    bool hasHost = false;
    std::string hostIp, hostUrl;
    int hostTcpPort = 8081;
    // #34: hotspot detection is still fed by the app, but the card currently
    // shows "coming soon" until hotspot hosting is enabled again.
    bool hotspotActive = false;
    std::string hotspotIp;
    // #24: local-only Join screen (never a host scene).
    std::string sceneOverride, joinText;
    bool joinFocus = false;
    // #33: LAN tables advertised by hosts; drawn under the address field.
    std::vector<JoinTable> tables;
    // #35: Android-only Bluetooth options (empty on desktop builds). The UI
    // currently labels the feature as coming soon; the data is kept for later.
    bool btAvailable = false;
    std::vector<JoinTable> btDevices;
    std::vector<CardPose> poses;                                 // #18 animation seam
};

void setAssetDir(const std::string& dir);   // folder holding emoji_*.png sprites (default "assets")
// Game-logo watermark texture (logo_watermark.png inside the asset dir); null
// if the asset is missing. Shared path resolution for Android and desktop.
Texture2D* logoTexture();
// Full-colour rounded splash logo (icon_1024_rounded.png inside the asset dir).
Texture2D* brandTexture();
// #P4: use the client's live i18n table instead of the snapshot's baked copy.
void setTranslator(std::function<std::string(const std::string&)> fn);

// #7: colours the px renderer uses, so the client's table themes can still
// change the palette. Defaults are the exact browser-reference colours.
struct Palette {
    uint32_t gold = 0xD4A843, border = 0x8B5E3C, panel = 0x2A1A0E;
    uint32_t cream = 0xF5DEB3, cyan = 0x7EE8FA;
    uint32_t woodLight = 0x6B4A2F, woodDark = 0x3E2914;
    uint32_t highlight = 0xFFEBBE, buttonText = 0xFFF8DC;
    uint32_t felt = 0x2B7D5F, feltInner = 0x1D5C46, feltInnerDark = 0x123A2C;
    uint32_t feltDark = 0x173A2D, feltMid = 0x0A1913, feltDeep = 0x060F0B;
};
void setPalette(const Palette& p);

class Ui {
public:
    Ui(int w = 1280, int h = 720) : W(w), H(h) {}
    // Draw everything inside your own BeginTextureMode (modal backdrops are dimmed but NOT blurred).
    void draw(const UiState& s, Vector2 mouse, bool mouseDown);
    // Full-fidelity path: renders into `target` itself, including the 2px backdrop blur behind modals.
    void render(RenderTexture2D target, const UiState& s, Vector2 mouse, bool mouseDown);
    // #21: draw the card lifted by a tap/drag with the same procedural art as
    // the table, so the app never needs the old card_view renderer.
    void drawDragCard(char suit, int rank, Vector2 center, float w, float h,
                      float rotation);
    ~Ui();
    // Free shaders/render targets while the GL context is still alive.
    // Idempotent; call before CloseWindow() (the destructor calls it too).
    void releaseGpu();
    // Full render-canvas rectangle in design coordinates. Backgrounds and dim
    // overlays fill this instead of 0,0,W,H (set per frame by the app).
    Rectangle bg{0, 0, 1280, 720};
    float logScrollMax = 0;                                      // set by modalLog(): real scroll limit of the game log
    // #22: inset-free area in design coordinates (full canvas minus gesture bar / notch), set per frame by the app.
    // Buttons and centred panels stay inside it; backgrounds keep filling `bg`.
    Rectangle safe{0, 0, 1280, 720};
    float modalScale = 1.f;                                      // >1 enlarges all gameplay modals (phones), set per frame by the app
    float tableExtra = 0;                                        // extra felt width (design px) on wide screens, set per frame by the app
    float scale = 1.f;                                           // framebuffer px per design px (set per frame by the app)
    // Scissor in DESIGN coordinates. raylib's BeginScissorMode works in framebuffer pixels and ignores the
    // scale/translate we draw with, so this converts (canvas offset + scale) before clipping.
    void beginClip(float x, float y, float w, float h);
    void setWidth(int w) { W = w; }                              // layout width in design px (canvas width on non-table screens)
    void drawBg(const Texture2D& t, bool logo = true);   // logo: faint game-logo watermark centred on the canvas
    std::vector<HitRect> hits;                                   // rebuilt every draw()
    float settingsScrollMax = 0;                                 // set by settings(): real scroll limit
    Rectangle settingsView{ 0, 0, 0, 0 };                        // set by settings(): scrolling rows viewport
private:
    int W, H;
    const UiState* S = nullptr; Vector2 M{}; bool Down = false;
    void home(); void hostScreen(); void hostPanel(float x, float y, float pw, float maxQr);
    void join(); void lobby(); void settings(); void stats(); void howTo(); void gameplay();
    void modalTrump(); void modalConfirm(); void modalResume(); void modalTutorial(); void modalRound(); void modalMatch(); void modalLog();
    void statusDot(); void toastLayer();
    void scene(); void overlays();
    // #47: visual polish helpers (all drawing only).
    void ensureFxShaders();
    void drawGlow(float x, float y, float w, float h, Color tint);
    void drawCardShadow(Texture2D& tex, float w, float h, float cx, float cy, float deg);
    void drawParticles(bool confetti);   // false: dust/sparks (under modals); true: confetti (over modals)
    void transitionLayer();

    RenderTexture2D rtA{}, rtB{}; Shader blur{}; int dirLoc = -1; bool ready = false;
    Shader glow{}; int glowTintLoc = -1, glowTimeLoc = -1; bool glowTried = false;
    Shader shadow{}; int shadowColorLoc = -1, shadowTexelLoc = -1;
};
}
