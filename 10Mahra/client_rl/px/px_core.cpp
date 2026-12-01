#include "px_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <map>
#include <utility>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

namespace px {

// ───────────────────────────── canvas → texture ─────────────────────────────
Image Canvas::toImage() const {
    Image img{}; img.width = w; img.height = h; img.mipmaps = 1; img.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    uint8_t* px_ = (uint8_t*)MemAlloc((unsigned)(w * h * 4));
    for (int i = 0; i < w * h; ++i) {
        const P& s = d[i]; float a = clamp01(s.a);
        float r = a > 1e-5f ? s.r / a : 0, g = a > 1e-5f ? s.g / a : 0, b = a > 1e-5f ? s.b / a : 0;
        px_[i * 4 + 0] = (uint8_t)std::lround(clamp01(r) * 255.f);
        px_[i * 4 + 1] = (uint8_t)std::lround(clamp01(g) * 255.f);
        px_[i * 4 + 2] = (uint8_t)std::lround(clamp01(b) * 255.f);
        px_[i * 4 + 3] = (uint8_t)std::lround(a * 255.f);
    }
    img.data = px_;
    return img;
}
Texture2D Canvas::upload() const {
    Image img = toImage();
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
    return t;
}

// ───────────────────────────── gradients ─────────────────────────────
static P evalStops(const std::vector<Stop>& s, float t) {
    if (t <= s.front().pos) return s.front().c;
    for (size_t i = 1; i < s.size(); ++i) {
        if (t < s[i].pos) {
            float span = s[i].pos - s[i - 1].pos;
            return span <= 0 ? s[i].c : lerp(s[i - 1].c, s[i].c, (t - s[i - 1].pos) / span);
        }
    }
    return s.back().c;
}
Paint linearGradient(float deg, float w, float h, std::vector<Stop> stops, bool posInPx) {
    const float rad = deg * 3.14159265f / 180.f, dx = std::sin(rad), dy = -std::cos(rad);
    const float L = std::fabs(w * dx) + std::fabs(h * dy);
    if (!posInPx) for (auto& s : stops) s.pos *= L;
    return [=](float x, float y) { return evalStops(stops, (x - w / 2) * dx + (y - h / 2) * dy + L / 2); };
}
Paint stripes(float deg, float w, float h, P c1, float len1, P c2, float len2) {
    const float rad = deg * 3.14159265f / 180.f, dx = std::sin(rad), dy = -std::cos(rad);
    const float L = std::fabs(w * dx) + std::fabs(h * dy), per = len1 + len2;
    return [=](float x, float y) {
        float t = (x - w / 2) * dx + (y - h / 2) * dy + L / 2;
        t -= per * std::floor(t / per);
        return t < len1 ? c1 : c2;
    };
}
Paint radialGradient(float cx, float cy, float rx, float ry, std::vector<Stop> stops) {
    return [=](float x, float y) {
        float u = (x - cx) / rx, v = (y - cy) / ry;
        return evalStops(stops, std::sqrt(u * u + v * v));
    };
}
Paint solid(P c) { return [=](float, float) { return c; }; }
Paint stack(std::vector<Paint> tf) {
    return [=](float x, float y) {
        P out{};
        for (int i = (int)tf.size() - 1; i >= 0; --i) { P s = tf[i](x, y); float k = 1.f - s.a; out = { s.r + out.r * k, s.g + out.g * k, s.b + out.b * k, s.a + out.a * k }; }
        return out;
    };
}

// ───────────────────────────── rounded rects ─────────────────────────────
float rrCov(float px_, float py, float x, float y, float w, float h, float r) {
    r = std::min(r, std::min(w, h) / 2.f); if (r < 0) r = 0;
    float qx = std::fabs(px_ - (x + w / 2)) - (w / 2 - r), qy = std::fabs(py - (y + h / 2)) - (h / 2 - r);
    float sd = std::hypot(std::max(qx, 0.f), std::max(qy, 0.f)) + std::min(std::max(qx, qy), 0.f) - r;
    return clamp01(0.5f - sd);
}
void fillRR(Canvas& c, float x, float y, float w, float h, float r, const Paint& p, float ox, float oy) {
    int x0 = std::max(0, (int)std::floor(x) - 1), y0 = std::max(0, (int)std::floor(y) - 1);
    int x1 = std::min(c.w, (int)std::ceil(x + w) + 1), y1 = std::min(c.h, (int)std::ceil(y + h) + 1);
    for (int j = y0; j < y1; ++j) for (int i = x0; i < x1; ++i) {
        float cv = rrCov(i + .5f, j + .5f, x, y, w, h, r);
        if (cv > 0) c.over(i, j, p(i + .5f - (x + ox), j + .5f - (y + oy)), cv);
    }
}
void ringRR(Canvas& c, float x, float y, float w, float h, float r, float bw, P col) {
    int x0 = std::max(0, (int)std::floor(x) - 1), y0 = std::max(0, (int)std::floor(y) - 1);
    int x1 = std::min(c.w, (int)std::ceil(x + w) + 1), y1 = std::min(c.h, (int)std::ceil(y + h) + 1);
    for (int j = y0; j < y1; ++j) for (int i = x0; i < x1; ++i) {
        float o = rrCov(i + .5f, j + .5f, x, y, w, h, r);
        float in = rrCov(i + .5f, j + .5f, x + bw, y + bw, w - 2 * bw, h - 2 * bw, std::max(0.f, r - bw));
        c.over(i, j, col, clamp01(o - in));
    }
}
void fillEllipse(Canvas& c, float cx, float cy, float rx, float ry, P col) {
    for (int j = std::max(0, (int)(cy - ry) - 1); j < std::min(c.h, (int)(cy + ry) + 2); ++j)
        for (int i = std::max(0, (int)(cx - rx) - 1); i < std::min(c.w, (int)(cx + rx) + 2); ++i) {
            float u = (i + .5f - cx) / rx, v = (j + .5f - cy) / ry;
            float d = (std::sqrt(u * u + v * v) - 1.f) * std::min(rx, ry);
            c.over(i, j, col, clamp01(0.5f - d));
        }
}

// ───────────────────────────── blur / shadows ─────────────────────────────
static void boxBlurH(const std::vector<float>& s, std::vector<float>& t, int w, int h, int r, bool clampEdge) {
    const float inv = 1.f / (2 * r + 1);
    for (int j = 0; j < h; ++j) {
        const float* row = &s[(size_t)j * w]; float* o = &t[(size_t)j * w];
        auto at = [&](int i) { return (i < 0 || i >= w) ? (clampEdge ? row[std::clamp(i, 0, w - 1)] : 0.f) : row[i]; };
        float acc = 0; for (int i = -r; i <= r; ++i) acc += at(i);
        for (int i = 0; i < w; ++i) { o[i] = acc * inv; acc += at(i + r + 1) - at(i - r); }
    }
}
static void transpose(const std::vector<float>& s, std::vector<float>& t, int w, int h) {
    for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i) t[(size_t)i * h + j] = s[(size_t)j * w + i];
}
static void blurImpl(std::vector<float>& a, int w, int h, float sigma, bool clampEdge) {
    if (sigma < 0.3f) return;
    // three box passes approximating a gaussian ("boxes for gauss")
    const int n = 3; float wi = std::sqrt(12.f * sigma * sigma / n + 1);
    int wl = (int)std::floor(wi); if (wl % 2 == 0) --wl;
    int wu = wl + 2;
    float mi = (12 * sigma * sigma - n * wl * wl - 4 * n * wl - 3 * n) / (-4.f * wl - 4);
    std::vector<float> tmp(a.size());
    for (int pass = 0; pass < n; ++pass) {
        int r = ((pass < std::lround(mi)) ? wl : wu) / 2;
        boxBlurH(a, tmp, w, h, r, clampEdge); transpose(tmp, a, w, h);
        boxBlurH(a, tmp, h, w, r, clampEdge); transpose(tmp, a, h, w);
    }
}
void blurAlpha(std::vector<float>& a, int w, int h, float sigma) { blurImpl(a, w, h, sigma, false); }

