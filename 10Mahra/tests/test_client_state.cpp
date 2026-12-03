// tests/test_client_state.cpp — #28: the raylib client's GL-free protocol
// layer. Unit tests drive the port directly, then an end-to-end test runs a
// real GameRoom over the loopback transport and replays its events into it.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include "client_state.hpp"
#include "game_room.hpp"
#include "join_target.hpp"
#include "loopback_transport.hpp"

using namespace nepali::rl;
using nepali::GameRoom;
using nepali::LoopbackTransport;
using nepali::PeerId;
using nepali::Suit;

namespace {

nlohmann::json cardJson(const std::string& id) {
    return {{"id", id}, {"rank", "10"}, {"suit", "♠"}, {"red", false}};
}

nlohmann::json deal(int seat, std::vector<std::string> ids,
                    const std::string& phase = "playing") {
    nlohmann::json you = nlohmann::json::array();
    for (const auto& id : ids) you.push_back(cardJson(id));
    return {{"type", "deal_part"}, {"seat", seat}, {"you", you},
            {"counts", {5, 5, 5, 5}}, {"phase", phase}, {"picker", 0},
            {"dealer", 3}, {"round", 1}, {"tens", {0, 0}},
            {"matchWins", {0, 0}}, {"matchTarget", 0}};
}

void applyAll(ClientState& state, const std::vector<LoopbackTransport::Sent>& sent,
              std::size_t from) {
    for (std::size_t i = from; i < sent.size(); ++i) state.apply(sent[i].msg);
}

}  // namespace

TEST_CASE("client state: welcome flags a resumable game until a state arrives") {
    ClientState state;
    CHECK_FALSE(state.resumeAvailable());
    state.apply({{"type", "welcome"}, {"scene", "home"}, {"seat", 0}, {"resume", true}});
    CHECK(state.resumeAvailable());
    CHECK(state.scene() == Scene::Home);
    state.apply({{"type", "welcome"}, {"scene", "home"}, {"seat", 0}});
    CHECK_FALSE(state.resumeAvailable());   // a later welcome without the flag clears it
}

TEST_CASE("client state: names a host sends are limited to letters and digits (#38)") {
    ClientState state;
    CHECK(state.apply({{"type", "settings"},
                       {"settings", {{"playerNames", {"\u0930\u093e\u092e", "Hari Bahadur", "S!ta", ""}}}}}));
    CHECK(state.settings().playerNames[0] == "You");              // Devanagari only: keep the old name
    CHECK(state.settings().playerNames[1] == "Hari Bahadur");
    CHECK(state.settings().playerNames[2] == "Sta");
    CHECK(state.settings().playerNames[3] == "Ram");              // empty: keep the old name
}

TEST_CASE("client state: welcome carries seat, scene, settings and stats") {
    ClientState state;
    CHECK(state.apply({{"type", "welcome"}, {"scene", "home"}, {"seat", 2},
                       {"settings", {{"language", "Nepali"}, {"speed", "Fast"},
                                     {"playerNames", {"A", "B", "C", "D"}}}},
                       {"stats", {{"rounds", 7}, {"teamWins", {4, 3}}}}}));
    CHECK(state.mySeat() == 2);
    CHECK(state.scene() == Scene::Home);
    CHECK(state.settings().language == "Nepali");
    CHECK(state.settings().speed == "Fast");
    CHECK(state.settings().playerNames[2] == "C");
    CHECK(state.stats().rounds == 7);
    CHECK(state.stats().teamWins[0] == 4);

    // Invalid values must not replace good ones (same rule as the host).
    CHECK(state.apply({{"type", "settings"},
                       {"settings", {{"speed", "Turbo"}, {"music", 12.0}}}}));
    CHECK(state.settings().speed == "Fast");
    CHECK(state.settings().music == 1.0);

    // #7: theme is client-local presentation, but still validated on merge.
    CHECK(state.settings().theme == "Emerald");
    CHECK(state.apply({{"type", "settings"},
                       {"settings", {{"theme", "Midnight"}}}}));
    CHECK(state.settings().theme == "Midnight");
    state.apply({{"type", "settings"}, {"settings", {{"theme", "Turbo"}}}});
    CHECK(state.settings().theme == "Midnight");
}

TEST_CASE("client state: the Host screen is a regular scene") {
    ClientState state;
    CHECK(state.apply({{"type", "scene"}, {"name", "host"}}));
    CHECK(state.scene() == Scene::Host);
    CHECK(state.apply({{"type", "scene"}, {"name", "home"}}));
    CHECK(state.scene() == Scene::Home);
}

