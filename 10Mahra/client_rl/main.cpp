// client_rl/main.cpp — #28: native raylib client entry point.
//
// Remote play: start the server with `./nepali_card_game --tcp-port 8081` and
// run `./nepali_rl_client --host <ip> --port 8081`.
// Solo play:   run `./nepali_rl_client --local` — an in-process GameRoom over
//              loopback speaks the exact same framed JSON as the TCP host.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#ifdef PLATFORM_ANDROID
#include <android_native_app_glue.h>

// Exported by raylib's Android platform (rcore_android.c).
extern "C" struct android_app* GetAndroidApp(void);
#endif

#include "app.hpp"
#include "text_atlas.hpp"

using nepali::rl::textAtlas;

namespace {

#ifdef PLATFORM_ANDROID
// raylib only learns the display size at APP_CMD_INIT_WINDOW (inside
// InitWindow), but InitWindow's width/height decide the screen aspect. Ask the
// Activity for its real display metrics first so the screen matches the panel
// instead of being letterboxed to 16:9 (#22/#30).
bool androidDisplaySize(int& width, int& height) {
    struct android_app* app = GetAndroidApp();
    if (!app || !app->activity || !app->activity->vm || !app->activity->clazz)
        return false;
    JavaVM* vm = app->activity->vm;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return false;
        attached = true;
    }
    const bool ok = [&]() -> bool {
        jclass activityClass = env->GetObjectClass(app->activity->clazz);
        jmethodID getWm = env->GetMethodID(activityClass, "getWindowManager",
                                           "()Landroid/view/WindowManager;");
        if (!getWm) { env->DeleteLocalRef(activityClass); return false; }
        jobject wm = env->CallObjectMethod(app->activity->clazz, getWm);
        env->DeleteLocalRef(activityClass);
        if (!wm) return false;
        jclass wmClass = env->FindClass("android/view/WindowManager");
        jmethodID getDisplay = env->GetMethodID(wmClass, "getDefaultDisplay",
                                                "()Landroid/view/Display;");
        jobject display = env->CallObjectMethod(wm, getDisplay);
        env->DeleteLocalRef(wm);
        env->DeleteLocalRef(wmClass);
        if (!display) return false;
        jclass displayClass = env->FindClass("android/view/Display");
        jmethodID getWidth = env->GetMethodID(displayClass, "getWidth", "()I");
        jmethodID getHeight = env->GetMethodID(displayClass, "getHeight", "()I");
        const int w = env->CallIntMethod(display, getWidth);
        const int h = env->CallIntMethod(display, getHeight);
        env->DeleteLocalRef(display);
        env->DeleteLocalRef(displayClass);
        if (w <= 0 || h <= 0) return false;
        width = w;
        height = h;
        return true;
    }();
    if (attached) vm->DetachCurrentThread();
    return ok;
}
#endif

void usage() {
    std::printf(
        "10 Mahra raylib client (#28)\n"
        "  --host HOST     host address (default 127.0.0.1)\n"
        "  --port N        native TCP port (default 8081)\n"
        "  --local         run an in-process host (single player)\n"
        "  --verbose       trace sent commands and applied events on stderr\n"
        "  --atlas PATH    pre-rendered Devanagari text atlas PNG (#38)\n"
        "                  (default: client_rl/assets/text_atlas.png)\n"
        "  --font PATH     TTF to use instead of raylib's default font\n"
        "                  (Devanagari needs a font that covers U+0900..U+097F)\n"
        "  --width N --height N   initial window size (default 1280x720)\n"
        "  --help          show this text\n");
}

}  // namespace

int main(int argc, char** argv) {
    nepali::rl::App::Options options;
#ifdef PLATFORM_ANDROID
    // #30: the APK has no command line. Until the lobby/host screens (#12,
    // #23, #32) land, the phone runs the in-process host: a full solo game
    // with three AI seats, speaking the same framed JSON as remote play.
    options.local = true;
    int displayW = 0, displayH = 0;
    if (androidDisplaySize(displayW, displayH)) {
        // Keep the design height; only widen the canvas to the panel's aspect.
        options.windowHeight = 720;
        options.windowWidth = std::clamp(
            static_cast<int>(std::lround(720.0 * displayW / displayH)), 1280, 2560);
    }
#endif
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto next = [&]() -> std::string {
            return (i + 1 < argc) ? argv[++i] : std::string();
        };
        if (arg == "--host") options.host = next();
        else if (arg == "--port") options.port = std::atoi(next().c_str());
        else if (arg == "--local") options.local = true;
        else if (arg == "--verbose") options.verbose = true;
        else if (arg == "--font") options.fontPath = next();
        else if (arg == "--atlas") textAtlas().setPath(next());
        else if (arg == "--width") options.windowWidth = std::atoi(next().c_str());
        else if (arg == "--height") options.windowHeight = std::atoi(next().c_str());
        else if (arg == "--help" || arg == "-h") { usage(); return 0; }
        else {
            std::fprintf(stderr, "unknown option: %s\n", arg.c_str());
            usage();
            return 2;
        }
    }
    if (options.port < 1 || options.port > 65535) {
        std::fprintf(stderr, "invalid port\n");
        return 2;
    }
    return nepali::rl::App(options).run();
}
