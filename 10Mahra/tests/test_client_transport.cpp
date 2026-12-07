// tests/test_client_transport.cpp — #29: native TCP client end-to-end.
// Drives the real server-side TcpTransport by hand (no server thread) and the
// real ClientTransport with its network thread, then checks framing, lifecycle
// and cross-thread delivery.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include "socket_compat.hpp"

#include "client_transport.hpp"
#include "tcp_transport.hpp"

using namespace nepali;

namespace {

template <class Pred>
bool waitFor(Pred pred, int tries = 150, int ms = 10) {
    for (int i = 0; i < tries; ++i) {
        if (pred()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    }
    return false;
}

bool has(const std::vector<TransportEvent>& events, TransportEventKind kind) {
    return std::any_of(events.begin(), events.end(),
                       [kind](const TransportEvent& e) { return e.kind == kind; });
}

bool hasMessage(const std::vector<TransportEvent>& events, const std::string& text) {
    return std::any_of(events.begin(), events.end(), [&](const TransportEvent& e) {
        return e.kind == TransportEventKind::Message && e.text == text;
    });
}

// The `you` field of the one deal_part a client received, or "" if none.
// Peer ids depend on which network thread connects first, so the test can't
// assume a fixed client<->peer mapping.
std::string privateHandSeen(const std::vector<TransportEvent>& events) {
    for (const auto& e : events) {
        if (e.kind != TransportEventKind::Message) continue;
        try {
            const auto msg = nlohmann::json::parse(e.text);
            if (msg.value("type", "") == "deal_part")
                return msg.value("you", std::string());
        } catch (const std::exception&) {
        }
    }
    return "";
}

int countPrivateHands(const std::vector<TransportEvent>& events) {
    int count = 0;
    for (const auto& e : events) {
        if (e.kind != TransportEventKind::Message) continue;
        try {
            if (nlohmann::json::parse(e.text).value("type", "") == "deal_part") ++count;
        } catch (const std::exception&) {
        }
    }
    return count;
}

// One select() tick of the server socket, with its handler events recorded.
struct ServerHarness {
    explicit ServerHarness(int port)
        : nextPeer_(1), net(port, [this] { return nextPeer_++; }) {
        net.setHandler([this](const TransportEvent& e) {
            std::lock_guard<std::mutex> lock(mutex);
            events.push_back(e);
        });
    }

    bool start() { return net.start(); }
    int boundPort() const { return net.boundPort(); }

    void tick() {
        fd_set rfds, wfds;
        FD_ZERO(&rfds);
        FD_ZERO(&wfds);
        FD_SET(net.fd(), &rfds);
        int maxFd = static_cast<int>(net.fd());
        net.addToFdSets(rfds, wfds, maxFd);
        timeval tv{0, 0};
        if (::select(maxFd + 1, &rfds, &wfds, nullptr, &tv) <= 0) return;
        if (FD_ISSET(net.fd(), &rfds)) net.onReadable();
        net.onFdEvents(rfds, wfds);
        net.reap();
    }

    std::vector<TransportEvent> take() {
        std::lock_guard<std::mutex> lock(mutex);
        std::vector<TransportEvent> out = events;
        events.clear();
        return out;
    }

    std::atomic<int> nextPeer_;
    std::mutex mutex;
    std::vector<TransportEvent> events;
    // Destroyed first (reverse order): its destructor may notify Disconnected,
    // and that handler locks `mutex` and pushes into `events`.
    TcpTransport net;
};

}  // namespace

TEST_CASE("native TCP client connects, round-trips framed JSON and disconnects") {
    ServerHarness server(0);  // port 0: let the OS choose a free port
    REQUIRE(server.start());
    const int port = server.boundPort();
    REQUIRE(port > 0);

    ClientTransport client("127.0.0.1", port);
    REQUIRE(client.start());
    REQUIRE(waitFor([&] { return client.connected(); }));

    std::vector<TransportEvent> serverEvents;
    auto driveServer = [&] {
        server.tick();
        auto batch = server.take();
        serverEvents.insert(serverEvents.end(), batch.begin(), batch.end());
    };

    // Both sides observe the connection; the client gets a Connected event.
    REQUIRE(waitFor([&] {
        driveServer();
        return has(serverEvents, TransportEventKind::Connected);
    }));
    auto clientEvents = client.drainEvents();
    CHECK(has(clientEvents, TransportEventKind::Connected));

    // Client -> server: a payload larger than one recv() chunk, with UTF-8.
    nlohmann::json big;
    big["type"] = "chat";
    big["text"] = std::string(9000, 'A') + " — नेपाली";
    REQUIRE(client.send(big));
    REQUIRE(waitFor([&] {
        driveServer();
        return hasMessage(serverEvents, big.dump());
    }));

    // Server -> client: a private-looking event, proving the reverse framing.
    const nlohmann::json reply{{"type", "deal_part"}, {"seat", 0},
                               {"you", {{"hand", {"SA", "H10"}}}}};
    REQUIRE(server.net.send(1, reply));
    std::vector<TransportEvent> got;
    REQUIRE(waitFor([&] {
        driveServer();
        auto batch = client.drainEvents();
        got.insert(got.end(), batch.begin(), batch.end());
        return hasMessage(got, reply.dump());
    }));

    // Clean client shutdown is reported to the server as a disconnect.
    client.stop();
    REQUIRE(waitFor([&] {
        driveServer();
        return has(serverEvents, TransportEventKind::Disconnected);
    }));
    CHECK_FALSE(client.connected());
}

TEST_CASE("native TCP delivers private messages only to their peer") {
    ServerHarness server(0);
    REQUIRE(server.start());
    const int port = server.boundPort();
    REQUIRE(port > 0);

    ClientTransport alice("127.0.0.1", port);
    ClientTransport bob("127.0.0.1", port);
    REQUIRE(alice.start());
    REQUIRE(bob.start());
    REQUIRE(waitFor([&] { return alice.connected() && bob.connected(); }));
    REQUIRE(waitFor([&] {
        server.tick();
        return server.net.peerCount() >= 2;
    }));

    const nlohmann::json aliceHand{{"type", "deal_part"}, {"seat", 0}, {"you", "ALICE-CARDS"}};
    const nlohmann::json bobHand{{"type", "deal_part"}, {"seat", 1}, {"you", "BOB-CARDS"}};
    const nlohmann::json publicEvent{{"type", "scene"}, {"name", "gameplay"}};
    REQUIRE(server.net.send(1, aliceHand));
    REQUIRE(server.net.send(2, bobHand));
    server.net.broadcast(publicEvent);

    std::vector<TransportEvent> aliceEvents, bobEvents;
    REQUIRE(waitFor([&] {
        server.tick();
        auto a = alice.drainEvents();
        auto b = bob.drainEvents();
        aliceEvents.insert(aliceEvents.end(), a.begin(), a.end());
        bobEvents.insert(bobEvents.end(), b.begin(), b.end());
        // Wait for the broadcast too: it can land a tick after the private
        // frames, and the assertions below expect all three messages.
        return !privateHandSeen(aliceEvents).empty() &&
               !privateHandSeen(bobEvents).empty() &&
               hasMessage(aliceEvents, publicEvent.dump()) &&
               hasMessage(bobEvents, publicEvent.dump());
    }));

    // Each client got exactly one private frame, and never the other's — #25.
    const std::string aliceSeen = privateHandSeen(aliceEvents);
    const std::string bobSeen = privateHandSeen(bobEvents);
    CHECK((aliceSeen == "ALICE-CARDS" || aliceSeen == "BOB-CARDS"));
    CHECK((bobSeen == "ALICE-CARDS" || bobSeen == "BOB-CARDS"));
    CHECK(aliceSeen != bobSeen);
    CHECK(countPrivateHands(aliceEvents) == 1);
    CHECK(countPrivateHands(bobEvents) == 1);
    CHECK(hasMessage(aliceEvents, publicEvent.dump()));
    CHECK(hasMessage(bobEvents, publicEvent.dump()));

    alice.stop();
    bob.stop();
}

TEST_CASE("native TCP client rejects oversized outbound frames") {
    ClientTransport client("127.0.0.1", 1);
    const std::string tooBig(kMaxFrameBytes + 1, 'x');
    CHECK_FALSE(client.send({{"type", "big"}, {"blob", tooBig}}));
}

TEST_CASE("native TCP client reports a failed connect instead of hanging") {
    ClientTransport client("127.0.0.1", 19999);  // nothing listening
    REQUIRE(client.start());
    std::vector<TransportEvent> events;
    REQUIRE(waitFor([&] {
        auto batch = client.drainEvents();
        events.insert(events.end(), batch.begin(), batch.end());
        return has(events, TransportEventKind::Disconnected);
    }));
    CHECK_FALSE(client.connected());
    client.stop();
}
