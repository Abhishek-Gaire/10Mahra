// net/game_room.cpp — host logic lifted out of the WebSocket server (#36).
#include "game_room.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>

namespace nepali {
namespace {
// #41: five pings at 5 s intervals can be missed before a peer is declared
// dead. Long enough for a Wi-Fi flap, short enough for AI takeover to feel
// prompt.
constexpr auto kPeerTimeout = std::chrono::seconds(20);
}  // namespace

GameRoom::GameRoom(Transport& transport, std::string snapshotPath,
                   std::string statsPath)
    : transport_(transport),
      store_("settings.json"),
      scenes_([this](const nlohmann::json& ev) { broadcast(ev); }),
      snapshots_(std::move(snapshotPath)),
      stats_(std::move(statsPath)) {
    store_.load();
    audio_.applySettings(store_.get());
    stats_.load();                       // #20: lifetime stats survive restarts

    // #15: remember an in-progress round if a valid save exists, but do NOT
    // resume it here. The player chooses Continue / New game after pressing
    // PLAY; until then the host stays on Home with an idle session. An empty
    // snapshot path (tests) means there is never anything to resume.
    nlohmann::json saved;
    GameSession probe;                   // validate without touching session_
    if (snapshots_.load(saved) && probe.fromJson(saved) &&
        probe.phase() != Phase::Idle) {
        saved_ = std::move(saved);
        hasSaved_ = true;
    }

    // Optional pacing for every host (server, --local, threaded, Bluetooth)
    // without plumbing: NEPALI_AI_DELAY_MS="2000,5000" (min,max in ms).
    if (const char* env = std::getenv("NEPALI_AI_DELAY_MS")) {
        int lo = 0, hi = 0;
        if (std::sscanf(env, "%d,%d", &lo, &hi) == 2) setAiPacing(lo, hi);
    }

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
    checkHeartbeat();
    checkHumanTurnTimeout();
    if (seatsDirty_) {
        seatsDirty_ = false;
        broadcast(seatsEvent());
    }
    // A seat may have flipped to AI on a disconnect: advance it before saving
    // so a resumed host never waits for a seat that nobody controls.
    if (snapshotDirty_) {
        snapshotDirty_ = false;
        driveAi();
        // Keep the pending save intact until it is resumed or replaced.
        if (!hasSaved_) snapshots_.save(session_.toJson());
    }
    if (aiPaced_) stepPacedAi();
}

void GameRoom::setAiPacing(int minMs, int maxMs) {
    aiPaced_ = maxMs > 0;
    aiMinMs_ = std::max(0, std::min(minMs, maxMs));
    aiMaxMs_ = std::max(0, maxMs);
    aiArmed_ = false;
    // Paced: the core must not auto-play the following AI seats itself.
    session_.setAiAutoRun(!aiPaced_);
}

void GameRoom::setHumanTurnTimeouts(std::chrono::milliseconds response,
                                    std::chrono::milliseconds grace) {
    humanTurnResponse_ = std::max(std::chrono::milliseconds::zero(), response);
    humanTurnGrace_ = std::max(std::chrono::milliseconds::zero(), grace);
    resetHumanTurnTimer();
}

void GameRoom::resetHumanTurnTimer() {
    watchedHumanTurnSeat_ = -1;
    humanTurnInGrace_ = false;
}

void GameRoom::checkHeartbeat() {
    if (!transport_.heartbeatEnabled()) return;
    const auto now = std::chrono::steady_clock::now();
    std::vector<PeerId> stale;
    for (const auto& [peer, seen] : lastSeen_)
        if (now - seen > kPeerTimeout) stale.push_back(peer);
    for (PeerId peer : stale) {
        lastSeen_.erase(peer);
        transport_.close(peer);  // notifies Disconnected -> AI takes the seat
    }
}

void GameRoom::checkHumanTurnTimeout() {
    const int seat = session_.phase() == Phase::TrumpSelection ? session_.picker()
                    : session_.phase() == Phase::Playing ? session_.turn() : -1;
    const bool connectedHuman = seat >= 0 && seat < 4 && session_.isHumanSeat(seat) &&
        std::any_of(seats_.begin(), seats_.end(), [seat](const auto& entry) {
            return entry.second == seat;
        });
    if (!connectedHuman) {
        resetHumanTurnTimer();
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    if (watchedHumanTurnSeat_ != seat) {
        watchedHumanTurnSeat_ = seat;
        humanTurnInGrace_ = false;
        humanTurnDeadline_ = now + humanTurnResponse_;
        return;
    }
    if (now < humanTurnDeadline_) return;
    if (!humanTurnInGrace_) {
        humanTurnInGrace_ = true;
        humanTurnDeadline_ = now + humanTurnGrace_;
        return;
    }

    auto humanSeats = session_.humanSeats();
    humanSeats[seat] = false;
    session_.setHumanSeats(humanSeats);
    resetHumanTurnTimer();
    snapshotDirty_ = true;  // pump() hands the timed-out turn to the AI below
}

// Non-blocking: never sleeps. The first pump() that sees a pending AI step
// arms a random deadline; a later pump() past it plays exactly one step.
// Arming on observation covers round start, resume-from-snapshot, a human's
// play, and a seat flipping to/from AI without touching those code paths.
void GameRoom::stepPacedAi() {
    if (!session_.aiTurnPending()) {
        aiArmed_ = false;               // human's turn / idle / round over
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (!aiArmed_) {
        std::uniform_int_distribution<int> pick(aiMinMs_, aiMaxMs_);
        aiDueAt_ = now + std::chrono::milliseconds(pick(aiRng_));
        aiArmed_ = true;
        return;
    }
    if (now < aiDueAt_) return;

    std::vector<nlohmann::json> events;
    session_.playAiTurn(events);        // exactly one step (auto-run is off)
    for (const auto& ev : events) emit(ev);
    snapshots_.save(session_.toJson());
    aiArmed_ = false;                   // re-armed next pump if more AI is due
}

void GameRoom::driveAi() {
    if (aiPaced_) return;               // stepPacedAi() owns the AI when paced
    std::vector<nlohmann::json> events;
    while (session_.playAiTurn(events)) {}
    for (const auto& ev : events) emit(ev);
}

bool GameRoom::gameActive() const {
    return session_.phase() == Phase::TrumpSelection ||
           session_.phase() == Phase::Playing;
}

bool GameRoom::resumable() const {
    const Phase p = session_.phase();
    return p == Phase::TrumpSelection || p == Phase::Playing ||
           p == Phase::RoundOver;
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
    lastSeen_[peer] = std::chrono::steady_clock::now();
    // Snapshot before adding the peer: a fresh connection must get `welcome`
    // first, not the fade-out/scene broadcasts meant for the other clients.
    const bool active = resumable();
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
            // #23: publish the new occupancy so every client's lobby (and the
            // newcomer's own seat card) shows who is actually at the table.
            seatsDirty_ = true;
            snapshotDirty_ = true;
            break;
        }
    }

    const int seat = seatOf(peer);
    sendToPeer(peer, welcomeEvent(seat));
    // #15: a reconnect mid-round gets the full redacted state snapshot — own
    // hand, public trick, turn/tens — so the client catches up in one event.
    if (active && seat >= 0) emit(session_.stateEvent(seat));
}

void GameRoom::processDisconnected(PeerId peer) {
    lastSeen_.erase(peer);
    auto it = seats_.find(peer);
    if (it == seats_.end()) return;
    if (it->second >= 0) {
        // #37 hands a dropped seat to the AI only while OTHER players are
        // still at the table. If the last peer leaves (host shutdown), freeze
        // the round instead: AI would play it out and #15 would resume a
        // finished game rather than the one the player was in.
        if (seats_.size() > 1) {
            auto hs = session_.humanSeats();
            hs[it->second] = false;
            session_.setHumanSeats(hs);
            seatsDirty_ = true;
            snapshotDirty_ = true;
        }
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
    const std::string type = ev.value("type", std::string());
    // #20: observe the authoritative round/match events at the single routing
    // point, so AI and human games are counted identically and only once.
    if (type == "round_over") {
        stats_.recordRound(ev);
        broadcast(statsEvent());
    } else if (type == "match_over") {
        stats_.recordMatch(ev);
        broadcast(statsEvent());
    }
    // Both deal_part and the reconnect state carry a seat's private hand.
    if (type == "deal_part" || type == "state")
        sendToSeat(ev.value("seat", -1), ev);
    else
        broadcast(ev);
}

nlohmann::json GameRoom::settingsEvent() const {
    return {{"type", "settings"}, {"settings", store_.get().toJson()}};
}

nlohmann::json GameRoom::statsEvent() const {
    return {{"type", "stats"}, {"stats", stats_.get().toJson()}};
}

nlohmann::json GameRoom::welcomeEvent(int seat) const {
    nlohmann::json ev = {{"type", "welcome"}, {"scene", scenes_.current()},
                         {"seat", seat},
                         {"settings", store_.get().toJson()},
                         {"stats", stats_.get().toJson()}};
    if (hasSaved_) ev["resume"] = true;   // client offers Continue / New game
    return ev;
}

nlohmann::json GameRoom::seatsEvent() const {
    std::array<bool, 4> taken{};       // false, false, false, false
    for (const auto& kv : seats_)
        if (kv.second >= 0) taken[kv.second] = true;
    return {{"type", "seats"}, {"seats", taken}};
}

void GameRoom::processMessage(PeerId peer, const nlohmann::json& msg) {
    if (!msg.is_object()) return;
    lastSeen_[peer] = std::chrono::steady_clock::now();
    const std::string type = msg.value("type", std::string());
    if (type == "ping") {           // #41: app-level heartbeat from native clients
        sendToPeer(peer, {{"type", "pong"}});
        return;
    }
    if (type == "pong") return;     // WS control pongs are handled in GameServer
    const int seat = seatOf(peer);

    if (type == "start_game") {
        std::vector<nlohmann::json> events;
        hasSaved_ = false;                         // "New game": drop the old save
        saved_ = nlohmann::json();
        session_.setRules(store_.get().rules);     // #14: lock rules before play
        session_.newGame(events);                  // chosen dealer, match reset
        scenes_.loadScene("gameplay");
        for (const auto& ev : events) emit(ev);
        snapshotDirty_ = true;
    } else if (type == "resume_game") {
        // "Continue previous game": only a seated player, only when a valid
        // save is waiting. Seats stay as they are now (humanSeats_ is not
        // part of the snapshot), so reconnecting peers keep their seats.
        if (!hasSaved_ || seat < 0 || gameActive()) return;
        if (!session_.fromJson(saved_)) {
            hasSaved_ = false;
            saved_ = nlohmann::json();
            sendToPeer(peer, {{"type", "error"},
                              {"message", "Saved game could not be loaded."}});
            return;
        }
        hasSaved_ = false;
        saved_ = nlohmann::json();
        scenes_.loadScene("gameplay");
        for (const auto& kv : seats_)
            if (kv.second >= 0) emit(session_.stateEvent(kv.second));
        seatsDirty_ = true;
        snapshotDirty_ = true;
    } else if (type == "next_round") {
        // Every round is independent; only the dealer carries over.
        if (session_.phase() == Phase::RoundOver) {
            std::vector<nlohmann::json> events;
            session_.startRound(events);
            for (const auto& ev : events) emit(ev);
            snapshotDirty_ = true;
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
        const int previous = seats_[peer];
        seats_[peer] = wanted;
        auto hs = session_.humanSeats();
        // The seat this peer was auto-seated in (or held before) must go back
        // to the AI, otherwise nobody controls it and the round stalls.
        if (previous >= 0 && previous != wanted) hs[previous] = false;
        hs[wanted] = true;
        session_.setHumanSeats(hs);
        sendToPeer(peer, {{"type", "joined"}, {"seat", wanted}});
        if (resumable()) emit(session_.stateEvent(wanted));
        seatsDirty_ = true;
        snapshotDirty_ = true;
    } else if (type == "pick_trump") {
        // #25: a client may only act for its own seat.
        if (seat < 0 || seat != session_.picker()) {
            sendToPeer(peer, {{"type", "error"},
                              {"message", "It is not your seat to pick trump."}});
            return;
        }
        const std::string s = msg.value("suit", std::string());
        Suit suit;
        const bool wasHuman = session_.isHumanSeat(seat);
        if (!wasHuman) {
            auto humanSeats = session_.humanSeats();
            humanSeats[seat] = true;  // a valid foreground action reclaims its seat
            session_.setHumanSeats(humanSeats);
        }
        std::vector<nlohmann::json> events;
        auto result = GameSession::PickResult::InvalidSuit;
        if (s.size() == 1 && suitFromChar(s[0], suit))
            result = session_.pickTrump(seat, suit, events);
        if (result == GameSession::PickResult::Ok) {
            resetHumanTurnTimer();
            for (const auto& ev : events) emit(ev);
            snapshotDirty_ = true;
        } else {
            if (!wasHuman) {
                auto humanSeats = session_.humanSeats();
                humanSeats[seat] = false;
                session_.setHumanSeats(humanSeats);
            }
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
        const bool wasHuman = session_.isHumanSeat(seat);
        if (!wasHuman) {
            auto humanSeats = session_.humanSeats();
            humanSeats[seat] = true;  // a valid foreground action reclaims its seat
            session_.setHumanSeats(humanSeats);
        }
        std::vector<nlohmann::json> events;
        auto result = session_.playSeatCard(seat, card, events);
        if (result == GameSession::PlayResult::Ok) {
            resetHumanTurnTimer();
            for (const auto& ev : events) emit(ev);
            snapshotDirty_ = true;
        } else {
            if (!wasHuman) {
                auto humanSeats = session_.humanSeats();
                humanSeats[seat] = false;
                session_.setHumanSeats(humanSeats);
            }
            sendToPeer(peer, {{"type", "error"},
                              {"message", result == GameSession::PlayResult::NotYourTurn
                                   ? "It is not your turn."
                                   : "You must follow suit if you can."}});
        }
    } else if (type == "hint") {
        // #10: suggest a card from the requester's own hand. Only that seat
        // receives the answer, and asking never changes the game state.
        if (seat < 0 || seat != session_.turn() ||
            session_.phase() != Phase::Playing) {
            sendToPeer(peer, {{"type", "error"}, {"message", "It is not your turn."}});
            return;
        }
        const Card card = session_.hintCard(seat);
        if (!card.valid()) {
            sendToPeer(peer, {{"type", "error"}, {"message", "No hint available."}});
            return;
        }
        sendToPeer(peer, {{"type", "hint"}, {"seat", seat}, {"card", card.id()}});
    } else if (type == "goto_scene") {
        const std::string scene = msg.value("scene", std::string("home"));
        if (scene != "home" && scene != "lobby" && scene != "settings" &&
            scene != "gameplay" && scene != "stats" && scene != "howto" &&
            scene != "host") return;
        if (scene != "gameplay") session_.reset();
        scenes_.loadScene(scene);
        snapshotDirty_ = true;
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
    } else if (type == "set_player_name") {
        // #4: names are public settings, but still validate the seat and type
        // before touching the store (the same rule as set_setting/set_rules).
        const int seat = msg.value("seat", -1);
        if (seat < 0 || seat > 3) return;
        if (!msg.contains("name") || !msg["name"].is_string()) return;
        store_.setPlayerName(seat, msg["name"].get<std::string>());
        broadcast(settingsEvent());
    } else if (type == "set_rules") {
        // #14: validated in Rules::fromJson — bad values are ignored rather
        // than trusted from a client. Applied at the next start_game().
        if (!msg.contains("rules") || !msg["rules"].is_object()) return;
        store_.setRules(Rules::fromJson(msg["rules"], store_.get().rules));
        broadcast(settingsEvent());
    } else if (type == "reset_settings") {
        store_.resetToDefaults();
        audio_.applySettings(store_.get());
        broadcast(settingsEvent());
    } else if (type == "reset_stats") {
        stats_.reset();
        broadcast(statsEvent());
    } else if (type == "confirm_leave") {
        session_.reset();
        scenes_.loadScene("home");
        snapshotDirty_ = true;
    }
}

}  // namespace nepali
