// px/fx.hpp — #47: GL-free particle maths for the px renderer.
//
// Positions are in the fixed 1280x720 virtual canvas (see layout.hpp), so the
// emitter and integrator have no raylib dependency and can be unit-tested
// headlessly. The renderer only turns each live FxParticle into a textured
// quad (or a rotated confetti rect); all motion and lifetime rules live here.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace px {

enum class FxKind {
    Spark,     // captured ten: fast, bright, upward sparks with gravity
    Dust,      // trick sweep: slow gold motes drifting toward the winner
    Confetti,  // round win: coloured flecks that tumble down the screen
};

struct FxParticle {
    float x = 0.0f, y = 0.0f;     // centre, virtual pixels
    float vx = 0.0f, vy = 0.0f;   // pixels / second
    float life = 0.0f;            // seconds remaining
    float maxLife = 1.0f;         // seconds at birth (drives the alpha envelope)
    float size = 4.0f;            // visual diameter
    float angle = 0.0f;           // degrees, for confetti
    float spin = 0.0f;            // degrees / second
    uint32_t color = 0xFFFFFF;    // 0xRRGGBB
    FxKind kind = FxKind::Spark;
};

// Fade in over the first 12% of life, hold, then fade out. Clamped to 0..1.
inline float fxAlpha(const FxParticle& p) {
    if (p.maxLife <= 0.0f || p.life <= 0.0f) return 0.0f;
    const float t = std::clamp(1.0f - p.life / p.maxLife, 0.0f, 1.0f);
    const float fadeIn = std::min(1.0f, t / 0.12f);
    const float fadeOut = std::min(1.0f, (1.0f - t) / 0.45f);
    return std::clamp(std::min(fadeIn, fadeOut), 0.0f, 1.0f);
}

// One explicit-Euler step. Kept separate from FxSystem::update() so tests can
// check the physics without constructing an emitter.
inline void fxStep(FxParticle& p, float dt) {
    if (dt <= 0.0f || p.life <= 0.0f) return;
    switch (p.kind) {
        case FxKind::Spark:
            p.vy += 520.0f * dt;          // gravity
            p.vx *= std::max(0.0f, 1.0f - 1.2f * dt);
            break;
        case FxKind::Dust:
            p.vy += 32.0f * dt;           // motes settle slowly
            p.vx *= std::max(0.0f, 1.0f - 0.8f * dt);
            p.vy *= std::max(0.0f, 1.0f - 0.5f * dt);
            break;
        case FxKind::Confetti:
            p.vy += 240.0f * dt;
            p.vx += 22.0f * std::sin(p.life * 7.0f) * dt;  // flutter
            p.angle += p.spin * dt;
            break;
    }
    p.x += p.vx * dt;
    p.y += p.vy * dt;
    p.life -= dt;
}

// Deterministic emitter. A fixed seed always yields the same burst, so a
// replayed game looks identical and the maths stays testable.
class FxSystem {
public:
    static constexpr std::size_t kMaxParticles = 256;

    void burst(FxKind kind, float x, float y, int count, uint32_t color, unsigned seed) {
        rng_ = seed ? seed : 0x9E3779B9u;
        const int n = std::max(0, count);
        for (int i = 0; i < n; ++i) {
            FxParticle p;
            p.kind = kind;
            p.color = color;
            p.x = x;
            p.y = y;
            const float a = next() * 6.2831853f;
            const float speed = next();
            switch (kind) {
                case FxKind::Spark:
                    p.vx = std::cos(a) * (50.0f + 190.0f * speed);
                    p.vy = -std::abs(std::sin(a)) * (140.0f + 220.0f * speed) - 90.0f;
                    p.maxLife = 0.55f + 0.45f * next();
                    p.size = 3.0f + 5.0f * next();
                    break;
                case FxKind::Dust:
                    p.vx = std::cos(a) * (20.0f + 90.0f * speed);
                    p.vy = std::sin(a) * (18.0f + 70.0f * speed) - 25.0f;
                    p.maxLife = 0.7f + 0.6f * next();
                    p.size = 4.0f + 7.0f * next();
                    break;
                case FxKind::Confetti:
                    p.vx = std::cos(a) * (70.0f + 190.0f * speed);
                    p.vy = -60.0f - 170.0f * next();
                    p.maxLife = 1.1f + 0.9f * next();
                    p.size = 5.0f + 6.0f * next();
                    p.angle = next() * 360.0f;
                    p.spin = (next() < 0.5f ? -1.0f : 1.0f) * (180.0f + 420.0f * next());
                    break;
            }
            p.life = p.maxLife;
            if (particles_.size() >= kMaxParticles)
                particles_.erase(particles_.begin());  // drop oldest on overflow
            particles_.push_back(p);
        }
    }

    void update(float dt) {
        if (dt <= 0.0f) return;
        for (FxParticle& p : particles_) fxStep(p, dt);
        particles_.erase(std::remove_if(particles_.begin(), particles_.end(),
                                        [](const FxParticle& p) { return p.life <= 0.0f; }),
                         particles_.end());
    }

    void clear() { particles_.clear(); }
    bool empty() const { return particles_.empty(); }
    std::size_t size() const { return particles_.size(); }
    const std::vector<FxParticle>& particles() const { return particles_; }

private:
    // xorshift32: small, fast, and reproducible across platforms.
    float next() {
        rng_ ^= rng_ << 13;
        rng_ ^= rng_ >> 17;
        rng_ ^= rng_ << 5;
        return static_cast<float>(rng_ & 0x00FFFFFFu) / 16777216.0f;
    }

    std::vector<FxParticle> particles_;
    unsigned rng_ = 0x9E3779B9u;
};

// ───────────────────────────── screen transition ─────────────────────────────
// The card-back wipe slides in from the left as a scene fades out and slides
// back out as it fades in. Pure maths so the shape can be checked headlessly.
// Returns the left edge of the wipe band, in virtual pixels: at 0 it is fully
// off-screen to the left, at 1 it covers the whole canvas.
inline float wipeLeft(float fade, float width) {
    return (std::clamp(fade, 0.0f, 1.0f) - 1.0f) * width;
}

}  // namespace px
