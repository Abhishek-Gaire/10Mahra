// net/game_server.cpp
#include "game_server.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>

#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#if __has_include("embedded_ui.h")
#include "embedded_ui.h"  // optional single-binary UI (tools/embed_html.py)
#endif

namespace nepali {

GameServer::GameServer(int port, std::string html)
    : port_(port), html_(std::move(html)), store_("settings.json"),
      scenes_([this](const nlohmann::json& j) { broadcast(j); }) {
    store_.load();
    audio_.applySettings(store_.get());
    if (html_.empty()) {
#if __has_include("embedded_ui.h")
        html_ = kEmbeddedUiHtml;
#endif
    }
    if (html_.empty()) {
        html_ = "<!DOCTYPE html><html><body style='background:#111;color:#F5DEB3;"
                "font-family:sans-serif;padding:2em'><h2>UI not found</h2>"
                "<p>Put <b>ui/game.html</b> next to the binary (or run "
                "<b>tools/embed_html.py</b> before building).</p></body></html>";
    }
}

bool GameServer::setupListen() {
    listenFd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listenFd_ < 0) return false;
    int one = 1;
    ::setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(static_cast<uint16_t>(port_));
    if (::bind(listenFd_, reinterpret_cast<sockaddr*>(&addr), sizeof addr) < 0) return false;
    if (::listen(listenFd_, 16) < 0) return false;

    int flags = ::fcntl(listenFd_, F_GETFL, 0);
    ::fcntl(listenFd_, F_SETFL, flags | O_NONBLOCK);
    return true;
}

void GameServer::acceptNew() {
    while (true) {
        int fd = ::accept(listenFd_, nullptr, nullptr);
        if (fd < 0) return;
        int flags = ::fcntl(fd, F_GETFL, 0);
        ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        conns_.push_back(Conn{fd, false, false, false, "", "", -1});
    }
}

void GameServer::closeConn(Conn& c) {
    releaseSeat(c);   // #25: the AI takes over a disconnected player's seat
    if (c.fd >= 0) {
        ::close(c.fd);
        c.fd = -1;
    }
    c.dead = true;
}

