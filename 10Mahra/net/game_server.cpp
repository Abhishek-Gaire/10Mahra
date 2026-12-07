// net/game_server.cpp — HTTP + WebSocket framing adapter (#36).
#include "game_server.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>

#include "socket_compat.hpp"
#include "net_util.hpp"

#if __has_include("embedded_ui.h")
#include "embedded_ui.h"  // optional single-binary UI (tools/embed_html.py)
#endif
#include "embedded_sounds.hpp"  // generated sound bank (tools/embed_sounds.py)

namespace nepali {
namespace {

// #42: serve the brand icons that live once in assets/icons/web/. The server
// is normally started from 10Mahra/, hence the "../assets" path first.
std::string readIcon(const char* name) {
    const std::string paths[] = {
        std::string("../assets/icons/web/") + name,
        std::string("assets/icons/web/") + name,
    };
    for (const std::string& path : paths) {
        std::ifstream in(path, std::ios::binary);
        if (in) return std::string(std::istreambuf_iterator<char>(in),
                                   std::istreambuf_iterator<char>());
    }
    return {};
}

bool isCardAsset(const std::string& name) {
    if (name == "back.png") return true;
    static const char* suits[] = {"spades", "hearts", "diamonds", "clubs"};
    static const char* ranks[] = {"2", "3", "4", "5", "6", "7", "8", "9", "10",
                                  "J", "Q", "K", "A"};
    for (const char* suit : suits)
        for (const char* rank : ranks)
            if (name == std::string(suit) + "_" + rank + ".png") return true;
    return false;
}

std::string readCardAsset(const std::string& name) {
    if (!isCardAsset(name)) return {};
    const std::string paths[] = {
        "ui/cards/" + name,
        "../ui/cards/" + name,
        "10Mahra/ui/cards/" + name,
        "../10Mahra/ui/cards/" + name,
    };
    for (const std::string& path : paths) {
        std::ifstream in(path, std::ios::binary);
        if (in) return std::string(std::istreambuf_iterator<char>(in),
                                   std::istreambuf_iterator<char>());
    }
    return {};
}

// Sounds come from the embedded table first (works in the single binary and on
// Android). The disk paths are a convenience for running straight from source;
// names are tightly validated because this is still a plain HTTP file route.
std::string readSoundFile(const std::string& name) {
    if (name.empty() || name.front() == '/' || name.find("..") != std::string::npos ||
        name.find('\\') != std::string::npos)
        return {};
    for (unsigned char ch : name)
        if (!(std::isalnum(ch) || ch == '/' || ch == '_' || ch == '-' || ch == '.'))
            return {};
    const std::string paths[] = {
        "ui/sounds/" + name,
        "../ui/sounds/" + name,
        "../10Mahra_sounds/" + name,
        "10Mahra_sounds/" + name,
    };
    for (const std::string& path : paths) {
        std::ifstream in(path, std::ios::binary);
        if (in) return std::string(std::istreambuf_iterator<char>(in),
                                   std::istreambuf_iterator<char>());
    }
    return {};
}

}  // namespace

GameServer::GameServer(int port, std::string html, int tcpPort,
                       std::string snapshotPath, std::string statsPath)
    : port_(port), html_(std::move(html)), tcpPort_(tcpPort),
      room_(*this, std::move(snapshotPath), std::move(statsPath)) {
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

    if (tcpPort_ > 0) {
        tcp_ = std::make_unique<TcpTransport>(
            tcpPort_, [this] { return nextPeerId_++; });
        // Transport callbacks may arrive on another thread; GameRoom queues
        // them and processes them serially in pump().
        tcp_->setHandler([this](const TransportEvent& event) {
            switch (event.kind) {
                case TransportEventKind::Connected:    room_.onConnected(event.peer); break;
                case TransportEventKind::Disconnected: room_.onDisconnected(event.peer); break;
                case TransportEventKind::Message:      room_.enqueueMessage(event.peer, event.text); break;
            }
        });
        if (!tcp_->start())
            std::fprintf(stderr, "could not listen for native TCP on port %d\n", tcpPort_);
    }
}

bool GameServer::setupListen() {
    sock::ensureInit();
    listenFd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (!sock::valid(listenFd_)) return false;
    int one = 1;
    ::setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&one), sizeof one);
    sock::setNoSigPipe(listenFd_);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(static_cast<uint16_t>(port_));
    if (::bind(listenFd_, reinterpret_cast<sockaddr*>(&addr), static_cast<sock::length>(sizeof addr)) < 0) return false;
    if (::listen(listenFd_, 16) < 0) return false;

    sock::setNonBlocking(listenFd_);
    return true;
}

