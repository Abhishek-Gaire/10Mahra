// client_rl/app.cpp — window loop, fixed virtual canvas, event timing and the
// single px scene renderer. All drawing/UI lives in px/px_ui.cpp.
#include "app.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <utility>  // std::move

#ifdef _WIN32
#include <windows.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

#ifdef PLATFORM_ANDROID
#include <android/log.h>
#include <unistd.h>  // chdir()

#include "android_jni.hpp"
#endif

#ifdef _WIN32
// windows.h (via raylib) defines LoadImage as a macro; we want raylib's.
#undef LoadImage
#endif

#include <nlohmann/json.hpp>
#include <rlgl.h>

#include "card_view.hpp"
#include "host_address.hpp"
#include "i18n.hpp"
#include "input.hpp"
#include "join_target.hpp"
#include "layout.hpp"
#include "px/px_core.hpp"
#include "px_hits.hpp"
#include "px_text_bridge.hpp"
#include "sound.hpp"
#include "text_atlas.hpp"
#include "theme.hpp"

namespace nepali {
namespace rl {
namespace {

std::string pxHitKey(const px::HitRect& h) {
    return h.id + "#" + std::to_string(h.index);
}

// #7: the px renderer is colourised from the client's existing Palette table.
uint32_t pxHex(Color c) {
    return (static_cast<uint32_t>(c.r) << 16) |
           (static_cast<uint32_t>(c.g) << 8) | static_cast<uint32_t>(c.b);
}
uint32_t pxShade(Color c, float factor) {
    return pxHex({static_cast<unsigned char>(std::clamp(c.r * factor, 0.0f, 255.0f)),
                  static_cast<unsigned char>(std::clamp(c.g * factor, 0.0f, 255.0f)),
                  static_cast<unsigned char>(std::clamp(c.b * factor, 0.0f, 255.0f)), 255});
}
void applyPxTheme(int index) {
    static int lastIndex = -1;
    if (index == lastIndex) return;  // avoid flushing px's texture cache on every event
    lastIndex = index;
    px::Palette pal;  // defaults are the exact reference colours
    if (index > 0) {
        const Palette& p = kPalettes[index];
        pal.gold = pxHex(p.gold);
        pal.border = pxShade(p.gold, 0.62f);
        pal.panel = pxHex({static_cast<unsigned char>(p.panel.r),
                           static_cast<unsigned char>(p.panel.g),
                           static_cast<unsigned char>(p.panel.b), 255});
        pal.cream = pxHex(p.paper);
        pal.cyan = pxHex(p.cyan);
        pal.woodLight = pxShade(p.gold, 0.55f);
        pal.woodDark = pxShade(p.panel, 0.9f);
        pal.highlight = pxHex(p.gold);
        pal.buttonText = pxHex(p.paper);
        pal.felt = pxHex(p.felt);
        pal.feltInner = pxShade(p.felt, 0.72f);
        pal.feltInnerDark = pxShade(p.felt, 0.48f);
        pal.feltDark = pxHex(p.feltDark);
        pal.feltMid = pxShade(p.feltDark, 0.65f);
        pal.feltDeep = pxShade(p.feltDark, 0.40f);
    }
    px::setPalette(pal);
}

// #48: packaged builds keep client_rl/assets next to the executable (or in
// Contents/Resources for a macOS .app). Running from the source tree has no
// such folder, so dev builds keep their working directory untouched.
std::filesystem::path executableDir() {
#if defined(_WIN32)
    char buf[MAX_PATH] = {};
    const DWORD n = ::GetModuleFileNameA(nullptr, buf, MAX_PATH);
    return n ? std::filesystem::path(std::string(buf, n)).parent_path()
             : std::filesystem::path();
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string buf(size, '\0');
    if (_NSGetExecutablePath(buf.data(), &size) != 0) return {};
    return std::filesystem::path(buf.c_str()).parent_path();
#else
    std::error_code ec;
    const auto exe = std::filesystem::read_symlink("/proc/self/exe", ec);
    return ec ? std::filesystem::path() : exe.parent_path();
#endif
}

void useInstalledAssetsDir() {
    const auto dir = executableDir();
    if (dir.empty()) return;
    std::error_code ec;
    for (const auto& candidate : {dir / "client_rl" / "assets",
                                  dir / ".." / "Resources" / "client_rl" / "assets",
                                  dir / ".." / "share" / "10mahra" / "client_rl" / "assets"}) {
        if (std::filesystem::exists(candidate, ec)) {
            std::filesystem::current_path(candidate.parent_path().parent_path(), ec);
            return;
        }
    }
}

}  // namespace

App::App(Options options) : options_(std::move(options)) {
    if (options_.local) {
#ifdef PLATFORM_ANDROID
        // #31: on the phone the in-process host runs on a worker thread so it
        // keeps progressing behind the foreground service when backgrounded.
        link_ = std::make_unique<ThreadedLocalLink>();
#else
        link_ = std::make_unique<LocalLink>();
#endif
    } else
        link_ = std::make_unique<TcpLink>(options_.host, options_.port);
}

App::~App() = default;

// The tutorial flag is client-local (no host protocol change). Like the host's
// settings.json it is a relative path: the working directory on desktop, and
// the app's internal data dir on Android (chdir in run()).
namespace {
constexpr const char* kTutorialFlagFile = "tutorial_seen";
}

void App::loadTutorialFlag() {
    std::error_code ec;
    tutorialSaved_ = std::filesystem::exists(kTutorialFlagFile, ec);
    tutorial_.seen = tutorialSaved_;
}

void App::saveTutorialFlag() {
    if (tutorialSaved_) return;
    std::ofstream out(kTutorialFlagFile, std::ios::trunc);
    if (out << "1\n") tutorialSaved_ = true;
}

int App::run() {
#ifdef PLATFORM_ANDROID
    // Avoid raylib's Android event poll blocking the first frame until focus arrives.
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_ALWAYS_RUN);
#else
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
#endif
    InitWindow(options_.windowWidth, options_.windowHeight, "10 Mahra");
    if (!IsWindowReady()) {
        std::fprintf(stderr, "raylib could not open a window\n");
        return 1;
    }
#ifndef PLATFORM_ANDROID
    // Desktop: the layout is designed for a 1280x720 canvas, so the window may be maximised or made
    // fullscreen freely but never dragged smaller than that. (FLAG_WINDOW_RESIZABLE is set above; raylib
    // enforces the minimum on the window manager side.) A monitor smaller than 1280x720 is the only
    // case where the limit is lowered, so the window can still fit on screen.
    {
        int minW = kVirtualWidth, minH = kVirtualHeight;
        const int mon = GetCurrentMonitor();
        if (GetMonitorWidth(mon) > 0)  minW = std::min(minW, GetMonitorWidth(mon));
        if (GetMonitorHeight(mon) > 0) minH = std::min(minH, GetMonitorHeight(mon));
        SetWindowMinSize(minW, minH);
        // --width / --height (or a restored size) below the minimum are raised to it.
        if (GetScreenWidth() < minW || GetScreenHeight() < minH)
            SetWindowSize(std::max(GetScreenWidth(), minW), std::max(GetScreenHeight(), minH));
    }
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
#else
    useInstalledAssetsDir();  // packaged desktop/macOS/Windows layouts
#endif
    // Escape belongs to the UI (close modals, skip the tutorial), not to the
    // window: raylib's default exit key would close the app on the same press.
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    loadTutorialFlag();   // after the Android chdir above, so the flag lives in internal storage

    // The px renderer rasterises text and the supplied card PNGs into its cache.
#ifdef PLATFORM_ANDROID
    // raylib's Android fopen() wrapper resolves paths relative to the APK's
    // assets/ root — no "assets/" prefix (unlike the desktop paths below).
    px::initFonts("fonts");
    px::setAssetDir("");
#else
    for (const char* dir : {"client_rl/assets/fonts", "../client_rl/assets/fonts",
                            "assets/fonts", "fonts"}) {
        if (!DirectoryExists(dir)) continue;
        px::initFonts(dir);
        break;
    }
    for (const char* dir : {"client_rl/assets", "../client_rl/assets", "assets"}) {
        if (!DirectoryExists(dir)) continue;
        px::setAssetDir(dir);
        break;
    }
#endif
    px::setTranslator([this](const std::string& key) {
        return tr(state_.settings().language, key);
    });
    applyPxTheme(themeIndex(state_.settings().theme.c_str()));
    target_ = LoadRenderTexture(canvasWidth(), kVirtualHeight);
    // Present the brand screen before audio, atlas upload and host startup.
    // The first few splash frames skip scene pre-warming so this frame stays cheap.
    renderSplash(1.0f / 60.0f);
    if (!IsAudioDeviceReady()) InitAudioDevice();
    if (IsAudioDeviceReady()) soundBank().load();

    if (!textAtlas().load())
        std::fprintf(stderr,
                     "text atlas not found — falling back to raylib's font "
                     "(Nepali text will not be shaped)\n");
    installPxTextAtlas();  // #38: shaped Devanagari inside px::Ui
#ifdef PLATFORM_ANDROID
    // #31/#35: no permission prompts and no host notification at launch. The
    // HostService (and its notification permission) is started only while the
    // user is hosting for friends (see the hostIntent_ block in update());
    // Bluetooth/nearby permissions are requested when Join or Bluetooth hosting is used.
    btAvailable_ = nepali::rl::android::bluetoothAvailable();
#endif
    link_->start();

    // Splash: brand screen that also pre-warms the px shape cache (see
    // renderSplash). The TCP connect started above progresses behind it.
    while (!WindowShouldClose() && splashActive_) {
        const float dt = std::min(GetFrameTime(), 0.1f);
        pumpNetwork(dt);
        renderSplash(dt);
    }

    // #12: the LAN address is local information; browser join still targets a
    // desktop host. The in-process host (#31) has no HTTP server yet.
    hostIp_ = nepali::preferredHostAddress();
#ifdef PLATFORM_ANDROID
    // #32: getifaddrs() may list a cellular/virtual interface first; the
    // WifiManager address is the one friends on Wi-Fi/hotspot can actually use.
    std::string wifiIp;
    if (nepali::rl::android::wifiAddress(wifiIp)) hostIp_ = wifiIp;
    __android_log_print(ANDROID_LOG_INFO, "10Mahra", "join address: %s",
                        hostIp_.empty() ? "(none)" : hostIp_.c_str());
#endif
    hasHost_ = !hostIp_.empty();
    hostUrl_ = hasHost_ ? "http://" + hostIp_ + ":" +
                           std::to_string(options_.httpPort) + "/"
                        : std::string();
    hostTcpPort_ = options_.port;
    // #34: an AP interface with a private IP means this device is the hotspot.
    hotspotActive_ = nepali::hotspotActive(&hotspotIp_);

