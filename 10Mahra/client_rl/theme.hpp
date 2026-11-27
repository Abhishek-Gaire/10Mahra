// client_rl/theme.hpp — #28/#22: one fixed virtual canvas, one palette.
#pragma once

#include <raylib.h>

#include "card.hpp"

namespace nepali {
namespace rl {

constexpr int kVirtualWidth = 1280;
constexpr int kVirtualHeight = 720;

namespace color {
inline constexpr Color felt{18, 74, 54, 255};
inline constexpr Color feltDark{10, 48, 35, 255};
inline constexpr Color panel{22, 32, 40, 235};
inline constexpr Color panelLight{34, 48, 58, 255};
inline constexpr Color gold{232, 201, 138, 255};
inline constexpr Color cyan{126, 232, 250, 255};
inline constexpr Color paper{245, 238, 224, 255};
inline constexpr Color ink{28, 34, 42, 255};
inline constexpr Color red{198, 58, 58, 255};
inline constexpr Color green{76, 190, 120, 255};
inline constexpr Color muted{150, 166, 170, 255};
inline constexpr Color fade{0, 0, 0, 255};
}  // namespace color

inline Color suitColor(Suit suit) {
    return (suit == Suit::Hearts || suit == Suit::Diamonds) ? color::red : color::ink;
}

}  // namespace rl
}  // namespace nepali
