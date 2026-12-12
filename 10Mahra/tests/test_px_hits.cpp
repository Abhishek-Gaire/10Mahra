// tests/test_px_hits.cpp — P2: px hit rectangles must produce exactly the
// commands the legacy widgets produced (no rules are reimplemented here).
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include "px_hits.hpp"

using namespace nepali;
using namespace nepali::rl;

namespace {

struct Fixture {
    ClientState state;
    Pointer pointer;
    bool leaving = false;
    bool confirmLeave = false;
    bool logOpen = false;
    int focusName = -1;
    float scroll = 0.0f;
    std::optional<float> music, sfx;
    std::string sliderDrag;
    std::array<std::string, 4> names{{"A", "B", "C", "D"}};
    bool canAct = false;
    std::string lastToast;
    std::vector<nlohmann::json> sent;

    Fixture() {
        state.apply({{"type", "welcome"}, {"scene", "settings"}, {"seat", 0},
                     {"settings", {{"rules", {{"matchTarget", 5},
                                              {"startingDealer", 1},
                                              {"aiDifficulty", 1}}}}}});
        pointer.pos = {150.0f, 120.0f};
        pointer.pressed = true;
    }
    PxHitContext ctx() {
        return {state, pointer, leaving, confirmLeave, logOpen, focusName, scroll,
                music, sfx, sliderDrag, names, canAct,
                [this](const std::string& s) { lastToast = s; }};
    }
    PxSend sink() {
        return [this](const nlohmann::json& m) { sent.push_back(m); };
    }
    px::HitRect hit(const std::string& id, int index = -1) {
        return {id, {100, 100, 200, 40}, index, true};
    }
    void dispatch(const px::HitRect& h) {
        auto c = ctx();
        CHECK(handlePxHit(h, c, sink()));
        focusName = c.focusName;  // input routing may change the focused field
    }
};

}  // namespace

TEST_CASE("px hits: home buttons and match picker send host commands") {
    Fixture f;
    f.dispatch(f.hit("btn-play"));
    f.dispatch(f.hit("btn-settings"));
    f.dispatch(f.hit("btn-stats"));
    f.dispatch(f.hit("btn-howto"));           // #9
    f.dispatch(f.hit("btn-host"));
    f.dispatch(f.hit("btn-howto-back"));
    f.dispatch(f.hit("match-8", 8));
    REQUIRE(f.sent.size() == 7);
    CHECK(f.sent[0] == nlohmann::json({{"type", "start_game"}}));
    CHECK(f.sent[1] == nlohmann::json({{"type", "goto_scene"}, {"scene", "settings"}}));
    CHECK(f.sent[2] == nlohmann::json({{"type", "goto_scene"}, {"scene", "stats"}}));
    CHECK(f.sent[3] == nlohmann::json({{"type", "goto_scene"}, {"scene", "howto"}}));
    CHECK(f.sent[4] == nlohmann::json({{"type", "goto_scene"}, {"scene", "host"}}));
    CHECK(f.sent[5] == nlohmann::json({{"type", "goto_scene"}, {"scene", "home"}}));
    CHECK(f.sent[6]["type"] == "set_rules");
    CHECK(f.sent[6]["rules"]["matchTarget"] == 8);
}

TEST_CASE("px hits: PLAY asks Continue / New game only when a save exists") {
    Fixture f;
    bool open = false;
    auto press = [&](const char* id) {
        auto c = f.ctx();
        c.resumeOpen = &open;
        CHECK(handlePxHit(f.hit(id), c, f.sink()));
    };

    press("btn-play");                       // no saved game -> deal immediately
    CHECK_FALSE(open);
    REQUIRE(f.sent.size() == 1);
    CHECK(f.sent[0] == nlohmann::json({{"type", "start_game"}}));

    f.state.apply({{"type", "welcome"}, {"scene", "home"}, {"seat", 0}, {"resume", true}});
    press("btn-play");                       // saved game -> modal, nothing sent yet
    CHECK(open);
    CHECK(f.sent.size() == 1);

    press("btn-resume-cancel");
    CHECK_FALSE(open);
    CHECK(f.sent.size() == 1);

    press("btn-play");
    press("btn-resume-new");                 // New game -> deal immediately
    CHECK_FALSE(open);
    REQUIRE(f.sent.size() == 2);
    CHECK(f.sent[1] == nlohmann::json({{"type", "start_game"}}));

    press("btn-play");
    press("btn-resume-continue");            // Continue previous game
    CHECK_FALSE(open);
    REQUIRE(f.sent.size() == 3);
    CHECK(f.sent[2] == nlohmann::json({{"type", "resume_game"}}));
}

