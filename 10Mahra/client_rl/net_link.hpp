// client_rl/net_link.hpp — #28/#29: one link seam for remote and local hosts.
//
// Both implementations expose exactly what the app needs: start/stop,
// connected(), send(json), drain(). Single-player uses the in-process
// GameRoom over loopback, so the client runs the same protocol path whether
// the host is another phone or a thread in this process.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "client_transport.hpp"
#include "game_room.hpp"
#include "loopback_transport.hpp"
#include "tcp_transport.hpp"
#include "transport.hpp"

#ifdef PLATFORM_ANDROID
// #35: these types are only used by the Bluetooth links below; keeping them
// inside the guard avoids unused-include diagnostics in desktop tooling.
#include <mutex>

#include "android_jni.hpp"
#include "bluetooth_bridge.hpp"
#include "bluetooth_relay_transport.hpp"
#endif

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

    // Open (port > 0) or close (port == 0) a real TCP listener so other
    // devices can join this host. Only in-process hosts support it.
    virtual void listenOnTcp(int /*port*/) {}
    virtual bool tcpFailed() const { return false; }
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

// Default AI thinking time for in-process hosts (0.25-2 s). NEPALI_AI_DELAY_MS
// ("min,max" ms, "0,0" = off) is read by GameRoom itself and wins over this.
inline void applyDefaultAiPacing(GameRoom& room) {
    if (!std::getenv("NEPALI_AI_DELAY_MS")) room.setAiPacing(250, 2000);
}

class LocalLink : public NetLink {
public:
    LocalLink() = default;

    bool start() override {
        // GameRoom registers its handler in the constructor, so create it
        // before connecting the loopback peer (otherwise `welcome` is lost).
        room_ = std::make_unique<GameRoom>(wire_, "snapshot.json", "stats.json");
        applyDefaultAiPacing(*room_);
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
        if (started_) room_->pump();   // lets paced AI deadlines fire per frame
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

// Transport for the in-process host that can also accept native TCP clients:
// the local player stays on the loopback wire, remote phones use TcpTransport.
// GameRoom sees one Transport. Everything except the loopback queues is only
// touched from the host worker thread.
class LocalTcpTransport : public Transport {
public:
    static constexpr PeerId kFirstTcpPeer = 1000;  // never collides with loopback ids

    explicit LocalTcpTransport(LoopbackTransport& local) : local_(local) {
        local_.setHandler([this](const TransportEvent& e) { notify(e); });
    }
    ~LocalTcpTransport() override { stopListening(); }

    void bindRoom(const GameRoom* room) { room_ = room; }
    void setLocalPeer(PeerId peer) { localPeer_ = peer; }

    bool listen(int port) {
        stopListening();
        auto tcp = std::make_unique<TcpTransport>(port, [this] { return nextTcpPeer_++; });
        tcp->setHandler([this](const TransportEvent& e) { notify(e); });
        if (!tcp->start()) return false;
        tcp_ = std::move(tcp);
        return true;
    }

    void stopListening() { tcp_.reset(); }  // closes sockets; seats fall back to AI

    // One select() tick (replaces the worker's sleep) for accept/read/write.
    void poll(int timeoutMs) {
        if (!tcp_ || tcp_->fd() < 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(timeoutMs));
            return;
        }
        fd_set rfds, wfds;
        FD_ZERO(&rfds);
        FD_ZERO(&wfds);
        FD_SET(tcp_->fd(), &rfds);
        int maxFd = tcp_->fd();
        tcp_->addToFdSets(rfds, wfds, maxFd);
        timeval tv{0, timeoutMs * 1000};
        const int rc = ::select(maxFd + 1, &rfds, &wfds, nullptr, &tv);
        if (rc <= 0) return;
        if (FD_ISSET(tcp_->fd(), &rfds)) tcp_->onReadable();
        tcp_->onFdEvents(rfds, wfds);
    }

    void reap() {
        if (tcp_) tcp_->reap();
    }

    bool send(PeerId peer, const nlohmann::json& msg) override {
        if (peer == localPeer_) return local_.send(peer, msg);
        return tcp_ && tcp_->send(peer, msg);
    }

    void broadcast(const nlohmann::json& msg) override {
        local_.broadcast(msg);
        if (!tcp_ || !room_) return;
        // Only seated peers: a socket that just connected still has `welcome` queued.
        for (PeerId peer : room_->peers())
            if (peer != localPeer_) tcp_->send(peer, msg);
    }

    void close(PeerId peer) override {
        if (peer == localPeer_) local_.close(peer);
        else if (tcp_) tcp_->close(peer);
    }

    // Remote peers ping; the worker sends the local peer's keep-alive.
    bool heartbeatEnabled() const override { return true; }

private:
    LoopbackTransport& local_;
    std::unique_ptr<TcpTransport> tcp_;
    const GameRoom* room_ = nullptr;
    PeerId localPeer_ = kInvalidPeer;
    PeerId nextTcpPeer_ = kFirstTcpPeer;
};

// #31: same in-process host, but GameRoom::pump() runs on a worker thread so
// the host keeps making progress (and owns its AI turns) independently of the
// render loop. Transport callbacks only enqueue; the host thread drains them
// serially, and LoopbackTransport's mutex guards the event/sent queues. This
// is what the Android APK uses together with its foreground service. While
// hosting for friends, listenOnTcp() also opens a real TCP listener (served by
// the same worker thread) so other phones/desktops can join over Wi-Fi.
class ThreadedLocalLink : public NetLink {
public:
    explicit ThreadedLocalLink(std::string snapshot = "snapshot.json",
                               std::string stats = "stats.json")
        : snapshot_(std::move(snapshot)), stats_(std::move(stats)) {}
    ~ThreadedLocalLink() override { stop(); }