void GameServer::flush(Conn& c) {
    while (!c.outBuf.empty()) {
        ssize_t n = ::send(c.fd, c.outBuf.data(), c.outBuf.size(), MSG_NOSIGNAL);
        if (n > 0) {
            c.outBuf.erase(0, static_cast<size_t>(n));
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;  // select() will retry
        if (n < 0 && errno == EINTR) continue;
        closeConn(c);
        return;
    }
}

void GameServer::onReadable(Conn& c) {
    char buf[4096];
    while (true) {
        ssize_t n = ::recv(c.fd, buf, sizeof buf, 0);
        if (n > 0) { c.inBuf.append(buf, static_cast<size_t>(n)); continue; }
        if (n == 0) { closeConn(c); return; }
        if (errno == EAGAIN || errno == EWOULDBLOCK) break;
        if (errno == EINTR) continue;
        closeConn(c);
        return;
    }

    if (!c.ws) {
        size_t pos = c.inBuf.find("\r\n\r\n");
        if (pos == std::string::npos) {
            if (c.inBuf.size() > 16 * 1024) closeConn(c);  // request-size guard
            return;
        }
        std::string request = c.inBuf.substr(0, pos + 4);
        c.inBuf.erase(0, pos + 4);
        handleHttp(c, request);
        return;
    }
    handleWsData(c);
}

void GameServer::handleHttp(Conn& c, const std::string& request) {
    // Request line: "GET /path HTTP/1.1"
    size_t sp1 = request.find(' ');
    size_t sp2 = request.find(' ', sp1 + 1);
    if (sp1 == std::string::npos || sp2 == std::string::npos) { closeConn(c); return; }
    std::string method = request.substr(0, sp1);
    std::string path = request.substr(sp1 + 1, sp2 - sp1 - 1);
    std::string headers = request.substr(sp2 + 1);

    std::string lower = headers;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });

    // ---- WebSocket upgrade ------------------------------------------
    if (lower.find("upgrade: websocket") != std::string::npos) {
        size_t keyPos = lower.find("sec-websocket-key:");
        if (keyPos == std::string::npos) { closeConn(c); return; }
        size_t vstart = headers.find_first_not_of(' ', keyPos + 18);
        size_t vend = headers.find("\r\n", vstart);
        if (vstart == std::string::npos) { closeConn(c); return; }
        if (vend == std::string::npos) vend = headers.size();
        std::string key = headers.substr(vstart, vend - vstart);

        // A game that is no longer active cannot be presented to a fresh
        // client (there is no hand/modal state to restore), so normalize the
        // table back to Home for everyone. Do this while `c.ws` is still
        // false: the new connection must receive `welcome` as its first event,
        // never the transition broadcasts meant for the other clients.
        const bool gameActive = (session_.phase() == Phase::TrumpSelection ||
                                 session_.phase() == Phase::Playing);
        if (!gameActive && scenes_.current() == "gameplay")
            scenes_.loadScene("home");

        std::string resp =
            "HTTP/1.1 101 Switching Protocols\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            "Sec-WebSocket-Accept: " + websocketAcceptKey(key) + "\r\n\r\n";
        c.outBuf += resp;
        c.ws = true;
        flush(c);
        if (c.dead) return;

        // #25: auto-seat the first arrivals so single-player keeps working;
        // extra clients become spectators until they send `join {seat}`.
        if (c.seat < 0) {
            bool taken[4] = {false, false, false, false};
            for (const auto& o : conns_)
                if (&o != &c && o.ws && !o.dead && o.seat >= 0) taken[o.seat] = true;
            for (int s = 0; s < 4; ++s)
                if (!taken[s]) { c.seat = s; break; }
            if (c.seat >= 0) {
                auto hs = session_.humanSeats();
                hs[c.seat] = true;
                session_.setHumanSeats(hs);
            }
        }

        sendJson(c, welcomeEvent(c.seat));
        // A client that reconnects mid-round gets *its own* hand back (#25),
        // never another seat's. During the trump pause this is the 5-card
        // deal; once play has begun it is the full 13-card deal.
        if (gameActive && c.seat >= 0)
            sendJson(c, session_.dealPartEvent(c.seat));
        // The client may have coalesced its first frame into the handshake
        // packet; process anything already buffered instead of waiting for
        // the next readable event.
        if (!c.dead && !c.inBuf.empty()) handleWsData(c);
        return;
    }

    // ---- Plain HTTP -------------------------------------------------
    if (method != "GET") { respond(c, "405 Method Not Allowed", "text/plain", "GET only"); return; }
    if (path == "/health") { respond(c, "200 OK", "application/json", "{\"ok\":true}"); return; }
    if (path == "/favicon.ico") { respond(c, "204 No Content", "text/plain", ""); return; }
    if (path == "/" || path == "/index.html" || path == "/game.html") {
        respond(c, "200 OK", "text/html; charset=utf-8", html_);
        return;
    }
    respond(c, "404 Not Found", "text/plain", "not found");
}

void GameServer::respond(Conn& c, const std::string& status, const std::string& type,
                         const std::string& body) {
    c.outBuf += "HTTP/1.1 " + status + "\r\n"
                "Content-Type: " + type + "\r\n"
                "Content-Length: " + std::to_string(body.size()) + "\r\n"
                "Cache-Control: no-store\r\n"
                "Connection: close\r\n\r\n" + body;
    flush(c);
    c.closeAfterFlush = true;
}

void GameServer::handleWsData(Conn& c) {
    while (true) {
        WsFrame frame;
        WsFrameStatus st = decodeWsFrame(c.inBuf, frame);
        if (st == WsFrameStatus::NeedMore) return;
        if (st == WsFrameStatus::Error) { closeConn(c); return; }

        switch (frame.opcode) {
            case 0x1:  // text
                onClientMessage(c, frame.payload);
                if (c.dead) return;
                break;
            case 0x8: {  // close: echo a close frame, then drop
                std::string closeFrame;
                closeFrame.push_back(static_cast<char>(0x88));
                closeFrame.push_back(static_cast<char>(0x02));
                closeFrame.push_back(static_cast<char>(0x03));  // code 1000
                closeFrame.push_back(static_cast<char>(0xE8));
                c.outBuf += closeFrame;
                flush(c);
                closeConn(c);
                return;
            }
            case 0x9: {  // ping -> pong
                std::string pong;
                pong.push_back(static_cast<char>(0x8A));
                if (frame.payload.size() < 126) {
                    pong.push_back(static_cast<char>(frame.payload.size()));
                } else {
                    pong.push_back(static_cast<char>(126));
                    pong.push_back(static_cast<char>(frame.payload.size() >> 8));
                    pong.push_back(static_cast<char>(frame.payload.size() & 0xFF));
                }
                pong += frame.payload;
                c.outBuf += pong;
                flush(c);
                if (c.dead) return;
                break;
            }
            case 0xA:  // pong: ignore
                break;
            default:
                closeConn(c);
                return;
        }
    }
}