    while (!WindowShouldClose()) {
#ifndef PLATFORM_ANDROID
        if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();   // quick fullscreen toggle (maximise button also works)
#endif
        const float dt = std::min(GetFrameTime(), 0.1f);
        update(dt);
        render();
    }

    link_->stop();
#ifdef PLATFORM_ANDROID
    nepali::rl::android::stopHostService();      // #31: no host, no service
    nepali::rl::android::setKeepScreenOn(false);  // #26: never leak a wake flag
    nepali::rl::android::setMulticastLock(false); // #32: never leak the lock
#endif
    soundBank().unload();
    if (IsAudioDeviceReady()) CloseAudioDevice();
    // Every GPU resource must go while the GL context still exists. ~App() runs
    // after CloseWindow(); unloading shaders there jumps into a dead GL
    // function pointer and segfaults on exit.
    pxUi_.releaseGpu();
    px::clearCaches();
    textAtlas().unload();
    UnloadRenderTexture(target_);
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

bool App::copyHostText(const std::string& id) {
    const bool copyUrl = id == "host-copy-url";
    const std::string& value = copyUrl ? hostUrl_ : hostIp_;
    if (value.empty()) return false;
#ifdef PLATFORM_ANDROID
    if (!android::setClipboardText(value)) return false;
#else
    SetClipboardText(value.c_str());
#endif
    showToast(tr(state_.settings().language, "copied"));
    return true;
}

namespace {
// Keep only the part parseJoinTarget() understands. A URL's port is the
// browser/HTTP port, not the game's TCP port, so it is dropped.
std::string cleanJoinAddress(std::string text) {
    if (text.rfind("mahra://", 0) == 0) {   // mahra://join?ip=A.B.C.D&port=N
        auto param = [&](const std::string& key, bool dots) {
            std::string out;
            const std::size_t at = text.find(key + "=");
            if (at == std::string::npos) return out;
            for (std::size_t i = at + key.size() + 1; i < text.size() && out.size() < 40; ++i) {
                const char c = text[i];
                if (c >= '0' && c <= '9') out.push_back(c);
                else if (dots && c == '.') out.push_back(c);
                else break;
            }
            return out;
        };
        const std::string ip = param("ip", true), port = param("port", false);
        return ip.empty() ? ip : (port.empty() ? ip : ip + ":" + port);
    }
    const std::size_t scheme = text.find("://");
    const bool isUrl = scheme != std::string::npos;
    if (isUrl) text.erase(0, scheme + 3);
    std::string clean;
    for (char c : text) {
        if (c == '/' || c == '?' || c == '#' || c == ' ' || c == '\n' || c == '\r' || c == '\t')
            break;  // path / query / trailing whitespace ends the address
        if ((c >= '0' && c <= '9') || c == '.' || c == ':') clean.push_back(c);
        if (clean.size() >= 40) break;
    }
    if (isUrl) clean = clean.substr(0, clean.find(':'));
    return clean;
}
}  // namespace

void App::pasteJoinText() {
    // #24: the in-field paste button. Accept a bare address, host:port or a
    // pasted URL.
    std::string text;
#ifdef PLATFORM_ANDROID
    if (!android::getClipboardText(text)) return;
#else
    if (const char* clip = GetClipboardText()) text = clip;
#endif
    const std::string clean = cleanJoinAddress(text);
    if (clean.empty()) return;
    joinText_ = clean;
    joinFocus_ = true;
}

void App::scanJoinQr() {
#ifdef PLATFORM_ANDROID
    joinFocus_ = false;
    android::showSoftKeyboard(false, true);
    if (!android::startQrScan())
        showToast(tr(state_.settings().language, "scanUnsupported"));
#else
    showToast(tr(state_.settings().language, "scanUnsupported"));
#endif
}

void App::joinFromScan(const std::string& text) {
    // The host's QR is "ip:port"; connect straight away.
    const std::string clean = cleanJoinAddress(text);
    if (clean.empty()) {
        showToast(tr(state_.settings().language, "joinBad"));
        return;
    }
    joinText_ = clean;
    connectToHost();
}

void App::connectToHost() {
    // #24: the typed code is short for an address on our own LAN/hotspot.
    JoinTarget target;
    const std::string local = hostIp_.empty() ? "192.168.1.1" : hostIp_;
    if (!parseJoinTarget(joinText_, options_.port, local, target)) {
        showToast(tr(state_.settings().language, "joinBad"));
        return;
    }
    connectToTable(target.ip, target.port);
}

void App::connectToTable(const std::string& host, int port) {
    link_->stop();
    // #31: once we are a remote client there is no host on this device; the
    // hostIntent_ block in update() stops the service because options_.local is cleared.
    options_.local = false;
    options_.host = host;
    options_.port = port;
    link_ = std::make_unique<TcpLink>(host, port);
    link_->start();
    pendingLobby_ = true;  // host sends `welcome` first; go to seats after it
    joinOpen_ = false;
    joinFocus_ = false;
    showToast(tr(state_.settings().language, "joinConnecting") + " " + host);
}

#ifdef PLATFORM_ANDROID
void App::hostBluetooth() {
    // Ask for Nearby devices / location only now that Bluetooth hosting is used.
    if (!nepali::rl::android::bluetoothPermissionsGranted()) {
        nepali::rl::android::requestBluetoothPermissions();
        showToast("Allow Nearby devices, then tap Bluetooth host again");
        return;
    }
    link_->stop();
    auto bt = std::make_unique<BluetoothHostLink>();
    if (!bt->start()) {
        showToast("Bluetooth host could not start");
        link_ = std::make_unique<ThreadedLocalLink>();
        link_->start();
        return;
    }
    link_ = std::move(bt);
    options_.local = false;
    state_.setConnected(true);
    showToast("Hosting over Bluetooth");
}

void App::joinBluetooth(const std::string& address) {
    link_->stop();
    auto bt = std::make_unique<BluetoothLink>(address);
    if (!bt->start()) {
        showToast("Could not connect to " + address);
        link_ = std::make_unique<ThreadedLocalLink>();
        link_->start();
        return;
    }
    link_ = std::move(bt);
    options_.local = false;
    pendingLobby_ = true;
    joinOpen_ = false;
    joinFocus_ = false;
    showToast("Connecting to " + address);
}
#endif  // PLATFORM_ANDROID

// ── Cold-scene veil bookkeeping ─────────────────────────────────────────────
// A scene key is warm once it has really been drawn; warm marks die with the
// px cache generation (a theme or raster-scale change drops every texture).
bool App::sceneWarm(int key) const {
    return warmGen_ == px::cacheGeneration() &&
           std::find(warmScenes_.begin(), warmScenes_.end(), key) != warmScenes_.end();
}

void App::markSceneWarm(int key) {
    if (warmGen_ != px::cacheGeneration()) {
        warmScenes_.clear();
        warmGen_ = px::cacheGeneration();
    }
    if (std::find(warmScenes_.begin(), warmScenes_.end(), key) == warmScenes_.end())
        warmScenes_.push_back(key);
}

// #22: refresh the gesture-bar / notch insets and publish them in design px.
// Android reads them over JNI (cached Java-side, polled twice a second and on
// size changes); every other platform keeps zero insets. The insets are in
// PHYSICAL pixels, but raylib may render into a smaller surface that the system
// stretches to the panel, so `scale` (render px per design px) is the wrong
// divisor: use physical display height / design height instead.
static void updateSafeInsets(float scale) {
    static int px[4] = {0, 0, 0, 0};
    static float physPerDesign = 0.0f;   // physical px per design px (0 = unknown)
#ifdef PLATFORM_ANDROID
    static float sinceRead = 1.0e9f;
    static int lastW = 0, lastH = 0;
    sinceRead += std::min(GetFrameTime(), 0.1f);
    if (sinceRead >= 0.5f || GetScreenWidth() != lastW || GetScreenHeight() != lastH) {
        sinceRead = 0.0f;
        lastW = GetScreenWidth();
        lastH = GetScreenHeight();
        nepali::rl::android::safeInsets(px[0], px[1], px[2], px[3]);
        int dw = 0, dh = 0;
        if (nepali::rl::android::displaySize(dw, dh))
            physPerDesign = static_cast<float>(std::min(dw, dh)) / static_cast<float>(kVirtualHeight);
    }
#endif
    const float unit = physPerDesign > 0.0f ? physPerDesign : scale;
    const float inv = unit > 0.0f ? 1.0f / unit : 0.0f;
    safeInsets() = {px[0] * inv, px[1] * inv, px[2] * inv, px[3] * inv};
}

// Inset-free part of the full canvas `bg` (both in design px).
static Rectangle safeRectOf(const Rectangle& bg) {
    const SafeInsets& in = safeInsets();
    return Rectangle{bg.x + in.left, bg.y + in.top,
                     std::max(0.0f, bg.width - in.left - in.right),
                     std::max(0.0f, bg.height - in.top - in.bottom)};
}

// Splash pre-warm order: the Home/Lobby play path, then Settings, Stats and
// How To Play. Host and Join are warmed in the background once Home is idle
// (kIdleWarm below); anything left is rasterised on first visit behind the
// scene-change veil.
// Gameplay is deliberately absent — its card textures depend on live deal
// state. It is also exempt from the scene-change veil (see update()), so its
// first draw happens on the first frame of the deal.
struct PrewarmEntry { Scene scene; const char* tag; const char* status; };
constexpr PrewarmEntry kPrewarm[] = {
    {Scene::Home, "home", "splashHome"},
    {Scene::Lobby, "lobby", "splashLobby"},
    {Scene::Settings, "settings", "splashSettings"},
    {Scene::Stats, "stats", "splashStats"},
    {Scene::HowTo, "howto", "splashHowTo"},
};

// Remaining menus, warmed one per frame while the player sits idle on Home.
// Join is Home with the local join overlay, hence scene Home + tag "join".
constexpr PrewarmEntry kIdleWarm[] = {
    {Scene::Host, "host", "splashHost"},
    {Scene::Home, "join", "splashJoin"},
};
constexpr float kIdleWarmDelay = 0.75f;   // seconds of calm Home before warming
constexpr float kIdleWarmGap = 0.35f;     // pause between two idle warms

// Splash chrome. Everything below is GPU-only drawing (rects, gradients,
// already-cached text textures), so it never competes with the pre-warm.
constexpr const char* kAppVersion = "1.0.0";
constexpr int kSplashTipCount = 6;
constexpr float kSplashTipSeconds = 2.5f;   // tip rotation period
constexpr float kSplashHintDelay = 1.0f;    // "tap to skip" appears after this
constexpr float kSplashLeaveSeconds = 0.30f; // fade from splash into Home
constexpr float kSplashMinSeconds = 1.0f;    // brand screen is shown at least this long
constexpr int kSplashPaintFirstFrames = 3;    // present the splash before CPU-heavy pre-warming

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
    // Screen changes are instant (like the local Join screen): the host's
    // transition events no longer hold the queue. The Phase 8 menu fade is a
    // local veil in update() and never delays events.
    if (type == "transition") return 0.0;
    if (type == "scene") return 0.0;
    // The deal plays out card by card; the next event (trump pick, the second
    // deal, play start) waits until the last card has landed.
    if (type == "deal_part") return (dealSeconds(ev) + kDealSettleSeconds) * f;
    if (type == "trump_picked") return 0.42 * f;
    if (type == "round_over" || type == "match_over") return 0.5 * f;
    if (type == "play_start") return 0.3 * f;
    return 0.0;
}

void App::pumpNetwork(float dt) {
    for (const auto& event : link_->drain()) {
        if (event.kind == TransportEventKind::Message) {
            try {
                const auto msg = nlohmann::json::parse(event.text);
                if (msg.value("type", std::string()) != "pong")  // #41: heartbeat
                    enqueue(msg);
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
    if (type == "welcome" && pendingLobby_) {
        // #24: the new connection is settled; show the seat lobby on the host.
        pendingLobby_ = false;
        send({{"type", "goto_scene"}, {"scene", "lobby"}});
    }
    if (type == "welcome" || type == "state" || type == "scene") {
        timeline_.clear();
        fx_.clear();       // #47: effects belong to the scene that spawned them
        tenFlash_ = 0.0f;
        winnerId_.clear();  // Phase 8
        winnerClock_ = winnerSpan_ = 0.0f;
        logOpen_ = false;  // #19: never leave the log open across scenes
        resetConfirm_ = false;
        resumeOpen_ = false;
        logScroll_ = 0.0f;
    }
    if (type == "scene") tutorial_.open = false;  // moved to another scene: drop the overlay (it stays "seen"-aware)
    // Capture the settled table *before* this event so tweens can interpolate
    // from the old card positions to the ones in the newly applied state.
    const std::vector<Pose> before = tablePoses(state_);
    const auto tensBefore = state_.tens();
    const std::size_t prevHandSize = state_.hand().size();
    const int prevRound = state_.round();
    state_.apply(ev);

    // #41: the turn clock is presentation-only — the host never auto-plays.
    if (type == "play_start" && ev.value("turn", -1) == state_.mySeat()) {
        turnDeadline_ = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        turnTimerActive_ = true;
    } else if (type == "card_played" || type == "deal_part" ||
               type == "round_over" || type == "match_over" || type == "scene") {
        turnTimerActive_ = false;
    }

    if (options_.verbose) std::fprintf(stderr, "EV %s\n", type.c_str());
    if (type == "welcome" || type == "settings")
        applyPxTheme(themeIndex(state_.settings().theme.c_str()));
    if (type == "welcome" || type == "deal_part") leaving_ = false;
    // Host "transition" events are still ignored (they never hold the queue or
    // drive a fade). The only scene fade is the short local one started in
    // update() when moving between Home/Host/Lobby/Join (Phase 8); fadeTarget_
    // stays 0, so it always settles back to a clear screen.
    // The whole sound pack, scaled by the host's SFX / music settings.
    const float sfx = static_cast<float>(state_.settings().sfx);
    if (type == "welcome" || type == "settings")
        soundBank().startMusic(static_cast<float>(state_.settings().music));
    if (!state_.toast().empty() && state_.toast() != lastServerToast_) {
        showToast(state_.toast());
        soundBank().play(SoundKind::Toast, sfx * 0.6f);
        lastServerToast_ = state_.toast();
    }
    const int myTeam = state_.mySeat() % 2;
    if (type == "deal_part") {
        // Shuffle once per fresh deal, then one deal flick for every card
        // that leaves the dealer (all four seats), timed with its tween.
        const bool freshDeal = prevHandSize == 0 || prevRound != state_.round() ||
                              state_.hand().size() < prevHandSize;
        if (freshDeal) soundBank().play(SoundKind::Shuffle, sfx * 0.5f);
        const bool firstDeal = ev.value("phase", std::string()) == "trump_pick";
        for (int k = 0; k < (firstDeal ? 20 : 32); ++k)
            soundBank().playVariationLater("card_deal", 3, sfx * 0.4f,
                                           dealLaunchOffset(firstDeal, k) * speedFactor());
    } else if (type == "trump_picked") {
        soundBank().play(SoundKind::TrumpPicked, sfx * 0.8f);
    } else if (type == "play_start") {
        if (ev.value("turn", -1) == state_.mySeat())
            soundBank().play(SoundKind::YourTurn, sfx * 0.7f);
    } else if (type == "card_played") {
        soundBank().playVariation("card_play", 3, sfx * 0.6f, 0.05f);
#ifdef PLATFORM_ANDROID
        // #11: short buzz when the turn comes back to this seat.
        if (state_.scene() == Scene::Gameplay &&
            ev.value("turn", -1) == state_.mySeat())
            nepali::rl::android::vibrate(12);
#endif
    } else if (type == "trick_complete") {
        const int winner = ev.value("winner", -1);
        const bool ours = winner >= 0 && winner % 2 == myTeam;
        const auto tens = state_.tens();
        const bool ten = tens[0] != tensBefore[0] || tens[1] != tensBefore[1];
        // Same as the browser: the trick sound always plays, and a captured
        // ten adds a second blip 180 ms later.
        if (winner >= 0)
            soundBank().play(ours ? SoundKind::TrickWin : SoundKind::TrickLost,
                             sfx * 0.7f);
        if (ten) soundBank().playLater(SoundKind::TenCaptured, sfx * 0.85f, 0.18f);
        // #47: gold motes stream toward the winner's pile; a captured ten adds
        // a brighter spark burst at the table centre and a short glow flash.
        // Phase 8: highlight the winning card for the whole sweep window. The
        // span is this event's pacing delay, so it ends exactly at trick_clear.
        winnerId_.clear();
        if (winner >= 0 && winner < 4 && state_.trick()[winner]) {
            winnerId_ = state_.trick()[winner]->id();
            winnerClock_ = 0.0f;
            winnerSpan_ = static_cast<float>(delayFor(ev));
        }
        if (winner >= 0) {
            const float sh = tableSideShift();
            const float dx[4] = {640, 100 - sh, 640, 1180 + sh};
            static const float dy[4] = {560, 624, 190, 624};
            const unsigned seed = 0x47A11u + static_cast<unsigned>(state_.round()) * 131u +
                                  static_cast<unsigned>(state_.trickNumber());
            const int winSlot = state_.viewSlot(winner);  // pile position on MY screen
            fx_.burst(px::FxKind::Dust, dx[winSlot], dy[winSlot], 16, 0xD4A843, seed);
            if (ten) {
                fx_.burst(px::FxKind::Spark, 640, 350, 24,
                          ours ? 0xF5C542 : 0xE8743C, seed ^ 0x5EEDu);
                tenFlash_ = 1.0f;
            }
        }
#ifdef PLATFORM_ANDROID
        // #11: a captured ten gets a longer pulse (stronger for our team);
        // ordinary tricks stay silent so a round does not buzz 13 times.
        if (ten && state_.scene() == Scene::Gameplay)
            nepali::rl::android::vibrate(ours ? 45 : 25);
#endif
    } else if (type == "round_over" && !ev.value("matchOver", false)) {
        const int winnerTeam = ev.value("winnerTeam", -1);
        if (winnerTeam >= 0 && !ev.value("tie", false)) {
            soundBank().play(winnerTeam == myTeam ? SoundKind::RoundWin
                                                  : SoundKind::RoundLose, sfx);
            // #47: confetti for a round win; a four-ten sweep gets twice as much.
            const bool sweep = state_.reason() == "four_tens";
            const unsigned seed = 0xC0FFEEu + static_cast<unsigned>(state_.round());
            fx_.burst(px::FxKind::Confetti, 640, 180, sweep ? 48 : 28,
                      winnerTeam == myTeam ? 0x2ECC71 : 0xE74C3C, seed);
            if (sweep)
                fx_.burst(px::FxKind::Spark, 640, 300, 30, 0xD4A843, seed ^ 0x1234u);
        }
#ifdef PLATFORM_ANDROID
        if (winnerTeam == myTeam) nepali::rl::android::vibrate(70);
#endif
    } else if (type == "match_over") {
        const int winnerTeam = ev.value("winnerTeam", -1);
        if (winnerTeam >= 0) {
            soundBank().play(winnerTeam == myTeam ? SoundKind::MatchWin
                                                  : SoundKind::MatchLose, sfx);
            const uint32_t tint = winnerTeam == myTeam ? 0xF5C542 : 0xE74C3C;
            fx_.burst(px::FxKind::Confetti, 640, 120, 70, tint, 0xBEEFu);
            // Phase 8: two flanking cannons so the win also reaches the screen edges.
            fx_.burst(px::FxKind::Confetti, 60, 260, 40,
                      winnerTeam == myTeam ? 0x2ECC71 : 0xD4A843, 0xBEEFu ^ 0x1111u);
            fx_.burst(px::FxKind::Confetti, 1220, 260, 40,
                      winnerTeam == myTeam ? 0x2ECC71 : 0xD4A843, 0xBEEFu ^ 0x2222u);
        }
    } else if (type == "error") {
        soundBank().play(SoundKind::Error, sfx * 0.8f);
    }

    if (type == "trick_clear" || type == "card_played" || type == "deal_part")
        winnerId_.clear();  // Phase 8: never carry a highlight into the next trick
    wait_ = delayFor(ev);
    // Each tween is capped to this event's pacing window (#18), so a burst of
    // host events never leaves cards hanging mid-flight at the next event.
    planAnimations(timeline_, ev, state_, before, speedFactor(), wait_);
    state_.setUiBusy(!queue_.empty() || wait_ > 0.0);
}

void App::update(float dt) {
    // Keeps the embedded music loop streaming and fires delayed effects.
    soundBank().tick(dt);
    if (turnTimerActive_) {
        const auto left = std::chrono::duration_cast<std::chrono::seconds>(
            turnDeadline_ - std::chrono::steady_clock::now()).count();
        if (left <= 0) { turnTimerActive_ = false; pxOverrides_.turnSeconds = 0; }
        else pxOverrides_.turnSeconds = static_cast<int>(left);
    } else {
        pxOverrides_.turnSeconds = 0;
    }
    // #33: UDP discovery runs only while the local Join screen is open.
    if (joinOpen_ && !discoveryActive_) {
        discovery_.start();
        discoveryActive_ = true;
        discoveryRefresh_ = 0.0f;
    } else if (!joinOpen_ && discoveryActive_) {
        discovery_.stop();
        discoveryActive_ = false;
        joinTables_.clear();
    }
    if (joinOpen_) {
        discoveryRefresh_ -= dt;
        if (discoveryRefresh_ <= 0.0f) {
            discoveryRefresh_ = 0.25f;
            joinTables_.clear();
            const auto heardNow = std::chrono::steady_clock::now();
            for (const auto& t : discovery_.tables())
                joinTables_.push_back({t.name, t.host, t.port,
                                       std::chrono::duration<float>(heardNow - t.seen).count()});
        }
#ifdef PLATFORM_ANDROID
        btRefresh_ -= dt;
        if (btRefresh_ <= 0.0f) {
            btRefresh_ = 1.0f;
            joinBt_.clear();
            for (const auto& entry : android::pairedBluetoothDevices()) {
                const auto bar = entry.find('|');
                if (bar != std::string::npos)
                    joinBt_.push_back({entry.substr(0, bar), entry.substr(bar + 1), 0});
            }
        }
#endif
    }
    actions_ = actionTracker_.sample();
    // Typed characters must not also navigate or activate px widgets.
    if (pxFocusName_ >= 0 || joinOpen_)
        actions_.left = actions_.right = actions_.up = actions_.down =
            actions_.confirm = false;
#ifdef PLATFORM_ANDROID
    {
        const bool wantKeyboard = (joinOpen_ && joinFocus_) || pxFocusName_ >= 0;
        if (wantKeyboard != keyboardShown_) {
            keyboardShown_ = wantKeyboard;
            nepali::rl::android::showSoftKeyboard(
                wantKeyboard, joinOpen_ && joinFocus_);
        }
    }
#endif
    // #6: the focus ring is a navigation cue, not a permanent decoration. Show it
    // for a few seconds after the last keyboard/gamepad input, then let it fade.
    if (actions_.left || actions_.right || actions_.up || actions_.down ||
        actions_.confirm || actions_.cancel)
        pxFocusUntil_ = static_cast<float>(GetTime()) + 3.5f;
    if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) || IsMouseButtonPressed(MOUSE_RIGHT_BUTTON))
        pxFocusUntil_ = 0.0f;
    // #34: hotspot can be turned on/off from Settings while the app is open.
    hotspotTimer_ -= dt;
    if (hotspotTimer_ <= 0.0f) {
        hotspotTimer_ = 1.0f;
        hotspotActive_ = nepali::hotspotActive(&hotspotIp_);
    }
#ifdef PLATFORM_ANDROID
    {   // QR scan result or a tapped mahra:// link arrives from the Java side, on any screen
        std::string scanned;
        if (android::takeQrScanResult(scanned)) joinFromScan(scanned);
    }
#endif
    pumpNetwork(dt);
    applyQueued(dt);
    timeline_.update(dt);
    fx_.update(dt);  // #47: integrate particles (and retire expired ones)
    tenFlash_ = std::max(0.0f, tenFlash_ - dt * 1.7f);
    if (!winnerId_.empty()) {  // Phase 8: advance the winning-card glow, retire it at the end
        winnerClock_ += dt;
        if (winnerClock_ >= winnerSpan_) winnerId_.clear();
    }
    // Scene-change veil. px rasterises a scene's widgets on its FIRST draw
    // (CPU cost grows with canvas size and shapeScale — hundreds of ms on
    // phones), so a cold scene must not be drawn while visible: the veil rises
    // to full opacity over the old scene first, the cold frame is drawn under
    // the opaque cover, and only then does the veil fade away. Warm scenes
    // (cached textures) swap instantly with no veil at all.
    const int key = drawSceneKeyOf(state_.scene());
    if (key != curKey_) {
        curKey_ = key;
        // Gameplay never gets the veil: the table appears instantly and the
        // deal animation is the only transition. (dt is capped at 0.1 s, so a
        // slow first draw cannot swallow the start of the deal.)
        if (!coverActive_ && !sceneWarm(key) && drawnKey_ != key &&
            state_.scene() != Scene::Gameplay) {
            coverActive_ = true;               // keep drawing the old scene below a rising veil
            fade_ = 0.0f;
            fadeTarget_ = 1.0f;
        } else if (!coverActive_) {            // warm target: instant swap, no veil
            drawnScene_ = state_.scene();
            drawnKey_ = key;
            fade_ = 0.0f;
            fadeTarget_ = 0.0f;
        }
    }
    if (coverActive_ && fadeTarget_ > 0.5f && fade_ >= 1.0f) {
        // Fully covered: swap the drawn scene now — the first-draw rasterisation
        // stall happens while an opaque veil hides it — and start the reveal.
        drawnScene_ = state_.scene();
        drawnKey_ = curKey_;
        fadeTarget_ = 0.0f;
        coverActive_ = false;
    }
    // Linear, time-based fade that reaches its target exactly. The old exponential
    // ease (dt * 9) never got there: ~97% after 0.38 s, so the scene swapped while
    // the old screen was still faintly visible. Rising (cover) is quicker than the
    // reveal so the input outage stays short.
    constexpr float kCoverSeconds = 0.16f;
    constexpr float kRevealSeconds = 0.30f;
    const float fadeStep = dt / (fadeTarget_ > fade_ ? kCoverSeconds : kRevealSeconds);
    if (fade_ < fadeTarget_)      fade_ = std::min(fadeTarget_, fade_ + fadeStep);
    else if (fade_ > fadeTarget_) fade_ = std::max(fadeTarget_, fade_ - fadeStep);
    if (toastTimer_ > 0.0f) {
        toastTimer_ -= dt;
        if (toastTimer_ <= 0.0f) {
            localToast_.clear();
            state_.clearToast();
            lastServerToast_.clear();
        }
    }
    if (actions_.cancel) { confirmLeave_ = false; logOpen_ = false; resetConfirm_ = false; resumeOpen_ = false; }  // #6/#19
    if (actions_.cancel && !joinOpen_ && state_.scene() == Scene::Home) mpOpen_ = false;
    if (state_.scene() == Scene::Gameplay) mpOpen_ = false;

#ifdef PLATFORM_ANDROID
    // #31: the "hosting" notification belongs to hosting with friends only.
    // Opening the Host screen starts it; going back Home (or becoming a remote
    // client / Bluetooth host) stops it. Solo play against the AI never shows it.
    if (state_.scene() == Scene::Host) hostIntent_ = true;
    else if (state_.scene() == Scene::Home) hostIntent_ = false;
    const bool wantHostService = hostIntent_ && options_.local;
    // The Host screen advertises a TCP port, so actually listen on it while
    // hosting (and only then); other phones join it like a desktop host.
    link_->listenOnTcp(wantHostService ? hostTcpPort_ : 0);
    if (wantHostService && link_->tcpFailed()) {
        if (!tcpFailToasted_) {
            tcpFailToasted_ = true;
            showToast("Could not open port " + std::to_string(hostTcpPort_));
        }
    } else {
        tcpFailToasted_ = false;
    }
    if (wantHostService != hostServiceOn_) {
        hostServiceOn_ = wantHostService;
        if (wantHostService) {
            nepali::rl::android::requestNotificationPermission();  // asked now, not at launch
            nepali::rl::android::startHostService();
        } else {
            nepali::rl::android::stopHostService();
        }
    }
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
            // Android can close the miniaudio/AAudio stream while the Activity
            // is paused (device switch / frozen app). IsAudioDeviceReady() only
            // tracks raylib's own init flag and cannot notice, so rebuild the
            // audio stack unconditionally. unload() -> stopMusic() drops the
            // music stream as well, so restart it by hand: startMusic() is
            // otherwise only wired to the welcome/settings host events.
            soundBank().unload();
            if (IsAudioDeviceReady()) CloseAudioDevice();
            InitAudioDevice();
            soundBank().load();
            soundBank().startMusic(static_cast<float>(state_.settings().music));
        } else {
            // FLAG_WINDOW_ALWAYS_RUN keeps this loop alive in the background, so
            // silence the music explicitly when the app loses focus / is closed.
            soundBank().stopMusic();
        }
    }
    const bool keepAwake = focused && state_.scene() == Scene::Gameplay;
    if (keepAwake != wakeHeld_) {
        wakeHeld_ = keepAwake;
        nepali::rl::android::setKeepScreenOn(keepAwake);
    }
    // #32: UDP discovery (#33) needs a MulticastLock; hold it only while a
    // networked scene is on screen so an idle Home does not keep Wi-Fi awake.
    const bool needMulticast = state_.scene() == Scene::Lobby ||
                               state_.scene() == Scene::Gameplay;
    if (needMulticast != multicastHeld_) {
        multicastHeld_ = needMulticast;
        nepali::rl::android::setMulticastLock(multicastHeld_);
    }
#endif
}

