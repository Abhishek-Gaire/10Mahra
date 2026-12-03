// core/game_core.hpp — "10" (दस / 10 Mahra) game session, village rules.
#pragma once

#include <array>
#include <random>
#include <vector>

#include <nlohmann/json.hpp>

#include "ai_memory.hpp"
#include "card.hpp"
#include "rules.hpp"

namespace nepali {

// Seats: 0 = South (You), 1 = West, 2 = North, 3 = East.
// Teams: seat % 2  →  Team 0 = {South, North}, Team 1 = {West, East}.
struct PlayedCard {
    int seat;
    Card card;
};

// #5: one line of recent-round history, kept by the host so reconnect/resume
// shows the same list. All fields are public information.
struct RoundRecord {
    int round = 0;
    int winnerTeam = -1;                 // -1 = tie
    int dealer = 0;
    std::array<int, 2> tens{0, 0};
    std::array<int, 2> cards{0, 0};      // captured cards (the 2–2 tiebreak)
    std::array<int, 2> matchWins{0, 0};
    std::string reason = "tie";          // three_tens | four_tens | card_count | tie

    nlohmann::json toJson() const {
        return {{"round", round}, {"winnerTeam", winnerTeam}, {"dealer", dealer},
                {"tens", tens}, {"cards", cards}, {"matchWins", matchWins},
                {"reason", reason}};
    }
};

// The final verdict, derived only from public tallies. finishRound() writes it
// into events and stateEvent() reuses it so a reconnect shows the same result.
struct RoundOutcome {
    bool tie = false;
    int winnerTeam = -1;
    std::string reason = "tie";
};

enum class Phase { Idle, TrumpSelection, Playing, RoundOver };

// #17: AI trump choice — pure, deterministic scoring over a hand. Free
// functions so the unit tests and the simulator can exercise them directly.
double highCardPoints(Rank r);          // A=4 K=3 Q=2 J=1 9..6=0.5, else 0
double scoreSuit(const std::vector<Card>& hand, Suit suit);
Suit chooseAiTrump(const std::vector<Card>& hand);

class GameSession {
public:
    enum class PlayResult { Ok, NotYourTurn, IllegalCard };
    enum class PickResult { Ok, NotSelecting, InvalidSuit };

    static constexpr int kCardsPerHand = 13;
    static constexpr int kFirstDeal    = 5;
    // v2 (#15): adds "aiRng", the Easy-AI generator state, so a restored game
    // plays on exactly like the original. v1 saves still load (see fromJson).
    static constexpr int kSnapshotVersion = 2;
    static constexpr int kOldestSnapshotVersion = 1;
    static constexpr int kMaxFaceRedeals = 25;
    static constexpr std::size_t kMaxHistory = 20;

    static int teamOf(int seat) { return seat % 2; }

    // #25: which seats are human-controlled. Others are played by the AI.
    // Default: seat 0 (South) human, seats 1-3 AI — the original single-player
    // setup. The server updates this as clients join/leave.
    void setHumanSeats(const std::array<bool, 4>& seats) { humanSeats_ = seats; }
    const std::array<bool, 4>& humanSeats() const { return humanSeats_; }
    bool isHumanSeat(int seat) const { return humanSeats_[seat]; }

    // #14: set before newGame() — the host takes these from settings. The
    // #13 match target is chosen before play and only reset by newGame().
    void setRules(const Rules& rules) {
        rules_ = rules;
        aiMemory_.setWindow(rules.aiMemoryTricks);  // #39: played-card memory size
    }
    const Rules& rules() const { return rules_; }
    // #16: seed the Easy AI's random legal-card picks so tests/sim are repeatable.
    void setAiSeed(unsigned seed) { aiRng_.seed(seed); }
    // Experiment seam: per-seat difficulty override, used by paired matches.
    // The Hard feature flags were retired after the winning rules were baked in.
    void setSeatDifficulty(int seat, AiDifficulty d) {
        if (seat < 0 || seat > 3) return;
        seatDiff_[seat] = d;
        seatDiffSet_[seat] = true;
    }
    int matchWins(int team) const { return matchWins_[team]; }
    bool matchOver() const { return matchOver_; }
    const std::vector<RoundRecord>& history() const { return history_; }
    // #39: read-only view for tests and the hint path; the AI never peeks.
    const AiMemory& aiMemory() const { return aiMemory_; }

    void newGame(std::vector<nlohmann::json>& events);    // rules + round 1
    void startRound(std::vector<nlohmann::json>& events); // redeal (keeps dealer rules)
    // `redeal` keeps the same round number and dealer (face-card rule retry).
    void startRound(std::vector<nlohmann::json>& events, bool redeal);
    void reset();

    Phase phase() const { return phase_; }
    int turn() const { return turn_; }
    int dealer() const { return dealer_; }
    int picker() const { return picker_; }          // who chooses trump this round
    Suit trump() const { return trump_; }
    bool trumpChosen() const { return trumpChosen_; }
    int roundNumber() const { return round_; }
    int trickNumber() const { return trickNumber_; }
    const std::vector<Card>& hand(int seat) const { return hands_[seat]; }
    int teamTens(int team) const { return tens_[team]; }
    int teamCardsWon(int team) const { return cardsWon_[team]; }