void shadowRR(Canvas& c, float x, float y, float w, float h, float r, float dx, float dy, float blur, float spread, P col, bool inset,
              float cx, float cy, float cw, float ch, float cr) {
    // CSS: an inset shadow's shape (and spread) is measured from the padding box, which is the clip box here.
    if (inset) { x = cx; y = cy; w = cw; h = ch; r = cr; }
    // mask is built on a padded canvas so blur edges are exact (matters for inset shadows at canvas borders)
    const int pad = (int)std::ceil(blur * 1.5f) + 2, W = c.w + 2 * pad, H = c.h + 2 * pad;
    std::vector<float> m((size_t)W * H);
    for (int j = 0; j < H; ++j) for (int i = 0; i < W; ++i) {
        float px_ = i - pad + .5f, py = j - pad + .5f;
        float cv = inset ? 1.f - rrCov(px_, py, x + dx + spread, y + dy + spread, w - 2 * spread, h - 2 * spread, std::max(0.f, r - spread))
                         : rrCov(px_, py, x + dx - spread, y + dy - spread, w + 2 * spread, h + 2 * spread, r > 0 ? r + spread : 0);
        m[(size_t)j * W + i] = cv;
    }
    blurImpl(m, W, H, blur / 2.f, false);
    for (int j = 0; j < c.h; ++j) for (int i = 0; i < c.w; ++i) {
        float clip = rrCov(i + .5f, j + .5f, cx, cy, cw, ch, cr);
        float k = inset ? clip : 1.f - clip;
        c.over(i, j, col, m[(size_t)(j + pad) * W + (i + pad)] * k);
    }
}
void filterBrightnessSaturate(Canvas& c, float b, float s) {
    for (auto& p : c.d) {
        if (p.a <= 0) continue;
        float r = p.r / p.a * b, g = p.g / p.a * b, bl = p.b / p.a * b;
        float R = (0.213f + 0.787f * s) * r + (0.715f - 0.715f * s) * g + (0.072f - 0.072f * s) * bl;
        float G = (0.213f - 0.213f * s) * r + (0.715f + 0.285f * s) * g + (0.072f - 0.072f * s) * bl;
        float B = (0.213f - 0.213f * s) * r + (0.715f - 0.715f * s) * g + (0.072f + 0.928f * s) * bl;
        p = { clamp01(R) * p.a, clamp01(G) * p.a, clamp01(B) * p.a, p.a };
    }
}

