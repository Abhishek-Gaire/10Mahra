// net/game_room.hpp — #36 host layer: owns GameSession and all seat/privacy
// routing. It talks only to a Transport, never to sockets, raylib or HTML.
//
// Network callbacks may arrive on other threads; they enqueue events, and the
// host thread drains them in pump() so the session is always touched serially.
#pragma once

#include <chrono>
#include <cstddef>
#include <deque>
#include <map>
#include <mutex>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

#include "audio_manager.hpp"
#include "game_core.hpp"
#include "scene_manager.hpp"
#include "settings_store.hpp"
#include "snapshot_store.hpp"
#include "stats_store.hpp"
#include "transport.hpp"

namespace nepali {

class GameRoom {
public:
    // `snapshotPath` may be empty to disable #15 persistence (tests, or a
    // client that only wants an in-memory room).
    explicit GameRoom(Transport& transport, std::string snapshotPath = "snapshot.json",
                      std::string statsPath = "stats.json");

    // Thread-safe entry points: transports call these from their own threads.
    void onConnected(PeerId peer);
    void onDisconnected(PeerId peer);
    void enqueueMessage(PeerId peer, const std::string& text);
    void enqueueMessage(PeerId peer, const nlohmann::json& msg);

    // Called by the host/render loop: processes all queued events in order.
    void pump();

    // Server-side AI "thinking time". Each AI action (trump pick or card)
    // is played no sooner than a random delay in [minMs, maxMs] after it
    // became the next action. Never blocks: pump() just checks a deadline.
    // maxMs <= 0 disables pacing (default; AI plays in one burst as before).
    void setAiPacing(int minMs, int maxMs);
    bool aiPaced() const { return aiPaced_; }

    // Human gameplay actions get a response window followed by a grace window.
    // If both expire, AI takes the seat; a valid later action lets the peer reclaim it.
    void setHumanTurnTimeouts(std::chrono::milliseconds response,
                              std::chrono::milliseconds grace);

    // A valid unfinished game is waiting on disk. It is NOT loaded into the
    // session until a seated client sends `resume_game` (Home -> PLAY ->
    // "Continue"); `start_game` discards it.
    bool hasSavedGame() const { return hasSaved_; }

    bool gameActive() const;
    const GameSession& session() const { return session_; }
    std::size_t peerCount() const;

    // Used by the server adapter so a socket that has upgraded but whose
    // Connected event has not been processed yet cannot receive broadcasts
    // ahead of its `welcome` (the old "c.ws still false" guarantee).
    bool hasPeer(PeerId peer) const;
    std::vector<PeerId> peers() const;

private:
    enum class Kind { Connected, Disconnected, Message };
    struct Incoming {
        Kind kind;
        PeerId peer;
        nlohmann::json msg;
    };

    void processConnected(PeerId peer);
    void processDisconnected(PeerId peer);
    void processMessage(PeerId peer, const nlohmann::json& msg);
    void checkHeartbeat();  // #41: drop peers that stopped answering pings
    void checkHumanTurnTimeout();
    void resetHumanTurnTimer();

    // #15: after a reconnect/AI takeover, let the AI finish any pending turn
    // and emit the resulting events before persisting the new state.
    void driveAi();

    // Paced mode: play at most ONE pending AI step once its deadline passed.
    void stepPacedAi();

    // #15: any non-idle phase can be handed to a reconnecting client.
    bool resumable() const;

    // #25: private deals go to one seat, everything else is public.
    void emit(const nlohmann::json& ev);
    void sendToSeat(int seat, const nlohmann::json& ev);
    void sendToPeer(PeerId peer, const nlohmann::json& ev);
    void broadcast(const nlohmann::json& ev);

    int seatOf(PeerId peer) const;
    nlohmann::json settingsEvent() const;
    nlohmann::json statsEvent() const;
    nlohmann::json welcomeEvent(int seat) const;
    nlohmann::json seatsEvent() const;

    Transport& transport_;
    mutable std::mutex queueMutex_;
    std::deque<Incoming> queue_;

    std::map<PeerId, int> seats_;  // peer -> seat (-1 = spectator)
    // #41: last time each peer sent anything (incl. a ping/pong).
    std::unordered_map<PeerId, std::chrono::steady_clock::time_point> lastSeen_;
    GameSession session_;
    SettingsStore store_;
    AudioManager audio_;
    SceneManager scenes_;
    SnapshotStore snapshots_;
    StatsStore stats_;
    bool seatsDirty_ = false;
    bool snapshotDirty_ = false;

    // Applies while a connected human owns the current gameplay action.
    std::chrono::milliseconds humanTurnResponse_{20000};
    std::chrono::milliseconds humanTurnGrace_{20000};
    int watchedHumanTurnSeat_ = -1;
    bool humanTurnInGrace_ = false;
    std::chrono::steady_clock::time_point humanTurnDeadline_{};

    // Saved game found at startup, held aside until the player asks for it.
    // While it is pending the on-disk snapshot must not be overwritten by the
    // (idle) live session.
    bool hasSaved_ = false;
    nlohmann::json saved_;

    // AI pacing (see setAiPacing). aiArmed_ == a deadline is running for the
    // currently pending AI step; it is cleared when that step is played or
    // when no AI step is pending any more (human's turn, round over, reset).
    bool aiPaced_ = false;
    bool aiArmed_ = false;
    int aiMinMs_ = 0;
    int aiMaxMs_ = 0;
    std::chrono::steady_clock::time_point aiDueAt_{};
    std::mt19937 aiRng_{std::random_device{}()};
};

}  // namespace nepali
