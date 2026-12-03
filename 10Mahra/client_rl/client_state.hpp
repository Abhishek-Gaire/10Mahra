// client_rl/client_state.hpp — #28: the browser client's `state` + `apply()`
// ported to plain C++ so it is testable without raylib, sockets or a window.
//
// This is a *view* of the host's authoritative state. It only consumes the
// events GameRoom broadcasts over the framed-JSON transport; it never decides
// rules. The rendering layer reads these fields, the app sets `connected` and
// `uiBusy` (the two things that are about the local UI, not the game).
#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "card.hpp"
#include "rules.hpp"

namespace nepali {
namespace rl {

enum class Phase { Idle, Trump, Playing, RoundOver };
enum class Scene { Home, Lobby, Settings, Stats, HowTo, Host, Gameplay };

struct RoundRow {
    int round = 0;
    int winnerTeam = -1;                 // -1 = tie
    int dealer = 0;
    std::array<int, 2> tens{0, 0};
    std::array<int, 2> matchWins{0, 0};
    std::string reason = "tie";
};

// #19: one public event = one log line. The renderer formats the text from
// these fields so it stays bilingual; no private hand data is ever stored.
struct GameLogEntry {
    enum class Kind { Trump, Play, Trick, Round };
    Kind kind = Kind::Play;
    int seat = -1;                       // actor for Trump/Play, winner for Trick
    std::string card;                    // card id ("S14") or trump symbol ("♠")
    int round = 0;
    int trick = 0;
    int winnerTeam = -1;
    std::array<int, 2> tens{0, 0};
};

struct ClientSettings {
    double music = 0.8;
    double sfx = 1.0;
    std::string speed = "Normal";        // Slow | Normal | Fast
    std::string language = "English";    // English | Nepali
    std::string theme = "Emerald";      // #7: client-local table/card palette
    std::array<std::string, 4> playerNames{{"You", "Hari", "Sita", "Ram"}};
    Rules rules;

    void merge(const nlohmann::json& j);
};

struct ClientStats {
    int rounds = 0;
    std::array<int, 2> teamWins{0, 0};
    int ties = 0;
    int sweeps = 0;
    int matches = 0;
    std::array<int, 2> matchWins{0, 0};

    void merge(const nlohmann::json& j);
};

class ClientState {
public:
    // --- events -------------------------------------------------------
    // Applies one server event. Unknown types are ignored. Returns true if
    // the event was recognised (useful for tests and for queue accounting).
    bool apply(const nlohmann::json& ev);

    // --- identity / local UI ------------------------------------------
    int mySeat() const { return mySeat_; }
    void setMySeat(int seat) { mySeat_ = seat; }
    // View rotation: the table is always drawn from the local player's seat.
    // Screen slot 0 = South (me), 1 = West, 2 = North, 3 = East. Server seats stay
    // absolute everywhere else (network, rules, teams); only drawing uses slots.
    int viewSlot(int seat) const {
        return (seat < 0 || seat > 3) ? seat : ((seat - mySeat_) % 4 + 4) % 4;
    }
    int seatAtSlot(int slot) const {
        return (slot < 0 || slot > 3) ? slot : (slot + mySeat_) % 4;
    }
    void setConnected(bool on) { connected_ = on; }
    bool connected() const { return connected_; }
    // Host has an unfinished saved game; PLAY then offers Continue / New game.
    bool resumeAvailable() const { return resumeAvailable_; }
    // Set by the app while queued events are still animating; mirrors the
    // browser's `busy` flag so input is disabled until the table settles.
    void setUiBusy(bool busy) { uiBusy_ = busy; }
    bool uiBusy() const { return uiBusy_; }
    // #7: presentation only — no host event is sent for a theme change.
    void setTheme(const std::string& theme) { settings_.theme = theme; }
    void clearToast() { toast_.clear(); }
    void dismissModals() { roundOverVisible_ = false; matchOverVisible_ = false; }

