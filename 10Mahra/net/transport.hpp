// net/transport.hpp — #36: transport seam between the wire and the game host.
//
// A Transport only moves JSON messages and reports peer lifecycle. It knows
// nothing about game rules, seats or hand privacy — that lives in GameRoom.
// The same wire codec (4-byte length + UTF-8 JSON) is used by TCP and by the
// Bluetooth relay, so #29/#35 plug into this interface without touching core.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace nepali {

using PeerId = int;
constexpr PeerId kInvalidPeer = -1;

enum class TransportEventKind { Connected, Message, Disconnected };

struct TransportEvent {
    TransportEventKind kind = TransportEventKind::Message;
    PeerId peer = kInvalidPeer;
    std::string text;  // JSON payload when kind == Message
};

class Transport {
public:
    using Handler = std::function<void(const TransportEvent&)>;

    virtual ~Transport() = default;

    // The host (GameRoom) registers one handler. Implementations call it for
    // connect / message / disconnect; it may be invoked from another thread,
    // so GameRoom enqueues events and processes them serially in pump().
    void setHandler(Handler handler) { handler_ = std::move(handler); }

    virtual bool send(PeerId peer, const nlohmann::json& msg) = 0;
    virtual void broadcast(const nlohmann::json& msg) = 0;
    virtual void close(PeerId peer) = 0;

    // #41: in-process loopback peers never send wire heartbeats, so GameRoom
    // must not time them out. Real transports (TCP/Bluetooth/WS) keep the
    // default and either send app-level pings or rely on WS control frames.
    virtual bool heartbeatEnabled() const { return true; }

protected:
    void notify(TransportEvent event) const {
        if (handler_) handler_(event);
    }

private:
    Handler handler_;
};

// ---- Shared wire codec --------------------------------------------------
// One framed JSON message = big-endian uint32 byte length + UTF-8 JSON.
// 1 MiB cap stops a corrupt/huge Bluetooth frame from exhausting memory.
constexpr std::size_t kMaxFrameBytes = 1u << 20;

inline std::string encodeFrame(const std::string& payload) {
    std::string out;
    const uint32_t n = static_cast<uint32_t>(payload.size());
    for (int i = 3; i >= 0; --i)
        out.push_back(static_cast<char>((n >> (i * 8)) & 0xFF));
    out += payload;
    return out;
}

enum class FrameStatus { NeedMore, Ok, Error };

// Drains every complete frame from `in`. Returns Ok if at least one frame was
// decoded, NeedMore if the buffer ends mid-frame, Error on an oversized length.
inline FrameStatus decodeFrames(std::string& in, std::vector<std::string>& out) {
    FrameStatus status = FrameStatus::NeedMore;
    while (in.size() >= 4) {
        uint32_t n = 0;
        for (int i = 0; i < 4; ++i)
            n = (n << 8) | static_cast<unsigned char>(in[static_cast<std::size_t>(i)]);
        if (n > kMaxFrameBytes) return FrameStatus::Error;
        if (in.size() < static_cast<std::size_t>(4) + n) break;
        out.push_back(in.substr(4, n));
        in.erase(0, static_cast<std::size_t>(4) + n);
        status = FrameStatus::Ok;
    }
    return status;
}

}  // namespace nepali