void GameServer::broadcast(const nlohmann::json& msg) {
    std::string payload = msg.dump();
    for (auto& c : conns_) {
        if (c.ws && !c.dead) {
            appendWsTextFrame(c.outBuf, payload);
            flush(c);
        }
    }
}

void GameServer::sendJson(Conn& c, const nlohmann::json& msg) {
    if (c.dead) return;
    appendWsTextFrame(c.outBuf, msg.dump());
    flush(c);
}

// #25: private messages go only to the client bound to that seat.
void GameServer::sendToSeat(int seat, const nlohmann::json& msg) {
    if (seat < 0) return;             // spectators get no hands
    std::string payload = msg.dump();
    for (auto& c : conns_) {
        if (c.ws && !c.dead && c.seat == seat) {
            appendWsTextFrame(c.outBuf, payload);
            flush(c);
        }
    }
}

// #25: deal_part carries the recipient seat; everything else is public.
void GameServer::sendEvent(const nlohmann::json& ev) {
    if (ev.value("type", "") == "deal_part")
        sendToSeat(ev.value("seat", -1), ev);
    else
        broadcast(ev);
}

void GameServer::releaseSeat(Conn& c) {
    if (c.seat < 0) return;
    auto hs = session_.humanSeats();
    hs[c.seat] = false;               // AI takes over until someone rejoins
    session_.setHumanSeats(hs);
    c.seat = -1;
    seatsDirty_ = true;
}

nlohmann::json GameServer::settingsEvent() const {
    return {{"type", "settings"}, {"settings", store_.get().toJson()}};
}

nlohmann::json GameServer::welcomeEvent(int seat) const {
    return {{"type", "welcome"}, {"scene", scenes_.current()}, {"seat", seat},
            {"settings", store_.get().toJson()}};
}

nlohmann::json GameServer::seatsEvent() const {
    std::array<bool, 4> taken{};       // false, false, false, false
    for (const auto& c : conns_)
        if (c.ws && !c.dead && c.seat >= 0) taken[c.seat] = true;
    return {{"type", "seats"}, {"seats", taken}};
}