void App::render() {
    const float canvasW = static_cast<float>(canvasWidth());
    const float scale = std::min(static_cast<float>(GetScreenWidth()) / canvasW,
                                 static_cast<float>(GetScreenHeight()) / kVirtualHeight);
    // Render at the real on-screen resolution (not 1280x720 + bilinear upscale) and
    // rasterise text that much larger, so fullscreen / HiDPI text stays sharp.
    const int tw = std::max(1, static_cast<int>(std::lround(canvasW * scale)));
    const int th = std::max(1, static_cast<int>(std::lround(kVirtualHeight * scale)));
    if (target_.texture.width != tw || target_.texture.height != th) {
        UnloadRenderTexture(target_);
        target_ = LoadRenderTexture(tw, th);
    }
    // quarter steps keep the cache rebuilds rare while the window is being resized
    px::setRasterScale(std::clamp(std::ceil(scale * 4.0f) / 4.0f, 1.0f, 3.0f), scale);
    // The shape cache is a byte-budgeted LRU (px::tickFrame below): it keeps
    // every screen's rasterised panels/cards across scene changes. Re-rasterising
    // a whole scene after a wipe stalled the Android render thread for hundreds
    // of milliseconds, which looked like the app ignoring the tap (the CPU
    // rasteriser costs grow with canvas size and shapeScale, up to 3x on phones).
    // Only theme / raster-scale changes clear it now, inside px itself.
    px::tickFrame();

    const float w = static_cast<float>(tw);
    const float h = static_cast<float>(th);
    pointerScale_ = {1.0f / scale, 1.0f / scale};
    // Menu screens lay out across the whole canvas (W = canvas width, no offset). Only the table
    // keeps the centred 1280 space, because card poses (card_view.cpp) are authored in it.
    // The gameplay design space is drawn offset inside the wider canvas; compensate so
    // pointer/touch coordinates still land on the same widgets (#22/#30).
    const bool fullWidth = drawnScene_ != Scene::Gameplay;
    const float offX = fullWidth ? 0.0f : canvasOffsetX();
#ifdef PLATFORM_ANDROID
    {
        float target = 0.0f;
        if (keyboardShown_) {
            const int ime = nepali::rl::android::imeHeight();  // physical pixels
            // Android reports physical pixels, while raylib may expose a scaled
            // logical surface. Convert the IME height into raylib screen units.
            static float physicalHeight = 0.0f;
            if (physicalHeight <= 0.0f) {
                int displayWidth = 0, displayHeight = 0;
                if (nepali::rl::android::displaySize(displayWidth, displayHeight))
                    physicalHeight = static_cast<float>(std::min(displayWidth, displayHeight));
            }
            const float imeScreen = (ime > 0 && physicalHeight > 0.0f)
                ? static_cast<float>(ime) * static_cast<float>(GetScreenHeight()) / physicalHeight
                : static_cast<float>(ime);
            const std::string focusId = joinOpen_ ? std::string("join-field")
                : (pxFocusName_ >= 0 ? "name-" + std::to_string(pxFocusName_) : std::string());
            if (ime > 0.0f && !focusId.empty()) {
                for (const auto& hit : pxUi_.hits) {
                    if (hit.id != focusId) continue;
                    const float y0 = std::floor((GetScreenHeight() - h) / 2.0f);
                    const float margin = 16.0f * scale;
                    const float top = y0 + hit.r.y * scale;
                    const float bottom = top + hit.r.height * scale;
                    const float kbTop = static_cast<float>(GetScreenHeight()) - imeScreen;
                    const float need = bottom + margin - kbTop;
                    const float noGap = (y0 + h) - kbTop;
                    const float keepOnScreen = top - margin;
                    target = std::clamp(need, 0.0f,
                                        std::max(0.0f, std::min(noGap, keepOnScreen)));

                    break;
                }
            }
        }
        kbLift_ += (target - kbLift_) * std::min(1.0f, GetFrameTime() * 14.0f);
        if (std::abs(kbLift_ - target) < 0.5f) kbLift_ = target;
    }
#endif
    pointerOffset_ = {-(GetScreenWidth() - w) / (2.0f * scale) - offX,
                      -(GetScreenHeight() - h) / (2.0f * scale) + kbLift_ / scale};
    const Pointer p = pointerTracker_.sample(pointerScale_, pointerOffset_);

    pxUi_.setWidth(fullWidth ? canvasWidth() : kVirtualWidth);
    pxUi_.bg = fullWidth ? Rectangle{0, 0, canvasW, static_cast<float>(kVirtualHeight)} : canvasRect();
    pxUi_.safe = safeRectOf(pxUi_.bg);
    pxUi_.tableExtra = 2.0f * tableSideShift();  // widen the felt on wide screens
#ifdef PLATFORM_ANDROID
    pxUi_.modalScale = 1.4f;
#else
    pxUi_.modalScale = 1.0f;
#endif
    pxUi_.scale = scale;      // scissor rects need design -> framebuffer conversion

    // Idle warm: while Home is calm and untouched, rasterise one remaining menu
    // (Host, Join) per pass into the render target; the real frame below clears
    // and redraws it, so nothing of it is ever shown.
    const bool homeCalm = !splashActive_ && state_.scene() == Scene::Home &&
                          drawnScene_ == Scene::Home && !coverActive_ && fade_ <= 0.0f &&
                          !joinOpen_ && !mpOpen_ && !resumeOpen_ && !leaving_ && !resetConfirm_ &&
                          !p.down && !p.pressed;
    idleWarmClock_ = homeCalm ? idleWarmClock_ + std::min(GetFrameTime(), 0.1f) : 0.0f;
    if (homeCalm && idleWarmClock_ >= kIdleWarmDelay) {
        for (const PrewarmEntry& e : kIdleWarm) {
            const int key = static_cast<int>(e.scene) * 2 + (std::strcmp(e.tag, "join") == 0 ? 1 : 0);
            if (sceneWarm(key)) continue;
            BeginTextureMode(target_);
            ClearBackground({0x06, 0x0F, 0x0B, 255});
            rlPushMatrix();
            rlScalef(scale, scale, 1.0f);
            Pointer off{};
            off.pos = {-10000.f, -10000.f};
            drawPxScene(off, e.tag);
            rlPopMatrix();
            EndTextureMode();
            markSceneWarm(key);
            idleWarmClock_ = kIdleWarmDelay - kIdleWarmGap;   // one scene per gap
            break;
        }
    }

    BeginTextureMode(target_);
    ClearBackground({0x06, 0x0F, 0x0B, 255});  // felt-deep: never show transparent/black bands
    rlPushMatrix();
    rlScalef(scale, scale, 1.0f);              // design space -> native pixels
    rlTranslatef(offX, 0, 0);
    drawPxScene(p);
    rlPopMatrix();
    EndTextureMode();

    BeginDrawing();
    // Letterbox/pillarbox bars (e.g. 16:9 canvas on a 16:10 screen) get the felt's
    // darkest colour so they blend into the table instead of showing as black.
    ClearBackground({0x06, 0x0F, 0x0B, 255});
    DrawTexturePro(target_.texture, {0, 0, w, -h},
                   {std::floor((GetScreenWidth() - w) / 2.0f),
                    std::floor((GetScreenHeight() - h) / 2.0f) - kbLift_, w, h},
                   {0, 0}, 0.0f, WHITE);
    EndDrawing();
    // This frame really drew drawnScene_, so its textures are now cached: the
    // scene is warm and future visits swap instantly (until the cache is
    // dropped by a theme/raster-scale change, which bumps the generation).
    markSceneWarm(drawSceneKeyOf(drawnScene_));
}

