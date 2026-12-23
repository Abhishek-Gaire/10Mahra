// web/wasm_host.cpp — in-browser host for the Instant Games build.
//
// This is the wasm equivalent of LocalLink (client_rl/net_link.hpp): GameRoom
// runs in-process over a LoopbackTransport, and JS drives it with pump().
#include <emscripten.h>

#include <deque>
#include <memory>
#include <string>
#include <utility>

#include "game_room.hpp"
#include "loopback_transport.hpp"

using namespace nepali;

namespace {
LoopbackTransport wire;
std::unique_ptr<GameRoom> room;
PeerId peer = kInvalidPeer;
std::deque<std::string> outbox;
std::string current;                 // keeps the returned c_str() alive

void collect() {
    for (const auto& s : wire.sent()) outbox.push_back(s.msg.dump());
    wire.clearSent();
}
}  // namespace

extern "C" {

// Call once, after saved files (if any) were written into the virtual FS.
EMSCRIPTEN_KEEPALIVE void host_start(int aiMinMs, int aiMaxMs) {
    // GameRoom registers its handler in its constructor, so create it BEFORE
    // connecting the loopback peer, otherwise `welcome` is lost (same as LocalLink).
    room = std::make_unique<GameRoom>(wire, "snapshot.json", "stats.json");
    room->setAiPacing(aiMinMs, aiMaxMs);          // e.g. 250, 2000
    peer = wire.connect();
    room->pump();
    collect();
}

EMSCRIPTEN_KEEPALIVE void host_send(const char* json) {
    if (!room) return;
    wire.deliverText(peer, json);
    room->pump();
    collect();
}

// Call every animation frame / 50 ms so paced AI deadlines fire.
EMSCRIPTEN_KEEPALIVE void host_pump() {
    if (!room) return;
    room->pump();
    collect();
}

// Returns the next outbound JSON message, or "" when the queue is empty.
EMSCRIPTEN_KEEPALIVE const char* host_next() {
    if (outbox.empty()) { current.clear(); return current.c_str(); }
    current = std::move(outbox.front());
    outbox.pop_front();
    return current.c_str();
}

EMSCRIPTEN_KEEPALIVE void host_stop() {
    if (room) {
        wire.disconnect(peer);
        wire.setHandler({});   // room is about to die; drop the dangling handler
    }
    room.reset();
}

}  // extern "C"
