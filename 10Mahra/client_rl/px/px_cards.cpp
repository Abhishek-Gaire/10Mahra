#include "px_cards.hpp"
#include <algorithm>
#include <cmath>
namespace px {

static const char* SUIT_D[4] = {
    // H, D, S, C(path part only; circles added separately)
    "M50 90C8 58 4 32 24 20c12-7 22-1 26 10 4-11 14-17 26-10 20 12 16 38-26 70z",
    "M50 6 88 50 50 94 12 50z",
    "M50 6C50 6 92 40 88 62c-3 16-24 18-34 6 1 12 5 18 14 24H32c9-6 13-12 14-24-10 12-31 10-34-6C8 40 50 6 50 6z",
    "M50 52l10 40H40z" };
static int suitIdx(char s) { return s == 'H' ? 0 : s == 'D' ? 1 : s == 'S' ? 2 : 3; }
static std::vector<Poly> suitPolys(char s) {
    auto v = parsePath(SUIT_D[suitIdx(s)]);
    if (s == 'C') { for (auto& p : circlePoly(50, 30, 19)) v.push_back(p); for (auto& p : circlePoly(29, 62, 19)) v.push_back(p); for (auto& p : circlePoly(71, 62, 19)) v.push_back(p); }
    return v;
}
static void fillSuit(Canvas& c, char s, float scl, float ox, float oy, P col, float rotAboutX = -1, float rotAboutY = -1) {
    (void)rotAboutX; (void)rotAboutY;
    fillPolys(c, suitPolys(s), scl, 0, 0, scl, ox, oy, col);
}
static const float PIPS[9][10][2] = {
    {{.5f,.22f},{.5f,.78f}},
    {{.5f,.22f},{.5f,.5f},{.5f,.78f}},
    {{0,0},{1,0},{0,1},{1,1}},
    {{0,0},{1,0},{.5f,.5f},{0,1},{1,1}},
    {{0,0},{1,0},{0,.5f},{1,.5f},{0,1},{1,1}},
    {{0,0},{1,0},{.5f,.25f},{0,.5f},{1,.5f},{0,1},{1,1}},
    {{0,0},{1,0},{.5f,.25f},{0,.5f},{1,.5f},{.5f,.75f},{0,1},{1,1}},
    {{0,0},{1,0},{0,.33f},{1,.33f},{.5f,.5f},{0,.67f},{1,.67f},{0,1},{1,1}},
    {{0,0},{1,0},{.5f,.17f},{0,.33f},{1,.33f},{0,.67f},{1,.67f},{.5f,.83f},{0,1},{1,1}} };
static const int PIPN[9] = { 2, 3, 4, 5, 6, 7, 8, 9, 10 };

std::string rankLabel(int r) { return r == 14 ? "A" : r == 13 ? "K" : r == 12 ? "Q" : r == 11 ? "J" : std::to_string(r); }
int cardPad(const CardLook& l) { float m = 6; for (auto& s : l.outer) m = std::max(m, std::fabs(s.dx) + std::fabs(s.dy) + s.blur * 1.5f + s.spread + 3); return (int)std::ceil(m); }

static void drawArt(Canvas& c, const CardLook& l, float ax, float ay, float aw, float ah, P col, P bg) {
    const std::string& lab = l.label; char S = l.suit;
    if (lab == "A") {
        float sc = std::min(aw, ah) / 100.f; fillSuit(c, S, sc, ax + (aw - 100 * sc) / 2, ay + (ah - 100 * sc) / 2, col);
    } else if (lab == "J" || lab == "Q" || lab == "K") {
        float sc = std::min(aw / 100.f, ah / 160.f), ox = ax + (aw - 100 * sc) / 2, oy = ay + (ah - 160 * sc) / 2;
        // frame: rect 3,3,94x154 rx10, stroke 2, opacity .5  → ring 2..4
        for (int j = (int)oy - 2; j < (int)(oy + 160 * sc) + 3; ++j) for (int i = (int)ox - 2; i < (int)(ox + 100 * sc) + 3; ++i) {
            float u = (i + .5f - ox) / sc, v = (j + .5f - oy) / sc;
            float o = rrCov(u, v, 2, 2, 96, 156, 11), in = rrCov(u, v, 4, 4, 92, 152, 9);
            // coverage in viewBox units → approximate AA by scaling edge distance
            float k = clamp01((o - in)); c.over(i, j, col, k * .5f);
        }
        auto T = [&](float a, float b, float cc, float d, float e, float f, const std::vector<Poly>& p, P colr) { fillPolys(c, p, a * sc, b * sc, cc * sc, d * sc, ox + e * sc, oy + f * sc, colr); };
        std::vector<Poly> crest;
        if (lab == "K") { crest = parsePath("M18 62 12 26l22 18 16-26 16 26 22-18-6 36z"); }
        if (lab == "Q") { crest = parsePath("M18 62 14 36q18 12 36-14 18 26 36 14l-4 26z"); for (auto& p : circlePoly(14, 32, 5)) crest.push_back(p); for (auto& p : circlePoly(50, 18, 6)) crest.push_back(p); for (auto& p : circlePoly(86, 32, 5)) crest.push_back(p); }
        if (lab == "J") crest = parsePath("M24 16h52v36q0 18-26 30-26-12-26-30z");
        if (lab != "J") { auto r = parsePath("M18 66h64v8h-64z"); for (auto& p : r) crest.push_back(p); }
        T(1, 0, 0, 1, 0, 6, crest, col);                               // translate(0,6)
        if (lab == "J") {                                               // bg-coloured cross, stroke 5
            T(1, 0, 0, 1, 0, 6, parsePath("M47.5 26h5v40h-5z"), bg); T(1, 0, 0, 1, 0, 6, parsePath("M34 37.5h32v5h-32z"), bg); }
        // divider line y=80 x14..86 width 2 opacity .5
        fillPolys(c, parsePath("M14 79h72v2h-72z"), sc, 0, 0, sc, ox, oy, col, .5f);
        fillPolys(c, suitPolys(S), .48f * sc, 0, 0, .48f * sc, ox + 26 * sc, oy + 92 * sc, col);
    } else {
        int n = std::atoi(lab.c_str()); if (n < 2 || n > 10) n = 10;
        const auto* lay = PIPS[n - 2]; int cnt = PIPN[n - 2], mid = cnt / 2;
        float sc = std::min(aw, ah) / 100.f, ox = ax + (aw - 100 * sc) / 2, oy = ay + (ah - 100 * sc) / 2;
        for (int i = 0; i < cnt; ++i) {
            float x = lay[i][0], y = lay[i][1]; bool big = (cnt % 2 == 1 && i == mid);
            float px_ = 12 + x * 76, py = 8 + y * 84, size = big ? 34.f : 26.f, k = size / 100.f;
            bool flip = y > .5f;
            // pip in art coords: p' = c + R(p - c) with c=(px,py); p = (px - size/2, py - size/2) + k*s
            float tx = px_ - size / 2, ty = py - size / 2;
            if (!flip) fillPolys(c, suitPolys(S), k * sc, 0, 0, k * sc, ox + tx * sc, oy + ty * sc, col);
            else {  // rotate 180 about (px,py): x' = 2px - x, y' = 2py - y
                float e = 2 * px_ - tx, f = 2 * py - ty;
                fillPolys(c, suitPolys(S), -k * sc, 0, 0, -k * sc, ox + e * sc, oy + f * sc, col);
            }
        }
    }
}

// one corner index (rank over suit), unrotated, drawn at (x,y) top-left of its box
static void drawIndex(Canvas& c, const CardLook& l, float x, float y, float cq, P col) {
    TextStyle ts; ts.size = .21f * cq; ts.bold = true; ts.serif = true;
    float tw = textWidth(l.label, ts), sw = .13f * cq, W = std::max(tw, sw);
    int a = lineAsc(l.label, ts), d = lineDesc(l.label, ts);
    float lh = ts.size, lead = (lh - (a + d)) / 2.f, base = y + std::floor(lead) + a;
    textToCanvas(c, l.label, ts, x + (W - tw) / 2, base, col);
    fillSuit(c, l.suit, sw / 100.f, x + (W - sw) / 2, y + lh + .01f * cq, col);
}
static std::pair<float, float> indexSize(const CardLook& l, float cq) {
    TextStyle ts; ts.size = .21f * cq; ts.bold = true; ts.serif = true;
    return { std::max(textWidth(l.label, ts), .13f * cq), ts.size + .01f * cq + .13f * cq };
}

Canvas makeCard(const CardLook& look) {
    // Rasterise the whole card S× larger than its design size; the draw helper
    // divides by S again, so edges, pips and the baked corner indices land on
    // real device pixels instead of being upscaled.
    const float rs = shapeScale();
    CardLook l = look;
    l.w *= rs; l.h *= rs; l.border *= rs; l.radius *= rs;
    for (auto& sh : l.outer) { sh.dx *= rs; sh.dy *= rs; sh.blur *= rs; sh.spread *= rs; }

    const int pad = cardPad(l); Canvas c((int)std::ceil(l.w) + 2 * pad, (int)std::ceil(l.h) + 2 * pad);
    const float x = (float)pad, y = (float)pad, w = l.w, h = l.h, r = l.radius, bw = l.border;
    for (int i = (int)l.outer.size() - 1; i >= 0; --i) { auto& s = l.outer[i]; shadowRR(c, x, y, w, h, r, s.dx, s.dy, s.blur, s.spread, s.col, false, x, y, w, h, r); }
    const float px0 = x + bw, py0 = y + bw, pw = w - 2 * bw, ph = h - 2 * bw, pr = std::max(0.f, r - bw);
    P ink = l.black ? rgb(0xece4d2) : rgb(0xc5302b);
    if (l.back) {
        fillRR(c, x, y, w, h, r, stripes(45, pw, ph, rgb(0x7a1f2b), 6, rgb(0x5e1620), 6), bw, bw);
        shadowRR(c, x, y, w, h, r, 0, 0, 0, 4, rgb(0xf0e0b8, .5f), true, px0, py0, pw, ph, pr);   // inset 0 0 0 4px (lower)
        shadowRR(c, x, y, w, h, r, 0, 0, 0, 3, rgb(0x7a1f2b), true, px0, py0, pw, ph, pr);        // inset 0 0 0 3px (top)
        ringRR(c, x, y, w, h, r, bw, rgb(0xf0e0b8));
        return c;
    }
    P bg0 = l.black ? rgb(0x2a3441) : rgb(0xfbf6ea), bg1 = l.black ? rgb(0x1e2733) : rgb(0xf5eee0);
    fillRR(c, x, y, w, h, r, linearGradient(160, pw, ph, { {bg0, 0}, {bg1, 1} }), bw, bw);
    // overflow:hidden → content is clipped to the padding-box rounded rect. Content is drawn in absolute canvas
    // coordinates so the fractional border offset (1.5px) is preserved like in the browser.
    Canvas in(c.w, c.h);
    float cq = pw;
    { float fx = px0 + .07f * pw, fy = py0 + .07f * ph, fw = .86f * pw, fh = .86f * ph;     // ::after inner frame, inset 7%, 1px, opacity .22
      ringRR(in, fx, fy, fw, fh, .06f * std::min(pw, ph), rs, scale(ink, .22f)); }
    { auto sz = indexSize(l, cq);
      drawIndex(in, l, px0 + .08f * pw, py0 + .06f * ph, cq, ink);
      float bx = px0 + pw - .08f * pw - sz.first, by = py0 + ph - .06f * ph - sz.second;          // bottom-right index, rotated 180° about its centre
      int ix = (int)std::floor(bx) - 2, iy = (int)std::floor(by) - 2; Canvas t((int)std::ceil(sz.first) + 6, (int)std::ceil(sz.second) + 6);
      drawIndex(t, l, 2 + (bx - (ix + 2)) + 0.f, 2 + (by - (iy + 2)) + 0.f, cq, ink);
      // rotate180 maps pixel (i,j) → (w-1-i,h-1-j); the box centre is preserved because the canvas is symmetric around it
      Canvas rt = rotate180(t); (void)rt;
      Canvas t2((int)std::ceil(sz.first) + 6, (int)std::ceil(sz.second) + 6); drawIndex(t2, l, 3, 3, cq, ink);
      float ox = bx - 3, oy = by - 3;                                                              // top-left of t2 in card space
      blitRot(in, t2, ox + t2.w / 2.f, oy + t2.h / 2.f, 180.f); }
    drawArt(in, l, px0 + .17f * pw, py0 + .19f * ph, .66f * pw, .62f * ph, ink, bg1);
    for (int j = 0; j < in.h; ++j) for (int i = 0; i < in.w; ++i) {
        const P& s = in.d[(size_t)j * in.w + i]; if (s.a <= 0) continue;
        c.over(i, j, s, rrCov(i + .5f, j + .5f, px0, py0, pw, ph, pr));
    }
    ringRR(c, x, y, w, h, r, bw, l.black ? rgb(0x0c1118) : rgb(0xd9cdb4));
    return c;
}
} // namespace px
