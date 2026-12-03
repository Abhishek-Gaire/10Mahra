// net/tcp_transport.cpp — non-blocking TCP framing for native clients (#36/#29).
#include "tcp_transport.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <utility>

#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

namespace nepali {

TcpTransport::TcpTransport(int port, std::function<PeerId()> allocate)
    : port_(port), allocate_(std::move(allocate)) {}

bool TcpTransport::start() {
    listenFd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listenFd_ < 0) return false;
    int one = 1;
    ::setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(static_cast<uint16_t>(port_));
    if (::bind(listenFd_, reinterpret_cast<sockaddr*>(&addr), sizeof addr) < 0) {
        ::close(listenFd_);
        listenFd_ = -1;
        return false;
    }
    if (::listen(listenFd_, 16) < 0) {
        ::close(listenFd_);
        listenFd_ = -1;
        return false;
    }
    int flags = ::fcntl(listenFd_, F_GETFL, 0);
    ::fcntl(listenFd_, F_SETFL, flags | O_NONBLOCK);
    return true;
}

void TcpTransport::stop() {
    for (auto& c : conns_) closeConn(c);  // notifies Disconnected per client
    conns_.clear();
    if (listenFd_ >= 0) {
        ::close(listenFd_);
        listenFd_ = -1;
    }
}

int TcpTransport::boundPort() const {
    if (listenFd_ < 0) return 0;
    sockaddr_in addr{};
    socklen_t len = sizeof addr;
    if (::getsockname(listenFd_, reinterpret_cast<sockaddr*>(&addr), &len) < 0)
        return 0;
    return ntohs(addr.sin_port);
}

void TcpTransport::acceptNew() {
    while (true) {
        int fd = ::accept(listenFd_, nullptr, nullptr);
        if (fd < 0) return;
        int flags = ::fcntl(fd, F_GETFL, 0);
        ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        Conn c;
        c.fd = fd;
        c.peer = allocate_ ? allocate_() : static_cast<PeerId>(conns_.size() + 1);
        conns_.push_back(std::move(c));
        notify({TransportEventKind::Connected, conns_.back().peer, ""});
    }
}

TcpTransport::Conn* TcpTransport::find(PeerId peer) {
    for (auto& c : conns_)
        if (!c.dead && c.peer == peer) return &c;
    return nullptr;
}

void TcpTransport::flush(Conn& c) {
    while (!c.outBuf.empty()) {
        ssize_t n = ::send(c.fd, c.outBuf.data(), c.outBuf.size(), MSG_NOSIGNAL);
        if (n > 0) {
            c.outBuf.erase(0, static_cast<std::size_t>(n));
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
        if (n < 0 && errno == EINTR) continue;
        closeConn(c);
        return;
    }
}

void TcpTransport::closeConn(Conn& c) {
    if (c.dead) return;
    const PeerId peer = c.peer;
    c.dead = true;
    if (c.fd >= 0) ::close(c.fd);
    c.fd = -1;
    notify({TransportEventKind::Disconnected, peer, ""});
}

void TcpTransport::onReadable() {
    acceptNew();  // listening socket became readable
}

void TcpTransport::readConn(Conn& c) {
    char buf[4096];
    while (true) {
        ssize_t n = ::recv(c.fd, buf, sizeof buf, 0);
        if (n > 0) {
            c.inBuf.append(buf, static_cast<std::size_t>(n));
            continue;
        }
        if (n == 0) { closeConn(c); return; }
        if (errno == EAGAIN || errno == EWOULDBLOCK) break;
        if (errno == EINTR) continue;
        closeConn(c);
        return;
    }
    if (c.dead) return;

    std::vector<std::string> frames;
    while (true) {
        FrameStatus st = decodeFrames(c.inBuf, frames);
        if (st == FrameStatus::Error) { closeConn(c); return; }
        if (st == FrameStatus::NeedMore) break;
    }
    for (const auto& frame : frames)
        notify({TransportEventKind::Message, c.peer, frame});
}

void TcpTransport::onWritable() {
    for (auto& c : conns_)
        if (!c.dead && !c.outBuf.empty()) flush(c);
}

void TcpTransport::addToFdSets(fd_set& rfds, fd_set& wfds, int& maxFd) const {
    for (const auto& c : conns_) {
        if (c.dead || c.fd < 0) continue;
        FD_SET(c.fd, &rfds);
        if (!c.outBuf.empty()) FD_SET(c.fd, &wfds);
        if (c.fd > maxFd) maxFd = c.fd;
    }
}

void TcpTransport::onFdEvents(const fd_set& rfds, const fd_set& wfds) {
    for (auto& c : conns_) {
        if (c.dead) continue;
        if (FD_ISSET(c.fd, &rfds)) readConn(c);
        if (!c.dead && FD_ISSET(c.fd, &wfds)) flush(c);
    }
}

bool TcpTransport::send(PeerId peer, const nlohmann::json& msg) {
    Conn* c = find(peer);
    if (!c) return false;
    c->outBuf += encodeFrame(msg.dump());
    flush(*c);  // best effort; select()/onWritable() retries the remainder
    return true;
}

void TcpTransport::broadcast(const nlohmann::json& msg) {
    const std::string frame = encodeFrame(msg.dump());
    for (auto& c : conns_) {
        if (c.dead) continue;
        c.outBuf += frame;
        flush(c);
    }
}

void TcpTransport::close(PeerId peer) {
    if (Conn* c = find(peer)) closeConn(*c);
}

std::size_t TcpTransport::peerCount() const {
    std::size_t n = 0;
    for (const auto& c : conns_)
        if (!c.dead) ++n;
    return n;
}

void TcpTransport::reap() {
    conns_.erase(std::remove_if(conns_.begin(), conns_.end(),
                                [](const Conn& c) { return c.dead; }),
                 conns_.end());
}

}  // namespace nepali