// ───────────────────────────── vector paths ─────────────────────────────
std::vector<Poly> parsePath(const std::string& d) {
    std::vector<Poly> out; Poly cur; float x = 0, y = 0, sx = 0, sy = 0; size_t i = 0; char cmd = 0;
    auto num = [&](float& v) {
        while (i < d.size() && (d[i] == ' ' || d[i] == ',')) ++i;
        if (i >= d.size()) return false;
        char* e; v = std::strtof(d.c_str() + i, &e); if (e == d.c_str() + i) return false; i = e - d.c_str(); return true; };
    auto flush = [&]() { if (cur.pts.size() > 1) out.push_back(cur); cur = Poly{}; };
    while (i < d.size()) {
        while (i < d.size() && (d[i] == ' ' || d[i] == ',')) ++i;
        if (i >= d.size()) break;
        if (std::isalpha((unsigned char)d[i])) cmd = d[i++];
        bool rel = std::islower((unsigned char)cmd); char C = (char)std::toupper(cmd); float a, b, c1, c2, e, f;
        if (C == 'Z') { if (!cur.pts.empty()) cur.pts.push_back({ sx, sy }); flush(); x = sx; y = sy; continue; }
        if (C == 'M') { if (!num(a) || !num(b)) break; flush(); x = rel ? x + a : a; y = rel ? y + b : b; sx = x; sy = y; cur.pts.push_back({ x, y }); cmd = rel ? 'l' : 'L'; }
        else if (C == 'L') { if (!num(a) || !num(b)) break; x = rel ? x + a : a; y = rel ? y + b : b; cur.pts.push_back({ x, y }); }
        else if (C == 'H') { if (!num(a)) break; x = rel ? x + a : a; cur.pts.push_back({ x, y }); }
        else if (C == 'V') { if (!num(a)) break; y = rel ? y + a : a; cur.pts.push_back({ x, y }); }
        else if (C == 'C') { if (!num(a) || !num(b) || !num(c1) || !num(c2) || !num(e) || !num(f)) break;
            if (rel) { a += x; b += y; c1 += x; c2 += y; e += x; f += y; }
            for (int k = 1; k <= 24; ++k) { float t = k / 24.f, u = 1 - t;
                cur.pts.push_back({ u*u*u*x + 3*u*u*t*a + 3*u*t*t*c1 + t*t*t*e, u*u*u*y + 3*u*u*t*b + 3*u*t*t*c2 + t*t*t*f }); }
            x = e; y = f; }
        else if (C == 'Q') { if (!num(a) || !num(b) || !num(c1) || !num(c2)) break;
            if (rel) { a += x; b += y; c1 += x; c2 += y; }
            for (int k = 1; k <= 16; ++k) { float t = k / 16.f, u = 1 - t; cur.pts.push_back({ u*u*x + 2*u*t*a + t*t*c1, u*u*y + 2*u*t*b + t*t*c2 }); }
            x = c1; y = c2; }
        else break;
    }
    flush(); return out;
}
std::vector<Poly> circlePoly(float cx, float cy, float r) {
    Poly p; for (int k = 0; k <= 64; ++k) { float t = k / 64.f * 6.2831853f; p.pts.push_back({ cx + r * std::cos(t), cy + r * std::sin(t) }); }
    return { p };
}
void fillPolys(Canvas& c, const std::vector<Poly>& polys, float A, float B, float Cc, float D, float E, float F, P col, float opacity) {
    // affine: x' = A x + Cc y + E ; y' = B x + D y + F. Non-zero winding, 8 sub-scanlines, exact x coverage.
    struct Edge { float x0, y0, x1, y1; int dir; };
    std::vector<Edge> edges; float minY = 1e9f, maxY = -1e9f;
    for (auto& p : polys) {
        size_t n = p.pts.size(); if (n < 2) continue;
        for (size_t k = 0; k < n; ++k) {
            auto a = p.pts[k], b = p.pts[(k + 1) % n];
            float ax = A * a.first + Cc * a.second + E, ay = B * a.first + D * a.second + F;
            float bx = A * b.first + Cc * b.second + E, by = B * b.first + D * b.second + F;
            if (ay == by) continue;
            minY = std::min({ minY, ay, by }); maxY = std::max({ maxY, ay, by });
            if (ay < by) edges.push_back({ ax, ay, bx, by, 1 }); else edges.push_back({ bx, by, ax, ay, -1 });
        }
    }
    if (edges.empty()) return;
    const int SS = 8; int y0 = std::max(0, (int)std::floor(minY)), y1 = std::min(c.h - 1, (int)std::ceil(maxY));
    std::vector<float> cov(c.w);
    for (int y = y0; y <= y1; ++y) {
        std::fill(cov.begin(), cov.end(), 0.f);
        for (int s = 0; s < SS; ++s) {
            float sy = y + (s + .5f) / SS; std::vector<std::pair<float, int>> xs;
            for (auto& e : edges) if (sy >= e.y0 && sy < e.y1) xs.push_back({ e.x0 + (sy - e.y0) / (e.y1 - e.y0) * (e.x1 - e.x0), e.dir });
            std::sort(xs.begin(), xs.end()); int wnd = 0;
            for (size_t k = 0; k + 1 < xs.size(); ++k) {
                wnd += xs[k].second;
                if (wnd != 0) {
                    float xa = xs[k].first, xb = xs[k + 1].first;
                    for (int px_ = std::max(0, (int)std::floor(xa)); px_ <= std::min(c.w - 1, (int)std::floor(xb)); ++px_)
                        cov[px_] += std::max(0.f, std::min(xb, px_ + 1.f) - std::max(xa, (float)px_)) / SS;
                }
            }
        }
        for (int x = 0; x < c.w; ++x) if (cov[x] > 0) c.over(x, y, col, clamp01(cov[x]) * opacity);
    }
}

