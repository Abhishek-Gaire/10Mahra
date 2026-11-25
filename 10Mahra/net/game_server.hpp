// net/game_server.hpp — HTTP + WebSocket front end for the game.
#pragma once

#include <csignal>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "audio_manager.hpp"
#include "game_core.hpp"
#include "net_util.hpp"
#include "scene_manager.hpp"
#include "settings_store.hpp"

extern volatile sig_atomic_t g_running;  // defined in main.cpp

namespace nepali {

class GameServer {
public:
    GameServer(int port, std::string html);

    int run();  // blocks until SIGINT/SIGTERM

private:
    struct Conn {
        int fd = -1;
        bool ws = false;             // upgraded to WebSocket?
        bool dead = false;
        bool closeAfterFlush = false;  // plain HTTP: respond then close
        std::string inBuf;
        std::string outBuf;
        int seat = -1;               // #25: -1 = spectator / not joined yet
    };

    bool setupListen();
    void acceptNew();
    void onReadable(Conn& c);
    void flush(Conn& c);
    void closeConn(Conn& c);

    void handleHttp(Conn& c, const std::string& request);
    void handleWsData(Conn& c);
    void respond(Conn& c, const std::string& status, const std::string& type,
                 const std::string& body);

    void broadcast(const nlohmann::json& msg);
    void sendJson(Conn& c, const nlohmann::json& msg);
    void sendToSeat(int seat, const nlohmann::json& msg);
    void sendEvent(const nlohmann::json& ev);  // #25: private deals vs public events
    void onClientMessage(Conn& sender, const std::string& text);
    void releaseSeat(Conn& c);                 // #25: AI takes over on disconnect

    nlohmann::json settingsEvent() const;
    nlohmann::json welcomeEvent(int seat) const;
    nlohmann::json seatsEvent() const;

    int port_;
    std::string html_;
    int listenFd_ = -1;
    std::vector<Conn> conns_;
    bool seatsDirty_ = false;  // broadcast a `seats` update on the next tick

    SettingsStore store_;
    AudioManager audio_;
    SceneManager scenes_;
    GameSession session_;
};

}  // namespace nepali
