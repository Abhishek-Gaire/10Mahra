// client_rl/main.cpp — #28: native raylib client entry point.
//
// Remote play: start the server with `./nepali_card_game --tcp-port 8081` and
// run `./nepali_rl_client --host <ip> --port 8081`.
// Solo play:   run `./nepali_rl_client --local` — an in-process GameRoom over
//              loopback speaks the exact same framed JSON as the TCP host.
#include <cstdio>
#include <cstdlib>
#include <string>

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
