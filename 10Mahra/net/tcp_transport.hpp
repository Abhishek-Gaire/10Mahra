// net/tcp_transport.hpp — native-client transport (#29) on the #36 seam.
//
// Non-blocking TCP with length-prefixed JSON (the shared wire codec). The
// owning server drives it from its select() loop: onReadable()/onWritable().
// No game logic here — connect/message/disconnect go straight to GameRoom.
#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include "socket_compat.hpp"
#include "transport.hpp"

namespace nepali {

class TcpTransport : public Transport {
public:
    TcpTransport(int port, std::function<PeerId()> allocate);
    ~TcpTransport() override { stop(); }

    bool start();
    void stop();                // close the listener and every client socket               // create a non-blocking listening socket
    sock::handle fd() const { return listenFd_; }
    int boundPort() const;       // actual port after start() (port 0 = ephemeral)

    void onReadable();          // accept new clients on the listening socket
    void onWritable();          // flush pending bytes
    void reap();                // drop closed connections

    // The owner's select() loop must watch accepted client sockets too.
    void addToFdSets(fd_set& rfds, fd_set& wfds, int& maxFd) const;
    void onFdEvents(const fd_set& rfds, const fd_set& wfds);

    bool send(PeerId peer, const nlohmann::json& msg) override;
    void broadcast(const nlohmann::json& msg) override;
    void close(PeerId peer) override;

    std::size_t peerCount() const;

private:
    struct Conn {
        PeerId peer = kInvalidPeer;
        sock::handle fd = sock::invalid;
        std::string inBuf;
        std::string outBuf;
        bool dead = false;
    };

    void acceptNew();
    void readConn(Conn& c);
    void flush(Conn& c);
    void closeConn(Conn& c);
    Conn* find(PeerId peer);

    int port_;
    sock::handle listenFd_ = sock::invalid;
    std::function<PeerId()> allocate_;
    std::vector<Conn> conns_;
};

}  // namespace nepali
