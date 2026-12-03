// client_rl/layout.hpp — #22/#30: aspect-aware canvas.
//
// The UI is authored in a fixed 1280x720 design space (theme.hpp). On a wider
// screen (phones are ~2.2:1 in landscape) we grow the render canvas to match
// the display aspect and centre the design space inside it, so the felt fills
// the screen without stretching cards or text.
#pragma once

#include <algorithm>
#include <cmath>

#include <raylib.h>

#include "theme.hpp"

namespace nepali {
namespace rl {

inline int canvasWidth() {
    const int h = GetScreenHeight();
    if (h <= 0) return kVirtualWidth;
    const double aspect = static_cast<double>(GetScreenWidth()) / h;
    const int w = static_cast<int>(std::lround(kVirtualHeight * aspect));
    return std::clamp(w, kVirtualWidth, 2560);
}

// Offset applied when drawing the 1280-wide design space into the canvas.
inline float canvasOffsetX() {
    return (canvasWidth() - kVirtualWidth) * 0.5f;
}

// How far the felt (and the West/East hands) move outward on each side so the table
// uses the extra width of a wide screen instead of leaving empty margins.
// 0 on a 16:9 canvas; capped so the side hands stay clear of the table's middle.
inline float tableSideShift() {
    return std::min(canvasOffsetX() * 0.85f, 220.0f);
}

// #22: gesture-bar / notch insets in design pixels, refreshed every frame by
// the app (Android only; all zero on desktop so nothing moves there). Only
// interactive UI honours them; backgrounds still fill the whole canvas.
struct SafeInsets {
    float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;
};

inline SafeInsets& safeInsets() {
    static SafeInsets insets;
    return insets;
}

// Full-canvas rectangle expressed in design coordinates (after the translate).
inline Rectangle canvasRect() {
    return {-canvasOffsetX(), 0, static_cast<float>(canvasWidth()),
            static_cast<float>(kVirtualHeight)};
}

}  // namespace rl
}  // namespace nepali
