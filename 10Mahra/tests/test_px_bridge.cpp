// tests/test_px_bridge.cpp — P1: the draw-only UiState is a faithful view of
// the authoritative ClientState. Replay real events, then check every grouped
// field; purely local UI fields come from PxUiOverrides.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include "card_view.hpp"
#include "client_state.hpp"
#include "px_bridge.hpp"

using namespace nepali;
using namespace nepali::rl;

namespace {

nlohmann::json deal(int seat, const char* phase) {
    return {{"type", "deal_part"}, {"seat", seat},
            {"you", {{{"id", "S14"}}, {{"id", "H9"}}, {{"id", "D10"}}}},
            {"counts", {3, 3, 3, 3}}, {"phase", phase}, {"picker", 0},
            {"dealer", 1}, {"round", 2}, {"tens", {1, 0}},
            {"matchWins", {0, 0}}, {"matchTarget", 0}};
}

}  // namespace

TEST_CASE("px bridge: defaults mirror a fresh client state") {
    const px::UiState u = toPxState(ClientState{});
    CHECK(u.scene == "home");
    CHECK(u.phase == "idle");
    CHECK_FALSE(u.connected);
    CHECK(u.hand.empty());
    CHECK(u.counts[0] == 0);
    CHECK(u.turn == -1);
    CHECK(u.speed == 1);
    CHECK(u.startDealer == 3);
    CHECK(u.rotation == 0);
    CHECK(u.difficulty == 1);
    CHECK(u.matchSelect == 4);
    CHECK(u.requireFace);
}

TEST_CASE("px bridge: the #9 how-to scene reaches the px renderer") {
    ClientState state;
    REQUIRE(state.apply({{"type", "scene"}, {"name", "howto"}}));
    CHECK(state.scene() == Scene::HowTo);
    CHECK(toPxState(state).scene == "howto");
}

TEST_CASE("px bridge: the Host screen reaches the px renderer") {
    ClientState state;
    REQUIRE(state.apply({{"type", "scene"}, {"name", "host"}}));
    CHECK(state.scene() == Scene::Host);
    CHECK(toPxState(state).scene == "host");
}

TEST_CASE("px bridge: the #23 lobby sees real seat occupancy, not invented seats") {
    ClientState state;
    state.setMySeat(2);
    REQUIRE(state.apply({{"type", "scene"}, {"name", "lobby"}}));
    REQUIRE(state.apply({{"type", "seats"}, {"seats", {true, false, true, false}}}));

    PxUiOverrides o;
    o.local = true;  // in-process host: empty seats stay AI
    const px::UiState u = toPxState(state, o);
    CHECK(u.scene == "lobby");
    CHECK(u.seats[0]);
    CHECK_FALSE(u.seats[1]);
    CHECK(u.seats[2]);
    CHECK_FALSE(u.seats[3]);
    CHECK(u.mySeat == 2);
    CHECK(u.local);
}

TEST_CASE("px bridge: the #19 game log reaches the overlay in event order") {
    ClientState state;
    state.setMySeat(0);
    REQUIRE(state.apply(deal(0, "playing")));
    REQUIRE(state.apply({{"type", "card_played"}, {"seat", 3},
                         {"card", {{"id", "D10"}}}, {"turn", 0}}));
    REQUIRE(state.apply({{"type", "trick_complete"}, {"winner", 0},
                         {"trickNumber", 4}, {"tens", {1, 0}}}));

    PxUiOverrides o;
    o.logOpen = true;
    o.logScroll = 26.0f;
    const px::UiState u = toPxState(state, o);
    CHECK(u.logOpen);
    CHECK(u.logScroll == doctest::Approx(26.0f));
    REQUIRE(u.log.size() == 2);
    CHECK(u.log[0].kind == 1);
    CHECK(u.log[0].seat == 3);
    CHECK(u.log[0].card == "D10");
    CHECK(u.log[1].kind == 2);
    CHECK(u.log[1].trick == 4);
}

TEST_CASE("px bridge: host address and QR URL are app-local, not host events") {
    ClientState state;
    PxUiOverrides o;
    o.hasHost = true;
    o.hostIp = "192.168.43.1";
    o.hostUrl = "http://192.168.43.1:8080/";
    o.hostTcpPort = 8081;
    const px::UiState u = toPxState(state, o);
    CHECK(u.hasHost);
    CHECK(u.hostIp == "192.168.43.1");
    CHECK(u.hostUrl == "http://192.168.43.1:8080/");
    CHECK(u.hostTcpPort == 8081);
}

