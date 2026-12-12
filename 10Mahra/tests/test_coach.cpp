// tests/test_coach.cpp — the first-game coach picks advice from the live
// ClientState. It is view logic only: it must agree with playableCards().
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include "client_state.hpp"
#include "coach.hpp"

using namespace nepali::rl;

namespace {

nlohmann::json cardJson(const std::string& id) {
    return {{"id", id}, {"rank", "10"}, {"suit", "S"}, {"red", false}};
}

nlohmann::json deal(int seat, std::vector<std::string> ids, const std::string& phase, int picker = 0) {
    nlohmann::json you = nlohmann::json::array();
    for (const auto& id : ids) you.push_back(cardJson(id));
    return {{"type", "deal_part"}, {"seat", seat}, {"you", you}, {"counts", {5, 5, 5, 5}},
            {"phase", phase}, {"picker", picker}, {"dealer", 3}, {"round", 1},
            {"tens", {0, 0}}, {"matchWins", {0, 0}}, {"matchTarget", 0}};
}

nlohmann::json played(int seat, const std::string& id, int turn) {
    return {{"type", "card_played"}, {"seat", seat}, {"card", cardJson(id)}, {"turn", turn}};
}

ClientState gameplay(std::vector<std::string> hand, const std::string& phase, int picker = 0) {
    ClientState s;
    s.setMySeat(0);
    s.setConnected(true);
    s.apply({{"type", "scene"}, {"name", "gameplay"}});
    s.apply(deal(0, std::move(hand), phase, picker));
    return s;
}

}  // namespace

TEST_CASE("coach: stays quiet outside a game") {
    ClientState s;
    CHECK(coachSituation(s) == CoachSituation::None);
    CHECK(coachTip(s, "English").title.empty());
}

TEST_CASE("coach: trump selection, mine and someone else's") {
    ClientState mine = gameplay({"S10", "H14", "D9", "C5", "C6"}, "trump_pick", 0);
    CHECK(coachSituation(mine) == CoachSituation::PickTrump);
    ClientState theirs = gameplay({"S10", "H14", "D9", "C5", "C6"}, "trump_pick", 1);
    CHECK(coachSituation(theirs) == CoachSituation::WaitTrump);
    const CoachTip tip = coachTip(mine, "English");
    CHECK(tip.title == "Pick the trump suit");
    CHECK_FALSE(tip.doText.empty());
    CHECK_FALSE(tip.dontText.empty());
    CHECK_FALSE(tip.wantsHint);
}

TEST_CASE("coach: lead, follow and void agree with playableCards()") {
    ClientState s = gameplay({"S2", "S9", "H14", "H9", "D9"}, "playing");
    s.apply({{"type", "play_start"}, {"turn", 0}, {"trump", "C"}});
    CHECK(coachSituation(s) == CoachSituation::Lead);
    CHECK(s.playableCards().size() == 5);
    CHECK(coachTip(s, "English").wantsHint);

    // West leads a heart; we hold hearts, so we must follow.
    s.apply(played(1, "H5", 2));
    s.apply({{"type", "play_start"}, {"turn", 0}, {"trump", "C"}});
    CHECK(coachSituation(s) == CoachSituation::Follow);
    CHECK(s.playableCards().size() == 2);

    // West leads a club; we have none, so anything is legal.
    ClientState v = gameplay({"S2", "S9", "H14", "H9", "D9"}, "playing");
    v.apply({{"type", "play_start"}, {"turn", 1}, {"trump", "S"}});
    v.apply(played(1, "C5", 0));
    v.apply({{"type", "play_start"}, {"turn", 0}, {"trump", "S"}});
    CHECK(coachSituation(v) == CoachSituation::Void);
    CHECK(v.playableCards().size() == 5);
}

TEST_CASE("coach: a 10 on the table, watching, and trick results") {
    ClientState s = gameplay({"S2", "S9", "H14", "H9", "D9"}, "playing");
    s.apply({{"type", "play_start"}, {"turn", 1}, {"trump", "S"}});
    CHECK(coachSituation(s) == CoachSituation::Watch);
    CHECK_FALSE(coachTip(s, "English").wantsHint);

    s.apply(played(1, "H10", 0));
    s.apply({{"type", "play_start"}, {"turn", 0}, {"trump", "S"}});
    CHECK(coachSituation(s) == CoachSituation::TenOnTable);
    CHECK(coachTip(s, "English").wantsHint);

    // Finish the trick: partner (seat 2) wins -> our team won it.
    s.apply(played(0, "H9", 2));
    s.apply(played(2, "H14", 3));
    s.apply(played(3, "H4", -1));
    s.apply({{"type", "trick_complete"}, {"winner", 2}, {"tens", {1, 0}}, {"teamCards", {4, 0}},
             {"trickNumber", 1}, {"turn", 2}});
    CHECK(coachSituation(s) == CoachSituation::TrickWon);
    CHECK(coachTip(s, "English").stats.find("1 : 0") != std::string::npos);
}

TEST_CASE("coach: Nepali text exists for every situation") {
    ClientState s = gameplay({"S10", "H14", "D9", "C5", "C6"}, "trump_pick", 0);
    const CoachTip ne = coachTip(s, "Nepali");
    const CoachTip en = coachTip(s, "English");
    CHECK_FALSE(ne.title.empty());
    CHECK(ne.title != en.title);
    CHECK(ne.doText != en.doText);
}