TEST_CASE("client state: private events only apply to our seat") {
    ClientState state;
    state.setMySeat(1);
    state.setConnected(true);
    CHECK(state.apply(deal(0, {"S10", "H14"})));  // routed to seat 0, not us
    CHECK(state.hand().empty());

    CHECK(state.apply(deal(1, {"S10", "H14", "D9"}, "trump_pick")));
    REQUIRE(state.hand().size() == 3);
    CHECK(state.hand()[0].id() == "S10");
    CHECK(state.phase() == Phase::Trump);
    CHECK(state.picker() == 0);
}

TEST_CASE("client state: legality mirrors playableCards()") {
    ClientState state;
    state.setMySeat(0);
    state.setConnected(true);
    CHECK(state.apply(deal(0, {"S2", "S10", "H14", "H9", "D9"})));
    CHECK(state.apply({{"type", "play_start"}, {"turn", 0}, {"trump", "S"}}));

    // Lead: anything.
    REQUIRE(state.playableCards().size() == 5);
    // We led ♥14, so on our next turn we must follow with the remaining ♥.
    CHECK(state.apply({{"type", "card_played"}, {"seat", 0},
                       {"card", cardJson("H14")}, {"turn", 1}}));
    CHECK(state.apply({{"type", "play_start"}, {"turn", 0}, {"trump", "S"}}));
    REQUIRE(state.playableCards().size() == 1);
    CHECK(state.playableCards()[0].id() == "H9");
    CHECK(state.ledSuit().has_value());
    CHECK(*state.ledSuit() == Suit::Hearts);

    // Playing our last ♥ leaves us void: any remaining card is legal.
    CHECK(state.apply({{"type", "card_played"}, {"seat", 0},
                       {"card", cardJson("H9")}, {"turn", 0}}));
    REQUIRE(state.playableCards().size() == 3);
    CHECK(state.playableCards()[0].id() == "S2");

    // Local guards: not our turn, busy, or disconnected disables all input.
    state.apply({{"type", "card_played"}, {"seat", 1},
                 {"card", cardJson("C7")}, {"turn", 1}});
    CHECK(state.playableCards().empty());
    state.apply({{"type", "card_played"}, {"seat", 3},
                 {"card", cardJson("D2")}, {"turn", 0}});
    state.setUiBusy(true);
    CHECK(state.playableCards().empty());
    state.setUiBusy(false);
    state.setConnected(false);
    CHECK(state.playableCards().empty());
}

TEST_CASE("client state: card_played tracks hand, counts and the trick") {
    ClientState state;
    state.setMySeat(0);
    CHECK(state.apply(deal(0, {"S10", "H14", "D9"})));
    const auto before = state.counts();
    CHECK(before[0] == 5);

    CHECK(state.apply({{"type", "card_played"}, {"seat", 0},
                       {"card", cardJson("S10")}, {"turn", 1}}));
    CHECK(state.counts()[0] == 4);
    CHECK(state.hand().size() == 2);
    CHECK(state.trick()[0].has_value());
    CHECK(state.trick()[0]->id() == "S10");
    CHECK(*state.ledSuit() == Suit::Spades);

    // Another seat's card never touches our hand or hint.
    state.apply({{"type", "hint"}, {"card", "H14"}});
    CHECK(state.hintId() == "H14");
    CHECK(state.apply({{"type", "card_played"}, {"seat", 2},
                       {"card", cardJson("C7")}, {"turn", 2}}));
    CHECK(state.hand().size() == 2);
    CHECK(state.hintId().empty());  // a trick change makes the hint stale
    CHECK(state.trick()[2].has_value());

    CHECK(state.apply({{"type", "trick_complete"}, {"winner", 2},
                       {"trickNumber", 1}, {"turn", 2},
                       {"tens", {0, 1}}, {"teamCards", {0, 4}}}));
    CHECK(state.trickWinner() == 2);
    CHECK(state.tens()[1] == 1);
    CHECK(state.teamCards()[1] == 4);

    // #3: the review panel keeps the four cards after the table is cleared.
    const auto last = state.lastTrick();
    REQUIRE(last[0].has_value());
    CHECK(last[0]->id() == "S10");
    REQUIRE(last[2].has_value());
    CHECK(last[2]->id() == "C7");
    CHECK(state.lastTrickWinner() == 2);

    CHECK(state.apply({{"type", "trick_clear"}}));
    CHECK_FALSE(state.trick()[0].has_value());
    CHECK_FALSE(state.ledSuit().has_value());
    CHECK(state.lastTrick()[0].has_value());  // survives trick_clear

    // A new deal starts a new round, so the old trick is dropped.
    CHECK(state.apply(deal(0, {"S2"})));
    CHECK_FALSE(state.lastTrick()[0].has_value());
    CHECK(state.lastTrickWinner() == -1);
}

