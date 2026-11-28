// net/client_transport.cpp — non-blocking client TCP for native clients (#29).
#include "client_transport.hpp"

#include <cerrno>
#include <chrono>
#include <utility>

#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

// BSD/macOS have SO_NOSIGPIPE instead; the fallback keeps this file portable
// enough for the desktop builds in #48.
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

namespace nepali {

ClientTransport::ClientTransport(std::string host, int port)
    : host_(std::move(host)), port_(port) {}

ClientTransport::~ClientTransport() {
    stop();
}

bool ClientTransport::start() {
    bool expected = false;
    if (!running_.compare_exchange_strong(expected, true)) return false;
    thread_ = std::thread([this] { run(); });
    return true;
}

void ClientTransport::stop() {
    running_.store(false);
    if (thread_.joinable()) thread_.join();
    const int fd = fd_.exchange(-1);
    if (fd >= 0) ::close(fd);
}

bool ClientTransport::send(const nlohmann::json& msg) {
    const std::string payload = msg.dump();
    if (payload.size() > kMaxFrameBytes) return false;

    {
        std::lock_guard<std::mutex> lock(outMutex_);
        outBuf_ += encodeFrame(payload);
    }
    return connected_.load();  // best effort; #37 owns drop/rejoin semantics
}

std::vector<TransportEvent> ClientTransport::drainEvents() {
    std::vector<TransportEvent> out;
    std::lock_guard<std::mutex> lock(eventMutex_);
    out.reserve(events_.size());
    for (auto& event : events_) out.push_back(std::move(event));
    events_.clear();
    return out;
}

void ClientTransport::queueEvent(TransportEvent event) {
    std::lock_guard<std::mutex> lock(eventMutex_);
    events_.push_back(std::move(event));
}

void ClientTransport::queueHeartbeat() {
    const std::string payload = nlohmann::json{{"type", "ping"}}.dump();
    std::lock_guard<std::mutex> lock(outMutex_);
    outBuf_ += encodeFrame(payload);
}

int ClientTransport::openSocket() {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    const std::string service = std::to_string(port_);
    if (::getaddrinfo(host_.c_str(), service.c_str(), &hints, &res) != 0 || !res)
        return -1;

    const int fd = ::socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (fd < 0) {
        ::freeaddrinfo(res);
        return -1;
    }
#ifdef __APPLE__
    int noSigPipe = 1;  // macOS has no MSG_NOSIGNAL
    ::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &noSigPipe, sizeof noSigPipe);
#endif
    const int flags = ::fcntl(fd, F_GETFL, 0);
    ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    int rc = ::connect(fd, res->ai_addr, res->ai_addrlen);
    ::freeaddrinfo(res);

    if (rc < 0 && errno == EINPROGRESS) {
        pollfd pfd{};
        pfd.fd = fd;
        pfd.events = POLLOUT;
        const int pr = ::poll(&pfd, 1, kConnectTimeoutMs);
        if (pr <= 0) {  // timeout or poll error
            ::close(fd);
            return -1;
        }
        int soError = 0;
        socklen_t len = sizeof soError;
        if (::getsockopt(fd, SOL_SOCKET, SO_ERROR, &soError, &len) < 0 || soError != 0) {
            ::close(fd);
            return -1;
        }
        rc = 0;
    }
    if (rc < 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

bool ClientTransport::recvAvailable(int fd, std::string& inBuf) {
    char buf[4096];
    while (true) {
        const ssize_t n = ::recv(fd, buf, sizeof buf, 0);
        if (n > 0) {
            inBuf.append(buf, static_cast<std::size_t>(n));
            continue;
        }
        if (n == 0) return false;  // peer closed cleanly
        if (errno == EINTR) continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) return true;
        return false;
    }
}

void ClientTransport::flushOut(int fd) {
    std::lock_guard<std::mutex> lock(outMutex_);
    while (!outBuf_.empty()) {
        const ssize_t n = ::send(fd, outBuf_.data(), outBuf_.size(), MSG_NOSIGNAL);
        if (n > 0) {
            outBuf_.erase(0, static_cast<std::size_t>(n));
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        return;  // EAGAIN: poll() will call us again; real error: POLLIN/HUP ends the loop
    }
}

bool ClientTransport::decodeInto(std::string& inBuf) {
    std::vector<std::string> frames;
    while (true) {
        const FrameStatus status = decodeFrames(inBuf, frames);
        if (status == FrameStatus::Error) return false;  // malformed/oversized frame
        if (status == FrameStatus::NeedMore) break;
    }
    for (auto& frame : frames)
        queueEvent({TransportEventKind::Message, kHostPeer, std::move(frame)});
    return true;
}

void ClientTransport::run() {
    const int fd = openSocket();
    if (fd < 0) {
        connected_.store(false);
        if (running_.load())
            queueEvent({TransportEventKind::Disconnected, kHostPeer, ""});
        running_.store(false);
        return;
    }

    fd_.store(fd);
    connected_.store(true);
    if (running_.load())
        queueEvent({TransportEventKind::Connected, kHostPeer, ""});

    std::string inBuf;
    using Clock = std::chrono::steady_clock;
    auto lastRx = Clock::now();
    auto lastTx = lastRx;
    while (running_.load()) {
        bool haveOut = false;
        {
            std::lock_guard<std::mutex> lock(outMutex_);
            haveOut = !outBuf_.empty();
        }

        pollfd pfd{};
        pfd.fd = fd;
        pfd.events = POLLIN | (haveOut ? POLLOUT : 0);
        const int rc = ::poll(&pfd, 1, kPollTimeoutMs);
        if (!running_.load()) break;
        if (rc < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (rc > 0) {
            if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) break;
            if (pfd.revents & POLLIN) {
                if (!recvAvailable(fd, inBuf)) break;
                if (!decodeInto(inBuf)) break;
                lastRx = Clock::now();  // any frame, including a pong, counts
            }
            if (pfd.revents & POLLOUT) flushOut(fd);
        }

        // #41: proactively ping so a half-open Wi-Fi/TCP link is detected even
        // when the host sends no game events; drop it if nothing comes back.
        const auto now = Clock::now();
        if (now - lastTx >= std::chrono::milliseconds(kHeartbeatMs)) {
            queueHeartbeat();
            flushOut(fd);
            lastTx = now;
        }
        if (now - lastRx >= std::chrono::milliseconds(kStaleMs)) break;
    }

    connected_.store(false);
    // An intentional stop() means the app is going away; don't queue a fake
    // disconnect for a render loop that no longer exists.
    if (running_.load())
        queueEvent({TransportEventKind::Disconnected, kHostPeer, ""});
    running_.store(false);
}

}  // namespace nepali
