// client_rl/px_text_bridge.cpp — see px_text_bridge.hpp.
#include "px_text_bridge.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include <raylib.h>

#include "px/px_core.hpp"
#include "text_atlas.hpp"
#include "text_atlas_data.hpp"

namespace nepali {
namespace rl {
namespace {

struct AtlasImage {
    Image image{};
    bool tried = false;
    bool ok() const { return image.data != nullptr &&
                             image.format == PIXELFORMAT_UNCOMPRESSED_R8G8B8A8; }
    const unsigned char* pixels() const {
        return static_cast<const unsigned char*>(image.data);
    }
};

AtlasImage& atlas() {
    static AtlasImage a;
    if (a.tried) return a;
    a.tried = true;
    if (!textAtlas().path().empty()) {
        a.image = LoadImage(textAtlas().path().c_str());
        if (a.image.data != nullptr) return a;
    }
#ifdef PLATFORM_ANDROID
    const char* candidates[] = {"text_atlas.png", "assets/text_atlas.png"};
#else
    const char* candidates[] = {
        "client_rl/assets/text_atlas.png", "../client_rl/assets/text_atlas.png",
        "assets/text_atlas.png", "text_atlas.png"};
#endif
    for (const char* path : candidates) {
#ifndef PLATFORM_ANDROID
        if (!FileExists(path)) continue;
#endif
        a.image = LoadImage(path);
        if (a.image.data != nullptr) break;
    }
    return a;
}

std::size_t utf8Len(const std::string& s, std::size_t i) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}

bool hasDevanagari(const std::string& s) {
    for (std::size_t i = 0; i < s.size();) {
        const std::size_t n = utf8Len(s, i);
        if (n == 3) {
            const unsigned char* p = reinterpret_cast<const unsigned char*>(s.data() + i);
            const int cp = (p[0] & 15) << 12 | (p[1] & 63) << 6 | (p[2] & 63);
            if (cp >= 0x0900 && cp <= 0x097F) return true;
        }
        i += n;
    }
    return false;
}

bool shapedText(const std::string& text, float size, bool /*bold*/, px::TextTex& out) {
    if (!hasDevanagari(text)) return false;  // keep stb's pixel-exact Latin
    AtlasImage& a = atlas();
    if (!a.ok()) return false;

    const auto& sprites = textAtlasSprites();
    const float scale = size / static_cast<float>(kTextAtlasBaseSize);
    std::vector<std::pair<std::string, Sprite>> pieces;
    std::size_t i = 0;
    while (i < text.size()) {
        std::vector<std::size_t> bounds{i};
        std::size_t p = i;
        // Must reach the whole baked string (#9's long rules paragraphs are
        // ~200 codepoints), otherwise longest-match never sees the sprite.
        for (int count = 0; count < 512 && p < text.size(); ++count) {
            p += utf8Len(text, p);
            bounds.push_back(p);
        }
        bool matched = false;
        for (int j = static_cast<int>(bounds.size()) - 2; j >= 0; --j) {
            const std::string piece = text.substr(i, bounds[j + 1] - i);
            auto it = sprites.find(piece);
            if (it == sprites.end()) continue;
            pieces.push_back({piece, it->second});
            i = bounds[j + 1];
            matched = true;
            break;
        }
        if (!matched) i += utf8Len(text, i);  // unknown glyph: leave transparent
    }
    if (pieces.empty()) return false;

    float width = 0;
    for (const auto& piece : pieces) width += piece.second.w * scale;
    const int asc = static_cast<int>(std::lround(40.0f * scale));
    const int desc = static_cast<int>(std::lround(8.0f * scale));
    const int ox = 2, oy = asc + 2;
    const int W = static_cast<int>(std::ceil(width)) + 2 * ox + 2;
    const int H = asc + desc + 6;
    px::Canvas cv(W, H);

    float pen = 0;
    for (const auto& piece : pieces) {
        const Sprite& s = piece.second;
        const int sw = static_cast<int>(std::ceil(s.w * scale));
        const int sh = static_cast<int>(std::ceil(s.h * scale));
        for (int y = 0; y < sh; ++y) for (int x = 0; x < sw; ++x) {
            // Box filter: average every source pixel this destination pixel
            // covers (premultiplied). Nearest-neighbour sampling skipped ~3 of
            // 4 source pixels at small sizes and shredded thin strokes.
            const int sx0 = s.x + static_cast<int>(std::floor(x / scale));
            const int sy0 = s.y + static_cast<int>(std::floor(y / scale));
            const int sx1 = std::max(sx0 + 1, s.x + static_cast<int>(std::floor((x + 1) / scale)));
            const int sy1 = std::max(sy0 + 1, s.y + static_cast<int>(std::floor((y + 1) / scale)));
            float r = 0, g = 0, b = 0, al = 0; int n = 0;
            for (int yy = sy0; yy < sy1; ++yy) for (int xx = sx0; xx < sx1; ++xx) {
                if (xx < 0 || yy < 0 || xx >= a.image.width || yy >= a.image.height) continue;
                const unsigned char* src = a.pixels() + (yy * a.image.width + xx) * 4;
                const float pa = src[3] / 255.0f;
                r += src[0] / 255.0f * pa; g += src[1] / 255.0f * pa;
                b += src[2] / 255.0f * pa; al += pa; ++n;
            }
            if (n == 0 || al <= 0) continue;
            const float inv = 1.0f / static_cast<float>(n);
            cv.over(ox + static_cast<int>(pen) + x, y, {r * inv, g * inv, b * inv, al * inv});
        }
        pen += s.w * scale;
    }

    out = px::TextTex{};
    out.tex = cv.upload();
    out.width = pen;
    out.ox = ox;
    out.oy = oy;
    out.asc = asc;
    out.desc = desc;
    return true;
}

}  // namespace

void installPxTextAtlas() {
    px::setTextTexProvider(shapedText);
}

}  // namespace rl
}  // namespace nepali