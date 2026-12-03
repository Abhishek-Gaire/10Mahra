// client_rl/client_state.cpp — event application, ported from ui/game.html.
#include "client_state.hpp"

#include <algorithm>
#include <utility>

#include "name_rules.hpp"

namespace nepali {
namespace rl {
namespace {

const nlohmann::json* field(const nlohmann::json& j, const char* key) {
    if (!j.is_object()) return nullptr;
    auto it = j.find(key);
    return it == j.end() ? nullptr : &*it;
}

std::string str(const nlohmann::json& j, const char* key,
                const std::string& fallback = {}) {
    const nlohmann::json* v = field(j, key);
    return (v && v->is_string()) ? v->get<std::string>() : fallback;
}

int num(const nlohmann::json& j, const char* key, int fallback = 0) {
    const nlohmann::json* v = field(j, key);
    return (v && v->is_number_integer()) ? v->get<int>() : fallback;
}

double dbl(const nlohmann::json& j, const char* key, double fallback) {
    const nlohmann::json* v = field(j, key);
    return (v && v->is_number()) ? v->get<double>() : fallback;
}

bool boolean(const nlohmann::json& j, const char* key, bool fallback = false) {
    const nlohmann::json* v = field(j, key);
    return (v && v->is_boolean()) ? v->get<bool>() : fallback;
}

std::array<int, 2> pair(const nlohmann::json& j, const char* key,
                        const std::array<int, 2>& fallback) {
    const nlohmann::json* v = field(j, key);
    if (!v || !v->is_array() || v->size() < 2) return fallback;
    if (!(*v)[0].is_number_integer() || !(*v)[1].is_number_integer()) return fallback;
    return {(*v)[0].get<int>(), (*v)[1].get<int>()};
}

std::vector<Card> cardsFrom(const nlohmann::json& j, const char* key) {
    std::vector<Card> out;
    const nlohmann::json* v = field(j, key);
    if (!v || !v->is_array()) return out;
    out.reserve(v->size());
    for (const auto& item : *v) {
        Card card = Card::fromId(str(item, "id"));
        if (card.valid()) out.push_back(card);
    }
    return out;
}

Scene sceneFrom(const std::string& name) {
    if (name == "lobby") return Scene::Lobby;
    if (name == "settings") return Scene::Settings;
    if (name == "stats") return Scene::Stats;
    if (name == "howto") return Scene::HowTo;
    if (name == "host") return Scene::Host;
    if (name == "gameplay") return Scene::Gameplay;
    return Scene::Home;
}

Phase phaseFrom(const std::string& name) {
    if (name == "trump_pick") return Phase::Trump;
    if (name == "playing") return Phase::Playing;
    if (name == "roundover") return Phase::RoundOver;
    return Phase::Idle;
}

RoundRow rowFrom(const nlohmann::json& j, std::array<int, 2> matchWins) {
    RoundRow row;
    row.round = num(j, "round");
    row.winnerTeam = num(j, "winnerTeam", -1);
    row.dealer = num(j, "dealer");
    row.tens = pair(j, "tens", {0, 0});
    row.matchWins = pair(j, "matchWins", matchWins);
    row.reason = str(j, "reason", "tie");
    return row;
}

}  // namespace

// ---------------------------------------------------------------- settings

void ClientSettings::merge(const nlohmann::json& j) {
    if (!j.is_object()) return;
    if (const nlohmann::json* v = field(j, "music")) {
        if (v->is_number()) music = std::clamp(v->get<double>(), 0.0, 1.0);
    }
    if (const nlohmann::json* v = field(j, "sfx")) {
        if (v->is_number()) sfx = std::clamp(v->get<double>(), 0.0, 1.0);
    }
    const std::string sp = str(j, "speed");
    if (sp == "Slow" || sp == "Normal" || sp == "Fast") speed = sp;
    const std::string lang = str(j, "language");
    if (lang == "English" || lang == "Nepali") language = lang;
    // Ignored by today's host, but accepted if a host starts shipping it.
    const std::string th = str(j, "theme");
    if (th == "Emerald" || th == "Midnight" || th == "Crimson") theme = th;
    if (const nlohmann::json* names = field(j, "playerNames")) {
        if (names->is_array()) {
            for (std::size_t i = 0; i < playerNames.size() && i < names->size(); ++i)
                if ((*names)[i].is_string()) {
                    // #38: an older/other host may still send Devanagari; keep what renders correctly.
                    const std::string cleaned = cleanPlayerName((*names)[i].get<std::string>());
                    if (!cleaned.empty()) playerNames[i] = cleaned;
                }
        }
    }
    if (const nlohmann::json* r = field(j, "rules")) rules = Rules::fromJson(*r, rules);
}

void ClientStats::merge(const nlohmann::json& j) {
    if (!j.is_object()) return;
    rounds = num(j, "rounds", rounds);
    ties = num(j, "ties", ties);
    sweeps = num(j, "sweeps", sweeps);
    matches = num(j, "matches", matches);
    teamWins = pair(j, "teamWins", teamWins);
    matchWins = pair(j, "matchWins", matchWins);
}

// ------------------------------------------------------------------ helpers

std::optional<Suit> ClientState::suitFrom(const nlohmann::json& j) {
    if (!j.is_string()) return std::nullopt;
    const std::string s = j.get<std::string>();
    Suit suit;
    if (s.size() == 1 && nepali::suitFromChar(s[0], suit)) return suit;
    return std::nullopt;
}

void ClientState::resetTable() {
    hand_.clear();
    counts_ = {0, 0, 0, 0};
    trick_ = {};
    lastTrick_ = {};
    lastTrickWinner_ = -1;
    ledSuit_.reset();
    hintId_.clear();
    turn_ = -1;
    trickNumber_ = 0;
    trickWinner_ = -1;
    teamCards_ = {0, 0};
    roundOverVisible_ = false;
    matchOverVisible_ = false;
}

void ClientState::applyMatch(const nlohmann::json& ev) {
    if (field(ev, "matchWins"))
        matchWins_ = pair(ev, "matchWins", matchWins_);
    else if (field(ev, "wins"))
        matchWins_ = pair(ev, "wins", matchWins_);

    if (const nlohmann::json* t = field(ev, "matchTarget")) {
        if (t->is_number_integer()) matchTarget_ = t->get<int>();
    } else if (const nlohmann::json* t2 = field(ev, "target")) {
        if (t2->is_number_integer()) matchTarget_ = t2->get<int>();
    }
    if (const nlohmann::json* o = field(ev, "matchOver")) {
        if (o->is_boolean()) matchOver_ = o->get<bool>();
    }
}

void ClientState::recordHistory(const nlohmann::json& ev) {
    if (!field(ev, "round") || !field(ev, "round")->is_number_integer()) return;
    const int round = num(ev, "round");
    auto it = std::find_if(history_.begin(), history_.end(),
                           [round](const RoundRow& r) { return r.round == round; });
    if (it != history_.end()) return;  // one line per round, no duplicates
    history_.push_back(rowFrom(ev, matchWins_));
    if (history_.size() > 20) history_.erase(history_.begin());
}

void ClientState::pushLog(GameLogEntry entry) {
    log_.push_back(std::move(entry));
    if (log_.size() > 200) log_.erase(log_.begin());  // bounded across matches
}

// -------------------------------------------------------------------- apply

bool ClientState::apply(const nlohmann::json& ev) {
    if (!ev.is_object()) return false;
    const std::string type = str(ev, "type");
    const std::string phase = str(ev, "phase");

    if (type == "welcome") {
        setMySeat(num(ev, "seat"));
        scene_ = sceneFrom(str(ev, "scene", "home"));
        const nlohmann::json* s = field(ev, "settings");
        if (s) settings_.merge(*s);
        const nlohmann::json* st = field(ev, "stats");
        if (st) stats_.merge(*st);
        phase_ = Phase::Idle;
        resumeAvailable_ = ev.contains("resume") && ev["resume"].is_boolean() &&
                           ev["resume"].get<bool>();
        log_.clear();  // a new session starts a new log (#19)
        return true;
    }
    if (type == "scene") {
        scene_ = sceneFrom(str(ev, "name", "home"));
        if (scene_ == Scene::Home) log_.clear();
        roundOverVisible_ = false;
        matchOverVisible_ = false;
        return true;
    }
    if (type == "settings") {
        if (const nlohmann::json* s = field(ev, "settings")) settings_.merge(*s);
        return true;
    }
    if (type == "stats") {
        if (const nlohmann::json* s = field(ev, "stats")) stats_.merge(*s);
        return true;
    }
    if (type == "seats") {
        if (const nlohmann::json* s = field(ev, "seats")) {
            if (s->is_array()) {
                for (std::size_t i = 0; i < seats_.size() && i < s->size(); ++i)
                    seats_[i] = (*s)[i].is_boolean() && (*s)[i].get<bool>();
            }
        }
        return true;
    }
    if (type == "joined") {
        setMySeat(num(ev, "seat", mySeat_));
        return true;
    }
    if (type == "transition") {
        return true;  // the renderer owns the fade; no state to keep
    }

    // Private events: only ever apply the copy routed to our own seat.
    if (type == "deal_part" || type == "state") {
        if (ev.contains("seat") && ev["seat"].is_number_integer() &&
            ev["seat"].get<int>() != mySeat_)
            return true;

        resetTable();
        resumeAvailable_ = false;  // a game is on the table: nothing left to resume
        hand_ = cardsFrom(ev, "you");
        if (const nlohmann::json* c = field(ev, "counts")) {
            if (c->is_array()) {
                for (std::size_t i = 0; i < counts_.size() && i < c->size(); ++i)
                    if ((*c)[i].is_number_integer()) counts_[i] = (*c)[i].get<int>();
            }
        }
        picker_ = num(ev, "picker");
        dealer_ = num(ev, "dealer", 3);
        round_ = num(ev, "round", 1);
        tens_ = pair(ev, "tens", {0, 0});
        applyMatch(ev);

        if (type == "deal_part") {
            phase_ = (phase == "trump_pick") ? Phase::Trump : Phase::Playing;
            if (phase_ == Phase::Trump) trump_.reset();
        } else {
            scene_ = Scene::Gameplay;
            if (const nlohmann::json* h = field(ev, "history")) {
                if (h->is_array()) {
                    history_.clear();
                    for (const auto& row : *h) history_.push_back(rowFrom(row, matchWins_));
                }
            }
            teamCards_ = pair(ev, "teamCards", {0, 0});
            trickNumber_ = num(ev, "trickNumber");
            turn_ = num(ev, "turn", -1);
            trump_.reset();
            if (const nlohmann::json* t = field(ev, "trump")) trump_ = suitFrom(*t);
            if (const nlohmann::json* t = field(ev, "trick")) {
                if (t->is_array()) {
                    for (const auto& pc : *t) {
                        const int seat = num(pc, "seat", -1);
                        const Card card = Card::fromId(str(pc, "card", "id"));
                        if (seat >= 0 && seat < 4 && card.valid()) {
                            trick_[seat] = card;
                            if (!ledSuit_) ledSuit_ = card.suit;
                        }
                    }
                }
            }
            const std::string ph = str(ev, "phase");
            phase_ = phaseFrom(ph);
            if (phase_ == Phase::RoundOver) {
                tie_ = boolean(ev, "tie");
                winnerTeam_ = num(ev, "winnerTeam", -1);
                reason_ = str(ev, "reason", "tie");
                roundOverVisible_ = !matchOver_;
                matchOverVisible_ = matchOver_;
            }
        }
        return true;
    }

    if (type == "trump_picked") {
        if (const nlohmann::json* s = field(ev, "suit")) trump_ = suitFrom(*s);
        toast_ = "Trump is " + str(ev, "symbol");
        GameLogEntry entry;
        entry.kind = GameLogEntry::Kind::Trump;
        entry.seat = num(ev, "picker");
        entry.card = str(ev, "symbol");
        pushLog(std::move(entry));
        return true;
    }
    if (type == "play_start") {
        phase_ = Phase::Playing;
        turn_ = num(ev, "turn", -1);
        if (const nlohmann::json* t = field(ev, "trump")) trump_ = suitFrom(*t);
        hintId_.clear();
        return true;
    }
    if (type == "hint") {
        hintId_ = str(ev, "card");
        toast_ = "Suggested card highlighted";
        return true;
    }
    if (type == "card_played") {
        hintId_.clear();
        const int seat = num(ev, "seat", -1);
        const nlohmann::json empty;
        const nlohmann::json& cardJson = field(ev, "card") ? *field(ev, "card") : empty;
        const Card card = Card::fromId(str(cardJson, "id"));
        if (seat >= 0 && seat < 4) {
            counts_[seat] = std::max(0, counts_[seat] - 1);
            if (seat == mySeat_) {
                hand_.erase(std::remove(hand_.begin(), hand_.end(), card), hand_.end());
            }
            const bool first = std::none_of(trick_.begin(), trick_.end(),
                                            [](const std::optional<Card>& c) {
                                                return c.has_value();
                                            });
            if (first && card.valid()) ledSuit_ = card.suit;
            if (card.valid()) trick_[seat] = card;
            if (card.valid()) {
                GameLogEntry entry;
                entry.kind = GameLogEntry::Kind::Play;
                entry.seat = seat;
                entry.card = card.id();
                pushLog(std::move(entry));
            }
        }
        if (ev.contains("turn") && ev["turn"].is_number_integer())
            turn_ = ev["turn"].get<int>();
        return true;
    }
    if (type == "trick_complete") {
        tens_ = pair(ev, "tens", tens_);
        teamCards_ = pair(ev, "teamCards", teamCards_);
        trickNumber_ = num(ev, "trickNumber", trickNumber_);
        turn_ = num(ev, "turn", turn_);
        trickWinner_ = num(ev, "winner", -1);
        // Snapshot before trick_clear wipes the slots (#3).
        lastTrick_ = trick_;
        lastTrickWinner_ = trickWinner_;
        GameLogEntry entry;
        entry.kind = GameLogEntry::Kind::Trick;
        entry.seat = trickWinner_;
        entry.trick = trickNumber_;
        if (trickWinner_ >= 0 && trickWinner_ < 4 && trick_[trickWinner_])
            entry.card = trick_[trickWinner_]->id();
        pushLog(std::move(entry));
        return true;
    }
    if (type == "trick_clear") {
        trick_ = {};
        ledSuit_.reset();
        return true;
    }
    if (type == "round_over") {
        phase_ = Phase::RoundOver;
        turn_ = -1;
        tens_ = pair(ev, "tens", {0, 0});
        teamCards_ = pair(ev, "teamCards", teamCards_);
        tie_ = boolean(ev, "tie");
        winnerTeam_ = num(ev, "winnerTeam", -1);
        reason_ = str(ev, "reason", "tie");
        recordHistory(ev);
        applyMatch(ev);
        GameLogEntry entry;
        entry.kind = GameLogEntry::Kind::Round;
        entry.round = num(ev, "round", round_);
        entry.winnerTeam = winnerTeam_;
        entry.tens = tens_;
        pushLog(std::move(entry));
        if (!matchOver_) {
            roundOverVisible_ = true;
            matchOverVisible_ = false;
        }
        return true;
    }
    if (type == "match_over") {
        applyMatch(ev);
        roundOverVisible_ = false;
        matchOverVisible_ = true;
        return true;
    }
    if (type == "error") {
        toast_ = str(ev, "message");
        return true;
    }
    return false;
}

std::vector<Card> ClientState::playableCards() const {
    if (phase_ != Phase::Playing || turn_ != mySeat_ || uiBusy_ || !connected_)
        return {};
    if (!ledSuit_) return hand_;  // lead: anything
    std::vector<Card> followers;
    for (const Card& c : hand_)
        if (c.suit == *ledSuit_) followers.push_back(c);
    return followers.empty() ? hand_ : followers;  // void: anything
}

}  // namespace rl
}  // namespace nepali
