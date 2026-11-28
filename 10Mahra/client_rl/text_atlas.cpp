// client_rl/text_atlas.cpp — runtime side of the #38 text atlas.
#include "text_atlas.hpp"

#include <vector>

#include "text_atlas_data.hpp"

namespace nepali {
namespace rl {
namespace {

std::size_t utf8Len(const std::string& s, std::size_t i) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}

// Codepoint boundaries starting at `i`. The cap must cover the longest baked
// string (rules paragraphs are ~200 codepoints) or greedy matching can never
// see the whole sprite and falls back to unshaped glyphs (#9).
std::vector<std::size_t> boundaries(const std::string& s, std::size_t i) {
    std::vector<std::size_t> out{i};
    std::size_t p = i;
    for (int count = 0; count < 512 && p < s.size(); ++count) {
        p += utf8Len(s, p);
        out.push_back(p);
    }
    return out;
}

}  // namespace

bool TextAtlas::load() {
    if (loaded()) return true;
    if (!path_.empty()) {
        Image image = LoadImage(path_.c_str());
        if (image.data != nullptr) {
            texture_ = LoadTextureFromImage(image);
            UnloadImage(image);
            if (texture_.id != 0) return true;
        }
    }
#ifdef PLATFORM_ANDROID
    // Gradle packs client_rl/assets/ at the APK root, and access() cannot see
    // APK files; LoadImage() uses raylib's wrapped fopen() to read them.
    const char* candidates[] = {"text_atlas.png", "assets/text_atlas.png"};
#else
    const char* candidates[] = {
        "client_rl/assets/text_atlas.png",
        "../client_rl/assets/text_atlas.png",
        "assets/text_atlas.png",
        "text_atlas.png",
    };
#endif
    for (const char* path : candidates) {
#ifndef PLATFORM_ANDROID
        if (!FileExists(path)) continue;
#endif
        Image image = LoadImage(path);
        if (image.data == nullptr) continue;
        texture_ = LoadTextureFromImage(image);
        UnloadImage(image);
        if (texture_.id != 0) return true;
    }
    return false;
}

void TextAtlas::unload() {
    if (texture_.id != 0) UnloadTexture(texture_);
    texture_ = {};
}

float TextAtlas::measure(Font fallback, const std::string& text, float size) const {
    if (!loaded()) return MeasureTextEx(fallback, text.c_str(), size, 1).x;
    const float scale = size / static_cast<float>(kTextAtlasBaseSize);
    const auto& sprites = textAtlasSprites();
    float width = 0.0f;
    std::size_t i = 0;
    while (i < text.size()) {
        const auto bounds = boundaries(text, i);
        bool matched = false;
        for (int j = static_cast<int>(bounds.size()) - 2; j >= 0; --j) {
            const std::string piece = text.substr(i, bounds[j + 1] - i);
            auto it = sprites.find(piece);
            if (it == sprites.end()) continue;
            width += it->second.w * scale;
            i = bounds[j + 1];
            matched = true;
            break;
        }
        if (!matched) {
            const std::size_t n = utf8Len(text, i);
            const std::string piece = text.substr(i, n);
            width += MeasureTextEx(fallback, piece.c_str(), size, 1).x;
            i += n;
        }
    }
    return width;
}

void TextAtlas::draw(Font fallback, const std::string& text, Vector2 pos, float size,
                     Color tint, bool centered) const {
    if (!loaded()) {
        const float w = MeasureTextEx(fallback, text.c_str(), size, 1).x;
        DrawTextEx(fallback, text.c_str(), {pos.x - (centered ? w / 2 : 0), pos.y},
                   size, 1, tint);
        return;
    }
    const float scale = size / static_cast<float>(kTextAtlasBaseSize);
    const auto& sprites = textAtlasSprites();
    float x = pos.x - (centered ? measure(fallback, text, size) / 2.0f : 0.0f);
    std::size_t i = 0;
    while (i < text.size()) {
        const auto bounds = boundaries(text, i);
        bool matched = false;
        for (int j = static_cast<int>(bounds.size()) - 2; j >= 0; --j) {
            const std::string piece = text.substr(i, bounds[j + 1] - i);
            auto it = sprites.find(piece);
            if (it == sprites.end()) continue;
            const Sprite& s = it->second;
            DrawTexturePro(texture_, {static_cast<float>(s.x), static_cast<float>(s.y),
                                      static_cast<float>(s.w), static_cast<float>(s.h)},
                           {x, pos.y, s.w * scale, s.h * scale}, {0, 0}, 0, tint);
            x += s.w * scale;
            i = bounds[j + 1];
            matched = true;
            break;
        }
        if (!matched) {
            const std::size_t n = utf8Len(text, i);
            const std::string piece = text.substr(i, n);
            DrawTextEx(fallback, piece.c_str(), {x, pos.y}, size, 1, tint);
            x += MeasureTextEx(fallback, piece.c_str(), size, 1).x;
            i += n;
        }
    }
}

TextAtlas& textAtlas() {
    static TextAtlas instance;
    return instance;
}

void drawText(Font fallback, const std::string& text, Vector2 pos, float size,
              Color tint, bool centered) {
    textAtlas().draw(fallback, text, pos, size, tint, centered);
}

float textWidth(Font fallback, const std::string& text, float size) {
    return textAtlas().measure(fallback, text, size);
}

}  // namespace rl
}  // namespace nepali
