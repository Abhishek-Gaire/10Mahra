// client/tcp_client_main.cpp — tiny console native client (#29).
//
// Connects to a host running `--tcp-port N`, prints every event it receives and
// sends one JSON message per stdin line. Useful for testing the native link
// without the (future) raylib UI. Example:
//
//   ./build/nepali_card_game --tcp-port 9000
//   ./build/nepali_tcp_client --port 9000
//   {"type":"start_game"}
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>

#include <nlohmann/json.hpp>

#include "client_transport.hpp"

namespace {
std::atomic<bool> g_running{true};
}

int main(int argc, char** argv) {
    using namespace nepali;

    std::string host = "127.0.0.1";
    int port = 9000;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if ((arg == "--host" || arg == "--port") && i + 1 < argc) {
            if (arg == "--host") host = argv[++i];
            else port = std::atoi(argv[++i]);
        } else if (arg == "--help") {
            std::printf("Usage: nepali_tcp_client [--host 127.0.0.1] [--port 9000]\n"
                        "Type one JSON message per line, e.g. {\"type\":\"start_game\"}\n");
            return 0;
        }
    }

    std::signal(SIGINT, [](int) { g_running.store(false); });
    std::signal(SIGTERM, [](int) { g_running.store(false); });
#ifndef _WIN32
    std::signal(SIGPIPE, SIG_IGN);
#endif

    ClientTransport client(host, port);
    if (!client.start()) {
        std::fprintf(stderr, "could not start the network thread\n");
        return 1;
    }

    std::printf("connecting to %s:%d ...\n", host.c_str(), port);
    for (int i = 0; i < 200 && !client.connected() && g_running.load(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    if (!client.connected()) {
        std::fprintf(stderr, "could not connect (is the host running --tcp-port %d?)\n", port);
        client.stop();
        return 1;
    }
    std::printf("connected. type JSON messages, one per line (Ctrl-C to quit).\n");

    // Reading stdin in its own thread keeps the event loop responsive while
    // the user is typing. EOF (e.g. piped input) just stops sending — keep
    // printing server events until Ctrl-C or a disconnect. Detached on exit.
    std::thread reader([&] {
        std::string line;
        while (g_running.load() && std::getline(std::cin, line)) {
            if (line.empty()) continue;
            try {
                const nlohmann::json msg = nlohmann::json::parse(line);
                if (!client.send(msg)) std::printf("! send failed (not connected)\n");
            } catch (const std::exception&) {
                std::printf("! invalid JSON, ignored\n");
            }
        }
    });

    while (g_running.load()) {
        for (const auto& event : client.drainEvents()) {
            switch (event.kind) {
                case TransportEventKind::Connected:
                    std::printf("[connected]\n");
                    break;
                case TransportEventKind::Message:
                    std::printf("< %s\n", event.text.c_str());
                    break;
                case TransportEventKind::Disconnected:
                    std::printf("[host disconnected]\n");
                    g_running.store(false);
                    break;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }

    client.stop();
    reader.detach();
    std::printf("client stopped\n");
    return 0;
}
