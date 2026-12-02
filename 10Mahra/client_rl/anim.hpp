// client_rl/anim.hpp — #18: a tiny GL-free tween/timeline for card motion.
//
// Poses are plain numbers in the fixed virtual canvas (see theme.hpp), so the
// engine has no raylib dependency and can be unit-tested headlessly. The
// renderer turns a sampled Pose into drawCard()/drawCardBack() calls.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace nepali {
namespace rl {

// Where a card is at a moment in time. `id` is a card id for face-up cards or
// a "back:seat:index" key for a hidden hand's card back (#25).
struct Pose {
    std::string id;
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    float rotation = 0.0f;
    bool faceDown = false;
    // #47: horizontal foreshortening of a face-down -> face-up flip. 1 = full
    // width, 0 = edge-on. The renderer multiplies the card width by this.
    float flipScale = 1.0f;
    // Uniform draw-size multiplier. The renderer keeps the card texture at
    // width x height (so tweening it never re-rasterises) and only scales how
    // large that texture is drawn. The deal uses it to grow cards out of a
    // small pile at the dealer.
    float scale = 1.0f;
};

enum class Ease { Linear, InCubic, OutCubic, InOutCubic };

inline float easeValue(Ease ease, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    switch (ease) {
        case Ease::Linear: return t;
        case Ease::InCubic: return t * t * t;
        case Ease::OutCubic: {
            const float u = 1.0f - t;
            return 1.0f - u * u * u;
        }
        case Ease::InOutCubic:
            return t < 0.5f ? 4.0f * t * t * t
                            : 1.0f - std::pow(-2.0f * t + 2.0f, 3) / 2.0f;
    }
    return t;
}

// Signed shortest turn from `from` to `to` in degrees (-180, 180].
// Smooth 0..1 pulse for the active-turn glow (#1). Pure maths so it can be
// unit-tested; the renderer passes a clock such as GetTime() into it.
inline float pulseValue(float seconds, float hz = 0.8f) {
    return 0.5f + 0.5f * std::sin(seconds * 2.0f * 3.14159265f * hz);
}

// Phase 8: envelope of the winning-card highlight over one trick sweep.
// `elapsed` runs 0..duration; the glow ramps in quickly, holds while the other
// cards sit in their slots, then fades as the cards slide to the winner's pile.
inline float highlightValue(float elapsed, float duration) {
    if (duration <= 0.0f || elapsed < 0.0f || elapsed >= duration) return 0.0f;
    const float t = elapsed / duration;
    const float in = std::min(1.0f, t / 0.15f);
    const float out = std::min(1.0f, (1.0f - t) / 0.30f);
    return std::clamp(std::min(in, out), 0.0f, 1.0f);
}

inline float rotationDelta(float from, float to) {
    float delta = std::fmod(to - from, 360.0f);
    if (delta > 180.0f) delta -= 360.0f;
    if (delta < -180.0f) delta += 360.0f;
    return delta;
}

// #47: width of a card halfway through a flip. cos() gives the perspective
// squash of a card turning about its vertical axis: full at both ends and
// edge-on at t = 0.5, where interpolate() swaps the face.
inline float flipScale(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return std::fabs(std::cos(t * 3.14159265f));
}

// `t` is already eased. Rotation takes the short way round; a face-up/down
// change reads as a flip halfway through the move.
inline Pose interpolate(const Pose& from, const Pose& to, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    Pose out;
    out.id = from.id;
    out.x = from.x + (to.x - from.x) * t;
    out.y = from.y + (to.y - from.y) * t;
    out.width = from.width + (to.width - from.width) * t;
    out.height = from.height + (to.height - from.height) * t;
    out.rotation = from.rotation + rotationDelta(from.rotation, to.rotation) * t;
    out.faceDown = (from.faceDown == to.faceDown)
                       ? from.faceDown
                       : (t < 0.5f ? from.faceDown : to.faceDown);
    out.flipScale = (from.faceDown == to.faceDown) ? 1.0f : flipScale(t);
    out.scale = from.scale + (to.scale - from.scale) * t;
    return out;
}

struct Tween {
    Pose from;
    Pose to;
    float duration = 0.2f;
    float startDelay = 0.0f;   // wait before the card starts moving
    Ease ease = Ease::OutCubic;
    float elapsed = 0.0f;      // managed by Timeline; begins at -startDelay
};

class Timeline {
public:
    void add(Tween tween) {
        tween.elapsed = -std::max(0.0f, tween.startDelay);
        tweens_.push_back(tween);
    }

    void update(float dt) {
        for (Tween& tween : tweens_) tween.elapsed += dt;
        // Small epsilon: three frame deltas that add up to a duration on
        // paper can fall a few ULPs short in float arithmetic.
        tweens_.erase(std::remove_if(tweens_.begin(), tweens_.end(),
                                     [](const Tween& t) {
                                         return t.elapsed >= t.duration - 0.0001f;
                                     }),
                      tweens_.end());
    }

    void clear() { tweens_.clear(); }
    bool empty() const { return tweens_.empty(); }
    std::size_t size() const { return tweens_.size(); }

    bool active(const std::string& id) const { return pose(id).has_value(); }

    std::optional<Pose> pose(const std::string& id) const {
        for (const Tween& tween : tweens_) {
            if (tween.from.id == id) return sample(tween);
        }
        return std::nullopt;
    }

    // In insertion order; the renderer draws these over the settled table.
    std::vector<Pose> poses() const {
        std::vector<Pose> out;
        out.reserve(tweens_.size());
        for (const Tween& tween : tweens_) out.push_back(sample(tween));
        return out;
    }

private:
    Pose sample(const Tween& tween) const {
        const float duration = std::max(tween.duration, 0.0001f);
        const float t = std::clamp(tween.elapsed / duration, 0.0f, 1.0f);
        return interpolate(tween.from, tween.to, easeValue(tween.ease, t));
    }

    std::vector<Tween> tweens_;
};

}  // namespace rl
}  // namespace nepali