TEST_CASE("px bridge: settings and stats carry over exactly") {
    ClientState state;
    REQUIRE(state.apply({{"type", "welcome"}, {"scene", "settings"}, {"seat", 2},
                         {"settings",
                          {{"language", "Nepali"}, {"speed", "Fast"},
                           {"music", 0.25}, {"sfx", 0.5},
                           {"playerNames", {"A", "B", "C", "D"}},
                           {"rules", {{"startingDealer", 1}, {"rotation", 2},
                                      {"tie", 1}, {"aiDifficulty", 2}, {"aiMemoryTricks", 5},
                                      {"matchTarget", 5}, {"requireFaceCard", false},
                                      {"mustHoldTrumpSuit", true}}}}},
                         {"stats", {{"rounds", 12}, {"teamWins", {7, 4}},
                                    {"ties", 1}, {"sweeps", 2},
                                    {"matchWins", {1, 0}}}}}));
    const px::UiState u = toPxState(state);
    CHECK(u.scene == "settings");
    CHECK(u.nepali);
    CHECK(u.speed == 2);
    CHECK(u.music == doctest::Approx(0.25f));
    CHECK(u.sfx == doctest::Approx(0.5f));
    CHECK(u.names[2] == "C");
    CHECK(u.startDealer == 1);
    CHECK(u.rotation == 2);
    CHECK(u.tie == 1);
    CHECK(u.difficulty == 2);
    CHECK(u.aiMemoryTricks == 5);
    CHECK(u.matchSelect == 5);
    CHECK_FALSE(u.requireFace);
    CHECK(u.mustHoldTrump);
    CHECK(u.stRounds == 12);
    CHECK(u.stWin0 == 7);
    CHECK(u.stWin1 == 4);
    CHECK(u.stTies == 1);
    CHECK(u.stSweeps == 2);
    CHECK(u.stMatch0 == 1);
    CHECK(u.stMatch1 == 0);
}

TEST_CASE("px bridge: gameplay hand, trick, hint and tens follow events") {
    ClientState state;
    state.setMySeat(0);
    state.setConnected(true);
    REQUIRE(state.apply(deal(0, "trump_pick")));
    px::UiState u = toPxState(state, {});
    CHECK(u.phase == "trump");
    CHECK(u.trumpModal);            // picker owns the modal
    CHECK(u.hand.size() == 3);
    CHECK(u.hand[0].suit == 'S');
    CHECK(u.hand[0].rank == 14);
    CHECK(u.counts[1] == 3);
    CHECK(u.dealer == 1);
    CHECK(u.round == 2);
    CHECK(u.tens[0] == 1);

    REQUIRE(state.apply({{"type", "play_start"}, {"turn", 0}, {"trump", "H"}}));
    u = toPxState(state);
    CHECK(u.phase == "playing");
    CHECK(u.trump == 'H');
    CHECK(u.turn == 0);
    CHECK_FALSE(u.trumpModal);

    REQUIRE(state.apply({{"type", "hint"}, {"card", "H9"}}));
    u = toPxState(state);
    CHECK(u.hintIndex == 1);

    REQUIRE(state.apply({{"type", "card_played"}, {"seat", 0},
                         {"card", {{"id", "H9"}}}, {"turn", 1}}));
    u = toPxState(state);
    CHECK(u.hand.size() == 2);
    CHECK(u.hintIndex == -1);
    CHECK(u.trickHas[0]);
    CHECK(u.trick[0].suit == 'H');
    CHECK(u.trick[0].rank == 9);
    CHECK(u.ledSuit == 'H');

    REQUIRE(state.apply({{"type", "card_played"}, {"seat", 1},
                         {"card", {{"id", "C2"}}}, {"turn", 2}}));
    REQUIRE(state.apply({{"type", "trick_complete"},
                         {"tens", {2, 0}}, {"winner", 1}}));
    u = toPxState(state);
    CHECK(u.trickHas[1]);
    CHECK_FALSE(u.trickHas[2]);
    CHECK(u.winnerSeat == 1);
    CHECK(u.counts[1] == 2);
    CHECK(u.tens[0] == 2);
}