// ───────────────────────────── fonts & text ─────────────────────────────
namespace {
struct Face { std::vector<uint8_t> data; stbtt_fontinfo info{}; int asc = 0, desc = 0, gap = 0; float upm = 1000; bool ok = false; };
std::vector<Face> g_faces;       // 0 SansR 1 SansB 2 DevaR 3 DevaB 4 Sym 5 DejaR 6 DejaB 7 SerifB
std::map<std::string, TextTex> g_text;
float g_rasterScale = 1.f;   // text raster scale (see setRasterScale)
float g_shapeScale = 1.f;    // card/box raster scale (mirrors g_rasterScale)
float g_deviceScale = 1.f;   // screen px per design px
struct TexEntry { Texture2D tex{}; std::size_t bytes = 0; unsigned used = 0; };
std::map<std::string, TexEntry> g_tex;
std::size_t g_texBytes = 0;  // resident uploaded bytes (LRU budget, see cached())
unsigned g_pxFrame = 0;      // bumped by tickFrame(); g_tex last-use stamps
unsigned g_cacheGen = 0;     // bumped by clearShapeCaches() (see cacheGeneration())
int g_frameMisses = 0;       // rasterisations so far this frame (see cached())
int g_lastFrameMisses = 0;   // rasterisations during the previous frame

// The distinct widget/card keys are few and stable, so the cache normally
// plateaus well below this. The budget guards pathological layouts.
constexpr std::size_t kTexBudget = 160u * 1024 * 1024;

bool loadFace(Face& f, const std::string& path) {
    // fopen(), not std::ifstream: raylib's Android build wraps fopen to read
    // APK assets, while ifstream's open() bypasses the wrapper and leaves every
    // face uninitialised (shape() then dereferences a null font). Desktop reads
    // the same files from disk.
    FILE* in = std::fopen(path.c_str(), "rb");
    if (!in) { std::fprintf(stderr, "px: missing font %s\n", path.c_str()); return false; }
    f.data.clear();
    unsigned char buf[8192];
    std::size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, in)) > 0)
        f.data.insert(f.data.end(), buf, buf + n);
    std::fclose(in);
    if (f.data.empty()) return false;
    if (!stbtt_InitFont(&f.info, f.data.data(), stbtt_GetFontOffsetForIndex(f.data.data(), 0))) return false;
    stbtt_GetFontVMetrics(&f.info, &f.asc, &f.desc, &f.gap);
    f.upm = 1.f / stbtt_ScaleForMappingEmToPixels(&f.info, 1.f); f.ok = true; return true;
}
std::vector<int> chain(const TextStyle& s) {
    if (s.serif) return { 7, 1, 3, 4, 6 };
    return s.bold ? std::vector<int>{ 1, 3, 4, 6 } : std::vector<int>{ 0, 2, 4, 5 };
}
std::vector<uint32_t> decode(const std::string& t) {
    std::vector<uint32_t> o; for (size_t i = 0; i < t.size();) {
        unsigned char c = t[i]; uint32_t cp; int n;
        if (c < 0x80) { cp = c; n = 1; } else if ((c >> 5) == 6) { cp = c & 31; n = 2; } else if ((c >> 4) == 14) { cp = c & 15; n = 3; } else { cp = c & 7; n = 4; }
        for (int k = 1; k < n && i + k < t.size(); ++k) cp = (cp << 6) | (t[i + k] & 63);
        o.push_back(cp); i += n; }
    return o;
}
struct G { int face, glyph; float adv; };
std::vector<G> shape(const std::string& t, const TextStyle& s, int* maxAsc, int* maxDesc) {
    auto ch = chain(s); std::vector<G> out; int ma = 0, md = 0; int prevFace = -1, prevGlyph = 0;
    std::vector<bool> used(g_faces.size(), false);
    for (uint32_t cp : decode(t)) {
        int fi = ch[0], gi = 0;
        for (int f : ch) { if (!g_faces[f].ok) continue; int g = stbtt_FindGlyphIndex(&g_faces[f].info, (int)cp); if (g) { fi = f; gi = g; break; } }
        Face& F = g_faces[fi]; float sc = s.size / F.upm; int adv, lsb; stbtt_GetGlyphHMetrics(&F.info, gi, &adv, &lsb);
        float a = adv * sc;
        if (fi == prevFace && prevGlyph) a += 0;                        // kerning applied to the previous glyph below
        if (!out.empty() && fi == prevFace && prevGlyph && gi) out.back().adv += stbtt_GetGlyphKernAdvance(&F.info, prevGlyph, gi) * sc;
        out.push_back({ fi, gi, a + s.spacing }); prevFace = fi; prevGlyph = gi; used[fi] = true;
    }
    for (size_t f = 0; f < used.size(); ++f) if (used[f]) {
        float sc = s.size / g_faces[f].upm;
        ma = std::max(ma, (int)std::lround(g_faces[f].asc * sc)); md = std::max(md, (int)std::lround(-g_faces[f].desc * sc)); }
    if (out.empty()) { Face& F = g_faces[ch[0]]; float sc = s.size / F.upm; ma = (int)std::lround(F.asc * sc); md = (int)std::lround(-F.desc * sc); }
    if (maxAsc) *maxAsc = ma; if (maxDesc) *maxDesc = md; return out;
}
} // namespace

