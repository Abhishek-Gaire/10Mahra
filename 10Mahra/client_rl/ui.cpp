// client_rl/ui.cpp — a tiny reusable widget layer for the raylib client.
#include "ui.hpp"

#include <algorithm>
#include <cmath>

#include "text_atlas.hpp"
#include "theme.hpp"

namespace nepali {
namespace rl {
namespace {

void appendCodepoint(std::string& s, int cp) {
    if (cp < 0x80) {
        s.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        s.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        s.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        s.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        s.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

}  // namespace

void Ui::panel(Rectangle rec, Color fill, Color border) const {
    DrawRectangleRounded(rec, 0.03f, 8, fill);
    if (border.a > 0) DrawRectangleRoundedLinesEx(rec, 0.03f, 8, 2, border);
}

void Ui::label(Vector2 pos, const std::string& text, int size, Color tint,
               bool centered) const {
    drawText(font_, text, pos, static_cast<float>(size), tint, centered);
}

void Ui::labelIn(Rectangle rec, const std::string& text, int size, Color tint) const {
    const float w = textWidth(font_, text, static_cast<float>(size));
    drawText(font_, text,
             {rec.x + (rec.width - w) / 2.0f, rec.y + (rec.height - size) / 2.0f},
             static_cast<float>(size), tint);
}

bool Ui::button(Rectangle rec, const std::string& text, bool enabled) const {
    const bool hovered = enabled && inside(pointer_, rec);
    const Color base = !enabled ? Fade(color::muted, 0.35f)
                      : hovered ? Fade(color::gold, 0.95f) : color::panelLight;
    DrawRectangleRounded(rec, 0.18f, 8, base);
    DrawRectangleRoundedLinesEx(rec, 0.18f, 8, 2,
                                enabled ? color::gold : Fade(color::muted, 0.4f));
    labelIn(rec, text, 20, enabled ? (hovered ? color::ink : color::gold)
                                   : color::muted);
    SetMouseCursor(hovered ? MOUSE_CURSOR_POINTING_HAND : MOUSE_CURSOR_ARROW);
    return enabled && hovered && pointer_.pressed;
}

bool Ui::checkBox(Rectangle rec, bool& value, const std::string& text) const {
    const bool hovered = inside(pointer_, rec);
    DrawRectangleRec(rec, value ? color::gold : Fade(color::paper, 0.08f));
    DrawRectangleLinesEx(rec, 2, color::gold);
    if (value) {
        DrawLineEx({rec.x + 5, rec.y + rec.height / 2},
                   {rec.x + rec.width / 2 - 1, rec.y + rec.height - 6}, 3, color::ink);
        DrawLineEx({rec.x + rec.width / 2 - 1, rec.y + rec.height - 6},
                   {rec.x + rec.width - 5, rec.y + 5}, 3, color::ink);
    }
    label({rec.x + rec.width + 12, rec.y + 4}, text, 18,
          hovered ? color::paper : color::muted);
    SetMouseCursor(hovered ? MOUSE_CURSOR_POINTING_HAND : MOUSE_CURSOR_ARROW);
    if (hovered && pointer_.pressed) {
        value = !value;
        return true;
    }
    return false;
}

float Ui::slider(Rectangle rec, float value) const {
    const bool hovered = inside(pointer_, rec);
    const float v = std::clamp(value, 0.0f, 1.0f);
    DrawRectangleRounded(rec, 0.5f, 8, Fade(color::paper, 0.16f));
    DrawRectangleRounded({rec.x, rec.y, rec.width * v, rec.height}, 0.5f, 8,
                         color::gold);
    const float x = rec.x + rec.width * v;
    DrawCircle(x, rec.y + rec.height / 2, rec.height * 0.72f, color::paper);
    if (hovered) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
    if (hovered && pointer_.down)
        return std::clamp((pointer_.pos.x - rec.x) / rec.width, 0.0f, 1.0f);
    return v;
}

bool Ui::textField(Rectangle rec, std::string& value, int id,
                   std::size_t maxChars) const {
    const bool hovered = inside(pointer_, rec);
    if (pointer_.pressed) focused_ = hovered ? id : -1;
    DrawRectangleRounded(rec, 0.12f, 8, Fade(color::paper, focused_ == id ? 0.18f : 0.10f));
    DrawRectangleRoundedLinesEx(rec, 0.12f, 8, 2,
                                focused_ == id ? color::cyan : color::muted);
    std::string shown = value;
    if (focused_ == id && (GetTime() - std::floor(GetTime())) < 0.5) shown += "|";
    const float tw = textWidth(font_, shown, 18);
    const float x = rec.x + 10 - std::max(0.0f, tw - rec.width + 20);
    drawText(font_, shown, {x, rec.y + rec.height / 2 - 10}, 18, color::paper);
    SetMouseCursor(hovered ? MOUSE_CURSOR_IBEAM : MOUSE_CURSOR_ARROW);

    if (focused_ != id) return false;
    bool changed = false;
    if (IsKeyPressed(KEY_BACKSPACE) && !value.empty()) {
        value.pop_back();
        changed = true;
    }
    int cp = 0;
    while ((cp = GetCharPressed()) != 0) {
        if (cp == '\n' || cp == '\r') {
            focused_ = -1;
            break;
        }
        if (value.size() < maxChars) {
            appendCodepoint(value, cp);
            changed = true;
        }
    }
    return changed;
}

}  // namespace rl
}  // namespace nepali
