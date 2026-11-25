// net/game_room.cpp — host logic lifted out of the WebSocket server (#36).
#include "game_room.hpp"

#include <array>
#include <utility>
#include <vector>

namespace nepali {

GameRoom::GameRoom(Transport& transport)
    : transport_(transport),
      store_("settings.json"),
      scenes_([this](const nlohmann::json& ev) { broadcast(ev); }) {
    store_.load();
    audio_.applySettings(store_.get());

    // One place turns transport events into host events, for every transport
    // (loopback, TCP, Bluetooth relay). Callbacks may come from other threads;
    // they only enqueue, and pump() processes them serially on the host thread.
    transport_.setHandler([this](const TransportEvent& event) {
        switch (event.kind) {
            case TransportEventKind::Connected:    onConnected(event.peer); break;
            case TransportEventKind::Disconnected: onDisconnected(event.peer); break;
            case TransportEventKind::Message:      enqueueMessage(event.peer, event.text); break;
        }
    });
}

void GameRoom::onConnected(PeerId peer) {
    std::lock_guard<std::mutex> lock(queueMutex_);
    queue_.push_back({Kind::Connected, peer, nlohmann::json()});
}

void GameRoom::onDisconnected(PeerId peer) {
    std::lock_guard<std::mutex> lock(queueMutex_);
    queue_.push_back({Kind::Disconnected, peer, nlohmann::json()});
}

void GameRoom::enqueueMessage(PeerId peer, const std::string& text) {
    nlohmann::json msg;
    try {
        msg = nlohmann::json::parse(text);
    } catch (const std::exception&) {
        return;  // malformed input is ignored, never crashes the host
    }
    enqueueMessage(peer, msg);
}

void GameRoom::enqueueMessage(PeerId peer, const nlohmann::json& msg) {
    std::lock_guard<std::mutex> lock(queueMutex_);
    queue_.push_back({Kind::Message, peer, msg});
}

void GameRoom::pump() {
    std::deque<Incoming> batch;
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        batch.swap(queue_);
    }
    for (const auto& event : batch) {
        switch (event.kind) {
            case Kind::Connected:    processConnected(event.peer); break;
            case Kind::Disconnected: processDisconnected(event.peer); break;
            case Kind::Message:      processMessage(event.peer, event.msg); break;
        }
    }
    if (seatsDirty_) {
        seatsDirty_ = false;
        broadcast(seatsEvent());
    }
}

bool GameRoom::gameActive() const {
    return session_.phase() == Phase::TrumpSelection ||
           session_.phase() == Phase::Playing;
}

std::size_t GameRoom::peerCount() const {
    std::lock_guard<std::mutex> lock(queueMutex_);
    return seats_.size();
}

bool GameRoom::hasPeer(PeerId peer) const {
    std::lock_guard<std::mutex> lock(queueMutex_);
    return seats_.find(peer) != seats_.end();
}

std::vector<PeerId> GameRoom::peers() const {
    std::lock_guard<std::mutex> lock(queueMutex_);
    std::vector<PeerId> out;
    out.reserve(seats_.size());
    for (const auto& kv : seats_) out.push_back(kv.first);
    return out;
}

int GameRoom::seatOf(PeerId peer) const {
    auto it = seats_.find(peer);
    return it == seats_.end() ? kInvalidPeer : it->second;
}

void GameRoom::processConnected(PeerId peer) {
    // Snapshot before adding the peer: a fresh connection must get `welcome`
    // first, not the fade-out/scene broadcasts meant for the other clients.
    const bool active = gameActive();
    if (!active && scenes_.current() == "gameplay") scenes_.loadScene("home");

    seats_[peer] = kInvalidPeer;

    // #25: auto-seat the first arrivals so single-player keeps working; extra
    // clients become spectators until they send `join {seat}`.
    bool taken[4] = {false, false, false, false};
    for (const auto& kv : seats_)
        if (kv.first != peer && kv.second >= 0) taken[kv.second] = true;
    for (int seat = 0; seat < 4; ++seat) {
        if (!taken[seat]) {
            seats_[peer] = seat;
            auto hs = session_.humanSeats();
            hs[seat] = true;
            session_.setHumanSeats(hs);
            break;
        }
    }

    const int seat = seatOf(peer);
    sendToPeer(peer, welcomeEvent(seat));
    // Reconnecting mid-round gets only *its own* hand, never another seat's.
    if (active && seat >= 0) sendToSeat(seat, session_.dealPartEvent(seat));
}

void GameRoom::processDisconnected(PeerId peer) {
    auto it = seats_.find(peer);
    if (it == seats_.end()) return;
    if (it->second >= 0) {
        auto hs = session_.humanSeats();
        hs[it->second] = false;       // AI takes over until someone rejoins
        session_.setHumanSeats(hs);
        seatsDirty_ = true;
    }
    seats_.erase(it);
}

void GameRoom::sendToPeer(PeerId peer, const nlohmann::json& ev) {
    if (peer == kInvalidPeer) return;
    transport_.send(peer, ev);
}

void GameRoom::sendToSeat(int seat, const nlohmann::json& ev) {
    if (seat < 0) return;             // spectators get no hands
    for (const auto& kv : seats_)
        if (kv.second == seat) transport_.send(kv.first, ev);
}

void GameRoom::broadcast(const nlohmann::json& ev) {
    transport_.broadcast(ev);
}