    bool start() override {
        if (started_) return true;
        // GameRoom registers its handler in the constructor, so create it
        // before connecting the loopback peer (otherwise `welcome` is lost).
        room_ = std::make_unique<GameRoom>(host_, snapshot_, stats_);
        host_.bindRoom(room_.get());
        applyDefaultAiPacing(*room_);   // before the worker thread starts
        peer_ = wire_.connect();
        host_.setLocalPeer(peer_);
        started_ = true;
        stopping_ = false;
        worker_ = std::thread([this] { workerLoop(); });
        return true;
    }

    void stop() override {
        if (!started_) return;
        stopping_ = true;
        if (worker_.joinable()) worker_.join();
        host_.stopListening();
        wire_.disconnect(peer_);
        room_.reset();
        started_ = false;
    }

    void listenOnTcp(int port) override { tcpWanted_ = port > 0 ? port : 0; }
    bool tcpFailed() const override { return tcpWanted_.load() > 0 && tcpFailed_.load(); }

    bool connected() const override { return started_; }

    bool send(const nlohmann::json& msg) override {
        if (!started_) return false;
        wire_.deliver(peer_, msg);  // enqueued; the host thread pumps it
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
    void workerLoop() {
        int active = 0;   // TCP port this thread is currently serving (0 = none)
        auto lastKeepAlive = std::chrono::steady_clock::now();
        while (!stopping_) {
            const int want = tcpWanted_.load();
            if (want != active) {
                active = want;
                host_.stopListening();
                tcpFailed_ = false;
                if (want > 0 && !host_.listen(want)) tcpFailed_ = true;
            }
            host_.poll(5);
            room_->pump();
            host_.reap();

            // GameRoom times out silent peers; the loopback peer never pings.
            const auto now = std::chrono::steady_clock::now();
            if (now - lastKeepAlive >= std::chrono::seconds(1)) {
                lastKeepAlive = now;
                room_->enqueueMessage(peer_, nlohmann::json{{"type", "pong"}});
            }
        }
    }

    LoopbackTransport wire_;
    LocalTcpTransport host_{wire_};
    std::unique_ptr<GameRoom> room_;
    PeerId peer_ = kInvalidPeer;
    std::thread worker_;
    std::atomic<bool> stopping_{false};
    std::atomic<int> tcpWanted_{0};
    std::atomic<bool> tcpFailed_{false};
    bool started_ = false;
    std::string snapshot_, stats_;
};

#ifdef PLATFORM_ANDROID
// #35: join a host over Bluetooth Classic. BtHelper owns the RFCOMM socket;
// this link feeds its bytes into the shared relay so events look just like TCP.
class BluetoothLink : public NetLink {
public:
    explicit BluetoothLink(std::string address)
        : address_(std::move(address)),
          relay_([](PeerId peer, const std::string& bytes) {
              return android::bluetoothSend(btJavaId(peer), bytes);
          }) {
        relay_.setHandler([this](const TransportEvent& e) { queueEvent(e); });
        activeBluetoothRelay() = &relay_;
    }
    ~BluetoothLink() override {
        stop();
        if (activeBluetoothRelay() == &relay_) activeBluetoothRelay() = nullptr;
    }