void initFonts(const std::string& dir, const std::string& serifTtf) {
    g_faces.assign(8, Face{});
    const char* names[] = { "NotoSans-Regular.ttf", "NotoSans-Bold.ttf", "NotoSansDevanagari-Regular.ttf", "NotoSansDevanagari-Bold.ttf", "NotoSansSymbols2-Regular.ttf" };
    for (int i = 0; i < 5; ++i) loadFace(g_faces[i], dir + "/" + names[i]);
    loadFace(g_faces[5], dir + "/DejaVuSans.ttf");
    loadFace(g_faces[6], dir + "/DejaVuSans-Bold.ttf");
    loadFace(g_faces[7], serifTtf.empty() ? dir + "/DejaVuSerif-Bold.ttf" : serifTtf);
    g_text.clear();
}
int lineAsc(const std::string& t, const TextStyle& s) { int a, d; shape(t, s, &a, &d); return a; }
int lineDesc(const std::string& t, const TextStyle& s) { int a, d; shape(t, s, &a, &d); return d; }

static void rasterTextCov(const std::string& t, const TextStyle& s, float penStart, std::vector<float>& cov, int W, int H, int base, int pad, std::vector<G>& gl) {
    float pen = penStart;
    for (auto& g : gl) {
        if (g.glyph) {
            Face& F = g_faces[g.face]; float sc = s.size / F.upm; int ip = (int)std::floor(pen); float sh = pen - ip;
            int x0, y0, x1, y1; stbtt_GetGlyphBitmapBoxSubpixel(&F.info, g.glyph, sc, sc, sh, 0, &x0, &y0, &x1, &y1);
            int bw = x1 - x0, bh = y1 - y0;
            if (bw > 0 && bh > 0) {
                std::vector<uint8_t> bm((size_t)bw * bh);
                stbtt_MakeGlyphBitmapSubpixel(&F.info, bm.data(), bw, bh, bw, sc, sc, sh, 0, g.glyph);
                const bool fake = s.bold && g.face == 4;                           // browser fake-bold for a regular-weight fallback face
                const float grow = fake ? std::min(1.5f, s.size / 32.f) / 2.f : 0.f;   // Skia: outline grows by ~size/32 (half each side)
                const int m = fake ? 2 : 0; int ow = bw + 2 * m, oh = bh + 2 * m;
                std::vector<float> o((size_t)ow * oh, 0.f);
                for (int j = 0; j < bh; ++j) for (int i = 0; i < bw; ++i) o[(size_t)(j + m) * ow + i + m] = bm[(size_t)j * bw + i] / 255.f;
                if (fake) { std::vector<float> d = o; for (int j = 1; j < oh - 1; ++j) for (int i = 1; i < ow - 1; ++i) {
                        float mx = std::max({ o[(size_t)j * ow + i - 1], o[(size_t)j * ow + i + 1], o[(size_t)(j - 1) * ow + i], o[(size_t)(j + 1) * ow + i],
                                              o[(size_t)(j - 1) * ow + i - 1] * .7f, o[(size_t)(j - 1) * ow + i + 1] * .7f, o[(size_t)(j + 1) * ow + i - 1] * .7f, o[(size_t)(j + 1) * ow + i + 1] * .7f });
                        d[(size_t)j * ow + i] = std::max(o[(size_t)j * ow + i], std::min(1.f, mx * grow * 2.f)); } o = d; }
                for (int j = 0; j < oh; ++j) for (int i = 0; i < ow; ++i) {
                    int X = ip + x0 - m + i, Y = base + y0 - m + j; if (X < 0 || Y < 0 || X >= W || Y >= H) continue;
                    float& c = cov[(size_t)Y * W + X]; c = std::min(1.f, c + o[(size_t)j * ow + i]);
                }
            }
        }
        pen += g.adv;
    }
    (void)t; (void)pad;
}
void textToCanvas(Canvas& c, const std::string& t, const TextStyle& s, float x, float baseline, P col) {
    int asc, desc; auto gl = shape(t, s, &asc, &desc);
    float total = 0; for (auto& g : gl) total += g.adv;
    int ix = (int)std::floor(x), pad = 4; float frac = x - ix;
    int W = (int)std::ceil(total) + 2 * pad + 4, H = asc + desc + 2 * pad + 8, base = pad + 4 + asc;
    std::vector<float> cov((size_t)W * H, 0.f); rasterTextCov(t, s, pad + frac, cov, W, H, base, pad, gl);
    int by = (int)std::lround(baseline);
    for (int j = 0; j < H; ++j) for (int i = 0; i < W; ++i) if (cov[(size_t)j * W + i] > 0) c.over(ix - pad + i, by - base + j, col, cov[(size_t)j * W + i]);
}
Canvas rotate180(const Canvas& s) { Canvas o(s.w, s.h); for (int j = 0; j < s.h; ++j) for (int i = 0; i < s.w; ++i) o.at(s.w - 1 - i, s.h - 1 - j) = s.d[(size_t)j * s.w + i]; return o; }
void blit(Canvas& dst, const Canvas& src, int x, int y) { for (int j = 0; j < src.h; ++j) for (int i = 0; i < src.w; ++i) { const P& p = src.d[(size_t)j * src.w + i]; if (p.a > 0) dst.over(x + i, y + j, p); } }
void blitRot(Canvas& dst, const Canvas& src, float cx, float cy, float deg, float opacity) {
    float r = deg * 3.14159265f / 180.f, co = std::cos(r), si = std::sin(r), hw = src.w / 2.f, hh = src.h / 2.f;
    float ext = std::hypot(hw, hh) + 2;
    for (int j = std::max(0, (int)(cy - ext)); j < std::min(dst.h, (int)(cy + ext) + 1); ++j)
        for (int i = std::max(0, (int)(cx - ext)); i < std::min(dst.w, (int)(cx + ext) + 1); ++i) {
            float dx = i + .5f - cx, dy = j + .5f - cy;
            float sx = co * dx + si * dy + hw - .5f, sy = -si * dx + co * dy + hh - .5f;   // inverse rotation
            int x0 = (int)std::floor(sx), y0 = (int)std::floor(sy); float fx = sx - x0, fy = sy - y0;
            auto g = [&](int X, int Y) { return (X < 0 || Y < 0 || X >= src.w || Y >= src.h) ? P{} : src.d[(size_t)Y * src.w + X]; };
            P a = lerp(g(x0, y0), g(x0 + 1, y0), fx), b = lerp(g(x0, y0 + 1), g(x0 + 1, y0 + 1), fx), v = lerp(a, b, fy);
            if (v.a > 0) dst.over(i, j, v, opacity);
        }
}

