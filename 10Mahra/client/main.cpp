// client/main.cpp — boots the server/UI, or runs the headless simulator (#40).
#include <csignal>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "discovery.hpp"
#include "game_server.hpp"
#include "host_address.hpp"
#include "simulator.hpp"

volatile sig_atomic_t g_running = 1;

namespace {
std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return "";
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}
}  // namespace

int main(int argc, char** argv) {
    int port = 8080;
    int tcpPort = 0;  // #36/#29: opt-in native TCP (length-prefixed JSON)
    int simulateGames = 0;
    int aiDelayMinMs = 250, aiDelayMaxMs = 2000;   // AI thinking time; --ai-delay 0 0 = off
    bool aiDelaySpecified = false;
    std::string htmlPath;  // optional override; default: ui/game.html next to cwd
    std::string snapshotPath = "snapshot.json";  // #15 save/resume file
    std::string statsPath = "stats.json";        // #20 lifetime statistics
    std::string tableName = "10 Mahra";           // #33 LAN discovery label
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--port" && i + 1 < argc) port = std::atoi(argv[++i]);
        else if (std::string(argv[i]) == "--tcp-port" && i + 1 < argc) tcpPort = std::atoi(argv[++i]);
        else if (std::string(argv[i]) == "--html" && i + 1 < argc) htmlPath = argv[++i];
        else if (std::string(argv[i]) == "--table-name" && i + 1 < argc) tableName = argv[++i];
        else if (std::string(argv[i]) == "--snapshot" && i + 1 < argc)
            snapshotPath = argv[++i];
        else if (std::string(argv[i]) == "--stats" && i + 1 < argc)
            statsPath = argv[++i];
        else if (std::string(argv[i]) == "--ai-delay" && i + 2 < argc) {
            aiDelaySpecified = true;
            aiDelayMinMs = std::atoi(argv[++i]);  // e.g. --ai-delay 500 1500
            aiDelayMaxMs = std::atoi(argv[++i]);
        }
        else if (std::string(argv[i]) == "--simulate" && i + 1 < argc)
            simulateGames = std::atoi(argv[++i]);
    }

    if (simulateGames > 0) {
        try {
            const auto stats = nepali::sim::run(simulateGames);
            std::printf("%s\n", nepali::sim::format(stats).c_str());
            return 0;
        } catch (const std::exception& e) {
            std::fprintf(stderr, "simulation failed: %s\n", e.what());
            return 1;
        }
    }

    std::signal(SIGINT, [](int) { g_running = 0; });
    std::signal(SIGTERM, [](int) { g_running = 0; });
#ifndef _WIN32
    std::signal(SIGPIPE, SIG_IGN);  // a closed tab must not kill the server
#endif

    std::string html;
    if (!htmlPath.empty()) {
        html = readFile(htmlPath);
    } else {
        // Prefer the editable UI; fall back to the copy next to the binary.
        html = readFile("ui/game.html");
        if (html.empty()) html = readFile("../ui/game.html");
        if (html.empty()) html = readFile("game.html");
    }
    nepali::GameServer server(port, std::move(html), tcpPort, snapshotPath, statsPath);
    // GameRoom applies NEPALI_AI_DELAY_MS during construction. Keep that value
    // unless the CLI explicitly overrides it; an explicit 0 0 disables pacing.
    if (aiDelaySpecified || !std::getenv("NEPALI_AI_DELAY_MS"))
        server.setAiPacing(aiDelayMinMs, aiDelayMaxMs);

    // #33: advertise the native TCP table so phones can find it without typing
    // an IP. Stops with the server; only public name/port go over UDP.
    nepali::DiscoveryBroadcaster discovery(tableName, tcpPort > 0 ? tcpPort : 0);
    if (tcpPort > 0 && !discovery.start())
        std::fprintf(stderr, "could not start LAN discovery\n");

    std::printf("10 Mahra (दस) C++ server — open http://localhost:%d\n", port);
    if (tcpPort > 0) std::printf("native TCP listening on port %d\n", tcpPort);
    // #12: print the addresses friends can actually reach over Wi-Fi/hotspot.
    for (const auto& a : nepali::hostAddresses())
        std::printf("share http://%s:%d/  [%s]\n", a.address.c_str(), port, a.iface.c_str());
    std::fflush(stdout);
    int rc = server.run();
    std::printf("server stopped\n");
    return rc;
}