    bool start() override {
        if (started_) return true;
        started_ = android::bluetoothConnect(address_);
        return started_;
    }
    void stop() override {
        if (!started_) return;
        android::bluetoothStop();
        for (const auto& kv : btJavaIds()) relay_.close(kv.second);
        btJavaIds().clear();
        started_ = false;
    }
    bool connected() const override { return started_ && !btJavaIds().empty(); }
    bool send(const nlohmann::json& msg) override {
        for (const auto& kv : btJavaIds()) return relay_.send(kv.second, msg);
        return false;
    }
    std::vector<TransportEvent> drain() override {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<TransportEvent> out;
        out.swap(events_);
        return out;
    }

private:
    void queueEvent(TransportEvent e) {
        std::lock_guard<std::mutex> lock(mutex_);
        events_.push_back(std::move(e));
    }

    std::string address_;
    BluetoothRelayTransport relay_;
    mutable std::mutex mutex_;
    std::vector<TransportEvent> events_;
    bool started_ = false;
};

// #35: host a game over Bluetooth. The local player is a relay peer whose
// sink writes framed events back to the render loop; remote peers use RFCOMM.
class BluetoothHostLink : public NetLink {
public:
    BluetoothHostLink(std::string snapshot = "snapshot.json",
                      std::string stats = "stats.json")
        : relay_([this](PeerId peer, const std::string& bytes) {
              return sink(peer, bytes);
          }),
          room_(relay_, std::move(snapshot), std::move(stats)) {
        activeBluetoothRelay() = &relay_;
    }
    ~BluetoothHostLink() override {
        stop();
        if (activeBluetoothRelay() == &relay_) activeBluetoothRelay() = nullptr;
    }

    bool start() override {
        if (started_) return true;
        if (!android::bluetoothStartServer()) return false;
        applyDefaultAiPacing(room_);    // before the worker thread starts
        localPeer_ = relay_.connect();
        room_.pump();
        started_ = true;
        stopping_.store(false);
        worker_ = std::thread([this] {
            while (!stopping_.load()) {
                room_.pump();
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        });
        return true;
    }
    void stop() override {
        if (!started_) return;
        stopping_.store(true);
        if (worker_.joinable()) worker_.join();
        for (const auto& kv : btJavaIds()) relay_.close(kv.second);
        btJavaIds().clear();
        relay_.close(localPeer_);
        android::bluetoothStop();
        started_ = false;
    }
    bool connected() const override { return started_; }
    bool send(const nlohmann::json& msg) override {
        if (!started_) return false;
        room_.enqueueMessage(localPeer_, msg);
        return true;
    }
    std::vector<TransportEvent> drain() override {
        std::lock_guard<std::mutex> lock(outMutex_);
        std::vector<TransportEvent> out;
        out.swap(appOut_);
        return out;
    }

private:
    bool sink(PeerId peer, const std::string& bytes) {
        if (peer != localPeer_)
            return android::bluetoothSend(btJavaId(peer), bytes);
        std::string buf = bytes;
        std::vector<std::string> frames;
        if (decodeFrames(buf, frames) == FrameStatus::Error) return false;
        std::lock_guard<std::mutex> lock(outMutex_);
        for (auto& frame : frames)
            appOut_.push_back({TransportEventKind::Message, kHostPeer, std::move(frame)});
        return true;
    }

    BluetoothRelayTransport relay_;
    GameRoom room_;
    PeerId localPeer_ = kInvalidPeer;
    std::thread worker_;
    std::atomic<bool> stopping_{false};
    std::mutex outMutex_;
    std::vector<TransportEvent> appOut_;
    bool started_ = false;
};
#endif  // PLATFORM_ANDROID

}  // namespace rl
}  // namespace nepali