TEST_CASE("px bridge: tween poses pass through unchanged (#18)") {
    PxUiOverrides o;
    o.poses.push_back({"S14", 100.0f, 200.0f, 86.0f, 124.0f, -8.0f, false});
    o.poses.push_back({"back:1:0", 50.0f, 300.0f, 44.0f, 30.0f, 90.0f, true});
    const px::UiState u = toPxState(ClientState{}, o);
    REQUIRE(u.poses.size() == 2);
    CHECK(u.poses[0].id == "S14");
    CHECK(u.poses[0].rotation == doctest::Approx(-8.0f));
    CHECK(u.poses[1].faceDown);
    CHECK(u.poses[1].w == doctest::Approx(44.0f));
}

TEST_CASE("px bridge: #47 flip scale and particles reach the renderer") {
    PxUiOverrides o;
    o.poses.push_back({"S14", 100.0f, 200.0f, 86.0f, 124.0f, 0.0f, false, 0.25f});
    o.tenFlash = 0.6f;
    o.particles.push_back({640.0f, 350.0f, 0.0f, -120.0f, 0.8f, 0.8f,
                           4.0f, 0.0f, 0.0f, 0xF5C542, px::FxKind::Spark});
    const px::UiState u = toPxState(ClientState{}, o);
    REQUIRE(u.poses.size() == 1);
    CHECK(u.poses[0].flipScale == doctest::Approx(0.25f));
    CHECK(u.tenFlash == doctest::Approx(0.6f));
    REQUIRE(u.particles.size() == 1);
    CHECK(u.particles[0].kind == px::FxKind::Spark);
    CHECK(u.particles[0].color == 0xF5C542);
}

TEST_CASE("px bridge: modals, toast, fade and history use the right source") {
    ClientState state;
    state.setMySeat(0);
    state.setConnected(true);
    REQUIRE(state.apply(deal(0, "playing")));
    REQUIRE(state.apply({{"type", "round_over"}, {"round", 3},
                         {"tens", {4, 0}}, {"winnerTeam", 0},
                         {"reason", "four_tens"}}));

    PxUiOverrides o;
    o.fade = 0.4f;
    o.toastShow = 0.75f;
    o.toast = "local";
    px::UiState u = toPxState(state, o);
    CHECK(u.roundOverModal);
    CHECK_FALSE(u.matchOverModal);
    CHECK(u.ro.mine);
    CHECK(u.ro.tie == false);
    CHECK(u.ro.sweep);
    CHECK(u.ro.tens[0] == 4);
    CHECK(u.toast == "local");
    CHECK(u.toastShow == doctest::Approx(0.75f));
    CHECK(u.fade == doctest::Approx(0.4f));
    REQUIRE(u.history.size() == 1);
    CHECK(u.history[0].sweep);

    o.leaving = true;
    o.confirmLeave = true;
    u = toPxState(state, o);
    CHECK_FALSE(u.roundOverModal);  // suppressed during a transition
    CHECK(u.leaveModal);

    o.leaving = false;
    REQUIRE(state.apply({{"type", "match_over"},
                         {"matchWins", {3, 1}}, {"matchTarget", 3}}));
    u = toPxState(state, o);
    CHECK(u.matchOverModal);
    CHECK(u.matchOverMine);
    CHECK(u.matchWins[0] == 3);
}

TEST_CASE("px bridge: frame time reaches the #1 pulsing turn cues") {
    ClientState state;
    PxUiOverrides o;
    o.time = 12.5f;
    CHECK(toPxState(state, o).time == doctest::Approx(12.5f));
    CHECK(toPxState(state).time == doctest::Approx(0.0f));
}

TEST_CASE("px bridge: Phase 8 winner highlight reaches the renderer") {
    PxUiOverrides o;
    o.highlightId = "S14";
    o.highlightGlow = 0.7f;
    const px::UiState u = toPxState(ClientState{}, o);
    CHECK(u.highlightId == "S14");
    CHECK(u.highlightGlow == doctest::Approx(0.7f));
    CHECK(toPxState(ClientState{}).highlightId.empty());
}