TEST_CASE("client state: round over records history once and applies match") {
    ClientState state;
    nlohmann::json over = {{"type", "round_over"}, {"tie", false},
                           {"winnerTeam", 0}, {"reason", "four_tens"},
                           {"tens", {4, 0}}, {"teamCards", {13, 9}},
                           {"dealer", 3}, {"round", 1},
                           {"matchWins", {1, 0}}, {"matchTarget", 3},
                           {"matchOver", false}};
    CHECK(state.apply(over));
    CHECK(state.phase() == Phase::RoundOver);
    CHECK(state.roundOverVisible());
    REQUIRE(state.history().size() == 1);
    CHECK(state.history()[0].reason == "four_tens");
    CHECK(state.matchWins()[0] == 1);
    CHECK(state.matchTarget() == 3);

    state.apply(over);  // duplicate delivery must not duplicate history
    CHECK(state.history().size() == 1);

    CHECK(state.apply({{"type", "match_over"}, {"winnerTeam", 0},
                       {"wins", {3, 1}}, {"target", 3}}));
    CHECK(state.matchOverVisible());
    CHECK_FALSE(state.roundOverVisible());
}

TEST_CASE("client state: reconnect snapshot rebuilds the table") {
    ClientState state;
    state.setMySeat(0);
    nlohmann::json trick = nlohmann::json::array();
    trick.push_back({{"seat", 0}, {"card", cardJson("S10")}});
    trick.push_back({{"seat", 1}, {"card", cardJson("H13")}});
    CHECK(state.apply({{"type", "state"}, {"seat", 0},
                       {"you", {cardJson("D9"), cardJson("C5")}},
                       {"counts", {11, 12, 13, 13}}, {"phase", "playing"},
                       {"picker", 0}, {"dealer", 3}, {"round", 2},
                       {"tens", {1, 1}}, {"teamCards", {12, 11}},
                       {"trump", "H"}, {"turn", 2}, {"trickNumber", 5},
                       {"trick", trick}, {"tie", false}, {"winnerTeam", -1},
                       {"reason", "tie"}, {"history", {}},
                       {"matchWins", {1, 0}}, {"matchTarget", 3},
                       {"matchOver", false}}));
    CHECK(state.scene() == Scene::Gameplay);
    CHECK(state.phase() == Phase::Playing);
    CHECK(state.hand().size() == 2);
    CHECK(state.counts()[3] == 13);
    CHECK(state.trickNumber() == 5);
    CHECK(state.turn() == 2);
    REQUIRE(state.trump().has_value());
    CHECK(*state.trump() == Suit::Hearts);
    CHECK(state.trick()[0].has_value());
    CHECK(state.trick()[1].has_value());
    CHECK(state.tens()[0] == 1);
}

TEST_CASE("client state: a real host's events replay into the client") {
    LoopbackTransport wire;
    GameRoom room(wire, "", "");  // no snapshot/stats files in tests
    const PeerId peer = wire.connect();
    room.pump();
    REQUIRE(room.peerCount() == 1);
    REQUIRE_FALSE(wire.sent().empty());
    CHECK(wire.sent().front().msg.value("type", "") == "welcome");

    ClientState state;
    state.setConnected(true);
    state.apply(wire.sent().front().msg);
    CHECK(state.mySeat() == 0);  // first arrival auto-seats South

    wire.clearSent();
    wire.deliver(peer, {{"type", "start_game"}});
    room.pump();
    const auto batch = wire.sent();
    applyAll(state, batch, 0);

    CHECK(state.scene() == Scene::Gameplay);
    CHECK(state.mySeat() == 0);
    CHECK(state.phase() == Phase::Trump);  // East dealt ⇒ South picks
    CHECK(state.hand().size() == 5);       // first deal only

    // No other seat's cards ever crossed the wire.
    int privateDeals = 0;
    for (const auto& s : batch) {
        if (s.msg.value("type", "") != "deal_part") continue;
        ++privateDeals;
        CHECK(s.msg.value("seat", -1) == 0);
    }
    // The face-card rule can redeal, so more than one private deal is valid;
    // every one of them must still be addressed to our seat only.
    CHECK(privateDeals >= 1);

    wire.clearSent();
    wire.deliver(peer, ClientState::pickTrump(Suit::Hearts));
    room.pump();
    const auto afterTrump = wire.sent();
    applyAll(state, afterTrump, 0);

    REQUIRE(state.trump().has_value());
    CHECK(*state.trump() == Suit::Hearts);
    CHECK(state.phase() == Phase::Playing);
    CHECK(state.hand().size() <= 13);
    CHECK(state.counts()[0] <= 13);
}

