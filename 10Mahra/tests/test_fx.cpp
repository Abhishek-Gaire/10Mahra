// tests/test_fx.cpp — #47: GL-free particle/transition maths.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include "fx.hpp"

using namespace px;

TEST_CASE("fx: alpha fades in, holds and fades out, clamped") {
    FxParticle p;
    p.maxLife = 1.0f;
    p.life = 1.0f;
    CHECK(fxAlpha(p) == doctest::Approx(0.0f));       // just born

    p.life = 0.94f;                                  // 6% in -> fade-in still rising
    const float early = fxAlpha(p);
    CHECK(early > 0.0f);
    CHECK(early < 1.0f);

    p.life = 0.5f;
    CHECK(fxAlpha(p) == doctest::Approx(1.0f));      // hold

    p.life = 0.2f;
    CHECK(fxAlpha(p) < 1.0f);
    p.life = 0.0f;
    CHECK(fxAlpha(p) == 0.0f);
    p.maxLife = 0.0f;
    CHECK(fxAlpha(p) == 0.0f);
}

TEST_CASE("fx: sparks fly up then fall under gravity") {
    FxParticle p;
    p.kind = FxKind::Spark;
    p.x = 100.0f; p.y = 200.0f;
    p.vx = 120.0f; p.vy = -200.0f;
    p.life = p.maxLife = 1.0f;

    fxStep(p, 0.1f);
    CHECK(p.x == doctest::Approx(110.56f).epsilon(0.01f));  // drag on vx
    CHECK(p.vy > -200.0f);                                  // gravity pulls down
    CHECK(p.y < 200.0f);                                    // still rising
    CHECK(p.life == doctest::Approx(0.9f));

    for (int i = 0; i < 12; ++i) fxStep(p, 0.1f);
    CHECK(p.vy > 0.0f);  // apex passed
    CHECK(p.life <= 0.0f);
}

TEST_CASE("fx: confetti tumbles, dust drifts") {
    FxParticle c;
    c.kind = FxKind::Confetti;
    c.vy = -100.0f; c.spin = 360.0f; c.angle = 0.0f;
    c.life = c.maxLife = 1.0f;
    fxStep(c, 0.5f);
    CHECK(c.angle == doctest::Approx(180.0f));
    CHECK(c.vy > -100.0f);

    FxParticle d;
    d.kind = FxKind::Dust;
    d.vx = 100.0f; d.vy = 10.0f;
    d.life = d.maxLife = 1.0f;
    fxStep(d, 0.5f);
    CHECK(d.vx < 100.0f);  // drag slows both axes
    CHECK(d.vy > 10.0f);   // gentle gravity
}

TEST_CASE("fx: bursts are deterministic and bounded") {
    FxSystem a, b;
    a.burst(FxKind::Spark, 640, 350, 12, 0xF5C542, 12345u);
    b.burst(FxKind::Spark, 640, 350, 12, 0xF5C542, 12345u);
    REQUIRE(a.size() == 12);
    REQUIRE(b.size() == 12);
    for (std::size_t i = 0; i < a.size(); ++i) {
        CHECK(a.particles()[i].x == doctest::Approx(b.particles()[i].x));
        CHECK(a.particles()[i].vy == doctest::Approx(b.particles()[i].vy));
        CHECK(a.particles()[i].color == 0xF5C542);
        CHECK(a.particles()[i].kind == FxKind::Spark);
    }

    // A different seed changes the pattern; non-positive counts are ignored.
    b.burst(FxKind::Spark, 640, 350, 12, 0xF5C542, 54321u);
    CHECK(b.particles()[12].vx != doctest::Approx(a.particles()[0].vx));
    a.burst(FxKind::Dust, 0, 0, -5, 0, 1u);
    CHECK(a.size() == 12);

    FxSystem capped;
    capped.burst(FxKind::Confetti, 0, 0, static_cast<int>(FxSystem::kMaxParticles) + 20,
                 0xFFFFFF, 7u);
    CHECK(capped.size() == FxSystem::kMaxParticles);
}

TEST_CASE("fx: update retires expired particles and clear empties") {
    FxSystem sys;
    sys.burst(FxKind::Spark, 0, 0, 4, 0xFFFFFF, 9u);
    CHECK_FALSE(sys.empty());
    sys.update(10.0f);
    CHECK(sys.empty());
    sys.burst(FxKind::Dust, 0, 0, 2, 0xFFFFFF, 9u);
    sys.clear();
    CHECK(sys.empty());
    CHECK(sys.size() == 0);
}

TEST_CASE("fx: transition wipe slides across the canvas monotonically") {
    CHECK(wipeLeft(0.0f, 1280.0f) == doctest::Approx(-1280.0f));
    CHECK(wipeLeft(1.0f, 1280.0f) == doctest::Approx(0.0f));
    CHECK(wipeLeft(2.0f, 1280.0f) == doctest::Approx(0.0f));
    CHECK(wipeLeft(-1.0f, 1280.0f) == doctest::Approx(-1280.0f));
    for (float a = 0.0f; a < 1.0f; a += 0.1f)
        CHECK(wipeLeft(a + 0.1f, 1280.0f) > wipeLeft(a, 1280.0f));
}