static TextTex& getTextQ(const std::string& t, const TextStyle& s, int q);
TextTex& getText(const std::string& t, const TextStyle& s) { return getTextQ(t, s, 0); }
static TextTexProvider g_textProvider;
void setTextTexProvider(TextTexProvider fn) { g_textProvider = std::move(fn); clearCaches(); }
static TextTex& getTextQ(const std::string& t, const TextStyle& s, int q) {
    char key[64]; std::snprintf(key, sizeof key, "|%.3f|%d|%.3f|%d|%d|", s.size, s.bold, s.spacing, s.serif, q);
    std::string k = t + key; auto it = g_text.find(k); if (it != g_text.end()) return it->second;
    const float S = g_rasterScale;
    if (g_textProvider) {
        TextTex custom;
        if (g_textProvider(t, s.size * S, s.bold, custom)) {
            custom.scale = S; custom.width /= S;     // provider worked in raster px
            return g_text.emplace(k, custom).first->second;
        }
    }
    TextStyle rs = s; rs.size *= S; rs.spacing *= S;   // rasterise S times larger, lay out in design px
    int asc, desc; auto gl = shape(t, rs, &asc, &desc);
    float total = 0; for (auto& g : gl) total += g.adv;
    const int pad = 4; int W = (int)std::ceil(total) + 2 * pad + 4, H = asc + desc + 2 * pad + 8; int base = pad + 4 + asc;
    std::vector<float> cov((size_t)W * H, 0.f); rasterTextCov(t, rs, pad + q * .25f * S, cov, W, H, base, pad, gl);
    Canvas cv(W, H);
    for (int i = 0; i < W * H; ++i) cv.d[i] = { cov[i], cov[i], cov[i], cov[i] };
    TextTex tt; tt.tex = cv.upload(); tt.width = total / S; tt.ox = pad; tt.oy = base; tt.asc = asc; tt.desc = desc; tt.scale = S;
    return g_text.emplace(k, tt).first->second;
}
void drawTextAt(const std::string& t, const TextStyle& s, float x, float baseline, Color tint) {
    int q4 = (int)std::lround((x - std::floor(x)) * 4.f); float fx = std::floor(x); if (q4 == 4) { q4 = 0; fx += 1; }
    TextTex& tt = getTextQ(t, s, q4);
    const float inv = 1.f / tt.scale, D = g_deviceScale;
    // snap to the device pixel grid so glyph texels land 1:1 on screen
    const float dx = std::round(((int)fx - tt.ox * inv) * D) / D;
    const float dy = std::round(((float)std::lround(baseline) - tt.oy * inv) * D) / D;
    DrawTexturePro(tt.tex, { 0, 0, (float)tt.tex.width, (float)tt.tex.height },
                   { dx, dy, tt.tex.width * inv, tt.tex.height * inv }, { 0, 0 }, 0.f, tint);
}