// ── Splash pre-warm ──────────────────────────────────────────────────────────
// Brand screen at startup. Once the first few frames are presented, it draws
// Home, Lobby, Settings, Stats and How To Play one scene per frame (Host/Join
// are warmed in the background from Home, see render()).
void App::renderSplash(float dt) {
    splashClock_ += dt;
    ++splashFrames_;
    px::tickFrame();
    if (splashTipSeed_ < 0)
        splashTipSeed_ = static_cast<int>(static_cast<long long>(GetTime() * 1000.0) % kSplashTipCount);
    if (splashLeaving_) splashLeave_ += dt / kSplashLeaveSeconds;

    const float canvasW = static_cast<float>(canvasWidth());
    const float scale = std::min(static_cast<float>(GetScreenWidth()) / canvasW,
                                 static_cast<float>(GetScreenHeight()) / kVirtualHeight);
    const int tw = std::max(1, static_cast<int>(std::lround(canvasW * scale)));
    const int th = std::max(1, static_cast<int>(std::lround(kVirtualHeight * scale)));
    if (target_.texture.width != tw || target_.texture.height != th) {
        UnloadRenderTexture(target_);
        target_ = LoadRenderTexture(tw, th);
    }
    // Same quarter-step raster scale as render(), so splash-warmed textures
    // and in-game textures share the same cache keys.
    px::setRasterScale(std::clamp(std::ceil(scale * 4.0f) / 4.0f, 1.0f, 3.0f), scale);
    constexpr int kPrewarmCount = static_cast<int>(sizeof(kPrewarm) / sizeof(kPrewarm[0]));
    const std::string& lang = state_.settings().language;

    // While leaving, the (already warm) Home scene is drawn underneath the
    // fading splash instead of the next cold scene, so the fade costs nothing.
    const PrewarmEntry* e = splashLeaving_ ? &kPrewarm[0]
                          : (prewarmIndex_ < kPrewarmCount ? &kPrewarm[prewarmIndex_] : nullptr);
    // Heavy rasterisation can block a frame for hundreds of ms. Present the
    // splash first so the user sees it instead of a blank window during that work.
    // The bar flows into each stage first: a stage only runs once the (smoothed)
    // bar has reached the middle of it, so progress moves between heavy frames.
    if (!splashLeaving_ &&
        (splashFrames_ <= kSplashPaintFirstFrames ||
         splashShown_ < (static_cast<float>(prewarmIndex_) + 0.5f) / static_cast<float>(kPrewarmCount)))
        e = nullptr;
    if (e) {
        // Menu layout: scenes lay out across the whole canvas (cf. render()).
        pxUi_.setWidth(canvasWidth());
        pxUi_.bg = Rectangle{0, 0, canvasW, static_cast<float>(kVirtualHeight)};
        updateSafeInsets(scale);   // #22: keep warm-up layouts identical to the real ones
        pxUi_.safe = safeRectOf(pxUi_.bg);
        pxUi_.tableExtra = 2.0f * tableSideShift();
#ifdef PLATFORM_ANDROID
        pxUi_.modalScale = 1.4f;
#else
        pxUi_.modalScale = 1.0f;
#endif
        pxUi_.scale = scale;
        BeginTextureMode(target_);
        ClearBackground({0x06, 0x0F, 0x0B, 255});
        rlPushMatrix();
        rlScalef(scale, scale, 1.0f);
        Pointer p{};                    // parked far off-canvas: no hover variants
        p.pos = {-10000.f, -10000.f};
        drawPxScene(p, e->tag);         // the actual pre-warm: rasterises + uploads
        rlPopMatrix();
        EndTextureMode();
        if (!splashLeaving_) {
            markSceneWarm(static_cast<int>(e->scene) * 2 +
                          (std::strcmp(e->tag, "join") == 0 ? 1 : 0));
            ++prewarmIndex_;
        }
    }

    // Progress: smoothed bar, percentage drawn inside it.
    // While a stage is pending the bar aims 60% into it, so it keeps moving
    // during the work instead of jumping once per scene.
    const float target = (splashLeaving_ || prewarmIndex_ >= kPrewarmCount) ? 1.0f
        : (static_cast<float>(prewarmIndex_) + 0.6f) / static_cast<float>(kPrewarmCount);
    splashShown_ += (target - splashShown_) * std::min(1.0f, dt * 12.0f);
    if (target >= 1.0f && splashShown_ > 0.995f) splashShown_ = 1.0f;
    const int percent = std::clamp(static_cast<int>(std::lround(splashShown_ * 100.0f)), 0, 100);

    // Splash visuals over the pre-warmed scene, presented every frame so the
    // Android ANR watchdog never sees a stalled frame. `vis` fades everything
    // (felt included) out once the splash is leaving.
    const float vis = splashLeaving_ ? std::clamp(1.0f - splashLeave_, 0.0f, 1.0f) : 1.0f;
    const auto A = [vis](float a) {   // alpha 0..255 scaled by the fade-out
        return static_cast<unsigned char>(std::clamp(a * vis, 0.0f, 255.0f));
    };
    // Content disappears in the first third of the fade, before Home shows through.
    const float cvis = splashLeaving_ ? std::clamp(1.0f - splashLeave_ * 3.0f, 0.0f, 1.0f) : 1.0f;
    const auto C = [cvis](float a) {
        return static_cast<unsigned char>(std::clamp(a * cvis, 0.0f, 255.0f));
    };
    const float w = static_cast<float>(tw), h = static_cast<float>(th);
    const float cx = canvasW * 0.5f;
    // The startup thread may be doing synchronous loading between splash frames;
    // start the entrance animation complete so the first presented frame is visible.
    const float t = splashClock_ + 1.0f;
    BeginTextureMode(target_);
    DrawRectangle(0, 0, tw, th, Color{6, 15, 11, A(255)});   // opaque felt: hides the pre-warm draw
    rlPushMatrix();
    rlScalef(scale, scale, 1.0f);

    // Icon: fade + scale-in (0.9 -> 1.0 over 0.4 s), then a gentle pulse/bob,
    // over a soft red glow so it lifts off the felt.
    const float iconCy = 215.0f;
    {
        const float in = std::clamp(t / 0.4f, 0.0f, 1.0f);
        const float ease = 1.0f - (1.0f - in) * (1.0f - in);
        const float alpha = std::clamp(t / 0.5f, 0.0f, 1.0f);
        DrawCircleGradient(Vector2{cx, iconCy}, 190.0f,
                           Color{200, 30, 55, C(70.0f * alpha)}, Color{200, 30, 55, 0});
        if (Texture2D* logo = px::brandTexture()) {
            const float pulse = 1.0f + 0.025f * std::sin(t * 2.2f);
            const float bob = 3.0f * std::sin(t * 1.4f);
            const float size = 200.0f * (0.9f + 0.1f * ease) * pulse;   // design px
            const float aspect = logo->height > 0
                                     ? static_cast<float>(logo->width) / static_cast<float>(logo->height)
                                     : 1.0f;
            DrawTexturePro(*logo,
                           Rectangle{0, 0, static_cast<float>(logo->width), static_cast<float>(logo->height)},
                           Rectangle{cx - size * aspect * 0.5f, iconCy + bob - size * 0.5f,
                                     size * aspect, size},
                           Vector2{0, 0}, 0.0f, Color{255, 255, 255, C(alpha * 255.0f)});
        }
    }
    {
        const float textIn = std::clamp((t - 0.15f) / 0.45f, 0.0f, 1.0f);
        const auto centered = [&](const std::string& str, const px::TextStyle& st, float baseline,
                                  Color c) {
            px::drawTextAt(str, st, cx - px::textWidth(str, st) * 0.5f, baseline, c);
        };

        // Title: more air under the icon than before.
        centered("10 Mahra", px::TextStyle{44, true, 0.0f, false}, 398.0f,
                 Color{240, 224, 184, C(255.0f * textIn)});

        // Status: tied to what the pre-warm is doing right now (the scene
        // that is about to be rasterised while this frame stays on screen).
        const char* statusKey = prewarmIndex_ < kPrewarmCount ? kPrewarm[prewarmIndex_].status
                                                              : "splashReady";
        centered(tr(lang, statusKey), px::TextStyle{18, false, 0.0f, false}, 442.0f,
                 Color{226, 216, 186, C(225.0f * textIn)});

        // Progress bar: dim track + gold fill + shimmer, percent inside.
        const float barW = 360.0f, barH = 22.0f;
        const float barX = cx - barW * 0.5f, barY = 468.0f;
        const float fillW = barW * splashShown_;
        DrawRectangleRounded(Rectangle{barX - 2, barY - 2, barW + 4, barH + 4}, 0.5f, 8,
                             Color{212, 168, 67, C(70.0f * textIn)});
        DrawRectangleRounded(Rectangle{barX, barY, barW, barH}, 0.5f, 8,
                             Color{18, 32, 26, C(255.0f * textIn)});
        if (fillW > barH) {
            DrawRectangleRounded(Rectangle{barX, barY, fillW, barH}, 0.5f, 8,
                                 Color{212, 168, 67, C(240.0f * textIn)});
            const float sw = 36.0f;
            const float sx = barX + std::fmod(t * 140.0f, fillW + sw) - sw;
            const float x0 = std::max(sx, barX + barH * 0.5f);
            const float x1 = std::min(sx + sw, barX + fillW - barH * 0.5f);
            if (x1 > x0) {
                const int ix0 = static_cast<int>(x0), ix1 = static_cast<int>(x1);
                const int mid = (ix0 + ix1) / 2, iy = static_cast<int>(barY + 2);
                const int ih = static_cast<int>(barH - 4);
                const Color clear{255, 236, 170, 0};
                const Color glow{255, 236, 170, C(95.0f * textIn)};
                if (mid > ix0)
                    DrawRectangleGradientH(ix0, iy, mid - ix0, ih, clear, glow);
                if (ix1 > mid)
                    DrawRectangleGradientH(mid, iy, ix1 - mid, ih, glow, clear);
            }
        }
        {
            // Dark outline keeps the number readable on both the gold fill
            // and the dark track.
            const px::TextStyle ps{14, true, 0.0f, false};
            const std::string pct = std::to_string(percent) + "%";
            const float px0 = cx - px::textWidth(pct, ps) * 0.5f, py = barY + 16.0f;
            const Color o{10, 14, 10, C(200.0f * textIn)};
            px::drawTextAt(pct, ps, px0 - 1, py, o);
            px::drawTextAt(pct, ps, px0 + 1, py, o);
            px::drawTextAt(pct, ps, px0, py - 1, o);
            px::drawTextAt(pct, ps, px0, py + 1, o);
            px::drawTextAt(pct, ps, px0, py, Color{255, 248, 225, C(255.0f * textIn)});
        }

        // Rotating tip (picked at random on launch, rotates if the splash lingers).
        {
            const int tipIdx = (splashTipSeed_ + static_cast<int>(t / kSplashTipSeconds)) %
                               kSplashTipCount;
            const std::string label = tr(lang, "splashTip");
            const std::string tip = tr(lang, "splashTip" + std::to_string(tipIdx + 1));
            const px::TextStyle ts{17, false, 0.0f, false};
            const px::TextStyle ls{17, true, 0.0f, false};
            const float gap = 10.0f;
            const float lw = px::textWidth(label, ls), tipW = px::textWidth(tip, ts);
            const float x = cx - (lw + gap + tipW) * 0.5f;
            const float inT = std::clamp((t - 0.5f) / 0.4f, 0.0f, 1.0f);
            px::drawTextAt(label, ls, x, 580.0f, Color{212, 168, 67, C(230.0f * inT)});
            px::drawTextAt(tip, ts, x + lw + gap, 580.0f, Color{214, 206, 178, C(210.0f * inT)});
        }

        // "Tap to skip": discoverable but quiet, shown after a short delay.
        if (t > kSplashHintDelay) {
            const float inH = std::clamp((t - kSplashHintDelay) / 0.4f, 0.0f, 1.0f);
            const float breathe = 0.8f + 0.2f * std::sin(t * 3.0f);   // 0.6..1
            centered(tr(lang, "splashSkip"), px::TextStyle{15, false, 0.0f, false}, 636.0f,
                     Color{214, 206, 178, C(235.0f * inH * breathe)});
        }

        // Footer: version (left) and engine credit (right).
        {
            const px::TextStyle fs{13, false, 0.0f, false};
            const Color fc{170, 166, 146, C(200.0f * textIn)};
            const float margin = 32.0f, fy = 696.0f;
            px::drawTextAt(std::string("v") + kAppVersion, fs, margin, fy, fc);
            const std::string credit = tr(lang, "splashEngine");
            px::drawTextAt(credit, fs, canvasW - margin - px::textWidth(credit, fs), fy, fc);
        }
    }
    rlPopMatrix();
    EndTextureMode();

    BeginDrawing();
    ClearBackground({0x06, 0x0F, 0x0B, 255});
    DrawTexturePro(target_.texture, {0, 0, w, -h},
                   {std::floor((GetScreenWidth() - w) / 2.0f),
                    std::floor((GetScreenHeight() - h) / 2.0f), w, h},
                   {0, 0}, 0.0f, WHITE);
    EndDrawing();

    // A skip request is remembered until the core Play path has been warmed.
    // Host/Join warm later while Home is idle; the rest on first visit.
    if (!splashLeaving_) {
        const bool warmed = prewarmIndex_ >= kPrewarmCount;
        splashSkipRequested_ |= IsMouseButtonPressed(MOUSE_LEFT_BUTTON) ||
                                GetTouchPointCount() > 0 || GetKeyPressed() != 0;
        if (warmed && (splashClock_ >= kSplashMinSeconds || splashSkipRequested_))
            splashLeaving_ = true;
    } else if (splashLeave_ >= 1.0f) {
        splashActive_ = false;
    }
}