TEST_CASE("client state: #19 game log records public plays, tricks and rounds") {
    ClientState state;
    state.setMySeat(0);
    REQUIRE(state.apply(deal(0, {"S14", "H10"}, "playing")));
    REQUIRE(state.apply({{"type", "trump_picked"}, {"picker", 0},
                         {"suit", "S"}, {"symbol", "♠"}}));
    REQUIRE(state.apply({{"type", "card_played"}, {"seat", 0},
                         {"card", {{"id", "S14"}}}, {"turn", 1}}));
    REQUIRE(state.apply({{"type", "card_played"}, {"seat", 1},
                         {"card", {{"id", "H10"}}}, {"turn", 2}}));
    REQUIRE(state.apply({{"type", "trick_complete"}, {"winner", 0},
                         {"trickNumber", 1}, {"tens", {1, 0}},
                         {"teamCards", {2, 0}}}));
    REQUIRE(state.apply({{"type", "round_over"}, {"round", 1},
                         {"winnerTeam", 0}, {"tens", {3, 1}},
                         {"reason", "three_tens"}}));

    const auto& log = state.log();
    REQUIRE(log.size() == 5);
    CHECK(log[0].kind == GameLogEntry::Kind::Trump);
    CHECK(log[0].seat == 0);
    CHECK(log[0].card == "♠");
    CHECK(log[1].kind == GameLogEntry::Kind::Play);
    CHECK(log[1].seat == 0);
    CHECK(log[1].card == "S14");
    CHECK(log[2].seat == 1);
    CHECK(log[3].kind == GameLogEntry::Kind::Trick);
    CHECK(log[3].trick == 1);
    CHECK(log[3].card == "S14");  // winner's card is still in the trick slots
    CHECK(log[4].kind == GameLogEntry::Kind::Round);
    CHECK(log[4].tens[0] == 3);

    REQUIRE(state.apply({{"type", "scene"}, {"name", "home"}}));
    CHECK(state.log().empty());
}

// #24: typed IP / short code -> TCP target. The prefix comes from our own LAN
// address, so both players on one Wi-Fi/hotspot can share a two-number code.
TEST_CASE("join target accepts full IPs and short codes") {
    JoinTarget t;
    REQUIRE(parseJoinTarget("192.168.1.4", 8081, "192.168.1.9", t));
    CHECK(t.ip == "192.168.1.4");
    CHECK(t.port == 8081);

    REQUIRE(parseJoinTarget(" 192.168.43.5:9000 ", 8081, "192.168.43.2", t));
    CHECK(t.ip == "192.168.43.5");
    CHECK(t.port == 9000);

    REQUIRE(parseJoinTarget("43.5", 8081, "192.168.43.2", t));
    CHECK(t.ip == "192.168.43.5");
    REQUIRE(parseJoinTarget("5", 8081, "192.168.43.2", t));
    CHECK(t.ip == "192.168.43.5");

    CHECK_FALSE(parseJoinTarget("", 8081, "192.168.1.9", t));
    CHECK_FALSE(parseJoinTarget("192.168.1.999", 8081, "192.168.1.9", t));
    CHECK_FALSE(parseJoinTarget("host.local", 8081, "192.168.1.9", t));
    CHECK_FALSE(parseJoinTarget("1.4:70000", 8081, "192.168.1.9", t));
    CHECK_FALSE(parseJoinTarget("4", 8081, "", t));  // no local prefix
}

TEST_CASE("a remote join command claims an empty seat") {
    LoopbackTransport net;
    GameRoom room(net, "", "");
    PeerId peer = net.connect();
    room.pump();
    net.clearSent();

    REQUIRE(ClientState::takeSeat(2).value("type", "") == "join");
    room.enqueueMessage(peer, ClientState::takeSeat(2));
    room.pump();
    const auto sent = net.sent();
    bool joined = false;
    for (const auto& s : sent)
        if (s.msg.value("type", "") == "joined" && s.msg.value("seat", -1) == 2)
            joined = true;
    CHECK(joined);
}