TEST_CASE("card view: Phase 8 trick sweep holds first and stays inside its window") {
    ClientState state;
    state.setMySeat(0);
    REQUIRE(state.apply(deal(0, "playing")));
    for (int seat = 0; seat < 4; ++seat) {
        static const char* ids[4] = {"S14", "H13", "D12", "C11"};
        REQUIRE(state.apply({{"type", "card_played"}, {"seat", seat},
                             {"card", {{"id", ids[seat]}}}, {"turn", (seat + 1) % 4}}));
    }
    const auto before = tablePoses(state);
    REQUIRE(state.apply({{"type", "trick_complete"}, {"winner", 2}, {"tens", {0, 0}},
                         {"teamCards", {0, 0}}, {"trickNumber", 1}, {"turn", 2}}));
    for (float speed : {0.55f, 1.0f, 1.6f}) {
        Timeline tl;
        const double window = 1.15 * speed;
        planAnimations(tl, {{"type", "trick_complete"}, {"winner", 2}}, state, before,
                       speed, window);
        REQUIRE(tl.size() > 0);
        // First instant: every trick card is still in its slot (the hold).
        for (const Pose& p : tl.poses()) CHECK(p.width > 60.0f);
        // After the window nothing is left mid-flight.
        for (int i = 0; i < 400; ++i) tl.update(static_cast<float>(window) / 400.0f);
        CHECK(tl.empty());
    }
}

TEST_CASE("deal pacing: 3 s for the first five, 2 s per batch of four after trump") {
    CHECK(dealSeconds(deal(0, "trump_pick")) == doctest::Approx(3.0f));
    CHECK(dealSeconds(deal(0, "playing")) == doctest::Approx(4.0f));
    CHECK(dealSeconds({{"type", "card_played"}}) == 0.0f);

    // First deal: 20 cards, the last one lands exactly at 3 s.
    CHECK(dealLaunchOffset(true, 0) == 0.0f);
    CHECK(dealLaunchOffset(true, 19) + kDealFlightSeconds == doctest::Approx(3.0f));
    for (int k = 1; k < 20; ++k)
        CHECK(dealLaunchOffset(true, k) > dealLaunchOffset(true, k - 1));  // never all at once
    // Second deal: batch 1 (16 cards) ends at 2 s, batch 2 starts then and ends at 4 s.
    CHECK(dealLaunchOffset(false, 15) + kDealFlightSeconds == doctest::Approx(2.0f));
    CHECK(dealLaunchOffset(false, 16) == doctest::Approx(2.0f));
    CHECK(dealLaunchOffset(false, 31) + kDealFlightSeconds == doctest::Approx(4.0f));
}

TEST_CASE("deal animation: cards leave the dealer one at a time and all land in time") {
    for (float speed : {0.55f, 1.0f, 1.6f}) {
        ClientState state;
        state.setMySeat(0);
        const auto before = tablePoses(state);
        const nlohmann::json ev = deal(0, "trump_pick");      // dealer = seat 1 (West)
        REQUIRE(state.apply(ev));
        Timeline tl;
        planAnimations(tl, ev, state, before, speed, (dealSeconds(ev) + kDealSettleSeconds) * speed);
        REQUIRE(tl.size() == 12);                              // 3 own cards + 3 backs x 3 seats

        // Just after the start only the first card(s) have left the dealer; the
        // rest still wait there, face-down, instead of all flying at once.
        tl.update(0.02f * speed);
        int atDealer = 0;
        for (const Pose& p : tl.poses()) if (p.faceDown && p.x < 100.0f) ++atDealer;
        CHECK(atDealer >= 8);                                  // West's fan origin, x ~ 70

        // The waiting pile is small: your own cards start at opponent size and
        // grow, while the texture size (width/height) stays fixed.
        int shrunk = 0;
        for (const Pose& p : tl.poses())
            if (p.width > 60.0f && p.scale < 0.5f) ++shrunk;
        CHECK(shrunk == 3);

        // Finished by the end of the deal window.
        for (int i = 0; i < 400; ++i) tl.update(dealSeconds(ev) * speed / 400.0f);
        CHECK(tl.empty());
    }
}

TEST_CASE("px bridge: trump modal waits until the deal has finished animating") {
    ClientState state;
    state.setMySeat(0);
    REQUIRE(state.apply(deal(0, "trump_pick")));
    state.setUiBusy(true);                      // the app sets this while the deal plays
    CHECK_FALSE(toPxState(state, {}).trumpModal);
    state.setUiBusy(false);
    CHECK(toPxState(state, {}).trumpModal);
}

TEST_CASE("px bridge: coach panel text passes straight through") {
    ClientState state;
    REQUIRE(state.apply({{"type", "scene"}, {"name", "gameplay"}}));
    PxUiOverrides o;
    o.coachOn = true;
    o.coachTitle = "T";
    o.coachDo = "D";
    o.coachDont = "N";
    o.coachStats = "S";
    const px::UiState u = toPxState(state, o);
    CHECK(u.coachOn);
    CHECK(u.coachTitle == "T");
    CHECK(u.coachDont == "N");
    CHECK_FALSE(toPxState(state).coachOn);
}
