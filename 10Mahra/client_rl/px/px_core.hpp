// px_core.hpp — CPU rasteriser used to reproduce the HTML/CSS look in raylib.
// Everything is drawn once into a float RGBA canvas (premultiplied), uploaded
// as a Texture2D and cached; raylib then just blits textures every frame.
#pragma once
#include "raylib.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace px {

struct P { float r = 0, g = 0, b = 0, a = 0; };           // premultiplied RGBA
inline P rgb(uint32_t hex, float a = 1.f) {
    return { ((hex >> 16) & 255) / 255.f * a, ((hex >> 8) & 255) / 255.f * a, (hex & 255) / 255.f * a, a };
}
inline P lerp(P a, P b, float t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t }; }
inline P scale(P a, float k) { return { a.r * k, a.g * k, a.b * k, a.a * k }; }
inline float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

using Paint = std::function<P(float, float)>;            // pixel-centre coords relative to the box origin

struct Canvas {
    int w = 0, h = 0;
    std::vector<P> d;
    Canvas(int w_, int h_) : w(w_), h(h_), d((size_t)w_ * h_) {}
    P& at(int x, int y) { return d[(size_t)y * w + x]; }
    void over(int x, int y, P s, float cov = 1.f) {      // source-over, s premultiplied
        if (x < 0 || y < 0 || x >= w || y >= h || cov <= 0) return;
        P& t = at(x, y); s = scale(s, cov);
        float k = 1.f - s.a;
        t = { s.r + t.r * k, s.g + t.g * k, s.b + t.b * k, s.a + t.a * k };
    }
    Texture2D upload() const;                             // premult -> straight RGBA8 texture
    Image toImage() const;
};

// ---- gradients (CSS semantics; stops interpolate in premultiplied space) ----
struct Stop { P c; float pos; };                          // pos in px (linear) or fraction (radial -> see below)
Paint linearGradient(float cssDeg, float w, float h, std::vector<Stop> stops, bool posInPx = false);
Paint stripes(float cssDeg, float w, float h, P c1, float len1, P c2, float len2);   // repeating hard stops
Paint radialGradient(float cx, float cy, float rx, float ry, std::vector<Stop> stops);  // pos = fraction of radius
Paint solid(P c);
Paint stack(std::vector<Paint> topFirst);                 // CSS multiple backgrounds (first = top)

// ---- shapes ----
// These draw in canvas (raster) pixels. Callers that build a HiDPI canvas (such
// as makeCard() and boxTex()) multiply their design-space geometry by
// shapeScale() before calling; the texture is then drawn back at design size.
float rrCov(float px, float py, float x, float y, float w, float h, float r);     // AA coverage of a rounded rect
void fillRR(Canvas& c, float x, float y, float w, float h, float r, const Paint& p, float ox = 0, float oy = 0);
void ringRR(Canvas& c, float x, float y, float w, float h, float r, float bw, P col);   // inside border
void shadowRR(Canvas& c, float x, float y, float w, float h, float r, float dx, float dy, float blur, float spread, P col, bool inset,
              float clipX, float clipY, float clipW, float clipH, float clipR);
void fillEllipse(Canvas& c, float cx, float cy, float rx, float ry, P col);
void filterBrightnessSaturate(Canvas& c, float bright, float sat);
void blurAlpha(std::vector<float>& a, int w, int h, float sigma);

// ---- vector paths (SVG subset: M L H V C Q Z, absolute+relative) ----
struct Poly { std::vector<std::pair<float, float>> pts; };
std::vector<Poly> parsePath(const std::string& d);
std::vector<Poly> circlePoly(float cx, float cy, float r);
void fillPolys(Canvas& c, const std::vector<Poly>& polys, float a, float b, float cc, float d, float e, float f, P col, float opacity = 1.f);   // affine x' = a x + c y + e

// ---- text ----
// `width` is in design px. tex/ox/oy/asc/desc are in raster px: the texture was
// rasterised `scale` times larger than its on-screen design size (crisp text on HiDPI/fullscreen).
struct TextTex { Texture2D tex{}; float width = 0; int ox = 0, oy = 0; int asc = 0, desc = 0; float scale = 1.f; };
// raster: how much larger than design px text is rasterised (>= 1). device: real screen px per design px.
// Changing `raster` drops the texture caches, so call it from the frame loop (it is a no-op when unchanged).
// The same value is also the default shape/card raster scale (see shapeScale()).
void setRasterScale(float raster, float device);
// Multiplier used by CPU-rasterised shapes (makeCard, boxTex in px_ui). Callers
// build their canvas S times larger and draw it at 1/S so borders and card art
// stay crisp on HiDPI/fullscreen. Cache keys must include this value.
float shapeScale();
struct TextStyle { float size = 16; bool bold = false; float spacing = 0; bool serif = false; };
// Optional shaped-text provider (client #38 atlas). Return true to replace the
// unshaped stb_truetype raster for a string; used for Devanagari only.
using TextTexProvider = std::function<bool(const std::string&, float, bool, TextTex&)>;
void setTextTexProvider(TextTexProvider fn);
// Resolve a relative path under the asset directory configured by the UI.
std::string assetPath(const std::string& relative);
// dir must hold NotoSans-{Regular,Bold}, NotoSansDevanagari-{Regular,Bold}, NotoSansSymbols2-Regular, DejaVuSans{,-Bold}, DejaVuSerif-Bold (.ttf)
void initFonts(const std::string& dir, const std::string& serifTtf = "");
void textToCanvas(Canvas& c, const std::string& t, const TextStyle& s, float x, float baseline, P col);
Canvas rotate180(const Canvas& s);
void blit(Canvas& dst, const Canvas& src, int x, int y);
void blitRot(Canvas& dst, const Canvas& src, float cx, float cy, float deg, float opacity = 1.f);
TextTex& getText(const std::string& utf8, const TextStyle& s);
inline float textWidth(const std::string& t, const TextStyle& s) { return getText(t, s).width; }
void drawTextAt(const std::string& t, const TextStyle& s, float x, float baseline, Color tint);   // x = pen start
int lineAsc(const std::string& t, const TextStyle& s);    // rounded ascent for the faces used
int lineDesc(const std::string& t, const TextStyle& s);

// texture cache so each distinct look is rasterised once
Texture2D& cached(const std::string& key, const std::function<Canvas()>& make);
void clearCaches();
// Bump the cache's LRU clock (call once per rendered frame). Textures unused
// for many frames are evicted only when the byte budget is exceeded, so scene
// changes no longer force a full re-rasterisation of the new screen.
void tickFrame();
// Monotonic counter bumped whenever the shape cache is dropped (theme or
// raster-scale change). Screens warmed before a bump are cold again.
unsigned cacheGeneration();
// New rasterisations performed during the last frame (cleared by tickFrame()).
// Diagnostic for pre-warm/veil logic: a warm screen that still rasterises means
// its warm flag was wrong.
int lastFrameCacheMisses();
// Drop ALL cached canvas textures (cards, panels), keeping the text atlas
// textures. Only for theme/raster-scale changes, which change what every key means.
void clearShapeCaches();

} // namespace px
