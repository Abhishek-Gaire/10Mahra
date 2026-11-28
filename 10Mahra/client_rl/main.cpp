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
        "  --http-port N   browser join port shown in the Home QR (default 8080)\n"
        "  --local         run an in-process host (single player)\n"
        "  --verbose       trace sent commands and applied events on stderr\n"
        "  --atlas PATH    pre-rendered Devanagari text atlas PNG (#38)\n"
        "                  (default: client_rl/assets/text_atlas.png)\n"
        "  --width N --height N   initial window size (default 1280x720)\n"
        "  --help          show this text\n");
}

}  // namespace

int main(int argc, char** argv) {
    nepali::rl::App::Options options;
#ifdef PLATFORM_ANDROID
    // #30: the APK has no command line, so the phone starts in the in-process
    // host (a solo game with three AI seats) speaking the same framed JSON as
    // remote play. The #23 lobby shows its seat cards; host IP/QR (#12),
    // join-by-IP/code (#24) and the host service (#31/#32) are wired in-app.
    options.local = true;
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
        else if (arg == "--http-port") options.httpPort = std::atoi(next().c_str());
        else if (arg == "--local") options.local = true;
        else if (arg == "--verbose") options.verbose = true;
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
    if (options.port < 1 || options.port > 65535 ||
        options.httpPort < 1 || options.httpPort > 65535) {
        std::fprintf(stderr, "invalid port\n");
        return 2;
    }
    return nepali::rl::App(options).run();
}