TEST_CASE("px hits: Local Multiplayer menu is local, with a lobby entry") {
    Fixture f;
    bool open = false;
    auto press = [&](const char* id) {
        auto c = f.ctx();
        c.multiOpen = &open;
        CHECK(handlePxHit(f.hit(id), c, f.sink()));
    };

    press("btn-multi");
    CHECK(open);
    CHECK(f.sent.empty());
    press("btn-multi-back");
    CHECK_FALSE(open);
    CHECK(f.sent.empty());
    press("btn-multi");
    press("btn-mp-lobby");
    CHECK(open);
    REQUIRE(f.sent.size() == 1);
    CHECK(f.sent[0] == nlohmann::json({{"type", "goto_scene"}, {"scene", "lobby"}}));
}

TEST_CASE("px hits: lobby seat cards, start and back send host commands (#23)") {
    Fixture f;
    f.dispatch(f.hit("btn-lobby-back"));
    f.dispatch(f.hit("btn-start"));
    f.dispatch(f.hit("seat-0", 0));
    f.dispatch(f.hit("seat-3", 3));
    REQUIRE(f.sent.size() == 4);
    CHECK(f.sent[0] == nlohmann::json({{"type", "goto_scene"}, {"scene", "home"}}));
    CHECK(f.sent[1] == nlohmann::json({{"type", "start_game"}}));
    CHECK(f.sent[2] == nlohmann::json({{"type", "join"}, {"seat", 0}}));
    CHECK(f.sent[3] == nlohmann::json({{"type", "join"}, {"seat", 3}}));
}

TEST_CASE("px hits: the game log is a local overlay, not a host command (#19)") {
    Fixture f;
    f.dispatch(f.hit("btn-log"));
    CHECK(f.logOpen);
    f.canAct = true;
    f.dispatch(f.hit("btn-hint"));   // other hits still route normally
    f.dispatch(f.hit("btn-log-close"));
    CHECK_FALSE(f.logOpen);
    REQUIRE(f.sent.size() == 1);
    CHECK(f.sent[0] == nlohmann::json({{"type", "hint"}}));
}

TEST_CASE("px hits: settings cycles the same rule values as the legacy UI") {
    Fixture f;
    f.dispatch(f.hit("speed"));
    f.dispatch(f.hit("lang-ne"));
    f.dispatch(f.hit("dealer"));
    f.dispatch(f.hit("rotation"));
    f.dispatch(f.hit("tie"));
    f.dispatch(f.hit("difficulty"));
    f.dispatch(f.hit("match"));
    f.dispatch(f.hit("must-hold"));
    f.dispatch(f.hit("require-face"));
    f.dispatch(f.hit("btn-reset"));
    REQUIRE(f.sent.size() == 10);
    CHECK(f.sent[0]["value"] == "Fast");                 // Normal -> Fast
    CHECK(f.sent[1]["value"] == "Nepali");
    CHECK(f.sent[2]["rules"]["startingDealer"] == 2);
    CHECK(f.sent[3]["rules"]["rotation"] == 1);
    CHECK(f.sent[4]["rules"]["tie"] == 1);
    CHECK(f.sent[5]["rules"]["aiDifficulty"] == 2);
    CHECK(f.sent[6]["rules"]["matchTarget"] == 8);       // legacy 5 steps into the 4 -> 8 cycle
    CHECK(f.sent[7]["rules"]["mustHoldTrumpSuit"] == true);
    CHECK(f.sent[8]["rules"]["requireFaceCard"] == false);
    CHECK(f.sent[9] == nlohmann::json({{"type", "reset_settings"}}));
}

