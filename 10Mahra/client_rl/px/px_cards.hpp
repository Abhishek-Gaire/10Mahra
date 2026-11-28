#pragma once
#include "px_core.hpp"
namespace px {
struct Shadow { float dx, dy, blur, spread; P col; };
struct CardLook {
    float w = 64, h = 91;          // border-box size in px
    bool back = false, black = false;
    std::string label = "A";       // "A","K","Q","J","10","9"...
    char suit = 'S';               // S H D C
    float border = 1.5f, radius = 7.f;
    std::vector<Shadow> outer;     // CSS order: first = topmost
    bool inner = true;             // false: no inset ring shadows (unused)
};
int cardPad(const CardLook& l);                       // transparent margin so shadows are not clipped
Canvas makeCard(const CardLook& l);                   // canvas of (w+2pad)x(h+2pad); card box at (pad,pad)
std::string rankLabel(int rank);                      // 14->"A", 13->"K"...
}
