// client_rl/net_link.hpp — #28/#29: one link seam for remote and local hosts.
//
// Both implementations expose exactly what the app needs: start/stop,
// connected(), send(json), drain(). Single-player uses the in-process
// GameRoom over loopback, so the client runs the same protocol path whether
// the host is another phone or a thread in this process.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "client_transport.hpp"
#include "game_room.hpp"
#include "loopback_transport.hpp"
#include "transport.hpp"

namespace nepali {
namespace rl {

class NetLink {
public:
    virtual ~NetLink() = default;
    virtual bool start() = 0;
    virtual void stop() = 0;
    virtual bool connected() const = 0;
    virtual bool send(const nlohmann::json& msg) = 0;
    virtual std::vector<TransportEvent> drain() = 0;
};

class TcpLink : public NetLink {
public:
    TcpLink(std::string host, int port) : link_(std::move(host), port) {}

    bool start() override { return link_.start(); }
    void stop() override { link_.stop(); }
    bool connected() const override { return link_.connected(); }
    bool send(const nlohmann::json& msg) override { return link_.send(msg); }
    std::vector<TransportEvent> drain() override { return link_.drainEvents(); }

private:
    ClientTransport link_;
};

class LocalLink : public NetLink {
public:
    LocalLink() = default;

    bool start() override {
        // GameRoom registers its handler in the constructor, so create it
        // before connecting the loopback peer (otherwise `welcome` is lost).
        room_ = std::make_unique<GameRoom>(wire_, "snapshot.json", "stats.json");
        peer_ = wire_.connect();
        room_->pump();
        started_ = true;
        return true;
    }

    void stop() override {
        if (started_) wire_.disconnect(peer_);
        room_.reset();
        started_ = false;
    }

    bool connected() const override { return started_; }

    bool send(const nlohmann::json& msg) override {
        if (!started_) return false;
        wire_.deliver(peer_, msg);
        room_->pump();
        return true;
    }

    std::vector<TransportEvent> drain() override {
        std::vector<TransportEvent> out;
        for (const auto& sent : wire_.sent())
            out.push_back({TransportEventKind::Message, kHostPeer, sent.msg.dump()});
        wire_.clearSent();
        return out;
    }

private:
    LoopbackTransport wire_;
    std::unique_ptr<GameRoom> room_;
    PeerId peer_ = kInvalidPeer;
    bool started_ = false;
};

}  // namespace rl
}  // namespace nepali
