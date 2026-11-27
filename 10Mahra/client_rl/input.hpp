// client_rl/input.hpp — #28/#21: one pointer seam for mouse and touch.
//
// Every widget and card hit-test reads through pointer(), so drag gestures,
// gamepad and Android touch can be added without touching scene code.
#pragma once

#include <raylib.h>

namespace nepali {
namespace rl {

struct Pointer {
    Vector2 pos{0, 0};
    bool down = false;
    bool pressed = false;
    bool released = false;
};

// `scale`/`offset` map window pixels onto the fixed virtual canvas (letterbox).
inline Pointer pointer(Vector2 scale, Vector2 offset) {
    Pointer p;
    Vector2 raw = GetMousePosition();
    if (GetTouchPointCount() > 0) raw = GetTouchPosition(0);
    p.pos = {raw.x * scale.x + offset.x, raw.y * scale.y + offset.y};
    p.down = IsMouseButtonDown(MOUSE_LEFT_BUTTON) ||
             (GetTouchPointCount() > 0 && IsMouseButtonDown(MOUSE_LEFT_BUTTON));
    p.pressed = IsMouseButtonPressed(MOUSE_LEFT_BUTTON);
    p.released = IsMouseButtonReleased(MOUSE_LEFT_BUTTON);
    if (GetTouchPointCount() > 0) {
        p.pressed = p.pressed || IsGestureDetected(GESTURE_TAP);
        p.released = p.released || IsGestureDetected(GESTURE_TAP);
    }
    return p;
}

inline bool inside(const Pointer& p, Rectangle r) {
    return p.pos.x >= r.x && p.pos.x <= r.x + r.width &&
           p.pos.y >= r.y && p.pos.y <= r.y + r.height;
}

}  // namespace rl
}  // namespace nepali
