// client_rl/main.cpp — #28: native raylib client entry point.
//
// Remote play: start the server with `./nepali_card_game --tcp-port 8081` and
// run `./nepali_rl_client --host <ip> --port 8081`.
// Solo play:   run `./nepali_rl_client --local` — an in-process GameRoom over
//              loopback speaks the exact same framed JSON as the TCP host.
#include <cstdio>
#include <cstdlib>
#include <string>

#ifdef PLATFORM_ANDROID
#include <algorithm>  // std::clamp, std::lround for the display-size branch
#include <cmath>

#include "android_jni.hpp"
#endif

#include "app.hpp"
#include "text_atlas.hpp"

using nepali::rl::textAtlas;

namespace {

void usage() {
    std::printf(
        "10 Mahra raylib client (#28)\n"
        "  --host HOST     host address (default 127.0.0.1)\n"
        "  --port N        native TCP port (default 8081)\n"
        "  --local         run an in-process host (single player)\n"
        "  --verbose       trace sent commands and applied events on stderr\n"
        "  --px-ui         use the pixel-faithful UI port (P2+; opt-in)\n"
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
    options.pxUi = true;   // P4: the phone ships the pixel-faithful UI
    int displayW = 0, displayH = 0;
    if (nepali::rl::android::displaySize(displayW, displayH)) {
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
        else if (arg == "--px-ui") options.pxUi = true;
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