void GameServer::acceptNew() {
    while (true) {
        sock::handle fd = ::accept(listenFd_, nullptr, nullptr);
        if (!sock::valid(fd)) return;
        sock::setNonBlocking(fd);
        sock::setNoSigPipe(fd);
        Conn c;
        c.fd = fd;
        c.peer = nextPeerId_++;
        conns_.push_back(std::move(c));
    }
}

void GameServer::closeConn(Conn& c) {
    if (c.dead) return;
    room_.onDisconnected(c.peer);  // AI takes over a disconnected player's seat
    if (sock::valid(c.fd)) {
        sock::closeSocket(c.fd);
        c.fd = sock::invalid;
    }
    c.dead = true;
}

void GameServer::flush(Conn& c) {
    while (!c.outBuf.empty()) {
        const auto n = ::send(c.fd, c.outBuf.data(),
                              static_cast<sock::buffer_size>(c.outBuf.size()), sock::sendFlags());
        if (n > 0) {
            c.outBuf.erase(0, static_cast<std::size_t>(n));
            continue;
        }
        const int e = sock::lastError();
        if (n < 0 && sock::wouldBlock(e)) return;
        if (n < 0 && sock::interrupted(e)) continue;
        closeConn(c);
        return;
    }
}

void GameServer::onReadable(Conn& c) {
    char buf[4096];
    while (true) {
        const auto n = ::recv(c.fd, buf, static_cast<sock::buffer_size>(sizeof buf), 0);
        if (n > 0) { c.inBuf.append(buf, static_cast<std::size_t>(n)); continue; }
        const int e = sock::lastError();
        if (n == 0) { closeConn(c); return; }
        if (sock::wouldBlock(e)) break;
        if (sock::interrupted(e)) continue;
        closeConn(c);
        return;
    }

    if (!c.ws) {
        std::size_t pos = c.inBuf.find("\r\n\r\n");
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
    std::size_t sp1 = request.find(' ');
    std::size_t sp2 = request.find(' ', sp1 + 1);
    if (sp1 == std::string::npos || sp2 == std::string::npos) { closeConn(c); return; }
    std::string method = request.substr(0, sp1);
    std::string path = request.substr(sp1 + 1, sp2 - sp1 - 1);
    std::string headers = request.substr(sp2 + 1);

    std::string lower = headers;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });

    // ---- WebSocket upgrade ------------------------------------------
    if (lower.find("upgrade: websocket") != std::string::npos) {
        std::size_t keyPos = lower.find("sec-websocket-key:");
        if (keyPos == std::string::npos) { closeConn(c); return; }
        std::size_t vstart = headers.find_first_not_of(' ', keyPos + 18);
        std::size_t vend = headers.find("\r\n", vstart);
        if (vstart == std::string::npos) { closeConn(c); return; }
        if (vend == std::string::npos) vend = headers.size();
        std::string key = headers.substr(vstart, vend - vstart);

        std::string resp =
            "HTTP/1.1 101 Switching Protocols\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            "Sec-WebSocket-Accept: " + websocketAcceptKey(key) + "\r\n\r\n";
        c.outBuf += resp;
        c.ws = true;
        flush(c);
        if (c.dead) return;

        // The room sends `welcome` first (and, on reconnect, the private
        // deal) when it processes this Connected event in pump().
        room_.onConnected(c.peer);

        // The client may have coalesced its first frame into the handshake
        // packet; process anything already buffered instead of waiting for
        // the next readable event.
        if (!c.dead && !c.inBuf.empty()) handleWsData(c);
        return;
    }

    // ---- Plain HTTP -------------------------------------------------
    if (method != "GET") { respond(c, "405 Method Not Allowed", "text/plain", "GET only"); return; }
    if (path == "/health") { respond(c, "200 OK", "application/json", "{\"ok\":true}"); return; }
    if (path == "/favicon.svg" || path == "/favicon-32.png" ||
        path == "/apple-touch-icon.png") {
        const char* name = path.c_str() + 1;
        const std::string body = readIcon(name);
        const char* type = (path == "/favicon.svg") ? "image/svg+xml" : "image/png";
        if (!body.empty()) {
            respond(c, "200 OK", type, body);
            return;
        }
    }
    if (path == "/favicon.ico") { respond(c, "204 No Content", "text/plain", ""); return; }

    if (path.rfind("/cards/", 0) == 0) {
        const std::string name = path.substr(std::string("/cards/").size());
        const std::string body = readCardAsset(name);
        if (!body.empty()) {
            respond(c, "200 OK", "image/png", body, true);
            return;
        }
    }

    // Sound pack: every asset is embedded, so this works from the single
    // binary and on every host OS; disk is only a development fallback.
    if (path.rfind("/sounds/", 0) == 0) {
        const std::string name = path.substr(std::string("/sounds/").size());
        const SoundAsset* asset = findSound(name);
        std::string body = asset ? decodeSound(*asset) : readSoundFile(name);
        if (!body.empty()) {
            const char* type = asset ? asset->type :
                (name.size() >= 4 && name.compare(name.size() - 4, 4, ".ogg") == 0
                     ? "audio/ogg" : "audio/wav");
            respond(c, "200 OK", type, body, true);
            return;
        }
    }
    if (path == "/" || path == "/index.html" || path == "/game.html") {
        respond(c, "200 OK", "text/html; charset=utf-8", html_);
        return;
    }
    respond(c, "404 Not Found", "text/plain", "not found");
}

