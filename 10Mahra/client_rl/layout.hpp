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

// Full-canvas rectangle expressed in design coordinates (after the translate).
inline Rectangle canvasRect() {
    return {-canvasOffsetX(), 0, static_cast<float>(canvasWidth()),
            static_cast<float>(kVirtualHeight)};
}

}  // namespace rl
}  // namespace nepali
