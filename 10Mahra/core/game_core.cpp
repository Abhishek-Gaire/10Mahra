// core/game_core.cpp — "10" (दस): two-stage deal, trump selection, tens.
#include "game_core.hpp"

#include <algorithm>

#include "deck.hpp"

namespace nepali {

static char suitLetter(Suit s) { return "SHDC"[static_cast<int>(s)]; }
static std::string suitSymbolStr(Suit s) {
    Card c(s, Rank::Ten);
    return c.suitSymbol();
}

// ------------------------------------------------------------ round setup

void GameSession::newGame(std::vector<nlohmann::json>& events) {
    dealer_ = 3;                       // SEAM: starting dealer (village default)
    round_ = 0;
    startRound(events);
}

void GameSession::startRound(std::vector<nlohmann::json>& events) {
    ++round_;
    for (auto& h : hands_) h.clear();
    trick_.clear();
    tens_ = {0, 0};
    cardsWon_ = {0, 0};
    trickNumber_ = 0;
    trumpChosen_ = false;

    // Shuffle the full deck; deal only the first five to each player.
    deck_ = makeFullDeck();
    std::mt19937 rng{std::random_device{}()};
    shuffleDeck(deck_, rng);
    dealFirstFive();                   // 20 cards out, 32 remain in deck_

    picker_ = (dealer_ + 1) % 4;       // first player the dealer deals to
    leader_ = picker_;                 // picker also leads trick 1
    turn_ = -1;
    phase_ = Phase::TrumpSelection;

    // #25: one private deal per seat; the server routes each to its client.
    for (int seat = 0; seat < 4; ++seat)
        events.push_back(dealPartEvent(seat));

    // If the picker is an AI, it picks immediately (same batch).
    if (!isHumanSeat(picker_)) {
        std::vector<nlohmann::json> more;
        pickTrump(picker_, chooseAiTrump(picker_), more);
        events.insert(events.end(), more.begin(), more.end());
    }
}

void GameSession::dealFirstFive() {
    for (int i = 0; i < kFirstDeal; ++i)
        for (int seat = 0; seat < 4; ++seat)
            hands_[seat].push_back(deck_.front()), deck_.erase(deck_.begin());
}

void GameSession::dealRestAndSort() {
    // Two further rounds of 4 (dealing order is irrelevant — deck is shuffled).
    for (int round = 0; round < 2; ++round)
        for (int seat = 0; seat < 4; ++seat)
            for (int i = 0; i < 4; ++i)
                hands_[seat].push_back(deck_.front()), deck_.erase(deck_.begin());

    auto byDisplay = [](const Card& a, const Card& b) {
        if (a.suit != b.suit) return static_cast<int>(a.suit) < static_cast<int>(b.suit);
        return a.rank > b.rank;
    };
    for (auto& h : hands_) std::sort(h.begin(), h.end(), byDisplay);
}

void GameSession::reset() {
    for (auto& h : hands_) h.clear();
    deck_.clear();
    trick_.clear();
    tens_ = {0, 0};
    cardsWon_ = {0, 0};
    trumpChosen_ = false;
    leader_ = 0;
    turn_ = -1;
    trickNumber_ = 0;
    round_ = 0;
    phase_ = Phase::Idle;
}

// #25: only `hands_[seat]` is exposed. Every other seat is a bare count, so
// no client ever receives another player's cards — even via a reconnect.
nlohmann::json GameSession::dealPartEvent(int seat) const {
    std::vector<nlohmann::json> cards;
    for (const auto& c : hands_[seat]) cards.push_back(c.toJson());
    std::vector<int> counts;
    for (int s = 0; s < 4; ++s) counts.push_back(static_cast<int>(hands_[s].size()));

    return {{"type", "deal_part"}, {"seat", seat}, {"you", cards},
            {"counts", counts},
            {"phase", phase_ == Phase::TrumpSelection ? "trump_pick" : "playing"},
            {"picker", picker_}, {"dealer", dealer_},
            {"round", round_}, {"tens", tens_}};
}

// ------------------------------------------------------------ trump

// ── SEAM: AI trump heuristic — most-held suit among its 5 cards ──────
// (ties broken by total rank weight). Replace freely.
Suit GameSession::chooseAiTrump(int seat) const {
    std::array<int, 4> count{0, 0, 0, 0};
    std::array<int, 4> weight{0, 0, 0, 0};
    for (const auto& c : hands_[seat]) {
        ++count[static_cast<int>(c.suit)];
        weight[static_cast<int>(c.suit)] += c.strength();
    }
    int best = 0;
    for (int s = 1; s < 4; ++s)
        if (count[s] > count[best] ||
            (count[s] == count[best] && weight[s] > weight[best]))
            best = s;
    return static_cast<Suit>(best);
}

GameSession::PickResult GameSession::pickTrump(int seat, Suit suit,
                                               std::vector<nlohmann::json>& events) {
    if (phase_ != Phase::TrumpSelection || seat != picker_)
        return PickResult::NotSelecting;

    trump_ = suit;
    trumpChosen_ = true;
    events.push_back({{"type", "trump_picked"}, {"picker", seat},
                      {"suit", std::string(1, suitLetter(suit))},
                      {"symbol", suitSymbolStr(suit)}});

    dealRestAndSort();                 // 4 + 4 more → 13 each
    // Advance the phase *before* announcing the full deal, otherwise this
    // 13-card deal_part is tagged "trump_pick" and reopens the picker UI.
    phase_ = Phase::Playing;
    for (int s = 0; s < 4; ++s)
        events.push_back(dealPartEvent(s)); // each seat sees only its 13
    beginPlay(events);
    return PickResult::Ok;
}

void GameSession::beginPlay(std::vector<nlohmann::json>& events) {
    phase_ = Phase::Playing;
    turn_ = leader_;                   // picker leads trick 1
    events.push_back({{"type", "play_start"}, {"turn", turn_},
                      {"trump", std::string(1, suitLetter(trump_))},
                      {"leader", leader_}});
    runAiTurns(events);
}

// #25: AI fills every seat without a client, not just seats 1-3.
void GameSession::runAiTurns(std::vector<nlohmann::json>& events) {
    while (phase_ == Phase::Playing && !isHumanSeat(turn_))
        playCard(turn_, chooseAiCard(turn_), events);
}

// ------------------------------------------------------------ play

bool GameSession::hasSuit(int seat, Suit suit) const {
    for (const auto& c : hands_[seat])
        if (c.suit == suit) return true;
    return false;
}

// ── SEAM 1: legality — follow suit if able; void → ANYTHING
//      (trumping is optional in this game; trump may be led freely) ────
bool GameSession::cardPlayable(int seat, const Card& card) const {
    if (trick_.empty()) return true;
    const Suit led = trick_.front().card.suit;
    if (hasSuit(seat, led)) return card.suit == led;
    return true;                       // void: discard or trump — player's choice
}

GameSession::PlayResult GameSession::playSeatCard(int seat, const Card& card,
                                                   std::vector<nlohmann::json>& events) {
    if (seat < 0 || seat > 3) return PlayResult::NotYourTurn;
    if (phase_ != Phase::Playing || turn_ != seat) return PlayResult::NotYourTurn;
    if (!card.valid()) return PlayResult::IllegalCard;
    const auto& hand = hands_[seat];
    auto it = std::find_if(hand.begin(), hand.end(),
                           [&](const Card& c) { return c == card; });
    if (it == hand.end()) return PlayResult::IllegalCard;
    if (!cardPlayable(seat, card)) return PlayResult::IllegalCard;

    playCard(seat, card, events);
    runAiTurns(events);   // AI fills the unclaimed seats up to the next human
    return PlayResult::Ok;
}

// Headless driver (#40): play whichever seat is currently AI-controlled.
// With all seats marked AI (setHumanSeats({false,false,false,false})) this
// drives a full 4-AI game; normally the AI already advanced inside
// startRound()/playSeatCard(), so there is nothing left to do here.
bool GameSession::playAiTurn(std::vector<nlohmann::json>& events) {
    if (phase_ == Phase::TrumpSelection && !isHumanSeat(picker_))
        return pickTrump(picker_, chooseAiTrump(picker_), events) == PickResult::Ok;

    if (phase_ == Phase::Playing && !isHumanSeat(turn_)) {
        const int seat = turn_;
        playCard(seat, chooseAiCard(seat), events);
        runAiTurns(events);        // may finish the round
        return true;
    }
    return false;                  // no AI action pending
}

void GameSession::playCard(int seat, const Card& card, std::vector<nlohmann::json>& events) {
    auto& hand = hands_[seat];
    hand.erase(std::find_if(hand.begin(), hand.end(),
                            [&](const Card& c) { return c == card; }));
    trick_.push_back({seat, card});

    nlohmann::json ev = {{"type", "card_played"}, {"seat", seat}, {"card", card.toJson()}};
    if (trick_.size() < 4) {
        turn_ = (seat + 1) % 4;
        ev["turn"] = turn_;
    } else {
        ev["turn"] = -1;
    }
    events.push_back(std::move(ev));

    if (trick_.size() == 4) resolveTrick(events);
}

// ── SEAM 2: trick winner — highest trump, else highest of led suit ───
void GameSession::resolveTrick(std::vector<nlohmann::json>& events) {
    const Suit led = trick_.front().card.suit;
    int winner = -1, best = -1;
    for (const auto& pc : trick_) {
        int s;
        if (pc.card.suit == trump_)    s = 100 + pc.card.strength();
        else if (pc.card.suit == led)  s = pc.card.strength();
        else                           s = 0;
        if (s > best) { best = s; winner = pc.seat; }
    }

    // Account captures: the cards (and any 10s in them) go to the team of the
    // trick WINNER — "a team counts the tens captured in tricks they won".
    // NOTE: the MD snippet credits `teamOf(pc.seat)` (who *played* the 10);
    // that contradicts §1 of the same MD, so the rule text wins here.
    cardsWon_[teamOf(winner)] += 4;
    for (const auto& pc : trick_)
        if (pc.card.rank == Rank::Ten) ++tens_[teamOf(winner)];

    ++trickNumber_;
    leader_ = winner;
    turn_ = winner;
    trick_.clear();

    events.push_back({{"type", "trick_complete"}, {"winner", winner},
                      {"trickNumber", trickNumber_}, {"turn", turn_},
                      {"tens", tens_}, {"teamCards", cardsWon_}});
    events.push_back({{"type", "trick_clear"}});

    if (roundDecided() || trickNumber_ == kCardsPerHand)
        finishRound(events);
}

// ── SEAM 3: round end + dealer rotation ──────────────────────────────
void GameSession::finishRound(std::vector<nlohmann::json>& events) {
    const bool tie = !roundDecided();              // only possible after 13 tricks
    int winnerTeam = tie ? -1 : (tens_[0] >= 3 ? 0 : 1);
    std::string reason = tie ? "tie"
                      : (tens_[winnerTeam] == 4 ? "four_tens" : "three_tens");

    // ⚠️ SEAM — placeholder dealer transfer rule (see §10):
    //   3-tens win  → dealer passes clockwise   (dealer + 1)
    //   4-tens sweep → dealer passes anti-clockwise (dealer + 3)
    //   tie         → dealer unchanged
    // Both win-directions land on the LOSING team; only which loser differs.
    if (!tie) {
        dealer_ = (tens_[winnerTeam] == 4) ? (dealer_ + 3) % 4 : (dealer_ + 1) % 4;
    }
    picker_ = (dealer_ + 1) % 4;

    phase_ = Phase::RoundOver;
    turn_ = -1;

    events.push_back({{"type", "round_over"}, {"tie", tie},
                      {"winnerTeam", winnerTeam}, {"reason", reason},
                      {"tens", tens_}, {"teamCards", cardsWon_},
                      {"dealer", dealer_}, {"picker", picker_}, {"round", round_}});
}

// Placeholder AI: follow with the cheapest winner, else lowest follower;
// when void play the lowest card (conservative — trumping is optional here).
Card GameSession::chooseAiCard(int seat) const {
    const auto& hand = hands_[seat];
    auto byStrength = [](const Card& a, const Card& b) { return a.strength() < b.strength(); };

    if (trick_.empty()) {
        // Lead: prefer a non-trump high card; lead trump only if nothing else.
        std::vector<Card> nonTrump;
        for (const auto& c : hand)
            if (c.suit != trump_) nonTrump.push_back(c);
        if (!nonTrump.empty())
            return *std::max_element(nonTrump.begin(), nonTrump.end(), byStrength);
        return *std::max_element(hand.begin(), hand.end(), byStrength);
    }

    const Suit led = trick_.front().card.suit;
    int currentBest = -1;
    for (const auto& pc : trick_) {
        int s = (pc.card.suit == trump_) ? 100 + pc.card.strength()
                : (pc.card.suit == led)   ? pc.card.strength() : 0;
        currentBest = std::max(currentBest, s);
    }

    std::vector<Card> legal;
    for (const auto& c : hand)
        if (cardPlayable(seat, c)) legal.push_back(c);
    std::sort(legal.begin(), legal.end(), byStrength);

    for (const auto& c : legal) {          // cheapest card that wins
        int s = (c.suit == trump_) ? 100 + c.strength()
                : (c.suit == led)   ? c.strength() : 0;
        if (s > currentBest) return c;
    }
    return legal.front();                  // can't win: dump lowest
}

}  // namespace nepali
