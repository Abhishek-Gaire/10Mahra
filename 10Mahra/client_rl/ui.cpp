// client_rl/ui.cpp — a tiny reusable widget layer for the raylib client.
#include "ui.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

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

std::string Ui::widgetId(const char* prefix, Rectangle rec) {
    return std::string(prefix) + ":" + std::to_string(static_cast<int>(rec.x)) + ":" +
           std::to_string(static_cast<int>(rec.y));
}

void Ui::registerFocus(const std::string& id, Rectangle rec) const {
    nextItems_.push_back({id, rec});
}

bool Ui::isFocused(const std::string& id) const {
    return !focusId_.empty() && focusId_ == id;
}

void drawFocusRing(Rectangle rec) {
    DrawRectangleRoundedLinesEx({rec.x - 4, rec.y - 4, rec.width + 8, rec.height + 8},
                                0.18f, 8, 2, color::cyan);
}

void Ui::endFrame() {
    if (nextItems_.empty()) {
        items_.clear();
        return;
    }
    const std::size_t n = nextItems_.size();
    std::size_t index = 0;
    bool found = false;
    for (std::size_t i = 0; i < n; ++i) {
        if (nextItems_[i].id == focusId_) {
            index = i;
            found = true;
            break;
        }
    }
    if (!found) {
        focusId_ = nextItems_.front().id;
    } else if (!consumedNav_) {
        const bool horizontal = actions_.left || actions_.right;
        const bool positive = actions_.right || actions_.down;
        if (horizontal || positive) {  // any navigation press
            const FocusItem& current = nextItems_[index];
            const float cx = centerX(current);
            const float cy = centerY(current);
            int best = -1;
            float bestScore = std::numeric_limits<float>::max();
            for (std::size_t i = 0; i < n; ++i) {
                if (i == index) continue;
                const float dx = centerX(nextItems_[i]) - cx;
                const float dy = centerY(nextItems_[i]) - cy;
                if (horizontal) {
                    if ((positive && dx <= 0) || (!positive && dx >= 0)) continue;
                } else {
                    if ((positive && dy <= 0) || (!positive && dy >= 0)) continue;
                }
                const float score = horizontal ? std::abs(dx) + std::abs(dy) * 2.0f
                                               : std::abs(dy) + std::abs(dx) * 2.0f;
                if (score < bestScore) {
                    bestScore = score;
                    best = static_cast<int>(i);
                }
            }
            if (best < 0)  // nothing in that direction: wrap around
                best = static_cast<int>((index + (positive ? 1 : n - 1)) % n);
            focusId_ = nextItems_[static_cast<std::size_t>(best)].id;
        }
    }
    items_ = nextItems_;
}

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
    const std::string id = widgetId("b", rec);
    registerFocus(id, rec);
    const bool focused = isFocused(id);
    const bool hovered = enabled && inside(pointer_, rec);
    const Color base = !enabled ? Fade(color::muted, 0.35f)
                      : hovered ? Fade(color::gold, 0.95f) : color::panelLight;
    DrawRectangleRounded(rec, 0.18f, 8, base);
    DrawRectangleRoundedLinesEx(rec, 0.18f, 8, 2,
                                enabled ? color::gold : Fade(color::muted, 0.4f));
    labelIn(rec, text, 20, enabled ? (hovered ? color::ink : color::gold)
                                   : color::muted);
    if (focused && enabled) drawFocusRing(rec);
    SetMouseCursor(hovered ? MOUSE_CURSOR_POINTING_HAND : MOUSE_CURSOR_ARROW);
    return enabled && ((hovered && pointer_.pressed) || (focused && actions_.confirm));
}

bool Ui::checkBox(Rectangle rec, bool& value, const std::string& text) const {
    const std::string id = widgetId("c", rec);
    registerFocus(id, rec);
    const bool focused = isFocused(id);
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
          hovered || focused ? color::paper : color::muted);
    if (focused) drawFocusRing(rec);
    SetMouseCursor(hovered ? MOUSE_CURSOR_POINTING_HAND : MOUSE_CURSOR_ARROW);
    if ((hovered && pointer_.pressed) || (focused && actions_.confirm)) {
        value = !value;
        return true;
    }
    return false;
}

float Ui::slider(Rectangle rec, float value) const {
    const std::string id = widgetId("s", rec);
    registerFocus(id, rec);
    const bool focused = isFocused(id);
    const bool hovered = inside(pointer_, rec);
    float v = std::clamp(value, 0.0f, 1.0f);
    // A focused slider uses left/right itself instead of moving focus (#6).
    if (focused && (actions_.left || actions_.right)) {
        v = std::clamp(v + (actions_.right ? 0.05f : -0.05f), 0.0f, 1.0f);
        consumedNav_ = true;
    }
    DrawRectangleRounded(rec, 0.5f, 8, Fade(color::paper, 0.16f));
    DrawRectangleRounded({rec.x, rec.y, rec.width * v, rec.height}, 0.5f, 8,
                         color::gold);
    const float x = rec.x + rec.width * v;
    DrawCircle(x, rec.y + rec.height / 2, rec.height * 0.72f, color::paper);
    if (focused) drawFocusRing(rec);
    if (hovered) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
    if (hovered && pointer_.down)
        return std::clamp((pointer_.pos.x - rec.x) / rec.width, 0.0f, 1.0f);
    return v;
}

bool Ui::textField(Rectangle rec, std::string& value, int id,
                   std::size_t maxChars) const {
    const std::string focusKey = widgetId("t", rec);
    registerFocus(focusKey, rec);
    const bool keyboardFocused = isFocused(focusKey);
    const bool hovered = inside(pointer_, rec);
    if (keyboardFocused) focused_ = id;  // arrows can reach a name field
    if (pointer_.pressed) focused_ = hovered ? id : -1;
    DrawRectangleRounded(rec, 0.12f, 8, Fade(color::paper, focused_ == id ? 0.18f : 0.10f));
    DrawRectangleRoundedLinesEx(rec, 0.12f, 8, 2,
                                focused_ == id ? color::cyan : color::muted);
    if (keyboardFocused) drawFocusRing(rec);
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
