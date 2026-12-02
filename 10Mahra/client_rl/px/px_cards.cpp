// px_cards.cpp — load supplied card PNGs into the CPU-rasterised card cache.
#include "px_cards.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace px {
namespace {

struct CardPixels {
    int w = 0;
    int h = 0;
    std::vector<Color> pixels;
};

std::string cardFilename(const CardLook& look) {
    if (look.back) return "back.png";
    const char* suit = look.suit == 'H' ? "hearts" :
                       look.suit == 'D' ? "diamonds" :
                       look.suit == 'C' ? "clubs" : "spades";
    return std::string(suit) + "_" + look.label + ".png";
}

std::string cardPath(const std::string& filename) {
    const std::string configured = assetPath("cards/" + filename);
#ifdef PLATFORM_ANDROID
    return configured;
#else
    if (FileExists(configured.c_str())) return configured;
    const std::string candidates[] = {
        "client_rl/assets/cards/" + filename,
        "../client_rl/assets/cards/" + filename,
        "assets/cards/" + filename,
        "cards/" + filename,
    };
    for (const std::string& path : candidates)
        if (FileExists(path.c_str())) return path;
    return configured;
#endif
}

const CardPixels* cardPixels(const std::string& filename) {
    static std::map<std::string, CardPixels> cache;
    auto found = cache.find(filename);
    if (found != cache.end()) return &found->second;

    const std::string path = cardPath(filename);
    Image image = LoadImage(path.c_str());
    if (image.data == nullptr) {
        TraceLog(LOG_WARNING, "Card art not found: %s", path.c_str());
        return nullptr;
    }

    CardPixels loaded;
    loaded.w = image.width;
    loaded.h = image.height;
    loaded.pixels.reserve(static_cast<std::size_t>(loaded.w) * loaded.h);
    for (int y = 0; y < loaded.h; ++y)
        for (int x = 0; x < loaded.w; ++x)
            loaded.pixels.push_back(GetImageColor(image, x, y));
    UnloadImage(image);
    return &cache.emplace(filename, std::move(loaded)).first->second;
}

P premultiplied(Color c) {
    const float a = c.a / 255.f;
    return { c.r / 255.f * a, c.g / 255.f * a, c.b / 255.f * a, a };
}

P sample(const CardPixels& image, float x, float y) {
    const float sx = std::clamp(x, 0.f, static_cast<float>(image.w - 1));
    const float sy = std::clamp(y, 0.f, static_cast<float>(image.h - 1));
    const int x0 = static_cast<int>(std::floor(sx));
    const int y0 = static_cast<int>(std::floor(sy));
    const int x1 = std::min(x0 + 1, image.w - 1);
    const int y1 = std::min(y0 + 1, image.h - 1);
    const float tx = sx - x0, ty = sy - y0;
    auto pixel = [&](int px, int py) {
        return premultiplied(image.pixels[static_cast<std::size_t>(py) * image.w + px]);
    };
    return lerp(lerp(pixel(x0, y0), pixel(x1, y0), tx),
                lerp(pixel(x0, y1), pixel(x1, y1), tx), ty);
}

} // namespace

std::string rankLabel(int rank) {
    return rank == 14 ? "A" : rank == 13 ? "K" : rank == 12 ? "Q" :
           rank == 11 ? "J" : std::to_string(rank);
}

int cardPad(const CardLook& look) {
    float margin = 6;
    for (const auto& shadow : look.outer)
        margin = std::max(margin, std::fabs(shadow.dx) + std::fabs(shadow.dy) +
                                  shadow.blur * 1.5f + shadow.spread + 3);
    return static_cast<int>(std::ceil(margin));
}

Canvas makeCard(const CardLook& look) {
    const float rasterScale = shapeScale();
    CardLook scaled = look;
    scaled.w *= rasterScale;
    scaled.h *= rasterScale;
    for (auto& shadow : scaled.outer) {
        shadow.dx *= rasterScale;
        shadow.dy *= rasterScale;
        shadow.blur *= rasterScale;
        shadow.spread *= rasterScale;
    }

    const int pad = cardPad(scaled);
    const int imageW = std::max(1, static_cast<int>(std::ceil(scaled.w)));
    const int imageH = std::max(1, static_cast<int>(std::ceil(scaled.h)));
    Canvas canvas(imageW + 2 * pad, imageH + 2 * pad);
    const float x = static_cast<float>(pad), y = static_cast<float>(pad);
    for (int i = static_cast<int>(scaled.outer.size()) - 1; i >= 0; --i) {
        const auto& shadow = scaled.outer[static_cast<std::size_t>(i)];
        shadowRR(canvas, x, y, scaled.w, scaled.h, scaled.radius * rasterScale,
                 shadow.dx, shadow.dy, shadow.blur, shadow.spread, shadow.col,
                 false, x, y, scaled.w, scaled.h, scaled.radius * rasterScale);
    }

    if (const CardPixels* art = cardPixels(cardFilename(look))) {
        for (int py = 0; py < imageH; ++py) {
            const float sourceY = (py + .5f) * art->h / imageH - .5f;
            for (int px = 0; px < imageW; ++px) {
                const float sourceX = (px + .5f) * art->w / imageW - .5f;
                canvas.over(pad + px, pad + py, sample(*art, sourceX, sourceY));
            }
        }
    } else {
        const P fill = scaled.back ? rgb(0x681b2a) : rgb(0xf5eee0);
        fillRR(canvas, x, y, scaled.w, scaled.h, scaled.radius * rasterScale, solid(fill));
        ringRR(canvas, x, y, scaled.w, scaled.h, scaled.radius * rasterScale,
               rasterScale, rgb(0xd4a843));
    }
    return canvas;
}

} // namespace px
