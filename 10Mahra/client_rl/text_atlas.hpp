// client_rl/text_atlas.hpp — #38: shaped-text rendering from a baked atlas.
//
// The atlas is produced offline by tools/gen_text_atlas.py (Pillow + RAQM /
// HarfBuzz), so the client never shapes Devanagari itself. drawText() greedily
// matches the longest baked string at each position and falls back to the
// raylib font for anything not in the sheet (all ASCII is baked in).
#pragma once

#include <string>
#include <unordered_map>
#include <utility>

#include <raylib.h>

namespace nepali {
namespace rl {

struct Sprite {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

using SpriteMap = std::unordered_map<std::string, Sprite>;

class TextAtlas {
public:
    // Optional explicit path (--atlas), then a few conventional locations.
    void setPath(std::string path) { path_ = std::move(path); }
    bool load();
    bool loaded() const { return texture_.id != 0; }
    const std::string& path() const { return path_; }
    void unload();

    void draw(Font fallback, const std::string& text, Vector2 pos, float size,
              Color tint, bool centered = false) const;
    float measure(Font fallback, const std::string& text, float size) const;

private:
    Texture2D texture_{};
    std::string path_;
};

TextAtlas& textAtlas();  // process-wide atlas, loaded once at startup

void drawText(Font fallback, const std::string& text, Vector2 pos, float size,
              Color tint, bool centered = false);
float textWidth(Font fallback, const std::string& text, float size);

}  // namespace rl
}  // namespace nepali
