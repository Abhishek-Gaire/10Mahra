// net/game_server.hpp — HTTP + WebSocket adapter for the game (#36).
//
// This class is the WebSocket Transport implementation. It owns sockets and
// frames only; all game/seat/privacy logic lives in GameRoom, so TCP and the
// Bluetooth relay share exactly the same host code.
#pragma once

#include <chrono>
#include <csignal>
#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "game_room.hpp"
#include "tcp_transport.hpp"
#include "transport.hpp"

extern volatile sig_atomic_t g_running;  // defined in main.cpp

namespace nepali {

class GameServer : public Transport {
public:
    // AI thinking-time range in ms (see GameRoom::setAiPacing); 0 = off.
    void setAiPacing(int minMs, int maxMs) { room_.setAiPacing(minMs, maxMs); }

    GameServer(int port, std::string html, int tcpPort = 0,
               std::string snapshotPath = "snapshot.json",
               std::string statsPath = "stats.json");

    int run();  // blocks until SIGINT/SIGTERM

    // Transport: send/broadcast JSON to WebSocket peers (and TCP peers via
    // the optional native transport). GameRoom calls these during pump().
    bool send(PeerId peer, const nlohmann::json& msg) override;
    void broadcast(const nlohmann::json& msg) override;
    void close(PeerId peer) override;

private:
    struct Conn {
        sock::handle fd = sock::invalid;
        bool ws = false;                    // upgraded to WebSocket?
        bool dead = false;
        bool closeAfterFlush = false;       // plain HTTP: respond then close
        std::string inBuf;
        std::string outBuf;
        PeerId peer = kInvalidPeer;
        std::chrono::steady_clock::time_point lastPong =
            std::chrono::steady_clock::now();
    };

    bool setupListen();
    void acceptNew();
    void onReadable(Conn& c);
    void flush(Conn& c);
    void closeConn(Conn& c);

    void handleHttp(Conn& c, const std::string& request);
    void handleWsData(Conn& c);
    void respond(Conn& c, const std::string& status, const std::string& type,
                 const std::string& body, bool cacheable = false);

    PeerId nextPeerId_ = 1;
    int port_;
    std::string html_;
    sock::handle listenFd_ = sock::invalid;
    std::vector<Conn> conns_;
    int tcpPort_ = 0;
    std::unique_ptr<TcpTransport> tcp_;
    GameRoom room_;
};

}  // namespace nepali