    // --- snapshots of the host state ----------------------------------
    Phase phase() const { return phase_; }
    Scene scene() const { return scene_; }
    const ClientSettings& settings() const { return settings_; }
    const ClientStats& stats() const { return stats_; }
    const std::vector<RoundRow>& history() const { return history_; }
    const std::vector<GameLogEntry>& log() const { return log_; }
    const std::vector<Card>& hand() const { return hand_; }
    const std::array<int, 4>& counts() const { return counts_; }
    std::array<std::optional<Card>, 4> trick() const { return trick_; }
    std::optional<Suit> ledSuit() const { return ledSuit_; }
    std::optional<Suit> trump() const { return trump_; }
    int picker() const { return picker_; }
    int dealer() const { return dealer_; }
    int round() const { return round_; }
    int turn() const { return turn_; }
    int trickNumber() const { return trickNumber_; }
    std::array<int, 2> tens() const { return tens_; }
    std::array<int, 2> teamCards() const { return teamCards_; }
    std::array<int, 2> matchWins() const { return matchWins_; }
    int matchTarget() const { return matchTarget_; }
    bool matchOver() const { return matchOver_; }
    const std::array<bool, 4>& seats() const { return seats_; }
    int trickWinner() const { return trickWinner_; }
    // #3: the four cards of the trick just cleared, for the review panel.
    std::array<std::optional<Card>, 4> lastTrick() const { return lastTrick_; }
    int lastTrickWinner() const { return lastTrickWinner_; }
    const std::string& hintId() const { return hintId_; }
    const std::string& toast() const { return toast_; }

    bool roundOverVisible() const { return roundOverVisible_; }
    bool matchOverVisible() const { return matchOverVisible_; }
    bool tie() const { return tie_; }
    int winnerTeam() const { return winnerTeam_; }
    const std::string& reason() const { return reason_; }

    // Port of `playableCards()`: lead / follow-suit / void-anything. The
    // local `connected` and `uiBusy` guards are part of the port.
    std::vector<Card> playableCards() const;

    // --- commands (the app sends these to the host) -------------------
    // Helpers only; the app owns the transport.
    static nlohmann::json playCard(const Card& card) {
        return {{"type", "play_card"}, {"card", card.id()}};
    }
    static nlohmann::json pickTrump(Suit suit) {
        return {{"type", "pick_trump"}, {"suit", std::string(1, suitLetter(suit))}};
    }
    static nlohmann::json takeSeat(int seat) {
        return {{"type", "join"}, {"seat", seat}};
    }

private:
    void resetTable();
    void pushLog(GameLogEntry entry);
    void applyMatch(const nlohmann::json& ev);
    void recordHistory(const nlohmann::json& ev);

    static char suitLetter(Suit suit) {
        return "SHDC"[static_cast<int>(suit)];
    }
    static std::optional<Suit> suitFrom(const nlohmann::json& j);

    int mySeat_ = 0;
    bool connected_ = false;
    bool resumeAvailable_ = false;
    bool uiBusy_ = false;

    Scene scene_ = Scene::Home;
    Phase phase_ = Phase::Idle;
    ClientSettings settings_;
    ClientStats stats_;
    std::vector<RoundRow> history_;
    std::vector<GameLogEntry> log_;

    std::vector<Card> hand_;
    std::array<int, 4> counts_{0, 0, 0, 0};
    std::array<std::optional<Card>, 4> trick_{};
    std::array<std::optional<Card>, 4> lastTrick_{};
    int lastTrickWinner_ = -1;
    std::optional<Suit> ledSuit_;
    std::optional<Suit> trump_;
    std::string hintId_;
    std::string toast_;

    int picker_ = 0;
    int dealer_ = 3;
    int round_ = 1;
    int turn_ = -1;
    int trickNumber_ = 0;
    int trickWinner_ = -1;
    std::array<int, 2> tens_{0, 0};
    std::array<int, 2> teamCards_{0, 0};
    std::array<bool, 4> seats_{false, false, false, false};

    std::array<int, 2> matchWins_{0, 0};
    int matchTarget_ = 0;
    bool matchOver_ = false;

    bool roundOverVisible_ = false;
    bool matchOverVisible_ = false;
    bool tie_ = false;
    int winnerTeam_ = -1;
    std::string reason_ = "tie";
};

}  // namespace rl
}  // namespace nepali
