// client_rl/px_bridge.cpp — see px_bridge.hpp.
#include "px_bridge.hpp"

namespace nepali {
namespace rl {

const char* sceneName(Scene scene) {  // exported via px_bridge.hpp (cold-scene veil)
    switch (scene) {
        case Scene::Lobby:    return "lobby";
        case Scene::Settings: return "settings";
        case Scene::Stats:    return "stats";
        case Scene::HowTo:    return "howto";
        case Scene::Host:     return "host";
        case Scene::Gameplay: return "gameplay";
        case Scene::Home:     break;
    }
    return "home";
}

namespace {

char suitChar(Suit suit) { return "SHDC"[static_cast<int>(suit)]; }
char suitChar(const std::optional<Suit>& suit) {
    return suit ? suitChar(*suit) : char(0);
}

px::UiCard toUiCard(const Card& card) {
    return {suitChar(card.suit), static_cast<int>(card.rank)};
}

const char* phaseName(Phase phase) {
    switch (phase) {
        case Phase::Trump:     return "trump";
        case Phase::Playing:   return "playing";
        case Phase::RoundOver: return "roundover";
        case Phase::Idle:      break;
    }
    return "idle";
}

int speedIndex(const std::string& speed) {
    if (speed == "Slow") return 0;
    if (speed == "Fast") return 2;
    return 1;
}

}  // namespace

px::UiState toPxState(const ClientState& state, const PxUiOverrides& o) {
    px::UiState u;

    u.scene = o.sceneOverride.empty() ? sceneName(state.scene()) : o.sceneOverride;
    // The gameplay renderer draws screen slots (0 South/me, 1 West, 2 North, 3 East),
    // so every seat-indexed value below is rotated to the local player's view.
    // The lobby keeps absolute seats (it is where a seat is chosen), and "tens"/"wins"
    // are reordered so index 0 is always MY team.
    const bool inGame = u.scene == "gameplay";
    const int myTeam = ((state.mySeat() % 2) + 2) % 2;
    auto teamIdx = [&](int viewTeam) { return viewTeam ^ myTeam; };  // 0 = mine, 1 = theirs
    auto teamView = [&](int absTeam) {  // absolute winner team -> view team (-1 tie stays)
        return absTeam < 0 ? absTeam : (absTeam == myTeam ? 0 : 1);
    };
    u.nepali = state.settings().language == "Nepali";
    u.connected = state.connected();

    // #23: the lobby reads seat occupancy straight from ClientState; it never
    // invents a seat — the host owns who is actually at the table.
    const auto& seats = state.seats();
    for (int i = 0; i < 4; ++i) u.seats[i] = seats[i];
    u.mySeat = state.mySeat();
    u.local = o.local;

    u.phase = phaseName(state.phase());
    u.turn = state.viewSlot(state.turn());
    u.busy = state.uiBusy();
    u.turnSeconds = o.turnSeconds;
    u.time = o.time;

    for (const Card& card : state.hand()) u.hand.push_back(toUiCard(card));
    const auto& counts = state.counts();
    for (int i = 0; i < 4; ++i) u.counts[i] = counts[state.seatAtSlot(i)];

    const auto trick = state.trick();
    for (int i = 0; i < 4; ++i) {
        const int seat = state.seatAtSlot(i);
        u.trickHas[i] = trick[seat].has_value();
        if (trick[seat]) u.trick[i] = toUiCard(*trick[seat]);
    }
    u.winnerSeat = state.viewSlot(state.trickWinner());

    u.trump = suitChar(state.trump());
    u.round = state.round();
    const auto tens = state.tens();
    u.tens[0] = tens[teamIdx(0)];
    u.tens[1] = tens[teamIdx(1)];
    const auto wins = state.matchWins();
    u.matchWins[0] = wins[teamIdx(0)];
    u.matchWins[1] = wins[teamIdx(1)];
    u.matchTarget = state.matchTarget();
    u.dealer = state.viewSlot(((state.dealer() % 4) + 4) % 4);

    const auto& names = o.names ? *o.names : state.settings().playerNames;
    for (int i = 0; i < 4; ++i) u.names[i] = names[inGame ? state.seatAtSlot(i) : i];
    if (inGame && state.mySeat() != 0) u.names[0].clear();  // own tag reads "You", not seat 0's default
    u.ledSuit = suitChar(state.ledSuit());

    u.hintIndex = -1;
    if (!state.hintId().empty()) {
        const auto& hand = state.hand();
        for (std::size_t i = 0; i < hand.size(); ++i) {
            if (hand[i].id() == state.hintId()) {
                u.hintIndex = static_cast<int>(i);
                break;
            }
        }
    }
    u.hoverIndex = o.hoverIndex;

    const Rules& rules = state.settings().rules;
    u.mustHoldTrump = rules.mustHoldTrumpSuit;
    u.trumpModal = state.phase() == Phase::Trump &&
                   state.picker() == state.mySeat() && !o.leaving &&
                   !state.uiBusy();  // not while the 5 cards are still being dealt
    u.leaveModal = o.confirmLeave;
    u.confirmReset = o.confirmReset;
    u.resumeModal = o.resumeModal;
    u.coachOn = o.coachOn;
    u.coachTitle = o.coachTitle;
    u.coachDo = o.coachDo;
    u.coachDont = o.coachDont;
    u.coachStats = o.coachStats;
    u.roundOverModal = state.roundOverVisible() && !o.leaving;
    u.matchOverModal = state.matchOverVisible() && !o.leaving;
    u.ro.tie = state.tie();
    u.ro.mine = state.winnerTeam() == state.mySeat() % 2;
    u.ro.tens[0] = tens[teamIdx(0)];
    u.ro.tens[1] = tens[teamIdx(1)];
    u.ro.sweep = state.reason() == "four_tens";
    // 2:2 tens is decided on cards won: show each team's card count.
    u.ro.cardCount = state.reason() == "card_count";
    const auto cards = state.teamCards();
    u.ro.cards[0] = cards[teamIdx(0)];
    u.ro.cards[1] = cards[teamIdx(1)];
    u.matchOverMine = wins[myTeam] >= state.matchTarget();

    u.music = o.music ? *o.music : static_cast<float>(state.settings().music);
    u.sfx = o.sfx ? *o.sfx : static_cast<float>(state.settings().sfx);
    u.speed = speedIndex(state.settings().speed);
    u.startDealer = rules.startingDealer;
    u.rotation = static_cast<int>(rules.rotation);
    u.tie = static_cast<int>(rules.tie);
    u.difficulty = static_cast<int>(rules.aiDifficulty);
    u.matchSelect = rules.matchTarget;
    u.requireFace = rules.requireFaceCard;
    u.aiMemoryTricks = rules.aiMemoryTricks;  // #39
    u.settingsScroll = o.settingsScroll;
    u.focusName = o.focusName;

    const ClientStats& stats = state.stats();
    u.stRounds = stats.rounds;
    u.stWin0 = stats.teamWins[0];
    u.stWin1 = stats.teamWins[1];
    u.stTies = stats.ties;
    u.stSweeps = stats.sweeps;
    u.stMatch0 = stats.matchWins[0];
    u.stMatch1 = stats.matchWins[1];
    for (const RoundRow& row : state.history())
        u.history.push_back({row.round, teamView(row.winnerTeam), row.tens[teamIdx(0)],
                             row.tens[teamIdx(1)], row.reason == "four_tens"});

    for (const GameLogEntry& e : state.log())
        u.log.push_back({static_cast<int>(e.kind), state.viewSlot(e.seat), e.card, e.round,
                         e.trick, teamView(e.winnerTeam),
                         {e.tens[teamIdx(0)], e.tens[teamIdx(1)]}});

    u.toast = o.toast.empty() ? state.toast() : o.toast;
    u.toastShow = o.toastShow;
    u.fade = o.fade;
    u.particles = o.particles;  // #47
    u.tenFlash = o.tenFlash;
    u.highlightId = o.highlightId;      // Phase 8
    u.highlightGlow = o.highlightGlow;
    u.logOpen = o.logOpen;
    u.logScroll = o.logScroll;
    u.hasHost = o.hasHost;
    u.hostIp = o.hostIp;
    u.hostUrl = o.hostUrl;
    u.hostTcpPort = o.hostTcpPort;
    u.hotspotActive = o.hotspotActive;
    u.hotspotIp = o.hotspotIp;
    u.sceneOverride = o.sceneOverride;
    u.joinText = o.joinText;
    u.joinFocus = o.joinFocus;
    u.tables = o.tables;  // #33
    u.btAvailable = o.btAvailable;
    u.btDevices = o.btDevices;  // #35
    u.poses = o.poses;
    return u;
}

}  // namespace rl
}  // namespace nepali