    // The picker (or the server on behalf of an AI picker) chooses trump.
    // Completes the deal, starts play; AI lead cards may follow in `events`.
    PickResult pickTrump(int seat, Suit suit, std::vector<nlohmann::json>& events);

    // The human controlling `seat` plays a card (phase Playing, their turn,
    // legal card). The core never guesses who is on the other end of the wire.
    PlayResult playSeatCard(int seat, const Card& card,
                            std::vector<nlohmann::json>& events);

    // --- Test / simulator seams (#40) ---------------------------------
    // Let the AI also play seat 0, so a headless driver can run 4-AI games.
    // Returns true if it made a trump pick or a card play.
    bool playAiTurn(std::vector<nlohmann::json>& events);

    // Host pacing seam: by default (true) an AI play is followed by every
    // other AI seat up to the next human, in one call. A host that wants to
    // pace the AI (e.g. a 2-5 s "thinking" delay) turns this off so each
    // playAiTurn() call plays exactly ONE AI step. Not part of the snapshot.
    void setAiAutoRun(bool on) { aiAutoRun_ = on; }
    bool aiAutoRun() const { return aiAutoRun_; }

    // True when the next action belongs to an AI seat (AI trump pick, or an
    // AI seat to play a card), i.e. playAiTurn() would do something.
    bool aiTurnPending() const {
        if (phase_ == Phase::TrumpSelection) return !isHumanSeat(picker_);
        return phase_ == Phase::Playing && turn_ >= 0 && !isHumanSeat(turn_);
    }

    // Legality is public so tests/simulator can assert it directly.
    bool cardPlayable(int seat, const Card& card) const;

    // #10: the card the AI would play for this seat right now (a hint).
    // Only valid on that seat's turn during play; never mutates state or the
    // live AI RNG, so asking for a hint cannot change what the AI does next.
    Card hintCard(int seat) const;

    // Card-conservation diagnostics: hands + deck + trick + captured == 52.
    int undealtCount() const { return static_cast<int>(deck_.size()); }
    int trickCards()   const { return static_cast<int>(trick_.size()); }

    // Private deal for ONE seat: only that seat's cards, everyone else's as
    // counts. The `"seat"` field lets the server route it to the right client.
    nlohmann::json dealPartEvent(int seat) const;

    // #15: one authoritative snapshot, used both for disk save/resume and as
    // the source of the redacted reconnect event below. toJson() contains ALL
    // hands and must never leave the host; fromJson() validates before it
    // touches any state (returns false on corrupt/incompatible input).
    nlohmann::json toJson() const;
    bool fromJson(const nlohmann::json& j);

    // Rejoin catch-up for a single seat: own hand + public table state only.
    // Same privacy rule as dealPartEvent — no other seat's cards, ever.
    nlohmann::json stateEvent(int seat) const;

private:
    void dealFirstFive();
    void dealRestAndSort();
    void beginPlay(std::vector<nlohmann::json>& events);
    void runAiTurns(std::vector<nlohmann::json>& events);
    void playCard(int seat, const Card& card, std::vector<nlohmann::json>& events);
    void resolveTrick(std::vector<nlohmann::json>& events);
    void finishRound(std::vector<nlohmann::json>& events);
    bool roundDecided() const { return tens_[0] >= 3 || tens_[1] >= 3; }
    RoundOutcome decideRound() const;
    bool faceCardInEveryHand() const;

    Suit chooseAiTrump(int seat) const;
    Card chooseAiCard(int seat);          // #16: consumes RNG on Easy
    Card chooseAiCardFor(int seat, std::mt19937& rng) const;  // #10: shared by hint
    bool hasSuit(int seat, Suit suit) const;

    std::vector<Card> hands_[4];
    std::vector<Card> deck_;              // undealt remainder (32 cards)
    std::vector<PlayedCard> trick_;

    std::array<int, 2> tens_{0, 0};        // 10-cards captured per team
    std::array<int, 2> cardsWon_{0, 0};    // total cards captured per team

    Suit trump_ = Suit::Spades;
    bool trumpChosen_ = false;

    int dealer_ = 3;        // East deals first → South picks trump in round 1 (SEAM)
    int picker_ = 0;        // = (dealer_ + 1) % 4
    int leader_ = 0;
    int turn_ = -1;
    int trickNumber_ = 0;
    int round_ = 0;         // display only — rounds have no memory of each other
    Phase phase_ = Phase::Idle;

    // #25: true = a client plays this seat, false = AI fills it.
    std::array<bool, 4> humanSeats_{true, false, false, false};
    bool aiAutoRun_ = true;  // false: hosts drive the AI one step at a time

    // #13/#14: match score and configurable rules.
    std::array<int, 2> matchWins_{0, 0};
    bool matchOver_ = false;
    Rules rules_;
    int redealCount_ = 0;    // face-card rule retries within the current round
    std::vector<RoundRecord> history_;   // #5, newest last, bounded
    AiMemory aiMemory_;                  // #39: public-play memory, per round
    // Experiment seam (#42): per-seat overrides for paired matches.
    std::array<AiDifficulty, 4> seatDiff_{};
    std::array<bool, 4> seatDiffSet_{};
    std::mt19937 aiRng_{std::random_device{}()};  // #16: Easy-mode legal picks
};

}  // namespace nepali
