// core/game_core.cpp — "10" (दस): two-stage deal, trump selection, tens.
#include "game_core.hpp"

#include <algorithm>
#include <set>

#include "deck.hpp"

namespace nepali {

// #17: AI trump-choice weights — one place to tune.
constexpr double kLengthWeight = 3.0;
constexpr double kTenBonus     = 2.5;

static char suitLetter(Suit s) { return "SHDC"[static_cast<int>(s)]; }
static std::string suitSymbolStr(Suit s) {
    Card c(s, Rank::Ten);
    return c.suitSymbol();
}

// ------------------------------------------------------------ round setup

void GameSession::newGame(std::vector<nlohmann::json>& events) {
    matchWins_ = {0, 0};               // #13: a new match starts from zero
    matchOver_ = false;
    redealCount_ = 0;
    history_.clear();                  // #5: history is per match
    dealer_ = rules_.startingDealer;   // #14: chosen before the game starts
    round_ = 0;
    startRound(events);
}

void GameSession::startRound(std::vector<nlohmann::json>& events) {
    startRound(events, false);
}

void GameSession::startRound(std::vector<nlohmann::json>& events, bool redeal) {
    if (!redeal) ++round_;               // a face-card redeal is the same round
    for (auto& h : hands_) h.clear();
    trick_.clear();
    tens_ = {0, 0};
    cardsWon_ = {0, 0};
    trickNumber_ = 0;
    trumpChosen_ = false;
    aiMemory_.reset();  // #39: every round starts with no observations
    aiMemory_.setWindow(rules_.aiMemoryTricks);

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
    matchWins_ = {0, 0};
    matchOver_ = false;
    redealCount_ = 0;
    history_.clear();
    aiMemory_.reset();
    aiMemory_.setWindow(rules_.aiMemoryTricks);
}

// #14 (opt-in, on by default): every seat — human or AI — must hold at least
// one J/Q/K/A after the full 13-card deal, otherwise the round is redealt.
bool GameSession::faceCardInEveryHand() const {
    for (const auto& hand : hands_) {
        bool found = false;
        for (const auto& c : hand)
            if (c.rank == Rank::Jack || c.rank == Rank::Queen ||
                c.rank == Rank::King || c.rank == Rank::Ace) {
                found = true;
                break;
            }
        if (!found) return false;
    }
    return true;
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
            {"round", round_}, {"tens", tens_},
            {"matchWins", matchWins_},
            {"matchTarget", rules_.matchTarget}};
}

// ------------------------------------------------------------ #15 snapshot

static const char* phaseName(Phase p) {
    switch (p) {
        case Phase::Idle:           return "idle";
        case Phase::TrumpSelection: return "trump_pick";
        case Phase::Playing:        return "playing";
        case Phase::RoundOver:      return "roundover";
    }
    return "idle";
}

static bool phaseFromString(const std::string& text, Phase& out) {
    if (text == "idle")           out = Phase::Idle;
    else if (text == "trump_pick") out = Phase::TrumpSelection;
    else if (text == "playing")    out = Phase::Playing;
    else if (text == "roundover")  out = Phase::RoundOver;
    else return false;
    return true;
}

// Stores just the card id ("S14") — Card::fromId() is the inverse.
static nlohmann::json cardIds(const std::vector<Card>& cards) {
    nlohmann::json out = nlohmann::json::array();
    for (const auto& c : cards) out.push_back(c.id());
    return out;
}

nlohmann::json GameSession::toJson() const {
    nlohmann::json hands = nlohmann::json::array();
    for (const auto& h : hands_) hands.push_back(cardIds(h));

    nlohmann::json trick = nlohmann::json::array();
    for (const auto& pc : trick_)
        trick.push_back({{"seat", pc.seat}, {"card", pc.card.id()}});

    nlohmann::json history = nlohmann::json::array();
    for (const auto& r : history_) history.push_back(r.toJson());

    return {{"version", kSnapshotVersion}, {"phase", phaseName(phase_)},
            {"round", round_}, {"dealer", dealer_}, {"picker", picker_},
            {"leader", leader_}, {"turn", turn_},
            {"trump", std::string(1, suitLetter(trump_))},
            {"trumpChosen", trumpChosen_}, {"trickNumber", trickNumber_},
            {"tens", tens_}, {"cardsWon", cardsWon_},
            {"hands", hands}, {"deck", cardIds(deck_)}, {"trick", trick},
            {"humanSeats", humanSeats_}, {"rules", rules_.toJson()},
            {"matchWins", matchWins_}, {"matchOver", matchOver_},
            {"history", history}, {"aiMemory", aiMemory_.toJson()}};
}