void App::drawPxScene(const Pointer& p, const char* prewarmTag) {
    pxOverrides_ = PxUiOverrides{};
    pxOverrides_.time = static_cast<float>(GetTime());  // #1: pulse the turn cues
    pxOverrides_.leaving = leaving_;
    pxOverrides_.confirmLeave = confirmLeave_;
    pxOverrides_.confirmReset = resetConfirm_;
    pxOverrides_.resumeModal = resumeOpen_ && !joinOpen_ && !mpOpen_ && state_.scene() == Scene::Home;
    pxOverrides_.tutorialModal = tutorial_.open && !joinOpen_ && !mpOpen_ &&
                                 (state_.scene() == Scene::Home || state_.scene() == Scene::HowTo);
    pxOverrides_.tutorialStep = tutorial_.step;
    pxOverrides_.tutorialStartsGame = tutorial_.startsGame;
    pxOverrides_.local = options_.local;
    pxOverrides_.logOpen = logOpen_;
    pxOverrides_.logScroll = logScroll_;
    pxOverrides_.hasHost = hasHost_;
    pxOverrides_.hostIp = hostIp_;
    pxOverrides_.hostUrl = hostUrl_;
    pxOverrides_.hostTcpPort = hostTcpPort_;
    pxOverrides_.hotspotActive = hotspotActive_;
    pxOverrides_.hotspotIp = hotspotIp_;
    pxOverrides_.btAvailable = btAvailable_;  // #35: Android-only home button
    pxOverrides_.btDevices = joinBt_;
    // While the cold-scene veil covers the screen the previous scene is still
    // drawn (its cache is warm, so this is cheap); route the px renderer to it
    // via sceneOverride. The Join screen keeps its own local tag (#24). The
    // splash pre-warm draws each cold scene through the same seam (prewarmTag).
    if (prewarmTag) {
        pxOverrides_.sceneOverride = prewarmTag;
    } else if (joinOpen_ && drawnScene_ == Scene::Home) {
        pxOverrides_.sceneOverride = "join";
        pxOverrides_.joinText = joinText_;
        pxOverrides_.joinFocus = joinFocus_;
        pxOverrides_.tables = joinTables_;  // #33: discovered LAN tables
    } else {
        pxOverrides_.tables.clear();
        if (mpOpen_ && drawnScene_ == Scene::Home)
            pxOverrides_.sceneOverride = "multi";
        else if (drawnScene_ != state_.scene())
            pxOverrides_.sceneOverride = sceneName(drawnScene_);
    }
    pxOverrides_.settingsScroll = pxScroll_;
    pxOverrides_.focusName = pxFocusName_;
    pxOverrides_.music = pxMusic_;
    pxOverrides_.sfx = pxSfx_;
    pxOverrides_.fade = fade_;
    pxOverrides_.particles = fx_.particles();  // #47
    pxOverrides_.tenFlash = tenFlash_;
    if (!winnerId_.empty()) {  // Phase 8
        pxOverrides_.highlightId = winnerId_;
        pxOverrides_.highlightGlow = highlightValue(winnerClock_, winnerSpan_);
    }
    const std::string& toast = !localToast_.empty() ? localToast_ : state_.toast();
    pxOverrides_.toast = toast;
    pxOverrides_.toastShow = toastTimer_ > 0.0f
                                 ? std::clamp(toastTimer_ / 0.4f, 0.0f, 1.0f)
                                 : 0.0f;

    if (drawnScene_ == Scene::Gameplay) {
        // Settled table + live tweens = the full card pose list (#18). Cards
        // currently tweening replace their settled pose; newly dealt cards
        // that have already left the hand are appended.
        std::vector<Pose> poses = tablePoses(state_);
        for (Pose& pose : poses)
            if (const auto tween = timeline_.pose(pose.id)) pose = *tween;
        for (const Pose& tween : timeline_.poses()) {
            bool found = false;
            for (const Pose& pose : poses)
                if (pose.id == tween.id) { found = true; break; }
            if (!found) poses.push_back(tween);
        }
        for (const Pose& pose : poses)
            pxOverrides_.poses.push_back({pose.id, pose.x, pose.y, pose.width,
                                          pose.height, pose.rotation, pose.faceDown,
                                          pose.flipScale, pose.scale});  // #47 flip, deal-pile scale
    } else if (drawnScene_ == Scene::Settings ||
               (prewarmTag && std::strcmp(prewarmTag, "settings") == 0)) {
        if (pxFocusName_ < 0) pxNames_ = state_.settings().playerNames;
        pxOverrides_.names = pxNames_;
    }

    pxUi_.draw(toPxState(state_, pxOverrides_), {p.pos.x, p.pos.y}, p.down);

    // Under the cold-scene veil the old scene's hit rects are still laid out;
    // swallow taps so the covered screen cannot be operated while hidden. The
    // splash pre-warm draws are never interactive.
    if (!coverActive_ && fade_ <= 0.0f && !prewarmTag) handlePxInput(p);
}