TEST_CASE("px hits: settings stepper '<' zones cycle backwards") {
    Fixture f;
    f.dispatch(f.hit("speed-prev"));
    f.dispatch(f.hit("dealer-prev"));
    f.dispatch(f.hit("rotation-prev"));
    f.dispatch(f.hit("tie-prev"));
    f.dispatch(f.hit("difficulty-prev"));
    f.dispatch(f.hit("match-prev"));
    f.dispatch(f.hit("memory-prev"));
    REQUIRE(f.sent.size() == 7);
    CHECK(f.sent[0]["value"] == "Slow");                 // Normal -> Slow (wraps)
    CHECK(f.sent[1]["rules"]["startingDealer"] == 0);    // 1 -> 0
    CHECK(f.sent[2]["rules"]["rotation"] == 3);          // House (0) wraps to None (3)
    CHECK(f.sent[3]["rules"]["tie"] == 1);               // SameDealer (0) wraps to RotateDealer
    CHECK(f.sent[4]["rules"]["aiDifficulty"] == 0);      // Normal (1) -> Easy
    CHECK(f.sent[5]["rules"]["matchTarget"] == 0);       // legacy 5 steps back to Unlimited
    CHECK(f.sent[6]["rules"]["aiMemoryTricks"] == 8);    // 13 -> 8
}

TEST_CASE("px hits: segmented settings pick a value directly") {
    Fixture f;
    f.dispatch(f.hit("speed-2", 2));        // Fast
    f.dispatch(f.hit("dealer-3", 3));       // East
    f.dispatch(f.hit("difficulty-0", 0));   // Easy
    REQUIRE(f.sent.size() == 3);
    CHECK(f.sent[0]["value"] == "Fast");
    CHECK(f.sent[1]["rules"]["startingDealer"] == 3);
    CHECK(f.sent[2]["rules"]["aiDifficulty"] == 0);
}

TEST_CASE("px hits: stats buttons and name focus") {
    Fixture f;
    f.dispatch(f.hit("btn-stats-back"));
    f.dispatch(f.hit("btn-reset-stats"));
    f.dispatch(f.hit("name-2"));
    REQUIRE(f.sent.size() == 2);
    CHECK(f.sent[0]["scene"] == "home");
    CHECK(f.sent[1] == nlohmann::json({{"type", "reset_stats"}}));
    CHECK(f.focusName == 2);
}

TEST_CASE("px hits: sliders follow the pointer and commit on release") {
    Fixture f;
    auto h = f.hit("music");
    auto c = f.ctx();
    f.pointer.down = true;
    f.pointer.pos.x = 200.0f;  // halfway through a 200px track
    CHECK(handlePxHit(h, c, f.sink()));
    REQUIRE(c.music.has_value());
    CHECK(*c.music == doctest::Approx(0.5f));
    CHECK(f.sent.empty());  // not committed while held

    // A drag keeps following the pointer even after leaving the thin track.
    f.pointer.pressed = false;
    f.pointer.pos = {260.0f, 300.0f};  // past the track end, below the hit rect
    CHECK(handlePxHit(h, c, f.sink()));
    REQUIRE(c.music.has_value());
    CHECK(*c.music == doctest::Approx(0.8f));

    f.pointer.down = false;
    f.pointer.released = true;
    CHECK(handlePxHit(h, c, f.sink()));
    REQUIRE(f.sent.size() == 1);
    CHECK(f.sent[0]["key"] == "music");
    CHECK(f.sent[0]["value"] == doctest::Approx(0.8f));
    CHECK_FALSE(c.music.has_value());
    CHECK(c.sliderDrag.empty());
}