void GameRoom::emit(const nlohmann::json& ev) {
    if (ev.value("type", "") == "deal_part")
        sendToSeat(ev.value("seat", -1), ev);
    else
        broadcast(ev);
}

nlohmann::json GameRoom::settingsEvent() const {
    return {{"type", "settings"}, {"settings", store_.get().toJson()}};
}

nlohmann::json GameRoom::welcomeEvent(int seat) const {
    return {{"type", "welcome"}, {"scene", scenes_.current()}, {"seat", seat},
            {"settings", store_.get().toJson()}};
}

nlohmann::json GameRoom::seatsEvent() const {
    std::array<bool, 4> taken{};       // false, false, false, false
    for (const auto& kv : seats_)
        if (kv.second >= 0) taken[kv.second] = true;
    return {{"type", "seats"}, {"seats", taken}};
}

void GameRoom::processMessage(PeerId peer, const nlohmann::json& msg) {
    if (!msg.is_object()) return;
    const std::string type = msg.value("type", std::string());
    const int seat = seatOf(peer);

    if (type == "start_game") {
        std::vector<nlohmann::json> events;
        session_.newGame(events);                  // dealer=East, round 1
        scenes_.loadScene("gameplay");
        for (const auto& ev : events) emit(ev);
    } else if (type == "next_round") {
        // Every round is independent; only the dealer carries over.
        if (session_.phase() == Phase::RoundOver) {
            std::vector<nlohmann::json> events;
            session_.startRound(events);
            for (const auto& ev : events) emit(ev);
        }
    } else if (type == "join") {
        const int wanted = msg.value("seat", -1);
        if (wanted < 0 || wanted > 3) {
            sendToPeer(peer, {{"type", "error"}, {"message", "Invalid seat."}});
            return;
        }
        for (const auto& kv : seats_)
            if (kv.first != peer && kv.second == wanted) {
                sendToPeer(peer, {{"type", "error"}, {"message", "That seat is taken."}});
                return;
            }
        if (seats_.find(peer) == seats_.end()) seats_[peer] = kInvalidPeer;
        seats_[peer] = wanted;
        auto hs = session_.humanSeats();
        hs[wanted] = true;
        session_.setHumanSeats(hs);
        sendToPeer(peer, {{"type", "joined"}, {"seat", wanted}});
        if (gameActive()) sendToSeat(wanted, session_.dealPartEvent(wanted));
        seatsDirty_ = true;
    } else if (type == "pick_trump") {
        // #25: a client may only act for its own seat.
        if (seat < 0 || seat != session_.picker()) {
            sendToPeer(peer, {{"type", "error"},
                              {"message", "It is not your seat to pick trump."}});
            return;
        }
        const std::string s = msg.value("suit", std::string());
        Suit suit;
        std::vector<nlohmann::json> events;
        auto result = GameSession::PickResult::InvalidSuit;
        if (s.size() == 1 && suitFromChar(s[0], suit))
            result = session_.pickTrump(seat, suit, events);
        if (result == GameSession::PickResult::Ok) {
            for (const auto& ev : events) emit(ev);
        } else {
            sendToPeer(peer, {{"type", "error"},
                              {"message", result == GameSession::PickResult::NotSelecting
                                   ? "It is not your turn to pick trump."
                                   : "Invalid suit — use S, H, D or C."}});
        }
    } else if (type == "play_card") {
        if (seat < 0 || seat != session_.turn()) {
            sendToPeer(peer, {{"type", "error"}, {"message", "It is not your turn."}});
            return;
        }
        const Card card = Card::fromId(msg.value("card", std::string()));
        std::vector<nlohmann::json> events;
        auto result = session_.playSeatCard(seat, card, events);
        if (result == GameSession::PlayResult::Ok) {
            for (const auto& ev : events) emit(ev);
        } else {
            sendToPeer(peer, {{"type", "error"},
                              {"message", result == GameSession::PlayResult::NotYourTurn
                                   ? "It is not your turn."
                                   : "You must follow suit if you can."}});
        }
    } else if (type == "goto_scene") {
        const std::string scene = msg.value("scene", std::string("home"));
        if (scene != "home" && scene != "settings" && scene != "gameplay") return;
        if (scene != "gameplay") session_.reset();
        scenes_.loadScene(scene);
    } else if (type == "set_setting") {
        // Never trust the client: check types before touching the store.
        const std::string key = msg.value("key", std::string());
        if (key == "music" && msg.contains("value") && msg["value"].is_number())
            store_.setMusic(msg["value"].get<double>());
        else if (key == "sfx" && msg.contains("value") && msg["value"].is_number())
            store_.setSfx(msg["value"].get<double>());
        else if (key == "speed" && msg.contains("value") && msg["value"].is_string())
            store_.setSpeed(msg["value"].get<std::string>());
        else if (key == "language" && msg.contains("value") && msg["value"].is_string())
            store_.setLanguage(msg["value"].get<std::string>());
        audio_.applySettings(store_.get());
        broadcast(settingsEvent());
    } else if (type == "reset_settings") {
        store_.resetToDefaults();
        audio_.applySettings(store_.get());
        broadcast(settingsEvent());
    } else if (type == "confirm_leave") {
        session_.reset();
        scenes_.loadScene("home");
    }
}

}  // namespace nepali