void GameServer::respond(Conn& c, const std::string& status, const std::string& type,
                         const std::string& body, bool cacheable) {
    c.outBuf += "HTTP/1.1 " + status + "\r\n"
                "Content-Type: " + type + "\r\n"
                "Content-Length: " + std::to_string(body.size()) + "\r\n"
                + (cacheable ? std::string("Cache-Control: public, max-age=86400\r\n")
                             : std::string("Cache-Control: no-store\r\n"))
                + "Connection: close\r\n\r\n" + body;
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
                room_.enqueueMessage(c.peer, frame.payload);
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
            case 0xA:  // pong: the browser is alive (#41)
                c.lastPong = std::chrono::steady_clock::now();
                // Serialise through GameRoom so the host's stale-peer check
                // sees the same heartbeat as a TCP client's app-level pong.
                room_.enqueueMessage(c.peer, nlohmann::json{{"type", "pong"}});
                break;
            default:
                closeConn(c);
                return;
        }
    }
}

bool GameServer::send(PeerId peer, const nlohmann::json& msg) {
    bool delivered = false;
    for (auto& c : conns_) {
        if (c.ws && !c.dead && c.peer == peer) {
            appendWsTextFrame(c.outBuf, msg.dump());
            flush(c);
            delivered = true;
        }
    }
    if (tcp_ && tcp_->send(peer, msg)) delivered = true;
    return delivered;
}

