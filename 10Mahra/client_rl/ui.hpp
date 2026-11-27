// client_rl/ui.hpp — #28: the one small widget layer (button / label / panel /
// checkbox / slider / text field). Reused by every scene; no raygui dependency.
#pragma once

#include <string>
#include <vector>

#include <raylib.h>

#include "input.hpp"

namespace nepali {
namespace rl {

struct FocusItem {
    std::string id;
    Rectangle rec{};
};

class Ui {
public:
    explicit Ui(Font font) : font_(font) {}

    // #6: `actions` drives arrow-key/gamepad focus; call endFrame() after the
    // whole scene has registered its widgets.
    void begin(const Pointer& p, const Actions& actions) {
        pointer_ = p;
        actions_ = actions;
        consumedNav_ = false;
        nextItems_.clear();
    }
    void endFrame();
    const Pointer& pointer() const { return pointer_; }
    const Actions& actions() const { return actions_; }
    Font font() const { return font_; }

    void panel(Rectangle rec, Color fill, Color border = BLANK) const;
    void label(Vector2 pos, const std::string& text, int size, Color tint,
               bool centered = false) const;
    void labelIn(Rectangle rec, const std::string& text, int size, Color tint) const;

    bool button(Rectangle rec, const std::string& text, bool enabled = true) const;
    bool checkBox(Rectangle rec, bool& value, const std::string& text) const;
    float slider(Rectangle rec, float value) const;
    bool textField(Rectangle rec, std::string& value, int id,
                   std::size_t maxChars = 20) const;

private:
    void registerFocus(const std::string& id, Rectangle rec) const;
    bool isFocused(const std::string& id) const;
    static std::string widgetId(const char* prefix, Rectangle rec);
    static float centerX(const FocusItem& item) { return item.rec.x + item.rec.width / 2; }
    static float centerY(const FocusItem& item) { return item.rec.y + item.rec.height / 2; }

    Font font_;
    Pointer pointer_;
    Actions actions_;
    std::vector<FocusItem> items_;                 // last completed frame
    mutable std::vector<FocusItem> nextItems_;     // widgets drawn this frame
    std::string focusId_;
    mutable bool consumedNav_ = false;             // a focused slider used the arrows
    // Mutable because widgets are const from a scene's point of view; the
    // focus id is shared between text fields in the same frame.
    mutable int focused_ = -1;
};

}  // namespace rl
}  // namespace nepali