bool GameSession::fromJson(const nlohmann::json& j) {
    try {
        if (!j.is_object() || j.value("version", 0) != kSnapshotVersion) return false;

        Phase phase;
        if (!phaseFromString(j.value("phase", std::string()), phase)) return false;

        const int round       = j.value("round", -1);
        const int dealer      = j.value("dealer", -1);
        const int picker      = j.value("picker", -1);
        const int leader      = j.value("leader", -1);
        const int turn        = j.value("turn", -2);
        const int trickNumber = j.value("trickNumber", -1);
        const bool trumpChosen = j.value("trumpChosen", false);
        if (round < 0 || dealer < 0 || dealer > 3 || picker < 0 || picker > 3 ||
            leader < 0 || leader > 3 || turn < -1 || turn > 3 ||
            trickNumber < 0 || trickNumber > kCardsPerHand) return false;
        if (phase != Phase::Idle && round < 1) return false;

        Suit trump = Suit::Spades;
        const std::string trumpText = j.value("trump", std::string());
        if (trumpText.size() != 1 || !suitFromChar(trumpText[0], trump)) return false;

        auto readPair = [&](const char* key, std::array<int, 2>& out, int max) {
            if (!j.contains(key) || !j[key].is_array() || j[key].size() != 2) return false;
            for (int i = 0; i < 2; ++i) {
                if (!j[key][i].is_number_integer()) return false;
                out[i] = j[key][i].get<int>();
                if (out[i] < 0 || out[i] > max) return false;
            }
            return true;
        };
        std::array<int, 2> tens{}, cardsWon{};
        if (!readPair("tens", tens, 4) || !readPair("cardsWon", cardsWon, 52)) return false;
        if (tens[0] + tens[1] > 4 || cardsWon[0] % 4 || cardsWon[1] % 4 ||
            cardsWon[0] + cardsWon[1] != 4 * trickNumber) return false;

        // Every card must be well formed and appear exactly once across all
        // zones — a corrupt save must never produce a duplicated card.
        std::set<std::string> seen;
        auto readCards = [&](const nlohmann::json& arr, std::vector<Card>& out) {
            if (!arr.is_array()) return false;
            out.clear();
            for (const auto& e : arr) {
                if (!e.is_string()) return false;
                const std::string id = e.get<std::string>();
                const Card c = Card::fromId(id);
                if (!c.valid() || c.id() != id || !seen.insert(id).second) return false;
                out.push_back(c);
            }
            return true;
        };

        if (!j.contains("hands") || !j["hands"].is_array() ||
            j["hands"].size() != 4) return false;
        std::vector<Card> hands[4];
        for (int s = 0; s < 4; ++s)
            if (!readCards(j["hands"][s], hands[s])) return false;

        std::vector<Card> deck;
        if (!j.contains("deck") || !readCards(j["deck"], deck)) return false;

        std::vector<PlayedCard> trick;
        if (!j.contains("trick") || !j["trick"].is_array() ||
            j["trick"].size() > 3) return false;
        for (const auto& pc : j["trick"]) {
            if (!pc.is_object() || !pc.contains("seat") || !pc.contains("card") ||
                !pc["card"].is_string()) return false;
            const int seat = pc["seat"].get<int>();
            if (seat < 0 || seat > 3) return false;
            const std::string id = pc["card"].get<std::string>();
            const Card c = Card::fromId(id);
            if (!c.valid() || c.id() != id || !seen.insert(id).second) return false;
            trick.push_back({seat, c});
        }

        std::array<bool, 4> human{};
        if (!j.contains("humanSeats") || !j["humanSeats"].is_array() ||
            j["humanSeats"].size() != 4) return false;
        for (int s = 0; s < 4; ++s) {
            if (!j["humanSeats"][s].is_boolean()) return false;
            human[s] = j["humanSeats"][s].get<bool>();
        }

        int total = static_cast<int>(deck.size()) + static_cast<int>(trick.size())
                  + cardsWon[0] + cardsWon[1];
        for (const auto& h : hands) total += static_cast<int>(h.size());
        if (total != 52) return false;

        // Phase consistency: these are guaranteed by the core, so a snapshot
        // that breaks them is corrupt rather than merely from an older build.
        if (phase == Phase::TrumpSelection &&
            (deck.size() != 32 || turn != -1 || !trick.empty() || trumpChosen)) return false;
        if (phase == Phase::Playing &&
            (turn < 0 || !deck.empty() || trick.size() > 3)) return false;
        if ((phase == Phase::RoundOver || phase == Phase::Idle) &&
            (!trick.empty() || turn != -1)) return false;

        // #13/#14: additive fields — saves written before these existed load
        // with the original house rules and an empty match score.
        const Rules rules = Rules::fromJson(
            j.contains("rules") ? j["rules"] : nlohmann::json::object());
        std::array<int, 2> matchWins{0, 0};
        if (j.contains("matchWins")) {
            if (!readPair("matchWins", matchWins, 99)) return false;
            if (rules.matchTarget > 0 &&
                (matchWins[0] > rules.matchTarget || matchWins[1] > rules.matchTarget))
                return false;
        }
        const bool matchOver = j.value("matchOver", false);
        if (matchOver && phase != Phase::RoundOver) return false;

        // #5: additive — saves from before history existed simply start empty.
        std::vector<RoundRecord> history;
        if (j.contains("history")) {
            if (!j["history"].is_array() || j["history"].size() > kMaxHistory) return false;
            for (const auto& hr : j["history"]) {
                if (!hr.is_object() || !hr.contains("round") || !hr.contains("tens") ||
                    !hr.contains("matchWins")) return false;
                RoundRecord rec;
                rec.round = hr["round"].get<int>();
                rec.winnerTeam = hr.value("winnerTeam", -1);
                rec.dealer = hr.value("dealer", 0);
                rec.reason = hr.value("reason", std::string("tie"));
                auto rt = hr["tens"].get<std::array<int, 2>>();
                auto rw = hr["matchWins"].get<std::array<int, 2>>();
                if (rec.round < 0 || rec.winnerTeam < -1 || rec.winnerTeam > 1 ||
                    rec.dealer < 0 || rec.dealer > 3 || rt[0] < 0 || rt[1] < 0 ||
                    rw[0] < 0 || rw[1] < 0) return false;
                rec.tens = rt;
                // #41: additive — histories saved before the card tiebreak
                // have no card tally; the UI only shows it when present.
                if (hr.contains("cards")) {
                    auto rc = hr["cards"].get<std::array<int, 2>>();
                    if (rc[0] < 0 || rc[1] < 0 || (rc[0] + rc[1]) % 4) return false;
                    rec.cards = rc;
                }
                rec.matchWins = rw;
                history.push_back(rec);
            }
        }

        for (int s = 0; s < 4; ++s) hands_[s] = hands[s];
        deck_ = deck;
        trick_ = trick;
        tens_ = tens;
        cardsWon_ = cardsWon;
        trump_ = trump;
        trumpChosen_ = trumpChosen;
        dealer_ = dealer;
        picker_ = picker;
        leader_ = leader;
        turn_ = turn;
        trickNumber_ = trickNumber;
        round_ = round;
        phase_ = phase;
        humanSeats_ = human;
        rules_ = rules;
        matchWins_ = matchWins;
        matchOver_ = matchOver;
        history_ = history;
        // #39: additive — older saves simply start with empty AI memory.
        aiMemory_ = j.contains("aiMemory") ? AiMemory::fromJson(j["aiMemory"])
                                           : AiMemory{};
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

// ── round verdict — tens first, then captured cards (#41) ─────────────
RoundOutcome GameSession::decideRound() const {
    // 3 tens wins immediately (possibly before trick 13); 4 is a sweep.
    if (tens_[0] >= 3 || tens_[1] >= 3) {
        const int w = tens_[0] >= 3 ? 0 : 1;
        return {false, w, tens_[w] == 4 ? "four_tens" : "three_tens"};
    }

    // 2–2 after all 13 tricks: the team that won more cards takes the round.
    // cardsWon_ are multiples of 4 summing to 52, so after 13 (odd) tricks the
    // tallies are always unequal — the fallback below only guards crafted or
    // older states. Mid-round 2–2 is not a verdict yet.
    const bool complete = phase_ == Phase::RoundOver || trickNumber_ == kCardsPerHand;
    if (complete && cardsWon_[0] != cardsWon_[1])
        return {false, cardsWon_[0] > cardsWon_[1] ? 0 : 1, "card_count"};

    return {true, -1, "tie"};
}

nlohmann::json GameSession::stateEvent(int seat) const {
    if (seat < 0) seat = 0;
    nlohmann::json cards = nlohmann::json::array();
    for (const auto& c : hands_[seat]) cards.push_back(c.toJson());
    std::vector<int> counts;
    for (int s = 0; s < 4; ++s)
        counts.push_back(static_cast<int>(hands_[s].size()));

    // The current trick is public — those cards are already on the table.
    nlohmann::json trick = nlohmann::json::array();
    for (const auto& pc : trick_)
        trick.push_back({{"seat", pc.seat}, {"card", pc.card.toJson()}});

    nlohmann::json trump = nullptr;
    if (trumpChosen_) trump = std::string(1, suitLetter(trump_));

    nlohmann::json history = nlohmann::json::array();
    for (const auto& r : history_) history.push_back(r.toJson());

    const RoundOutcome outcome = decideRound();
    const int winnerTeam = outcome.winnerTeam;

    return {{"type", "state"}, {"seat", seat}, {"you", cards},
            {"counts", counts}, {"phase", phaseName(phase_)},
            {"picker", picker_}, {"dealer", dealer_}, {"round", round_},
            {"tens", tens_}, {"teamCards", cardsWon_},
            {"trump", trump}, {"trumpChosen", trumpChosen_},
            {"turn", turn_}, {"leader", leader_},
            {"trickNumber", trickNumber_}, {"trick", trick},
            {"tie", outcome.tie}, {"winnerTeam", winnerTeam}, {"reason", outcome.reason},
            {"rules", rules_.toJson()}, {"matchWins", matchWins_},
            {"matchTarget", rules_.matchTarget}, {"matchOver", matchOver_},
            {"history", history}};
}

// ------------------------------------------------------------ trump

// ── SEAM: #17 AI trump heuristic ─────────────────────────────────────
// Score = length × kLengthWeight + highCardPoints + (holds the 10 ? kTenBonus).
// All scores are exact multiples of 0.5, so exact double comparison is safe.
double highCardPoints(Rank r) {
    switch (r) {
        case Rank::Ace:   return 4.0;
        case Rank::King:  return 3.0;
        case Rank::Queen: return 2.0;
        case Rank::Jack:  return 1.0;
        case Rank::Nine:  case Rank::Eight:
        case Rank::Seven: case Rank::Six: return 0.5;
        case Rank::Ten:   return 0.0;   // paid by kTenBonus only
        default:          return 0.0;   // 5, 4, 3, 2
    }
}

double scoreSuit(const std::vector<Card>& hand, Suit suit) {
    double score = 0.0;
    bool holdsTen = false;
    for (const Card& c : hand) {
        if (c.suit != suit) continue;
        score += kLengthWeight + highCardPoints(c.rank);
        if (c.rank == Rank::Ten) holdsTen = true;
    }
    if (holdsTen) score += kTenBonus;
    return score;
}

Suit chooseAiTrump(const std::vector<Card>& hand) {
    struct Pick {
        double score;
        bool   holdsTen;
        int    topCard;    // highest rank held in the suit, 0 if void
        int    suitOrder;  // ♠=0 > ♥=1 > ♦=2 > ♣=3 (lower enum wins ties)
    };
    Pick best{0.0, false, 0, 0};
    for (int s = 0; s < 4; ++s) {
        const Suit suit = static_cast<Suit>(s);
        Pick p{scoreSuit(hand, suit), false, 0, s};
        for (const Card& c : hand) {
            if (c.suit != suit) continue;
            if (c.rank == Rank::Ten) p.holdsTen = true;
            p.topCard = std::max(p.topCard, static_cast<int>(c.rank));
        }
        // Highest score wins. Exact ties: tens, then top card, then suit order.
        const bool better = s == 0
            || p.score > best.score
            || (p.score == best.score &&
                (p.holdsTen != best.holdsTen ? p.holdsTen
                 : p.topCard != best.topCard ? p.topCard > best.topCard
                 : p.suitOrder < best.suitOrder));
        if (better) best = p;
    }
    return static_cast<Suit>(best.suitOrder);
}

Suit GameSession::chooseAiTrump(int seat) const {
    return ::nepali::chooseAiTrump(hands_[seat]);
}

GameSession::PickResult GameSession::pickTrump(int seat, Suit suit,
                                               std::vector<nlohmann::json>& events) {
    if (phase_ != Phase::TrumpSelection || seat != picker_)
        return PickResult::NotSelecting;
    // #14: when enabled, the picker may only name a suit actually held in
    // their 5-card opening hand.
    if (rules_.mustHoldTrumpSuit && !hasSuit(seat, suit))
        return PickResult::InvalidSuit;

    const std::size_t marker = events.size();
    trump_ = suit;
    trumpChosen_ = true;
    events.push_back({{"type", "trump_picked"}, {"picker", seat},
                      {"suit", std::string(1, suitLetter(suit))},
                      {"symbol", suitSymbolStr(suit)}});

    dealRestAndSort();                 // 4 + 4 more → 13 each

    // Face-card rule: if ANY seat (AI included) has no J/Q/K/A, throw this
    // deal away and redeal with the same dealer/round. Retry a bounded number
    // of times so a pathological RNG can never hang the host.
    if (rules_.requireFaceCard && !faceCardInEveryHand() &&
        ++redealCount_ <= kMaxFaceRedeals) {
        events.resize(marker);         // discard trump_picked and the bad deal
        startRound(events, true);
        return PickResult::Ok;
    }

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
    // #39: observe the public play *before* adding it to the trick, so the
    // led-suit / void evidence is recorded correctly.
    const bool leading = trick_.empty();
    const Suit led = leading ? card.suit : trick_.front().card.suit;
    aiMemory_.observePlay(seat, card, led, leading, trickNumber_ + 1);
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
    aiMemory_.observeTrick(winner, trickNumber_);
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
    const int dealtBy = dealer_;                   // dealer of the round just played
    const RoundOutcome outcome = decideRound();
    const bool tie = outcome.tie;
    const int winnerTeam = outcome.winnerTeam;
    const std::string& reason = outcome.reason;

    redealCount_ = 0;                  // next round gets a fresh retry budget
    // #13: every won round is ONE match win — a sweep or a 2–2 card-count
    // win is no different from a three-ten win. Ties score for nobody.
    if (!tie) {
        ++matchWins_[winnerTeam];
        if (rules_.matchTarget > 0 && matchWins_[winnerTeam] >= rules_.matchTarget)
            matchOver_ = true;
    }

    // #14: dealer rotation. House keeps the original placeholder rule:
    // 3 tens / card count → +1, sweep → +3, tie → unchanged. The other modes
    // apply one direction to every decided round; None keeps the dealer.
    const bool rotate = !tie || rules_.tie == TieRule::RotateDealer;
    if (rotate) {
        int step = 0;
        switch (rules_.rotation) {
            case DealerRotation::House:
                step = (!tie && tens_[winnerTeam] == 4) ? 3 : 1;
                break;
            case DealerRotation::Clockwise:    step = 1; break;
            case DealerRotation::AntiClockwise: step = 3; break;
            case DealerRotation::None:         step = 0; break;
        }
        dealer_ = (dealer_ + step) % 4;
    }
    picker_ = (dealer_ + 1) % 4;

    phase_ = Phase::RoundOver;
    turn_ = -1;

    // #5: remember the round on the host so a reconnecting client sees the
    // same history. Cap it so a long match cannot grow the save forever.
    RoundRecord rec;
    rec.round = round_;
    rec.winnerTeam = winnerTeam;
    rec.dealer = dealtBy;
    rec.tens = tens_;
    rec.cards = cardsWon_;
    rec.matchWins = matchWins_;
    rec.reason = reason;
    history_.push_back(rec);
    if (history_.size() > kMaxHistory)
        history_.erase(history_.begin());

    events.push_back({{"type", "round_over"}, {"tie", tie},
                      {"winnerTeam", winnerTeam}, {"reason", reason},
                      {"tens", tens_}, {"teamCards", cardsWon_},
                      {"dealer", dealer_}, {"picker", picker_}, {"round", round_},
                      {"matchWins", matchWins_},
                      {"matchTarget", rules_.matchTarget},
                      {"matchOver", matchOver_}});
    if (matchOver_) {
        const int winner = matchWins_[0] >= rules_.matchTarget ? 0 : 1;
        events.push_back({{"type", "match_over"}, {"winnerTeam", winner},
                          {"wins", matchWins_}, {"target", rules_.matchTarget},
                          {"round", round_}});
    }
}

// #16: card-play policies. Easy picks uniformly among legal cards; Normal is
// the original conservative policy (cheapest winner, else lowest); Hard adds
// public-information trick sense — never spend a winner to overtake a partner
// already taking the trick, and keep trumps when discarding. No memory or
// hidden-hand inference here: that is #39.
Card GameSession::chooseAiCard(int seat) {
    return chooseAiCardFor(seat, aiRng_);
}

Card GameSession::hintCard(int seat) const {
    if (seat < 0 || seat > 3 || phase_ != Phase::Playing || turn_ != seat)
        return Card::invalid();
    std::mt19937 rng = aiRng_;            // a copy: hints must not consume picks
    return chooseAiCardFor(seat, rng);
}

Card GameSession::chooseAiCardFor(int seat, std::mt19937& rng) const {
    const auto& hand = hands_[seat];
    // #42 experiment seam: an explicit per-seat override wins over the global
    // rule so paired matches can put two policies on the same deal.
    const AiDifficulty diff = seatDiffSet_[seat] ? seatDiff_[seat] : rules_.aiDifficulty;
    const unsigned fl = seatDiffSet_[seat] ? seatFlags_[seat] : 0u;
    auto byStrength = [](const Card& a, const Card& b) { return a.strength() < b.strength(); };

    std::vector<Card> legal;
    for (const auto& c : hand)
        if (cardPlayable(seat, c)) legal.push_back(c);
    if (legal.empty()) return hand.front();   // defensive; a turn always has a card

    // A card is a master when every higher rank of its suit is either in this
    // seat's hand or remembered as played (F5 / H6 experiment flags).
    auto isMaster = [&](const Card& cc) {
        for (int r = cc.strength() + 1; r <= 14; ++r) {
            const Card h(cc.suit, static_cast<Rank>(r));
            if (std::find(hand.begin(), hand.end(), h) != hand.end()) continue;
            if (!aiMemory_.wasPlayed(h)) return false;
        }
        return true;
    };
    // F5 strict (4): lead a master ten if it is trump or no trump is unseen.
    if (diff == AiDifficulty::Hard && (fl & 4u) && trick_.empty()) {
        for (const Card& cc : hand)
            if (cc.rank == Rank::Ten && isMaster(cc) &&
                (cc.suit == trump_ || aiMemory_.unseen(seat, trump_, hand) == 0))
                return cc;
    }
    // F5 relaxed (128): lead a master ten unless an opponent is known void.
    if (diff == AiDifficulty::Hard && (fl & 128u) && trick_.empty()) {
        for (const Card& cc : hand)
            if (cc.rank == Rank::Ten && isMaster(cc) &&
                !aiMemory_.knownVoid((seat + 1) % 4, cc.suit) &&
                !aiMemory_.knownVoid((seat + 3) % 4, cc.suit))
                return cc;
    }

    // Universal lead rule (all three difficulties): a ten is never led while
    // the AI holds any other card. Leading has no follow-suit constraint, so
    // every held card is legal here. If the whole hand is tens — or the ten is
    // the last card — a ten is unavoidable and remains in the pool.
    if (trick_.empty() && legal.size() > 1) {
        std::vector<Card> nonTen;
        for (const auto& c : legal)
            if (c.rank != Rank::Ten) nonTen.push_back(c);
        if (!nonTen.empty()) legal.swap(nonTen);
    }

    if (diff == AiDifficulty::Easy) {
        std::uniform_int_distribution<std::size_t> pick(0, legal.size() - 1);
        return legal[pick(rng)];
    }

    if (trick_.empty()) {
        // Lead: prefer a non-trump high card; lead trump only if nothing else.
        std::vector<Card> nonTrump;
        for (const auto& c : legal)
            if (c.suit != trump_) nonTrump.push_back(c);
        const auto& pool = nonTrump.empty() ? legal : nonTrump;

        // If the lead pool holds A K Q J of one suit, randomise the lead among
        // just those four: any of them wins the trick unless someone trumps,
        // so always burning the Ace adds nothing. Easy is already random.
        if (diff != AiDifficulty::Easy) {
            for (Suit s : {Suit::Spades, Suit::Hearts, Suit::Diamonds, Suit::Clubs}) {
                std::vector<Card> quartet;
                for (Rank r : {Rank::Ace, Rank::King, Rank::Queen, Rank::Jack}) {
                    const Card wanted(s, r);
                    if (std::find(pool.begin(), pool.end(), wanted) == pool.end()) break;
                    quartet.push_back(wanted);
                }
                if (quartet.size() == 4) {
                    std::uniform_int_distribution<std::size_t> pick(0, 3);
                    return quartet[pick(rng)];
                }
            }
        }
        // H4 (256): lead trump when we hold a clear trump majority.
        if (diff == AiDifficulty::Hard && (fl & 256u)) {
            int myTrump = 0;
            for (const Card& cc : hand) if (cc.suit == trump_) ++myTrump;
            const int unseenTrump = aiMemory_.unseen(seat, trump_, hand);
            bool haveTrumpLegal = false;
            for (const Card& cc : legal) if (cc.suit == trump_) haveTrumpLegal = true;
            if (haveTrumpLegal && myTrump >= 4 && myTrump > unseenTrump) {
                const Card* t = nullptr;
                for (const Card& cc : legal)
                    if (cc.suit == trump_ && (!t || cc.strength() > t->strength())) t = &cc;
                if (t) return *t;
            }
        }
        // H3 (32): lead high cards of a suit where we hold the ten.
        if (diff == AiDifficulty::Hard && (fl & 32u)) {
            const Card* best = nullptr;
            for (const Card& cc : pool) {
                bool hasTen = false;
                for (const Card& t : hand) if (t.rank == Rank::Ten && t.suit == cc.suit) hasTen = true;
                if (hasTen && cc.strength() >= 11 && (!best || cc.strength() > best->strength())) best = &cc;
            }
            if (best) return *best;
        }
        // H6 (64): lead the highest master card, not just the highest card.
        if (diff == AiDifficulty::Hard && (fl & 64u)) {
            const Card* best = nullptr;
            for (const Card& cc : pool)
                if (isMaster(cc) && (!best || cc.strength() > best->strength())) best = &cc;
            if (best) return *best;
        }
        // 512: with no master, lead from the suit opponents most likely follow.
        if (diff == AiDifficulty::Hard && (fl & 512u)) {
            const Card* pick = nullptr; int bestUnseen = -1;
            for (const Card& cc : pool) {
                if (cc.rank == Rank::Ten) continue;
                const int u = aiMemory_.unseen(seat, cc.suit, hand);
                if (u > bestUnseen || (u == bestUnseen && pick && cc.strength() > pick->strength())) {
                    bestUnseen = u; pick = &cc;
                }
            }
            if (pick) return *pick;
        }
        return *std::max_element(pool.begin(), pool.end(), byStrength);
    }

    const Suit led = trick_.front().card.suit;
    const auto score = [&](const Card& c) {
        if (c.suit == trump_) return 100 + c.strength();
        if (c.suit == led)   return c.strength();
        return 0;
    };
    int currentBest = -1, bestSeat = -1;
    for (const auto& pc : trick_) {
        const int s = score(pc.card);
        if (s > currentBest) { currentBest = s; bestSeat = pc.seat; }
    }

    std::sort(legal.begin(), legal.end(), byStrength);

    if (diff != AiDifficulty::Hard) {
        // Normal: the original conservative policy, unchanged.
        for (const auto& c : legal)                // cheapest card that wins
            if (score(c) > currentBest) return c;
        return legal.front();                      // lowest dump
    }

    // #39: Hard now learns from public play. Everything below is derived from
    // the visible trick and aiMemory_ — no hidden hand is ever consulted.
    const int myTeam = teamOf(seat);
    const bool last = trick_.size() == 3;
    bool opponentTrumped = false;
    bool tenInTrick = false;
    for (const auto& pc : trick_) {
        if (pc.card.suit == trump_ && teamOf(pc.seat) != myTeam) opponentTrumped = true;
        if (pc.card.rank == Rank::Ten) tenInTrick = true;
    }
    const bool partnerWinning = bestSeat >= 0 && teamOf(bestSeat) == myTeam;

    // #39: tally the tens our memory says each team has captured. One more ten
    // decides the round, so dumping a ten becomes unacceptable.
    int captured[2] = {0, 0};
    for (const auto& t : aiMemory_.tens)
        if (t.played && (t.captorTeam == 0 || t.captorTeam == 1))
            ++captured[t.captorTeam];

    // Dump the lowest legal card from the most used-up suit: an exhausted suit
    // can never win a later trick, so that card has the least future value.
    // #39: a suit whose ten is already played is spent even if few of its cards
    // have been seen — no future trick can yield that ten.
    auto dumpCard = [&]() -> Card {
        const Card* pick = nullptr;
        bool pickSpent = false;
        int pickUnseen = 99;
        int pickStrength = 99;
        for (const Card& c : legal) {
            if (c.suit == trump_) continue;         // keep trumps when discarding
            // F3 (baked in): never gift a ten while any other card is legal,
            // not just when the opponents are one ten from winning.
            if (c.rank == Rank::Ten && legal.size() > 1)
                continue;
            const bool spent = !aiMemory_.liveTen(c.suit);
            const int unseen = aiMemory_.unseen(seat, c.suit, hand);
            const int strength = c.strength();
            if (!pick || (spent && !pickSpent) ||
                (spent == pickSpent && unseen < pickUnseen) ||
                (spent == pickSpent && unseen == pickUnseen && strength < pickStrength)) {
                pick = &c;
                pickSpent = spent;
                pickUnseen = unseen;
                pickStrength = strength;
            }
        }
        // F3: if the loop skipped every ten (or only trumps remain), throw the
        // lowest non-ten. A lone ten is unavoidable and still allowed.
        if (!pick)
            for (const Card& c : legal) if (c.rank != Rank::Ten) return c;
        return pick ? *pick : legal.front();        // tens only / one card
    };

    if (partnerWinning) {
        // F2 (baked in): we're last and our team holds the best card, so the
        // trick is already decided — an earlier opponent trump is irrelevant
        // once partner overtrumped it. Bank our ten safely.
        if (last)
            for (const Card& c : legal)
                if (c.rank == Rank::Ten) return c;

        // #39: 3rd place — bank under a partner's card that is now the highest
        // remaining card of its suit: an Ace always, or K/Q/J once every higher
        // rank is remembered as played. The one opponent still to play must not
        // be able to trump: they either still hold that suit (must follow) or
        // are known void in trump.
        if (!last && trick_.size() == 2) {
            Card partnerCard;
            bool havePartnerCard = false;
            for (const auto& pc : trick_)
                if (pc.seat == bestSeat) {
                    partnerCard = pc.card;
                    havePartnerCard = true;
                    break;
                }
            bool topRemaining = havePartnerCard;
            if (topRemaining)
                for (int r = partnerCard.strength() + 1; r <= 14; ++r)
                    if (!aiMemory_.wasPlayed(
                            Card(partnerCard.suit, static_cast<Rank>(r)))) {
                        topRemaining = false;
                        break;
                    }
            int lastSeat = -1;
            for (int s = 0; s < 4; ++s) {
                bool inTrick = false;
                for (const auto& pc : trick_) if (pc.seat == s) inTrick = true;
                if (s != seat && !inTrick) { lastSeat = s; break; }
            }
            const bool topTrump = topRemaining && partnerCard.suit == trump_;
            const bool lastCanTrump = lastSeat >= 0 &&
                aiMemory_.likelyVoid(lastSeat, partnerCard.suit) &&
                !aiMemory_.knownVoid(lastSeat, trump_);
            const bool safe = topTrump ||
                              (lastSeat >= 0 && !opponentTrumped && !lastCanTrump);
            if (topRemaining && safe)
                for (const Card& c : legal)
                    if (c.rank == Rank::Ten && c.suit == partnerCard.suit) return c;
        }
        // F4 (8): overtake with a ten on the table when we are not last.
        if ((fl & 8u) && tenInTrick && !last)
            for (const Card& c : legal)
                if (score(c) > currentBest) return c;
        return dumpCard();
    }

    // #39: the per-ten records say who played each ten and which team captured
    // it. If the opponents are one ten from winning and the ten in this trick is
    // theirs, cutting early is worth it when the next opponent cannot overtrump.
    bool opponentTenInTrick = false;
    for (const auto& pc : trick_)
        if (pc.card.rank == Rank::Ten) {
            const auto& t = aiMemory_.tens[static_cast<int>(pc.card.suit)];
            if (t.played && t.playedSeat >= 0 &&
                teamOf(t.playedSeat) != myTeam)
                opponentTenInTrick = true;
        }
    const bool earlyCut = !last && trick_.size() == 1 && opponentTenInTrick &&
                          captured[1 - myTeam] >= 2 &&
                          aiMemory_.knownVoid((seat + 1) % 4, trump_);

    // Opponent winning and a ten is in the trick: cut with the cheapest trump.
    // Flag 1024 disables this branch (measured behaviour-identical, doc §6).
    if (!(fl & 1024u) && tenInTrick && !opponentTrumped && (last || earlyCut))
        for (const Card& c : legal)
            if (c.suit == trump_ && score(c) > currentBest) return c;

    for (const Card& c : legal) {                    // cheapest card that wins
        if (score(c) > currentBest) {
            // H1 (16): do not trump a trick with no ten. Measured harmful.
            if ((fl & 16u) && !tenInTrick && c.suit == trump_ && led != trump_) continue;
            return c;
        }
    }
    return dumpCard();
}

}  // namespace nepali