void GameServer::onClientMessage(Conn& sender, const std::string& text) {
    nlohmann::json msg;
    try {
        msg = nlohmann::json::parse(text);
    } catch (const std::exception&) {
        return;  // malformed input: ignore, never crash
    }
    if (!msg.is_object()) return;
    std::string type = msg.value("type", std::string());

    if (type == "start_game") {
        std::vector<nlohmann::json> events;
        session_.newGame(events);                  // dealer=East, round 1
        scenes_.loadScene("gameplay");
        for (const auto& ev : events) sendEvent(ev);
    } else if (type == "next_round") {
        // Every round is independent; only the dealer carries over.
        if (session_.phase() == Phase::RoundOver) {
            std::vector<nlohmann::json> events;
            session_.startRound(events);           // same dealer on tie, rotated on win
            for (const auto& ev : events) sendEvent(ev);
        }
    } else if (type == "join") {
        // #25: claim a seat; the lobby (#23) will send this instead of relying
        // on the auto-seat of the first arrivals.
        const int seat = msg.value("seat", -1);
        if (seat < 0 || seat > 3) {
            sendJson(sender, {{"type", "error"}, {"message", "Invalid seat."}});
            return;
        }
        for (const auto& c : conns_) {
            if (&c != &sender && c.ws && !c.dead && c.seat == seat) {
                sendJson(sender, {{"type", "error"}, {"message", "That seat is taken."}});
                return;
            }
        }
        releaseSeat(sender);
        sender.seat = seat;
        auto hs = session_.humanSeats();
        hs[seat] = true;
        session_.setHumanSeats(hs);
        sendJson(sender, {{"type", "joined"}, {"seat", seat}});
        const bool active = session_.phase() == Phase::TrumpSelection ||
                            session_.phase() == Phase::Playing;
        if (active) sendToSeat(seat, session_.dealPartEvent(seat));
        seatsDirty_ = true;
    } else if (type == "pick_trump") {
        // #25: a client may only act for its own seat.
        if (sender.seat < 0 || sender.seat != session_.picker()) {
            sendJson(sender, {{"type", "error"},
                              {"message", "It is not your seat to pick trump."}});
            return;
        }
        std::string s = msg.value("suit", std::string());
        nepali::Suit suit;
        std::vector<nlohmann::json> events;
        auto result = GameSession::PickResult::InvalidSuit;
        if (s.size() == 1 && suitFromChar(s[0], suit))
            result = session_.pickTrump(sender.seat, suit, events);
        if (result == GameSession::PickResult::Ok) {
            for (const auto& ev : events) sendEvent(ev);
        } else {
            sendJson(sender, {{"type", "error"},
                              {"message", result == GameSession::PickResult::NotSelecting
                                   ? "It is not your turn to pick trump."
                                   : "Invalid suit — use S, H, D or C."}});
        }
    } else if (type == "play_card") {
        if (sender.seat < 0 || sender.seat != session_.turn()) {
            sendJson(sender, {{"type", "error"}, {"message", "It is not your turn."}});
            return;
        }
        Card card = Card::fromId(msg.value("card", std::string()));
        std::vector<nlohmann::json> events;
        auto result = session_.playSeatCard(sender.seat, card, events);
        if (result == GameSession::PlayResult::Ok) {
            for (const auto& ev : events) sendEvent(ev);
        } else {
            sendJson(sender, {{"type", "error"},
                              {"message", result == GameSession::PlayResult::NotYourTurn
                                   ? "It is not your turn."
                                   : "You must follow suit if you can."}});
        }
    } else if (type == "goto_scene") {
        std::string scene = msg.value("scene", std::string("home"));
        if (scene != "home" && scene != "settings" && scene != "gameplay") return;
        if (scene != "gameplay") session_.reset();
        scenes_.loadScene(scene);
    } else if (type == "set_setting") {
        // Never trust the client: check types before touching the store.
        std::string key = msg.value("key", std::string());
        if (key == "music" && msg.contains("value") && msg["value"].is_number())
            store_.setMusic(msg["value"].get<double>());
        else if (key == "sfx" && msg.contains("value") && msg["value"].is_number())
            store_.setSfx(msg["value"].get<double>());
        else if (key == "speed" && msg.contains("value") && msg["value"].is_string())
            store_.setSpeed(msg["value"].get<std::string>());
        else if (key == "language" && msg.contains("value") && msg["value"].is_string())
            store_.setLanguage(msg["value"].get<std::string>());
        audio_.applySettings(store_.get());
        broadcast(settingsEvent());
    } else if (type == "reset_settings") {
        store_.resetToDefaults();
        audio_.applySettings(store_.get());
        broadcast(settingsEvent());
    } else if (type == "confirm_leave") {
        session_.reset();
        scenes_.loadScene("home");
    }
}

int GameServer::run() {
    if (!setupListen()) {
        std::fprintf(stderr, "could not listen on port %d\n", port_);
        return 1;
    }

    while (g_running) {
        fd_set rfds, wfds;
        FD_ZERO(&rfds);
        FD_ZERO(&wfds);
        FD_SET(listenFd_, &rfds);
        int maxFd = listenFd_;
        for (auto& c : conns_) {
            if (c.dead) continue;
            FD_SET(c.fd, &rfds);
            if (!c.outBuf.empty()) FD_SET(c.fd, &wfds);
            if (c.fd > maxFd) maxFd = c.fd;
        }
        timeval tv{0, 200 * 1000};  // 200 ms tick keeps Ctrl-C responsive
        int rc = ::select(maxFd + 1, &rfds, &wfds, nullptr, &tv);
        if (rc < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (rc == 0) continue;

        if (FD_ISSET(listenFd_, &rfds)) acceptNew();
        for (auto& c : conns_) {
            if (c.dead) continue;
            if (FD_ISSET(c.fd, &rfds)) onReadable(c);
        }
        for (auto& c : conns_) {
            if (c.dead) continue;
            if (FD_ISSET(c.fd, &wfds)) flush(c);
        }
        for (auto& c : conns_)
            if (c.dead || (c.closeAfterFlush && c.outBuf.empty())) closeConn(c);
        conns_.erase(std::remove_if(conns_.begin(), conns_.end(),
                                    [](const Conn& c) { return c.dead; }),
                     conns_.end());
        if (seatsDirty_) {              // #25: tell everyone who holds which seat
            seatsDirty_ = false;
            broadcast(seatsEvent());
        }
    }

    for (auto& c : conns_) closeConn(c);
    if (listenFd_ >= 0) ::close(listenFd_);
    return 0;
}

}  // namespace nepali