void GameServer::broadcast(const nlohmann::json& msg) {
    // Only peers the room has registered are recipients: a socket that just
    // upgraded still has queued `welcome`, and must not see fade/scene events.
    const auto peerIds = room_.peers();
    const std::string payload = msg.dump();
    for (auto& c : conns_) {
        if (c.ws && !c.dead &&
            std::find(peerIds.begin(), peerIds.end(), c.peer) != peerIds.end()) {
            appendWsTextFrame(c.outBuf, payload);
            flush(c);
        }
    }
    if (tcp_)
        for (PeerId peer : peerIds) tcp_->send(peer, msg);
}

void GameServer::close(PeerId peer) {
    for (auto& c : conns_)
        if (!c.dead && c.peer == peer) closeConn(c);
    if (tcp_) tcp_->close(peer);
}

int GameServer::run() {
    if (!setupListen()) {
        std::fprintf(stderr, "could not listen on port %d\n", port_);
        return 1;
    }

    auto lastPing = std::chrono::steady_clock::now();
    while (g_running) {
        fd_set rfds, wfds;
        FD_ZERO(&rfds);
        FD_ZERO(&wfds);
        FD_SET(listenFd_, &rfds);
        int maxFd = static_cast<int>(listenFd_);
        const sock::handle tcpFd = tcp_ ? tcp_->fd() : sock::invalid;
        if (sock::valid(tcpFd)) {
            FD_SET(tcpFd, &rfds);
            if (static_cast<int>(tcpFd) > maxFd) maxFd = static_cast<int>(tcpFd);
        }
        for (auto& c : conns_) {
            if (c.dead) continue;
            FD_SET(c.fd, &rfds);
            if (!c.outBuf.empty()) FD_SET(c.fd, &wfds);
            if (static_cast<int>(c.fd) > maxFd) maxFd = static_cast<int>(c.fd);
        }
        if (tcp_) tcp_->addToFdSets(rfds, wfds, maxFd);
        timeval tv{0, 200 * 1000};  // 200 ms tick keeps Ctrl-C responsive
        int rc = ::select(maxFd + 1, &rfds, &wfds, nullptr, &tv);
        if (rc < 0) {
            if (sock::interrupted(sock::lastError())) continue;
            break;
        }

        if (rc > 0 && FD_ISSET(listenFd_, &rfds)) acceptNew();
        if (rc > 0 && sock::valid(tcpFd) && FD_ISSET(tcpFd, &rfds)) tcp_->onReadable();
        if (rc > 0 && tcp_) tcp_->onFdEvents(rfds, wfds);
        for (auto& c : conns_)
            if (!c.dead && FD_ISSET(c.fd, &rfds)) onReadable(c);

        // #41: proactive WS heartbeat. Browsers answer control pings with
        // pong automatically; a silent tab is dropped so AI takes its seat.
        const auto now = std::chrono::steady_clock::now();
        if (now - lastPing >= std::chrono::seconds(5)) {
            lastPing = now;
            for (auto& c : conns_) {
                if (c.dead || !c.ws) continue;
                if (now - c.lastPong > std::chrono::seconds(20)) {
                    closeConn(c);
                    continue;
                }
                c.outBuf += std::string{static_cast<char>(0x89), 0};  // ping, no payload
            }
        }

        // One serial batch of all queued transport events (WS, TCP, JNI...).
        room_.pump();
        if (tcp_) tcp_->reap();

        for (auto& c : conns_)
            if (!c.dead && FD_ISSET(c.fd, &wfds)) flush(c);
        for (auto& c : conns_)
            if (c.dead || (c.closeAfterFlush && c.outBuf.empty())) closeConn(c);
        conns_.erase(std::remove_if(conns_.begin(), conns_.end(),
                                    [](const Conn& c) { return c.dead; }),
                     conns_.end());
    }

    for (auto& c : conns_) closeConn(c);
    if (sock::valid(listenFd_)) sock::closeSocket(listenFd_);
    return 0;
}

}  // namespace nepali