void setRasterScale(float raster, float device) {
    raster = std::max(1.f, raster); g_deviceScale = std::max(0.25f, device);
    if (std::fabs(raster - g_rasterScale) > 1e-3f) {
        g_rasterScale = raster;
        g_shapeScale = raster;      // cards/boxes use the same quarter-step scale
        clearCaches();
    }
}
float shapeScale() { return g_shapeScale; }

Texture2D& cached(const std::string& key, const std::function<Canvas()>& make) {
    auto it = g_tex.find(key);
    if (it != g_tex.end()) { it->second.used = g_pxFrame; return it->second.tex; }
    ++g_frameMisses;
    Canvas c = make();
    TexEntry e{};
    e.tex = c.upload();
    e.used = g_pxFrame;
    e.bytes = static_cast<std::size_t>(e.tex.width) * static_cast<std::size_t>(e.tex.height) * 4u;
    g_texBytes += e.bytes;
    auto [ins, _] = g_tex.emplace(key, e);
    // Evict stalest textures while over budget, but never ones touched this frame.
    while (g_texBytes > kTexBudget && g_tex.size() > 1) {
        auto oldest = g_tex.end();
        for (auto jt = g_tex.begin(); jt != g_tex.end(); ++jt)
            if (jt->second.used != g_pxFrame &&
                (oldest == g_tex.end() || jt->second.used < oldest->second.used))
                oldest = jt;
        if (oldest == g_tex.end()) break;
        g_texBytes -= oldest->second.bytes;
        UnloadTexture(oldest->second.tex);
        g_tex.erase(oldest);
    }
    return ins->second.tex;
}
void tickFrame() {
    ++g_pxFrame;
    g_lastFrameMisses = g_frameMisses;
    g_frameMisses = 0;
}
unsigned cacheGeneration() { return g_cacheGen; }
int lastFrameCacheMisses() { return g_lastFrameMisses; }
void clearShapeCaches() {
    for (auto& kv : g_tex) UnloadTexture(kv.second.tex);
    g_tex.clear();
    g_texBytes = 0;
    ++g_cacheGen;
}
void clearCaches() { clearShapeCaches(); for (auto& kv : g_text) UnloadTexture(kv.second.tex); g_text.clear(); }

} // namespace px
