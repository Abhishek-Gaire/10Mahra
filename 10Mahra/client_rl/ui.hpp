// client_rl/ui.hpp — #28: the one small widget layer (button / label / panel /
// checkbox / slider / text field). Reused by every scene; no raygui dependency.
#pragma once

#include <string>

#include <raylib.h>

#include "input.hpp"

namespace nepali {
namespace rl {

class Ui {
public:
    explicit Ui(Font font) : font_(font) {}

    void begin(const Pointer& p) { pointer_ = p; }
    const Pointer& pointer() const { return pointer_; }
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
    Font font_;
    Pointer pointer_;
    // Mutable because widgets are const from a scene's point of view; the
    // focus id is shared between text fields in the same frame.
    mutable int focused_ = -1;
};

}  // namespace rl
}  // namespace nepali