TEST_CASE("px hits: gameplay buttons and modals send the host commands") {
    Fixture f;
    f.dispatch(f.hit("btn-leave"));
    CHECK(f.confirmLeave);
    f.canAct = false;
    f.dispatch(f.hit("btn-hint"));
    CHECK(f.lastToast == "Not your turn");
    f.canAct = true;
    f.dispatch(f.hit("btn-hint"));
    f.dispatch(f.hit("trump-btn", 1));   // S,H,D,C -> H
    f.dispatch(f.hit("btn-leave-yes"));
    f.confirmLeave = true;
    f.dispatch(f.hit("btn-again"));
    f.dispatch(f.hit("btn-match-home"));
    REQUIRE(f.sent.size() == 5);
    CHECK(f.sent[0] == nlohmann::json({{"type", "hint"}}));
    CHECK(f.sent[1] == nlohmann::json({{"type", "pick_trump"}, {"suit", "H"}}));
    CHECK(f.sent[2] == nlohmann::json({{"type", "confirm_leave"}}));
    CHECK(f.sent[3] == nlohmann::json({{"type", "next_round"}}));
    CHECK(f.sent[4]["scene"] == "home");
    CHECK(f.leaving);
    CHECK_FALSE(f.confirmLeave);
}

TEST_CASE("px hits: disabled hits are inert") {
    Fixture f;
    auto h = f.hit("btn-play");
    h.enabled = false;
    auto c = f.ctx();
    CHECK_FALSE(handlePxHit(h, c, f.sink()));
    CHECK(f.sent.empty());
}

TEST_CASE("px hits: first PLAY opens the tutorial, finishing it deals once") {
    Fixture f;
    TutorialState tut;
    tut.seen = false;
    auto press = [&](const char* id) {
        auto c = f.ctx();
        c.tutorial = &tut;
        CHECK(handlePxHit(f.hit(id), c, f.sink()));
    };
    press("btn-play");                        // first time: teach before dealing
    CHECK(tut.open);
    CHECK(tut.startsGame);
    CHECK(tut.step == 0);
    CHECK(f.sent.empty());
    press("btn-tut-back");                    // already on the first page
    CHECK(tut.step == 0);
    for (int i = 0; i + 1 < px::kTutorialSteps; ++i) press("btn-tut-next");
    CHECK(tut.step == px::kTutorialSteps - 1);
    CHECK(tut.open);
    press("btn-tut-back");
    CHECK(tut.step == px::kTutorialSteps - 2);
    press("btn-tut-next");
    press("btn-tut-next");                    // last page's button finishes
    CHECK_FALSE(tut.open);
    CHECK(tut.seen);
    REQUIRE(f.sent.size() == 1);
    CHECK(f.sent[0] == nlohmann::json({{"type", "start_game"}}));
    press("btn-play");                        // never again: straight to the deal
    CHECK_FALSE(tut.open);
    REQUIRE(f.sent.size() == 2);
}

TEST_CASE("px hits: Skip marks the tutorial seen; How To Play can replay it without dealing") {
    Fixture f;
    TutorialState tut;
    tut.seen = false;
    auto press = [&](const char* id) {
        auto c = f.ctx();
        c.tutorial = &tut;
        CHECK(handlePxHit(f.hit(id), c, f.sink()));
    };
    press("btn-play");
    press("btn-tut-next");
    press("btn-tut-skip");
    CHECK_FALSE(tut.open);
    CHECK(tut.seen);
    CHECK(f.sent.size() == 1);                // Skip still deals when PLAY opened it
    press("btn-howto-tutorial");              // replay from How To Play
    CHECK(tut.open);
    CHECK_FALSE(tut.startsGame);
    CHECK(tut.seen);
    press("btn-tut-skip");
    CHECK_FALSE(tut.open);
    CHECK(f.sent.size() == 1);                // replay never starts a game
}

TEST_CASE("px hits: returning players and saved games skip the first-run tutorial") {
    Fixture f;
    TutorialState tut;
    tut.seen = false;
    f.state.apply({{"type", "stats"}, {"stats", {{"rounds", 3}}}});
    auto c = f.ctx();
    c.tutorial = &tut;
    CHECK(handlePxHit(f.hit("btn-play"), c, f.sink()));
    CHECK_FALSE(tut.open);                    // has played before: no tutorial
    REQUIRE(f.sent.size() == 1);
    CHECK(f.sent[0] == nlohmann::json({{"type", "start_game"}}));
}
