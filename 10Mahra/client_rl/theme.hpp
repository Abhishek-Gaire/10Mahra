// client_rl/theme.hpp — #28/#22: one fixed virtual canvas, and #7 palettes.
#pragma once

#include <string>

#include <raylib.h>

#include "card.hpp"

namespace nepali {
namespace rl {

constexpr int kVirtualWidth = 1280;
constexpr int kVirtualHeight = 720;

// #7: complete colour schemes. Card artwork is shared across palettes; these
// colours change the table and UI, not the supplied card images.
struct Palette {
    const char* key;
    const char* labelKey;
    Color felt;
    Color feltDark;
    Color panel;
    Color panelLight;
    Color gold;
    Color cyan;
    Color paper;
    Color ink;
    Color red;
    Color green;
    Color muted;
};

inline const Palette kPalettes[] = {
    {"Emerald", "themeEmerald",
     {18, 74, 54, 255}, {10, 48, 35, 255}, {22, 32, 40, 235}, {34, 48, 58, 255},
     {232, 201, 138, 255}, {126, 232, 250, 255}, {245, 238, 224, 255},
     {28, 34, 42, 255}, {198, 58, 58, 255}, {76, 190, 120, 255},
     {150, 166, 170, 255}},
    {"Midnight", "themeMidnight",
     {24, 38, 74, 255}, {12, 22, 48, 255}, {22, 30, 52, 240}, {36, 48, 76, 255},
     {225, 196, 120, 255}, {130, 214, 250, 255}, {240, 240, 248, 255},
     {24, 28, 48, 255}, {214, 78, 94, 255}, {96, 196, 158, 255},
     {148, 160, 192, 255}},
    {"Crimson", "themeCrimson",
     {92, 26, 34, 255}, {54, 14, 22, 255}, {42, 28, 32, 238}, {62, 40, 44, 255},
     {244, 206, 132, 255}, {255, 222, 150, 255}, {250, 238, 224, 255},
     {48, 26, 28, 255}, {236, 104, 92, 255}, {132, 206, 138, 255},
     {186, 156, 150, 255}},
};

inline int themeCount() { return static_cast<int>(sizeof(kPalettes) / sizeof(kPalettes[0])); }

inline int themeIndex(const char* key) {
    for (int i = 0; i < themeCount(); ++i)
        if (std::string(key) == kPalettes[i].key) return i;
    return 0;
}

// Mutable so every existing `color::felt`-style call site follows the active
// palette. applyTheme() is called at startup and whenever the player switches.
namespace color {
inline Color felt{18, 74, 54, 255};
inline Color feltDark{10, 48, 35, 255};
inline Color panel{22, 32, 40, 235};
inline Color panelLight{34, 48, 58, 255};
inline Color gold{232, 201, 138, 255};
inline Color cyan{126, 232, 250, 255};
inline Color paper{245, 238, 224, 255};
inline Color ink{28, 34, 42, 255};
inline Color red{198, 58, 58, 255};
inline Color green{76, 190, 120, 255};
inline Color muted{150, 166, 170, 255};
inline Color fade{0, 0, 0, 255};
}  // namespace color

inline void applyTheme(int index) {
    if (index < 0 || index >= themeCount()) index = 0;
    const Palette& p = kPalettes[index];
    color::felt = p.felt;
    color::feltDark = p.feltDark;
    color::panel = p.panel;
    color::panelLight = p.panelLight;
    color::gold = p.gold;
    color::cyan = p.cyan;
    color::paper = p.paper;
    color::ink = p.ink;
    color::red = p.red;
    color::green = p.green;
    color::muted = p.muted;
}

inline Color suitColor(Suit suit) {
    return (suit == Suit::Hearts || suit == Suit::Diamonds) ? color::red : color::ink;
}

}  // namespace rl
}  // namespace nepali
