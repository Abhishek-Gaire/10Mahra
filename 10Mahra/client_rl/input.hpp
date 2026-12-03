// client_rl/input.hpp — #28/#21: one pointer seam for mouse and touch.
//
// Every widget and card hit-test reads through pointer(), so drag gestures
// and Android touch can be added without touching scene code. The tracker
// derives press/release from the down transition (works for both mouse and
// touch) and remembers the press origin so scenes can implement drag-to-play.
#pragma once

#include <cmath>

#include <raylib.h>

#ifdef PLATFORM_ANDROID
#include "android_jni.hpp"
#endif

namespace nepali {
namespace rl {

inline int nextTypedChar() {
    int cp = GetCharPressed();
#ifdef PLATFORM_ANDROID
    if (cp == 0) cp = android::popTypedChar();
#endif
    return cp;
}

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

// #6: keyboard / gamepad actions. Menus and the hand both read these instead
// of checking raw keys, so arrow keys, WASD, a D-pad and a left stick behave
// the same way.
struct Actions {
    bool left = false;
    bool right = false;
    bool up = false;
    bool down = false;
    bool confirm = false;
    bool cancel = false;
};

class ActionTracker {
public:
    Actions sample() {
        Actions a;
        a.left = IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A);
        a.right = IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D);
        a.up = IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W);
        a.down = IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S);
        a.confirm = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE);
        a.cancel = IsKeyPressed(KEY_ESCAPE);

        if (IsGamepadAvailable(0)) {
            const float dx = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X);
            const float dy = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y);
            constexpr float kDeadZone = 0.5f;
            a.left = a.left || dx < -kDeadZone ||
                     IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT);
            a.right = a.right || dx > kDeadZone ||
                      IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT);
            a.up = a.up || dy < -kDeadZone ||
                   IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_UP);
            a.down = a.down || dy > kDeadZone ||
                     IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN);
            a.confirm = a.confirm ||
                        IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
            a.cancel = a.cancel ||
                       IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT);
        }
        return a;
    }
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
