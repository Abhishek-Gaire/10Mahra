// tests/test_anim.cpp — #18: GL-free tween/timeline maths.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include "anim.hpp"

using namespace nepali::rl;

TEST_CASE("anim: easing functions are clamped and hit both endpoints") {
    for (Ease e : {Ease::Linear, Ease::InCubic, Ease::OutCubic, Ease::InOutCubic}) {
        CHECK(easeValue(e, -1.0f) == doctest::Approx(0.0f));
        CHECK(easeValue(e, 0.0f) == doctest::Approx(0.0f));
        CHECK(easeValue(e, 1.0f) == doctest::Approx(1.0f));
        CHECK(easeValue(e, 2.0f) == doctest::Approx(1.0f));
        CHECK(easeValue(e, 0.25f) >= 0.0f);
        CHECK(easeValue(e, 0.75f) <= 1.0f);
    }
    CHECK(easeValue(Ease::Linear, 0.5f) == doctest::Approx(0.5f));
    CHECK(easeValue(Ease::InCubic, 0.5f) == doctest::Approx(0.125f));
    CHECK(easeValue(Ease::OutCubic, 0.5f) == doctest::Approx(0.875f));
    CHECK(easeValue(Ease::InOutCubic, 0.5f) == doctest::Approx(0.5f));
}

TEST_CASE("anim: turn pulse stays in range and repeats") {
    for (int i = 0; i <= 100; ++i) {
        const float v = pulseValue(i * 0.017f);
        CHECK(v >= 0.0f);
        CHECK(v <= 1.0f);
    }
    CHECK(pulseValue(0.0f) == doctest::Approx(0.5f));
    CHECK(pulseValue(1.25f) == doctest::Approx(pulseValue(0.0f)).epsilon(0.001));
}

TEST_CASE("anim: rotation takes the short way round") {
    CHECK(rotationDelta(0.0f, 90.0f) == doctest::Approx(90.0f));
    CHECK(rotationDelta(170.0f, -170.0f) == doctest::Approx(20.0f));
    CHECK(rotationDelta(-170.0f, 170.0f) == doctest::Approx(-20.0f));
    CHECK(rotationDelta(-90.0f, 180.0f) == doctest::Approx(-90.0f));
}

TEST_CASE("anim: interpolation moves, scales, rotates and flips a card") {
    Pose from{"S10", 100.0f, 200.0f, 86.0f, 124.0f, 0.0f, true};
    Pose to{"S10", 300.0f, 100.0f, 40.0f, 58.0f, 190.0f, false};

    const Pose mid = interpolate(from, to, 0.5f);
    CHECK(mid.id == "S10");
    CHECK(mid.x == doctest::Approx(200.0f));
    CHECK(mid.y == doctest::Approx(150.0f));
    CHECK(mid.width == doctest::Approx(63.0f));
    CHECK(mid.height == doctest::Approx(91.0f));
    CHECK(mid.rotation == doctest::Approx(-85.0f));  // 190 wraps to -170
    CHECK(interpolate(from, to, 0.4f).faceDown);     // still a back before half-way
    CHECK_FALSE(mid.faceDown);                      // face-up from half-way on
    CHECK_FALSE(interpolate(from, to, 0.75f).faceDown);
    CHECK(interpolate(from, to, 1.0f).faceDown == to.faceDown);

    // No flip when both ends show the same side.
    from.faceDown = to.faceDown = false;
    CHECK_FALSE(interpolate(from, to, 0.4f).faceDown);
}

