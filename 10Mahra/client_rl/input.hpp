// client_rl/input.hpp — #28/#21: one pointer seam for mouse and touch.
//
// Every widget and card hit-test reads through pointer(), so drag gestures
// and Android touch can be added without touching scene code. The tracker
// derives press/release from the down transition (works for both mouse and
// touch) and remembers the press origin so scenes can implement drag-to-play.
#pragma once

#include <cmath>

#include <raylib.h>

namespace nepali {
namespace rl {

struct Pointer {
    Vector2 pos{0, 0};
    Vector2 start{0, 0};       // where the current press began
    bool down = false;
    bool pressed = false;
    bool released = false;
    bool dragging = false;     // down and beyond the drag threshold
    bool touch = false;
    float dragDistance = 0.0f;
};

class PointerTracker {
public:
    // `scale`/`offset` map window pixels onto the fixed virtual canvas (#22).
    Pointer sample(Vector2 scale, Vector2 offset) {
        const bool touch = GetTouchPointCount() > 0;
        if (touch) usingTouch_ = true;
        // While a finger is down, ignore the emulated mouse button; after it
        // lifts, ignore the stale mouse button for one frame.
        const bool down = usingTouch_ ? touch : IsMouseButtonDown(MOUSE_LEFT_BUTTON);

        Vector2 raw = touch ? GetTouchPosition(0) : GetMousePosition();
        Pointer p;
        p.pos = {raw.x * scale.x + offset.x, raw.y * scale.y + offset.y};
        p.touch = usingTouch_;
        p.down = down;
        p.pressed = down && !wasDown_;
        p.released = !down && wasDown_;

        if (p.pressed) {
            start_ = p.pos;
            wasDown_ = true;
        }
        p.start = start_;
        const float dx = p.pos.x - start_.x;
        const float dy = p.pos.y - start_.y;
        p.dragDistance = down ? std::sqrt(dx * dx + dy * dy) : 0.0f;
        p.dragging = down && p.dragDistance > 18.0f;
        if (p.released) {
            wasDown_ = false;
            usingTouch_ = false;
            start_ = p.pos;
        }
        return p;
    }

private:
    bool wasDown_ = false;
    bool usingTouch_ = false;
    Vector2 start_{0, 0};
};

inline bool inside(const Pointer& p, Rectangle r) {
    return p.pos.x >= r.x && p.pos.x <= r.x + r.width &&
           p.pos.y >= r.y && p.pos.y <= r.y + r.height;
}

// Bigger target for fingers (#21); rotation is handled by cardHitTest().
inline bool insidePadded(const Pointer& p, Rectangle r, float padX, float padY) {
    return p.pos.x >= r.x - padX && p.pos.x <= r.x + r.width + padX &&
           p.pos.y >= r.y - padY && p.pos.y <= r.y + r.height + padY;
}

}  // namespace rl
}  // namespace nepali
