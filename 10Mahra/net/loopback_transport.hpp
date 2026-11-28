// net/loopback_transport.hpp — in-process transport (#36), no sockets/UI.
//
// Used for single-player hosting, unit tests and the console test client.
// `deliver()` injects an inbound message; outbound messages are recorded in
// `sent()` so tests can assert exactly which peer received what.
#pragma once

#include <algorithm>
#include <mutex>
#include <utility>
#include <vector>

#include "transport.hpp"

namespace nepali {

class LoopbackTransport : public Transport {
public:
    struct Sent {
        PeerId peer;
        nlohmann::json msg;
    };

    PeerId connect() {
        PeerId id;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            id = next_++;
            peers_.push_back(id);
        }
        notify({TransportEventKind::Connected, id, ""});
        return id;
    }

    void disconnect(PeerId peer) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = std::find(peers_.begin(), peers_.end(), peer);
            if (it == peers_.end()) return;
            peers_.erase(it);
        }
        notify({TransportEventKind::Disconnected, peer, ""});
    }

    void deliver(PeerId peer, const nlohmann::json& msg) {
        notify({TransportEventKind::Message, peer, msg.dump()});
    }

    void deliverText(PeerId peer, std::string text) {
        notify({TransportEventKind::Message, peer, std::move(text)});
    }

    bool send(PeerId peer, const nlohmann::json& msg) override {
        std::lock_guard<std::mutex> lock(mutex_);
        sent_.push_back({peer, msg});
        return true;
    }

    void broadcast(const nlohmann::json& msg) override {
        std::lock_guard<std::mutex> lock(mutex_);
        for (PeerId peer : peers_) sent_.push_back({peer, msg});
    }

    void close(PeerId peer) override { disconnect(peer); }
    bool heartbeatEnabled() const override { return false; }  // #41: no wire

    std::vector<Sent> sent() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return sent_;
    }

    void clearSent() {
        std::lock_guard<std::mutex> lock(mutex_);
        sent_.clear();
    }

private:
    mutable std::mutex mutex_;
    PeerId next_ = 1;
    std::vector<PeerId> peers_;
    std::vector<Sent> sent_;
};

}  // namespace nepali