TEST_CASE("anim: #47 flip scale squashes a card to edge-on at the midpoint") {
    CHECK(flipScale(0.0f) == doctest::Approx(1.0f));
    CHECK(flipScale(1.0f) == doctest::Approx(1.0f));
    CHECK(flipScale(0.5f) == doctest::Approx(0.0f).epsilon(0.0001f));
    CHECK(flipScale(0.25f) == doctest::Approx(flipScale(0.75f)).epsilon(0.001f));
    CHECK(flipScale(-1.0f) == doctest::Approx(1.0f));
    CHECK(flipScale(2.0f) == doctest::Approx(1.0f));

    Pose back{"S10", 0, 0, 86, 124, 0, true};
    Pose face{"S10", 0, 0, 86, 124, 0, false};
    const Pose mid = interpolate(back, face, 0.5f);
    CHECK(mid.flipScale == doctest::Approx(0.0f).epsilon(0.0001f));
    CHECK(interpolate(back, face, 0.0f).flipScale == doctest::Approx(1.0f));
    CHECK(interpolate(back, face, 1.0f).flipScale == doctest::Approx(1.0f));
    // A move with no side change never squashes.
    CHECK(interpolate(face, face, 0.5f).flipScale == doctest::Approx(1.0f));
    // Settled poses keep the full width by default.
    CHECK(Pose{}.flipScale == doctest::Approx(1.0f));
}

TEST_CASE("anim: scale interpolates and defaults to 1") {
    Pose a, b;
    a.scale = 0.4f;
    b.scale = 1.0f;
    CHECK(Pose{}.scale == doctest::Approx(1.0f));
    CHECK(interpolate(a, b, 0.0f).scale == doctest::Approx(0.4f));
    CHECK(interpolate(a, b, 0.5f).scale == doctest::Approx(0.7f));
    CHECK(interpolate(a, b, 1.0f).scale == doctest::Approx(1.0f));
}

TEST_CASE("anim: timeline samples, completes and clears tweens") {
    Timeline timeline;
    CHECK(timeline.empty());

    Pose from{"H14", 0.0f, 0.0f, 10.0f, 10.0f, 0.0f, false};
    Pose to{"H14", 100.0f, 0.0f, 10.0f, 10.0f, 0.0f, false};
    timeline.add({from, to, 0.4f, 0.0f, Ease::Linear});

    CHECK(timeline.active("H14"));
    CHECK_FALSE(timeline.active("S10"));
    REQUIRE(timeline.pose("H14").has_value());
    CHECK(timeline.pose("H14")->x == doctest::Approx(0.0f));

    timeline.update(0.2f);
    REQUIRE(timeline.pose("H14").has_value());
    CHECK(timeline.pose("H14")->x == doctest::Approx(50.0f));
    CHECK(timeline.poses().size() == 1);

    timeline.update(0.19f);
    CHECK(timeline.size() == 1);
    timeline.update(0.01f);
    CHECK(timeline.empty());
    CHECK_FALSE(timeline.active("H14"));

    timeline.add({from, to, 0.1f});
    timeline.add({from, to, 0.1f});
    CHECK(timeline.size() == 2);
    timeline.clear();
    CHECK(timeline.empty());
}

TEST_CASE("anim: a delayed tween waits at its start pose") {
    Timeline timeline;
    Pose from{"D9", 640.0f, 350.0f, 20.0f, 30.0f, -8.0f, true};
    Pose to{"D9", 200.0f, 600.0f, 86.0f, 124.0f, 4.0f, false};
    timeline.add({from, to, 0.2f, 0.1f, Ease::Linear});

    REQUIRE(timeline.pose("D9").has_value());
    CHECK(timeline.pose("D9")->x == doctest::Approx(640.0f));
    timeline.update(0.1f);
    CHECK(timeline.pose("D9")->x == doctest::Approx(640.0f));
    timeline.update(0.1f);
    CHECK(timeline.pose("D9")->x == doctest::Approx(420.0f));
    timeline.update(0.1f);
    CHECK(timeline.empty());
}

TEST_CASE("anim: Phase 8 winner highlight envelope ramps in, holds, fades out") {
    CHECK(highlightValue(0.0f, 1.0f) == doctest::Approx(0.0f));
    CHECK(highlightValue(0.15f, 1.0f) == doctest::Approx(1.0f));
    CHECK(highlightValue(0.5f, 1.0f) == doctest::Approx(1.0f));
    CHECK(highlightValue(0.85f, 1.0f) < 1.0f);
    CHECK(highlightValue(0.99f, 1.0f) < 0.1f);
    CHECK(highlightValue(1.0f, 1.0f) == doctest::Approx(0.0f));
    CHECK(highlightValue(-0.1f, 1.0f) == doctest::Approx(0.0f));
    CHECK(highlightValue(0.5f, 0.0f) == doctest::Approx(0.0f));
}