void App::handlePxInput(const Pointer& p) {
    // #24: the Join screen is local UI. It owns input completely while open.
    if (joinOpen_) {
        for (const auto& hit : pxUi_.hits) {
            if (!hit.enabled || !p.pressed || !CheckCollisionPointRec(p.pos, hit.r)) continue;
            if (hit.id == "join-field") {
                joinFocus_ = true;
#ifdef PLATFORM_ANDROID
                nepali::rl::android::showSoftKeyboard(true, true);
#endif
            }
            else if (hit.id == "join-clear") joinText_.clear();
            else if (hit.id == "join-paste") pasteJoinText();
            else if (hit.id == "btn-join-scan") scanJoinQr();
            else if (hit.id.rfind("join-table-", 0) == 0 && hit.index >= 0 &&
                     hit.index < static_cast<int>(joinTables_.size())) {
                // #33: tap a discovered table and join host:port directly.
                connectToTable(joinTables_[hit.index].host, joinTables_[hit.index].port);
            }
            else if (hit.id == "btn-join-back") { joinOpen_ = false; joinFocus_ = false; }
            else if (hit.id == "btn-join-connect") connectToHost();
#ifdef PLATFORM_ANDROID
            else if (hit.id.rfind("join-bt-", 0) == 0 && hit.index >= 0 &&
                     hit.index < static_cast<int>(joinBt_.size()))
                joinBluetooth(joinBt_[hit.index].host);
#endif
            break;
        }
        // Keep focus for the field and its edit controls; tapping elsewhere
        // lets update() dismiss the Android keyboard on its next frame.
        if (p.pressed) {
            bool onJoinInput = false;
            for (const auto& hit : pxUi_.hits) {
                if (hit.enabled &&
                    (hit.id == "join-field" || hit.id == "join-clear" ||
                     hit.id == "join-paste") &&
                    CheckCollisionPointRec(p.pos, hit.r)) {
                    onJoinInput = true;
                    break;
                }
            }
            if (!onJoinInput) joinFocus_ = false;
        }
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {
            connectToHost();
            return;
        }
        if (joinFocus_) {
            if (IsKeyPressed(KEY_BACKSPACE) && !joinText_.empty()) joinText_.pop_back();
            int cp = 0;
            while ((cp = nextTypedChar()) != 0) {
                if (cp == '\b') { if (!joinText_.empty()) joinText_.pop_back(); continue; }
                if (cp == '\n' || cp == '\r') { connectToHost(); break; }
                if (cp >= 32 && cp < 127 && joinText_.size() < 40)
                    joinText_.push_back(static_cast<char>(cp));
            }
        } else {
            while (nextTypedChar() != 0) {}  // discard stray characters while unfocused
        }
        return;
    }

    const bool gameplay = state_.scene() == Scene::Gameplay;
    const bool myTurn = gameplay && state_.phase() == Phase::Playing &&
                        state_.turn() == state_.mySeat();
    const bool canAct = myTurn && !state_.uiBusy() && state_.connected();
    PxHitContext ctx{state_, p, leaving_, confirmLeave_, logOpen_, pxFocusName_,
                     pxScroll_, pxMusic_, pxSfx_, pxSlider_, pxNames_, canAct,
                     [this](const std::string& s) { showToast(s); },
                     [this](const char* name) {
                         soundBank().play(name,
                             static_cast<float>(state_.settings().sfx) * 0.6f);
                     },
                     &resetConfirm_, &resumeOpen_, &mpOpen_, &tutorial_};
    const auto emit = [this](const nlohmann::json& msg) { this->send(msg); };

    // Tutorial: while it is open it owns all input (pointer, Enter/arrows, Esc),
    // so the menu underneath cannot be pressed through it.
    if (tutorial_.open) {
        if (state_.scene() != Scene::Home && state_.scene() != Scene::HowTo) {
            tutorial_.open = false;
        } else {
            const auto press = [&](const char* id) {
                px::HitRect h;
                h.id = id;
                h.enabled = true;
                activatePxHit(h, ctx, emit);
            };
            if (actions_.confirm || actions_.right) press("btn-tut-next");
            else if (actions_.left) press("btn-tut-back");
            else if (actions_.cancel) press("btn-tut-skip");
            else if (p.pressed) {
                for (const auto& hit : pxUi_.hits) {
                    if (!hit.enabled || hit.id.rfind("btn-tut-", 0) != 0 ||
                        !CheckCollisionPointRec(p.pos, hit.r)) continue;
                    handlePxHit(hit, ctx, emit);
                    break;
                }
            }
            if (tutorial_.seen) saveTutorialFlag();
            return;
        }
    }

    // Home: the Continue / New game modal owns input while it is open, so the
    // menu buttons underneath cannot be pressed through it.
    if (resumeOpen_) {
        if (state_.scene() != Scene::Home) {
            resumeOpen_ = false;
        } else {
            for (const auto& hit : pxUi_.hits) {
                if (!hit.enabled || !p.pressed || hit.id.rfind("btn-resume-", 0) != 0 ||
                    !CheckCollisionPointRec(p.pos, hit.r)) continue;
                handlePxHit(hit, ctx, emit);
                break;
            }
            return;
        }
    }

    // #19: while the log is open it owns input — card/fan hits underneath must
    // not play a card, and the wheel or a touch drag scrolls the list.
    if (logOpen_) {
        for (const auto& hit : pxUi_.hits)
            if (hit.id == "btn-log-close" && p.pressed &&
                CheckCollisionPointRec(p.pos, hit.r)) {
                handlePxHit(hit, ctx, emit);
                break;
            }
        if (p.pressed) logDragY_ = p.pos.y;
        if (p.down && std::abs(p.pos.y - logDragY_) > 0.01f) {
            logScroll_ -= p.pos.y - logDragY_;
            logDragY_ = p.pos.y;
        }
        logScroll_ -= GetMouseWheelMove() * 42.0f;
        logScroll_ = std::clamp(logScroll_, 0.0f, std::max(0.0f, pxUi_.logScrollMax));  // real range, set by modalLog()
        return;
    }

    // #24: open the local Join screen from Home. No host scene command is sent.
    if (p.pressed && state_.scene() == Scene::Home) {
        for (const auto& hit : pxUi_.hits) {
#ifdef PLATFORM_ANDROID
            if (hit.enabled && hit.id == "btn-bt-host" &&
                CheckCollisionPointRec(p.pos, hit.r)) {
                soundBank().play(SoundKind::UiClick,
                                 static_cast<float>(state_.settings().sfx) * 0.6f);
                // Bluetooth hosting is not enabled yet; keep the code path for later.
                showToast(tr(state_.settings().language, "comingSoon"));
                return;
            }
#endif
            if (hit.enabled && hit.id == "btn-join" &&
                CheckCollisionPointRec(p.pos, hit.r)) {
                soundBank().play(SoundKind::UiClick,
                                 static_cast<float>(state_.settings().sfx) * 0.6f);
                joinOpen_ = true;
                joinFocus_ = true;
                joinText_.clear();
                return;
            }
        }
    }

    bool nameHit = false;
    for (const auto& hit : pxUi_.hits) {
        if (!hit.enabled || hit.id == "card") continue;
        if (p.pressed && hit.id.rfind("name-", 0) == 0 &&
            CheckCollisionPointRec(p.pos, hit.r)) {
            nameHit = true;
#ifdef PLATFORM_ANDROID
            nepali::rl::android::showSoftKeyboard(true);
#endif
        }
        if (p.pressed && (hit.id == "host-copy-ip" || hit.id == "host-copy-url") &&
            CheckCollisionPointRec(p.pos, hit.r)) {
            if (copyHostText(hit.id))
                soundBank().play(SoundKind::UiClick, static_cast<float>(state_.settings().sfx) * 0.6f);
            break;
        }
        if (handlePxHit(hit, ctx, emit) && hit.id != "music" && hit.id != "sfx") break;
    }
    if (p.pressed && !nameHit) pxFocusName_ = -1;

    if (state_.scene() == Scene::Settings) {
        handlePxNameInput(ctx, emit);
        const float maxScroll = pxUi_.settingsScrollMax;
        // Drag-to-scroll (touch or mouse): grab any empty spot inside the list.
        if (p.pressed) {
            scrollDrag_ = false;
            if (CheckCollisionPointRec(p.pos, pxUi_.settingsView)) {
                bool onWidget = false;
                for (const auto& h : pxUi_.hits)
                    if (h.enabled && CheckCollisionPointRec(p.pos, h.r)) { onWidget = true; break; }
                if (!onWidget) { scrollDrag_ = true; scrollDragY_ = p.pos.y; scrollDragFrom_ = pxScroll_; }
            }
        }
        if (!p.down) scrollDrag_ = false;
        if (scrollDrag_) pxScroll_ = scrollDragFrom_ - (p.pos.y - scrollDragY_);
        const float wheel = GetMouseWheelMove();
        if (wheel != 0.0f) pxScroll_ -= wheel * 24.0f;
        pxScroll_ = std::clamp(pxScroll_, 0.0f, maxScroll);
    }

    // #6: keyboard/gamepad navigation across the px widgets (cards use the
    // hand cursor below, exactly as in the legacy client).
    std::vector<const px::HitRect*> nav;
    for (const auto& hit : pxUi_.hits) {
        const bool prevZone = hit.id.size() > 5 && hit.id.compare(hit.id.size() - 5, 5, "-prev") == 0;
        if (hit.enabled && hit.id != "card" && !prevZone) nav.push_back(&hit);
    }
    if (!nav.empty()) {
        std::size_t index = 0;
        bool found = false;
        for (std::size_t i = 0; i < nav.size(); ++i)
            if (pxHitKey(*nav[i]) == pxFocusKey_) { index = i; found = true; break; }
        if (!found) pxFocusKey_ = pxHitKey(*nav.front());
        else if (actions_.left || actions_.right || actions_.up || actions_.down) {
            const px::HitRect& cur = *nav[index];
            if ((cur.id == "music" || cur.id == "sfx") &&
                (actions_.left || actions_.right)) {
                auto& value = cur.id == "music" ? pxMusic_ : pxSfx_;
                const float base = value ? *value
                    : static_cast<float>(cur.id == "music" ? state_.settings().music
                                                           : state_.settings().sfx);
                value = std::clamp(base + (actions_.right ? 0.05f : -0.05f), 0.0f, 1.0f);
                emit({{"type", "set_setting"}, {"key", cur.id}, {"value", *value}});
                soundBank().play(SoundKind::UiToggle,
                                 static_cast<float>(state_.settings().sfx) * 0.6f);
            } else {
                const bool horizontal = actions_.left || actions_.right;
                const bool positive = actions_.right || actions_.down;
                int best = -1;
                float bestScore = std::numeric_limits<float>::max();
                for (std::size_t i = 0; i < nav.size(); ++i) {
                    if (i == index) continue;
                    const float dx = nav[i]->r.x + nav[i]->r.width / 2 -
                                     (cur.r.x + cur.r.width / 2);
                    const float dy = nav[i]->r.y + nav[i]->r.height / 2 -
                                     (cur.r.y + cur.r.height / 2);
                    if (horizontal) {
                        if ((positive && dx <= 0) || (!positive && dx >= 0)) continue;
                    } else if ((positive && dy <= 0) || (!positive && dy >= 0)) continue;
                    const float score = horizontal ? std::abs(dx) + std::abs(dy) * 2.0f
                                                   : std::abs(dy) + std::abs(dx) * 2.0f;
                    if (score < bestScore) { bestScore = score; best = static_cast<int>(i); }
                }
                // Settings: when the next row is scrolled out of view, scroll
                // the list instead of wrapping focus around.
                bool scrolled = false;
                if (!horizontal && state_.scene() == Scene::Settings) {
                    const bool toBack = best >= 0 && nav[static_cast<std::size_t>(best)]->id == "btn-back";
                    const float maxScroll = pxUi_.settingsScrollMax;
                    if ((best < 0 || toBack) && (positive ? pxScroll_ < maxScroll : pxScroll_ > 0.0f)) {
                        pxScroll_ = std::clamp(pxScroll_ + (positive ? 48.0f : -48.0f), 0.0f, maxScroll);
                        scrolled = true;
                    }
                }
                if (!scrolled) {
                    if (best < 0) best = static_cast<int>(
                        (index + (positive ? 1 : nav.size() - 1)) % nav.size());
                    pxFocusKey_ = pxHitKey(*nav[static_cast<std::size_t>(best)]);
                }
            }
        }
        if (actions_.confirm)
            for (const auto& hit : nav)
                if (pxHitKey(*hit) == pxFocusKey_) {
                    if (hit->id == "host-copy-ip" || hit->id == "host-copy-url") {
                        if (copyHostText(hit->id))
                            soundBank().play(SoundKind::UiClick, static_cast<float>(state_.settings().sfx) * 0.6f);
                    } else activatePxHit(*hit, ctx, emit);
                    break;
                }
        if (static_cast<float>(GetTime()) < pxFocusUntil_)
            for (const auto& hit : nav)
                if (pxHitKey(*hit) == pxFocusKey_) {
                    DrawRectangleRoundedLinesEx(
                        {hit->r.x - 4, hit->r.y - 4, hit->r.width + 8, hit->r.height + 8},
                        0.18f, 8, 2, color::cyan);
                    break;
                }
    }

    // #21/#3: rotation-aware card hit testing, drag-to-play and hand cursor.
    const bool interactive = canAct && !state_.roundOverVisible() &&
                             !state_.matchOverVisible() && !confirmLeave_;
    if (interactive) {
        const float pad = p.touch ? 12.0f : 0.0f;
        if (p.pressed) {
            const auto hits = handHits(state_);
            for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
                if (!cardHitTest(*it, p.pos, pad)) continue;
                if (it->playable) draggingCard_ = it->card.id();
                else showToast(tr(state_.settings().language, "mustFollow"));
                break;
            }
        }
        if (!draggingCard_.empty() && p.released) {
            const bool liftedToTable = p.pos.y < 520.0f;
            const bool quickTap = p.dragDistance < 18.0f;
            if (quickTap || liftedToTable) {
                const Card card = Card::fromId(draggingCard_);
                if (card.valid()) send(ClientState::playCard(card));
            }
            draggingCard_.clear();
        }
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
            if (static_cast<float>(GetTime()) < pxFocusUntil_)
                drawCardFocus(selected, color::cyan);
            if (actions_.confirm) {
                send(ClientState::playCard(selected.card));
                draggingCard_.clear();
            }
        }
    } else {
        draggingCard_.clear();
        handCursor_ = -1;
    }

    if (!draggingCard_.empty() && p.down && p.dragging) {
        DrawLineEx(p.start, p.pos, 3.0f, Fade(color::gold, 0.35f));
        const Card card = Card::fromId(draggingCard_);
        if (card.valid())
            pxUi_.drawDragCard("SHDC"[static_cast<int>(card.suit)],
                               static_cast<int>(card.rank), p.pos, 86, 124, -3.0f);
        if (p.pos.y < 520.0f)
            DrawEllipseLines(640, 350, 190, 120, Fade(color::cyan, 0.5f));
    }

    SetCursorIfSupported(MOUSE_CURSOR_ARROW);
    for (const auto& hit : pxUi_.hits) {
        if (!hit.enabled || !CheckCollisionPointRec(p.pos, hit.r)) continue;
        SetCursorIfSupported(hit.id.rfind("name-", 0) == 0 ? MOUSE_CURSOR_IBEAM
                                                    : MOUSE_CURSOR_POINTING_HAND);
        break;
    }
}

}  // namespace rl
}  // namespace nepali