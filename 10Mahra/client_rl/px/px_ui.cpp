#include "px_ui.hpp"

#include "px_cards.hpp"
#include "px_core.hpp"
#include "qr_code.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <sstream>
#include <utility>

namespace px {
namespace {

// ───────────────────────────── helpers ─────────────────────────────
float clampf(float v, float lo, float hi) { return std::min(std::max(v, lo), hi); }
Color C(uint32_t hex, float a = 1.f) { return { (uint8_t)((hex >> 16) & 255), (uint8_t)((hex >> 8) & 255), (uint8_t)(hex & 255), (uint8_t)std::lround(a * 255.f) }; }
TextStyle TS(float size, bool bold = false, float ls = 0) { TextStyle t; t.size = size; t.bold = bold; t.spacing = ls; return t; }
int snap(float v) { return (int)std::lround(v); }
int lh(const std::string& t, const TextStyle& s) { return lineAsc(t, s) + lineDesc(t, s); }    // line-height: normal

// text whose line box top is `top` (line-height normal); returns advance width
float textTop(const std::string& t, const TextStyle& s, float x, float top, Color c) {
    drawTextAt(t, s, x, std::round(top + lineAsc(t, s)), c); return textWidth(t, s); }
float textCenter(const std::string& t, const TextStyle& s, float cx, float top, Color c) {
    float w = textWidth(t, s); textTop(t, s, cx - w / 2, top, c); return w; }

void drawTex(Texture2D& t, float x, float y, Color tint = WHITE) { DrawTexture(t, snap(x), snap(y), tint); }
Canvas fullCanvas(int W, int H) { return Canvas(W, H); }

// hit helper
void rectFill(Canvas& c, float x, float y, float w, float h, P col) { fillRR(c, x, y, w, h, 0, solid(col)); }

// ───────────────────────────── i18n (copied from game.html) ─────────────────────────────
using Dict = std::map<std::string, std::string>;
const Dict EN = {
    {"secAudio","AUDIO"},{"secGame","GAME"},{"secPlayers","PLAYERS"},{"secRules","RULES"},{"secAI","AI"},{"resetAsk","Reset all settings to defaults?"},
    {"play","PLAY"},{"settings","SETTINGS"},{"stats","STATS"},{"back","← Back"},{"leave","Leave Game"},{"leaveTitle","Leave Game?"},
    {"leaveBody","Are you sure you want to return to the main menu?"},{"yes","Yes"},{"no","No"},{"reset","Reset to Defaults"},
    {"music","Music Volume"},{"sfx","Sound FX"},{"speed","Game Speed"},{"language","Language"},{"yourName","Your name"},
    {"westName","West (AI)"},{"northName","North (partner)"},{"eastName","East (AI)"},{"yourTurn","YOUR TURN"},{"playAgain","Play Again"},
    {"home","Home"},{"hint","Hint"},{"pickTrump","Pick Trump"},{"pickTrumpBody","Choose the trump suit from your 5 cards."},
    {"tie","Tie"},{"sameDealer","Same dealer deals again"},{"yourTeamWins","Your team wins!"},{"opponentsWin","Opponents win"},
    {"sweep","All four 10s — sweep!"},{"nextRound","Next Round"},{"matchLength","Rounds to win (a sweep counts as one)"},{"unlimited","Unlimited"},{"startingDealer","Starting Dealer"},{"dealerRotation","Dealer Rotation"},
    {"tieRule","On Tie"},{"rotateDealer","Rotate dealer"},{"mustHoldTrump","Hold suit to name trump"},
    {"requireFaceCard","Redeal if a player has no J/Q/K/A"},{"aiDifficulty","AI difficulty"},{"aiMemory","AI memory (tricks)"},{"tricks","tricks"},{"easy","Easy (random)"},{"normal","Normal"},{"hard","Hard"},
    {"match","MATCH"},{"firstTo","first to"},{"matchOver","Match Over"},{"newMatch","New Match"},{"youWonMatch","You won the match!"},
    {"opponentsWonMatch","Opponents won the match"},{"statsTitle","Statistics"},{"roundsPlayed","Rounds played"},{"yourWins","Your wins"},
    {"opponentWins","Opponent wins"},{"winRate","Your win rate"},{"ties","Ties"},{"sweeps","Sweeps"},{"matchesWon","Matches won (you : opponents)"},
    {"recentRounds","Recent rounds"},{"resetStats","Reset Stats"},{"yourTeam","Your team"},{"opponents","Opponents"},{"tens","Tens"},{"sweepShort","sweep"},
    {"you","You"},{"p1","Player 1"},{"p2","Player 2"},{"p3","Player 3"},
    {"roundLabel","ROUND"},{"trickArea","TRICK AREA"},
    {"teamVs","Your Team vs Opponents · dealer:"},{"trump","TRUMP"},
    {"lobby","LOBBY"},{"lobbyBody","Empty seats are played by AI. Friends can join from another device."},
    {"startGame","START GAME"},{"open","OPEN · TAP TO JOIN"},{"joined","JOINED"},
    {"ai","AI"},{"waiting","Waiting for players…"},{"hostLocal","HOSTING ON THIS DEVICE"},
    {"players","PLAYERS"},
    {"log","LOG"},{"gameLog","GAME LOG"},{"logEmpty","No plays yet"},{"close","CLOSE"},
    {"played","played"},{"wonWith","won with"},{"namedTrump","named trump"},
    {"won","won"},{"trick","Trick"},
    {"host","HOST"},{"scanToJoin","Scan to join (browser)"},{"noLan","No LAN address"},
    {"nativeTcp","Native TCP"},
    {"tablesTitle","Tables on your network"},{"scanning","Scanning for tables…"},
    {"reconnecting","Reconnecting…"},{"turnSeconds","s"},
    {"btHost","BLUETOOTH HOST"},{"btDevices","Bluetooth devices"},
    {"btNone","No paired devices"},{"btHosting","Hosting over Bluetooth"}};
const Dict NE = {
    {"secAudio","AUDIO"},{"secGame","GAME"},{"secPlayers","PLAYERS"},{"secRules","RULES"},{"secAI","AI"},{"resetAsk","Reset all settings to defaults?"},
    {"play","खेल सुरु"},{"settings","सेटिङ"},{"stats","तथ्याङ्क"},{"back","← फर्कनुहोस्"},{"leave","खेल छोड्नुहोस्"},{"leaveTitle","खेल छोड्नुहोस्?"},
    {"leaveBody","के तपाईं मुख्य मेनुमा फर्कन चाहनुहुन्छ?"},{"yes","हो"},{"no","होइन"},{"reset","पूर्वनिर्धारितमा फर्काउनुहोस्"},
    {"music","सङ्गीत भोल्युम"},{"sfx","ध्वनि प्रभाव"},{"speed","खेल गति"},{"language","भाषा"},{"yourName","तपाईंको नाम"},
    {"westName","पश्चिम (कम्प्युटर)"},{"northName","उत्तर (साथी)"},{"eastName","पूर्व (कम्प्युटर)"},{"yourTurn","तपाईंको पालो"},
    {"playAgain","फेरि खेल्नुहोस्"},{"home","गृह"},{"hint","सुझाव"},{"pickTrump","ट्रम्प छान्नुहोस्"},{"pickTrumpBody","ट्रम्प रंग छान्नुहोस्।"},
    {"tie","बराबरी"},{"sameDealer","उही डिलरले फेरि बाँड्छ"},{"yourTeamWins","तपाईंको टोली विजयी!"},{"opponentsWin","प्रतिद्वन्द्वी विजयी"},
    {"sweep","चारै दस — स्वीप!"},{"nextRound","अर्को राउन्ड"},{"matchLength","जित्नुपर्ने राउन्ड (स्वीप पनि एक जित)"},
    {"unlimited","असीमित"},{"startingDealer","सुरुको डिलर"},{"dealerRotation","डिलर घुमाइ"},{"tieRule","बराबरीमा"},{"rotateDealer","डिलर घुमाउनुहोस्"},
    {"mustHoldTrump","भएको रंग मात्र ट्रम्प"},{"requireFaceCard","J/Q/K/A नभए फेरि बाँड्नुहोस्"},{"aiDifficulty","कम्प्युटर स्तर"},{"aiMemory","कम्प्युटर सम्झना"},{"tricks","ट्रिक"},
    {"easy","सजिलो (अनियमित)"},{"normal","सामान्य"},{"hard","कठिन"},{"match","म्याच"},{"firstTo","पहिले"},{"matchOver","म्याच समाप्त"},
    {"newMatch","नयाँ म्याच"},{"youWonMatch","तपाईंले म्याच जित्नुभयो!"},{"opponentsWonMatch","प्रतिद्वन्द्वीले म्याच जिते"},{"statsTitle","तथ्याङ्क"},
    {"roundsPlayed","खेलेको राउन्ड"},{"yourWins","तपाईंको जित"},{"opponentWins","प्रतिद्वन्द्वीको जित"},{"winRate","तपाईंको जित दर"},{"ties","बराबरी"},
    {"sweeps","स्वीप"},{"matchesWon","जितेको म्याच (तपाईं : प्रतिद्वन्द्वी)"},{"recentRounds","हालका राउन्ड"},{"resetStats","तथ्याङ्क मेटाउनुहोस्"},
    {"yourTeam","तपाईंको टोली"},{"opponents","प्रतिद्वन्द्वी"},{"tens","दस"},{"sweepShort","स्वीप"},{"you","तपाईं"},{"p1","खेलाडी १"},{"p2","खेलाडी २"},{"p3","खेलाडी ३"},
    {"roundLabel","राउन्ड"},{"trickArea","ट्रिक क्षेत्र"},
    {"teamVs","तपाईंको टोली बनाम प्रतिद्वन्द्वी · डिलर:"},{"trump","ट्रम्प"},
    {"lobby","लबी"},{"lobbyBody","खाली सिट कम्प्युटरले खेल्छ। साथीहरू अर्को यन्त्रबाट जोडिन सक्छन्।"},
    {"startGame","खेल सुरु गर्नुहोस्"},{"open","खाली — जोड्न ट्याप गर्नुहोस्"},{"joined","जोडियो"},
    {"ai","कम्प्युटर"},{"waiting","खेलाडीहरूको प्रतीक्षामा…"},{"hostLocal","यस यन्त्रमा होस्ट गर्दै"},
    {"players","खेलाडी"},
    {"log","विवरण"},{"gameLog","खेल विवरण"},{"logEmpty","अहिलेसम्म केही खेलिएको छैन"},{"close","बन्द"},
    {"played","खेले"},{"wonWith","सँग जित्यो"},{"namedTrump","ट्रम्प छाने"},
    {"won","जित्यो"},{"trick","ट्रिक"},
    {"host","होस्ट"},{"scanToJoin","जोड्न स्क्यान गर्नुहोस् (ब्राउजर)"},
    {"noLan","LAN ठेगाना छैन"},{"nativeTcp","नेटिभ TCP"},
    {"tablesTitle","तपाईंको नेटवर्कमा भएका टेबलहरू"},{"scanning","टेबलहरू खोज्दै…"},
    {"reconnecting","पुन: जोड्दै…"},{"turnSeconds","से."},
    {"btHost","ब्लुटुथ होस्ट"},{"btDevices","ब्लुटुथ उपकरणहरू"},
    {"btNone","कुनै जोडिएको उपकरण छैन"},{"btHosting","ब्लुटुथमा होस्ट गर्दै"}};
bool g_ne = false;
static Palette g_pal;
static std::function<std::string(const std::string&)> g_translator;
std::string t(const std::string& k) {
    if (g_translator) { std::string s = g_translator(k); if (!s.empty()) return s; }
    const Dict& d = g_ne ? NE : EN; auto it = d.find(k); if (it != d.end()) return it->second; auto e = EN.find(k); return e != EN.end() ? e->second : k;
}
std::string upper(std::string s) { for (auto& c : s) if (c >= 'a' && c <= 'z') c -= 32; return s; }   // text-transform: uppercase (ASCII)

const char* SUIT_GLYPH[] = { "♠", "♥", "♦", "♣" };
std::string suitGlyph(char s) { return s == 'S' ? "♠" : s == 'H' ? "♥" : s == 'D' ? "♦" : "♣"; }
bool isRed(char s) { return s == 'H' || s == 'D'; }
const float SHADOW_A = .45f;

// premultiplied helper for gradient stops
P cA(uint32_t hex, float a) { return rgb(hex, a); }

} // namespace

void setPalette(const Palette& p) { g_pal = p; clearCaches(); }
void setTranslator(std::function<std::string(const std::string&)> fn) { g_translator = std::move(fn); }

// ───────────────────────────── backgrounds ─────────────────────────────
static Texture2D& homeBg(int W, int H, bool strips, bool dim) {
    return cached(std::string("bg") + (strips ? "S" : "N") + (dim ? "D" : "L") + std::to_string(W) + "x" + std::to_string(H), [=] {
        Canvas c(W, H);
        Paint lin = linearGradient(180, (float)W, (float)H, { { rgb(0x1F3359), 0 }, { rgb(0x40594D), .45f }, { rgb(0x8C3326), 1 } });
        float cx = W * .5f, cy = H * 1.15f, rad = std::hypot(std::max(cx, W - cx), std::max(cy, cy - H > 0 ? cy : cy));   // farthest corner
        rad = std::hypot(W * .5f, cy);                                                                                      // top corners are farthest
        Paint rad1 = radialGradient(cx, cy, rad, rad, { { rgb(0xFFBE78, .22f), 0 }, { P{}, .55f } });
        fillRR(c, 0, 0, (float)W, (float)H, 0, stack({ rad1, lin }));
        if (strips) {
            const float sh = clampf(H * .08f, 40, 96); const int hs = snap(sh);
            Canvas s(W, hs);
            fillRR(s, 0, 0, (float)W, (float)hs, 0, stripes(90, (float)W, (float)hs, rgb(g_pal.gold, .28f), 14, rgb(g_pal.gold, .09f), 14));
            shadowRR(s, 0, 0, (float)W, (float)hs, 0, 0, 0, 26, 0, rgb(0, .35f), true, 0, 1, (float)W, (float)hs - 2, 0);
            for (int x = 0; x < W; ++x) { s.over(x, 0, rgb(g_pal.gold, .35f)); s.over(x, hs - 1, rgb(g_pal.gold, .35f)); }
            blit(c, s, 0, 0); blit(c, s, 0, H - hs);
        }
        float ex = W * .5f, ey = H * .4f, rx = std::max(ex, W - ex) * 1.41421356f, ry = std::max(ey, H - ey) * 1.41421356f;
        fillRR(c, 0, 0, (float)W, (float)H, 0, radialGradient(ex, ey, rx, ry, { { P{}, .35f }, { rgb(0, .42f), 1 } }));
        if (dim) filterBrightnessSaturate(c, .5f, .85f);
        return c;
    });
}

// wooden button (CSS .wood-btn): returns a canvas with its 12px shadow margin
static Canvas woodCanvas(float w, float h, int variant /*0 normal 1 hover 2 active*/) {
    const int pad = 14; Canvas c((int)std::lround(w) + 2 * pad, (int)std::lround(h) + 2 * pad);
    float x = pad, y = pad, bw = 2, r = 10; bool act = variant == 2;
    if (act) shadowRR(c, x, y, w, h, r, 2, 3, 0, 0, rgb(0, .35f), false, x, y, w, h, r);
    else shadowRR(c, x, y, w, h, r, 6, 8, 0, 0, rgb(0, .35f), false, x, y, w, h, r);
    fillRR(c, x, y, w, h, r, linearGradient(145, w - 2 * bw, h - 2 * bw, { { rgb(g_pal.woodLight), 0 }, { rgb(g_pal.woodDark), 1 } }), bw, bw);
    shadowRR(c, x, y, w, h, r, 0, 1, 0, 0, rgb(g_pal.highlight, .18f), true, x + bw, y + bw, w - 2 * bw, h - 2 * bw, r - bw);
    ringRR(c, x, y, w, h, r, bw, rgb(g_pal.border));
    if (variant == 1) for (auto& p : c.d) { p.r = std::min(p.a, p.r * 1.12f); p.g = std::min(p.a, p.g * 1.12f); p.b = std::min(p.a, p.b * 1.12f); }
    return c;
}
static void woodButton(const std::string& id, std::vector<HitRect>& hits, float x, float y, float w, float h, const std::string& label, const TextStyle& ts,
                       Vector2 m, bool down, bool enabled = true) {
    Rectangle r{ (float)snap(x), (float)snap(y), (float)(snap(x + w) - snap(x)), (float)(snap(y + h) - snap(y)) };
    bool hov = enabled && CheckCollisionPointRec(m, r), act = hov && down;
    Texture2D& tex = cached("wood" + std::to_string((int)r.width) + "x" + std::to_string((int)r.height) + "v" + std::to_string(act ? 2 : hov ? 1 : 0),
                            [&] { return woodCanvas(r.width, r.height, act ? 2 : hov ? 1 : 0); });
    float off = act ? 4.f : 0.f;
    DrawTexture(tex, (int)(r.x - 14 + off), (int)(r.y - 14 + off), WHITE);
    float tw = textWidth(label, ts);
    // The browser vertically centres button text (UA flex/button layout). Derive
    // the top from the real line box instead of a per-call padY guess: the button
    // heights are computed independently at each call site, so a fixed padding
    // drifts as soon as a height changes.
    const float labelTop = r.y + off + (r.height - lh(label, ts)) * 0.5f;
    textTop(label, ts, r.x + off + (r.width - tw) / 2.f, labelTop, C(g_pal.buttonText));
    hits.push_back({ id, r, -1, enabled });
}

// ───────────────────────────── status dot, toast ─────────────────────────────
void Ui::statusDot() {
    static Canvas* on = nullptr; (void)on;
    Texture2D& tx = cached(S->connected ? "dot_on" : "dot_off", [&] {
        Canvas c(30, 30); P col = S->connected ? rgb(0x2ECC71) : rgb(0xC0392B);
        float blur = S->connected ? 10.f : 8.f; P sh = S->connected ? rgb(0x2ECC71, .8f) : rgb(0xC0392B, .7f);
        shadowRR(c, 10, 10, 10, 10, 5, 0, 0, blur, 0, sh, false, 10, 10, 10, 10, 5);
        fillRR(c, 10, 10, 10, 10, 5, solid(col)); return c; });
    DrawTexture(tx, W - 12 - 10 - 10, 10 - 10, WHITE);
    // #41: a visible reconnect banner, not just a red dot, while we retry.
    if (!S->connected && (S->scene == "gameplay" || S->scene == "lobby")) {
        const std::string msg = t("reconnecting");
        const TextStyle rs = TS(clampf(W * .0105f, 9.6f, 11.8f));
        const float w = textWidth(msg, rs) + 18, h = lh(msg, rs) + 8;
        DrawRectangleRounded({ W - 24 - w, 28, w, h }, .2f, 6, C(0xC0392B, .92f));
        textTop(msg, rs, W - 24 - w + 9, 32, C(0xFFFFFF));
    }
}
void Ui::toastLayer() {
    if (S->toast.empty() || S->toastShow <= 0) return;
    TextStyle ts = TS(14.4f); float tw = textWidth(S->toast, ts), w = tw + 36 + 2, h = lh(S->toast, ts) + 20 + 2;
    float a = S->toastShow, y = H - 18 - h + (1 - a) * 20, x = (W - w) / 2;
    Texture2D& tx = cached("toast" + S->toast, [&] {
        Canvas c((int)std::ceil(w) + 80, (int)std::ceil(h) + 80);
        shadowRR(c, 40, 40, w, h, 8, 0, 10, 30, 0, rgb(0, .5f), false, 40, 40, w, h, 8);
        fillRR(c, 40, 40, w, h, 8, solid(rgb(0x140A04, .94f))); ringRR(c, 40, 40, w, h, 8, 1, rgb(g_pal.border)); return c; });
    Color tint = C(0xFFFFFF, a); DrawTexture(tx, snap(x - 40), snap(y - 40), tint);
    textTop(S->toast, ts, x + 19, y + 11, C(g_pal.cream, a));
}

// ───────────────────────────── HOME ─────────────────────────────
static Canvas textShadowCanvas(const std::string& txt, const TextStyle& ts, float x, float base, int W, int H) {
    Canvas out(W, H);
    auto layer = [&](float dx, float dy, float blur, P col, bool blurIt) {
        Canvas tmp(W, H); textToCanvas(tmp, txt, ts, x + dx, base + dy, P{ 1, 1, 1, 1 });
        std::vector<float> a((size_t)W * H); for (int i = 0; i < W * H; ++i) a[i] = tmp.d[i].a;
        if (blurIt) blurAlpha(a, W, H, blur / 2.f);
        for (int i = 0; i < W * H; ++i) if (a[i] > 0) out.over(i % W, i / W, col, a[i]);
    };
    layer(0, 0, 60, rgb(g_pal.gold, .18f), true);        // listed last → painted first
    layer(0, 0, 26, rgb(0, .5f), true);
    layer(2, -2, 0, rgb(0x2D1B0E), false);
    textToCanvas(out, txt, ts, x, base, rgb(g_pal.cream));
    return out;
}

// #47-layout: one small decorative hand fan, rasterised once into its own
// texture. It is blitted into each corner of Home instead of the centre, so
// the match-length label and picker stay readable.
static Texture2D& cornerFanTex(float cw, float ch, char suit) {
    return cached("cornerfan" + std::string(1, suit) + std::to_string(snap(cw)) + "x" + std::to_string(snap(ch)), [=] {
        const int pad = 36;  // room for the rotated cards and their group shadow
        const int fw = (int)std::ceil(cw + ch * 1.2f) + 2 * pad;
        const int fh = (int)std::ceil(ch * 1.4f) + 2 * pad;
        Canvas grp(fw, fh), out(fw, fh);
        const float ox = fw / 2.f, oy = fh - pad - 2.f;  // pivot at the fan's base
        struct D { float a, ty; bool front; } ds[5] = { { -28, -6, false }, { -14, -18, false }, { 0, -24, true }, { 14, -18, false }, { 28, -6, false } };
        const std::vector<int> order = { 0, 1, 3, 4, 2 };  // front card has z-index 3
        for (int i : order) {
            CardLook l; l.w = cw; l.h = ch; l.radius = 7; l.back = !ds[i].front;
            l.border = ds[i].front ? 1.5f : 2.f; l.label = "A"; l.suit = suit; l.black = !isRed(suit);
            l.outer = { { 2, 3, 10, 0, rgb(0, .5f) } };
            const Canvas card = makeCard(l);
            const float vx = 0.f, vy = -ch / 2.f + ds[i].ty;
            const float a = ds[i].a * 3.14159265f / 180.f;
            const float fx = ox + vx * std::cos(a) - vy * std::sin(a);
            const float fy = oy + vx * std::sin(a) + vy * std::cos(a);
            blitRot(grp, card, fx, fy, ds[i].a);
        }
        // group drop shadow: shift the union alpha down, blur, tint black
        const int drop = pad / 2;
        std::vector<float> sh((size_t)fw * fh, 0.f);
        for (int y = drop; y < fh; ++y)
            for (int x = 0; x < fw; ++x)
                sh[(size_t)y * fw + x] = grp.d[(size_t)(y - drop) * fw + x].a;
        blurAlpha(sh, fw, fh, 10.f);
        for (int i = 0; i < fw * fh; ++i) if (sh[i] > 0) out.over(i % fw, i / fw, rgb(0, .45f), sh[i]);
        blit(out, grp, 0, 0);
        return out;
    });
}

void Ui::home() {
    DrawTexture(homeBg(W, H, true, false), 0, 0, WHITE);
    // decorative fans in all four corners; the centre is left clear for the
    // title, menu, match label and picker (#47-layout).
    {
        const float cw = clampf(W * .045f, 40, 66), ch = cw * 1.42f;
        auto fanAt = [&](float cx, float cy, float deg, char suit) {
            Texture2D& fan = cornerFanTex(cw, ch, suit);
            const float fw = (float)fan.width, fh = (float)fan.height;
            DrawTexturePro(fan, { 0, 0, fw, fh }, { cx, cy, fw, fh },
                           { fw / 2.f, fh / 2.f }, deg, C(0xFFFFFF, .72f));
        };
        fanAt(72, 152, 180.f, 'S');        // top-left
        fanAt(W - 72, 152, 180.f, 'H');    // top-right
        fanAt(72, H - 118, 0.f, 'D');      // bottom-left
        fanAt(W - 72, H - 118, 0.f, 'C');  // bottom-right
    }

    // title
    TextStyle tt = TS(clampf(W * .07f, 33.6f, 76.8f), true, clampf(W * .07f, 33.6f, 76.8f) * .06f);
    const std::string title = "दस — 10 Mahra";
    float tw = textWidth(title, tt), tx = (W - tw) / 2, base = std::round(H * .12f + lineAsc(title, tt));
    Texture2D& ttex = cached("title" + std::to_string(W), [&] { return textShadowCanvas(title, tt, tx, base, W, H); });
    DrawTexture(ttex, 0, 0, WHITE);
    float titleBottom = H * .12f + lh(title, tt);
    // tagline
    TextStyle tg = TS(clampf(W * .0135f, 9.6f, 13.6f), false, clampf(W * .0135f, 9.6f, 13.6f) * .34f);
    const std::string tag = upper("Nepali Card Game · 2v2 · Three Tens Win");
    float tgTop = titleBottom + 10; textCenter(tag, tg, W / 2.f, tgTop, C(g_pal.cream, .62f));
    float menuTop = tgTop + lh(tag, tg) + clampf(H * .05f, 24, 52), gap = clampf(H * .012f, 6, 10);
    // wood buttons: play / join (#24) / settings / stats / how-to / host info
    TextStyle bs = TS(clampf(W * .022f, 15.2f, 24.f), false, clampf(W * .022f, 15.2f, 24.f) * .08f);
    float bw = std::max(clampf(W * .30f, 210, 330), 0.f), bh = 14 + lh("PLAY", bs), by0 = menuTop;
    const char* ids[7] = { "btn-play", "btn-join", "btn-settings", "btn-stats", "btn-howto",
                          "btn-host", "btn-bt-host" };
    const char* keys[7] = { "play", "join", "settings", "stats", "howTo", "host", "btHost" };
    const int count = S->btAvailable ? 7 : 6;  // #35: Bluetooth host on Android only
    for (int i = 0; i < count; ++i) {
        float w = std::max(bw, textWidth(t(keys[i]), bs) + 4 + 88);
        woodButton(ids[i], hits, (W - w) / 2, by0, w, bh, t(keys[i]), bs, M, Down); by0 += bh + gap; }
    // match length picker
    float mTop = by0 - gap + 12; TextStyle ms = TS(clampf(W * .015f, 12.8f, 15.2f));
    std::string lab = t("matchLength"); textCenter(lab, ms, W / 2.f, mTop, C(0xE8C98A));
    float oTop = mTop + lh(lab, ms) + 8; // values match the host's Rules.matchTarget cycle (#13)
    const char* tg2[4] = { "unlimited", "3", "5", "7" }; int tv[4] = { 0, 3, 5, 7 };
    float widths[4], total = 0;
    for (int i = 0; i < 4; ++i) { std::string s = i == 0 ? t("unlimited") : tg2[i]; TextStyle b = TS(ms.size, S->matchSelect == tv[i]); widths[i] = textWidth(s, b) + 28 + 2; total += widths[i]; }
    total += 8 * 3; float ox = (W - total) / 2.f; float bh2 = 2 + 12 + lh("Ag", ms);
    for (int i = 0; i < 4; ++i) {
        bool act = S->matchSelect == tv[i]; std::string s = i == 0 ? t("unlimited") : tg2[i]; TextStyle b = TS(ms.size, act);
        Rectangle r{ (float)snap(ox), (float)snap(oTop), (float)(snap(ox + widths[i]) - snap(ox)), (float)(snap(oTop + bh2) - snap(oTop)) };
        Texture2D& tx = cached("matchbtn" + std::to_string((int)r.width) + "x" + std::to_string((int)r.height) + (act ? "a" : "n"), [&] {
            Canvas c((int)r.width, (int)r.height); fillRR(c, 0, 0, r.width, r.height, 999, solid(act ? rgb(g_pal.gold) : rgb(g_pal.panel)));
            ringRR(c, 0, 0, r.width, r.height, 999, 1, act ? rgb(g_pal.gold) : rgb(g_pal.border)); return c; });
        DrawTexture(tx, (int)r.x, (int)r.y, WHITE);
        textTop(s, b, ox + 15, oTop + 7, act ? C(0x1A0A00) : C(g_pal.cream));
        hits.push_back({ "match-" + std::to_string(tv[i]), r, tv[i], true }); ox += widths[i] + 8; }
    // #12: the LAN address / join QR lives on its own Host screen, not on Home.
    // Latin part goes through the crisp font; only the Devanagari word uses the
    // baked atlas (which has no "(c)" / nbsp glyphs and is downscaled to ~13 px).
    TextStyle vs = TS(12.8f, false, 12.8f * .08f);
    const std::string verLatin = "v1.0.0  |  \u00a9 2026  |  ", verDev = "नेपाली तास";
    const float wLat = textWidth(verLatin, vs), wDev = textWidth(verDev, vs);
    const float vtop = H - 14 - 12.8f - std::max(lh(verLatin, vs), lh(verDev, vs));
    const float vx = W / 2.f - (wLat + wDev) / 2.f;
    textTop(verLatin, vs, vx, vtop, C(0xC4A882));
    textTop(verDev, vs, vx + wLat, vtop, C(0xC4A882));
}

// ───────────────────────────── small canvas widgets ─────────────────────────────
static void strokeSeg(Canvas& c, float x0, float y0, float x1, float y1, float w, P col) {
    for (int j = (int)std::min(y0, y1) - 3; j <= (int)std::max(y0, y1) + 3; ++j) for (int i = (int)std::min(x0, x1) - 3; i <= (int)std::max(x0, x1) + 3; ++i) {
        float px_ = i + .5f, py = j + .5f, dx = x1 - x0, dy = y1 - y0, tt = clamp01(((px_ - x0) * dx + (py - y0) * dy) / (dx * dx + dy * dy));
        float d = std::hypot(px_ - (x0 + tt * dx), py - (y0 + tt * dy)); c.over(i, j, col, clamp01(w / 2 + .5f - d));
    }
}
static Texture2D& boxTex(const std::string& key, float w, float h, float r, P bg, P border, float bw) {
    return cached(key, [=] { Canvas c((int)std::lround(w), (int)std::lround(h)); fillRR(c, 0, 0, w, h, r, solid(bg)); if (bw > 0) ringRR(c, 0, 0, w, h, r, bw, border); return c; });
}
static void dashedLineH(Canvas& c, float x0, float x1, float y, P col, float dash = 3, float gap = 3) {
    for (float x = x0; x < x1; x += dash + gap) for (int i = (int)x; i < (int)std::min(x1, x + dash); ++i) c.over(i, (int)y, col);
}
std::string g_assetDir = "assets";
static Texture2D* emojiTex(const std::string& n) {
    static std::map<std::string, Texture2D> m; auto it = m.find(n); if (it != m.end()) return &it->second;
    // Android's asset paths are root-relative (g_assetDir is empty there), so
    // do not prepend a slash in that case.
    const std::string path = (g_assetDir.empty() ? std::string() : g_assetDir + "/")
                           + "emoji_" + n + ".png";
    Texture2D t = LoadTexture(path.c_str()); if (t.id == 0) return nullptr; SetTextureFilter(t, TEXTURE_FILTER_BILINEAR); return &m.emplace(n, t).first->second; }
// 1px dashed border (3 on / 2 off) at a fractional y: coverage is split between two pixel rows like the browser does
static void drawDashRow(float x, float y, float w, P col) {
    float fy = std::floor(y), f = y - fy; int fq = (int)std::lround(f * 8);
    Texture2D& t = cached("dash" + std::to_string(snap(w)) + "_" + std::to_string(snap(col.a * 1000)) + "_" + std::to_string(fq), [&] {
        Canvas c((int)std::ceil(w), 2); for (float xx = 0; xx < w; xx += 5) for (int i = (int)xx; i < (int)std::min(w, xx + 3); ++i) { c.over(i, 0, col, 1 - fq / 8.f); c.over(i, 1, col, fq / 8.f); } return c; });
    DrawTexture(t, snap(x), (int)fy, WHITE);
}
// A stepper: "<" steps to the previous value, ">" (or anywhere else on the box)
// to the next one, so the control no longer pretends to open a list.
// The "<" zone is registered first as "<id>-prev" so it wins the hit test.
static void selectBox(std::vector<HitRect>& hits, const std::string& id, float x, float y, float w, float h, const std::string& text, Vector2 m, const char* icon = nullptr) {
    Rectangle r{ (float)snap(x), (float)snap(y), (float)(snap(x + w) - snap(x)), (float)(snap(y + h) - snap(y)) };
    const float zone = 28.f;
    Texture2D& tx = cached("sel" + std::to_string((int)r.width) + "x" + std::to_string((int)r.height), [&] {
        Canvas c((int)r.width, (int)r.height); fillRR(c, 0, 0, r.width, r.height, 6, solid(rgb(g_pal.panel))); ringRR(c, 0, 0, r.width, r.height, 6, 1, rgb(g_pal.border));
        const float cy = r.height / 2 + .5f, cl = zone / 2, cr = r.width - zone / 2; P cream = rgb(g_pal.cream);
        strokeSeg(c, cl + 1.8f, cy - 3.5f, cl - 1.7f, cy, 1.8f, cream); strokeSeg(c, cl - 1.7f, cy, cl + 1.8f, cy + 3.5f, 1.8f, cream);   // <
        strokeSeg(c, cr - 1.8f, cy - 3.5f, cr + 1.7f, cy, 1.8f, cream); strokeSeg(c, cr + 1.7f, cy, cr - 1.8f, cy + 3.5f, 1.8f, cream);   // >
        return c; });
    DrawTexture(tx, (int)r.x, (int)r.y, WHITE);
    const Rectangle prev{ r.x, r.y, zone, r.height }, next{ r.x + r.width - zone, r.y, zone, r.height };
    if (CheckCollisionPointRec(m, prev)) DrawRectangleRounded(prev, .3f, 4, C(g_pal.gold, .16f));
    else if (CheckCollisionPointRec(m, next)) DrawRectangleRounded(next, .3f, 4, C(g_pal.gold, .16f));
    TextStyle ts = TS(16);
    // Long labels (e.g. "Same dealer deals again") must fit between the arrows,
    // not overlap the right one. Shrink just this label when needed.
    const float avail = r.width - 2.f * zone - 6.f;
    float iconW = icon ? 19.97f + textWidth(" ", ts) : 0.f, tw = iconW + textWidth(text, ts);
    if (tw > avail && tw > 0.f) {
        ts.size = std::max(11.f, ts.size * avail / tw);
        iconW = icon ? 19.97f + textWidth(" ", ts) : 0.f;
        tw = iconW + textWidth(text, ts);
    }
    float tx0 = std::max(r.x + zone, r.x + (r.width - tw) / 2.f);   // centred between the arrows
    if (icon) { if (Texture2D* e = emojiTex(icon)) DrawTexture(*e, (int)tx0, (int)(r.y + (r.height - 19) / 2.f + 1), WHITE); tx0 += iconW; }
    textTop(text, ts, tx0, r.y + (r.height - lh(text, ts)) / 2.f, C(g_pal.cream));
    hits.push_back({ id + "-prev", prev, -1, true });
    hits.push_back({ id, r, -1, true });
}
static void textInput(std::vector<HitRect>& hits, const std::string& id, float x, float y, float w, float h, const std::string& text, bool focus, int maxLen = 0, float time = 0.f) {
    Rectangle r{ (float)snap(x), (float)snap(y), (float)(snap(x + w) - snap(x)), (float)(snap(y + h) - snap(y)) };
    DrawTexture(boxTex(std::string(focus ? "txtf" : "txt") + std::to_string((int)r.width) + "x" + std::to_string((int)r.height), r.width, r.height, 6,
                       focus ? rgb(0x1A0F07) : rgb(g_pal.panel), focus ? rgb(g_pal.gold) : rgb(g_pal.border), focus ? 2.f : 1.f), (int)r.x, (int)r.y, WHITE);
    TextStyle ts = TS(16); float tw = textTop(text, ts, r.x + 11, r.y + (r.height - lh(text, ts)) / 2.f, C(g_pal.cream));
    if (focus && std::fmod(time, 1.f) < .6f) DrawRectangle((int)(r.x + 11 + tw), (int)(r.y + 10), 1, (int)r.height - 20, C(g_pal.cream));   // blinking caret
    if (focus && maxLen > 0) {
        const std::string cnt = std::to_string((int)text.size()) + "/" + std::to_string(maxLen);
        TextStyle cs = TS(11.f); const float cw = textWidth(cnt, cs);
        textTop(cnt, cs, r.x + r.width - cw - 8, r.y + (r.height - lh(cnt, cs)) / 2.f, C(g_pal.cream, text.size() >= (size_t)maxLen ? .95f : .45f));
    }
    hits.push_back({ id, r, -1, true });
}
// Slider of width `w` (box height 20): 8px track, 19px gold thumb with a dark rim.
// If `readoutRight` > 0 the value is printed as a percentage, right-aligned to that x.
static void rangeInput(std::vector<HitRect>& hits, const std::string& id, float x, float y, float v, float w = 238.f, float readoutRight = -1.f) {
    const int iw = (int)std::lround(w);
    Texture2D& tx = cached("range" + std::to_string(iw) + "_" + std::to_string(snap(v * 1000)), [&] {
        Canvas c(iw, 20); float tx0 = 1, tw = w - 2, ty = 6, th = 8; float cx = 10 + v * (w - 20);
        fillRR(c, tx0, ty, tw, th, 4, solid(rgb(0x858585))); fillRR(c, tx0 + 1, ty + 1, tw - 2, th - 2, 3, [=](float px_, float) { return (px_ + tx0 + 1 < cx) ? rgb(g_pal.gold) : rgb(0x3B3B3B); });
        fillEllipse(c, cx, 10, 9.5f, 9.5f, rgb(0x1A0A00)); fillEllipse(c, cx, 10, 8, 8, rgb(g_pal.gold)); return c; });
    DrawTexture(tx, snap(x), snap(y), WHITE);
    if (readoutRight > 0.f) {
        const std::string pct = std::to_string((int)std::lround(v * 100.f)) + "%";
        TextStyle ts = TS(14.f); const float tw = textWidth(pct, ts);
        textTop(pct, ts, readoutRight - tw, snap(y) + (20 - lh(pct, ts)) / 2.f, C(g_pal.cream, .9f));
    }
    hits.push_back({ id, { (float)snap(x), (float)snap(y), (float)iw, 20 }, -1, true });
}
// Themed checkbox: dark well + brown border when off, gold fill + dark tick when on.
// `area` (optional) is the clickable region, e.g. the whole settings row; it also
// gets a faint hover highlight.
static void checkbox(std::vector<HitRect>& hits, const std::string& id, float x, float y, bool on, Rectangle area = { 0, 0, 0, 0 }, Vector2 m = { -1, -1 }) {
    Texture2D& tx = cached(on ? "chk1" : "chk0", [&] { Canvas c(18, 18);
        fillRR(c, 0, 0, 18, 18, 4, solid(on ? rgb(g_pal.gold) : rgb(0x1A0F07))); ringRR(c, 0, 0, 18, 18, 4, 1.5f, on ? rgb(g_pal.gold) : rgb(g_pal.border));
        if (on) { strokeSeg(c, 4.5f, 9.5f, 7.8f, 12.8f, 2.2f, rgb(0x1A0A00)); strokeSeg(c, 7.8f, 12.8f, 13.5f, 5.5f, 2.2f, rgb(0x1A0A00)); } return c; });
    const bool wide = area.width > 0.f;
    if (wide && CheckCollisionPointRec(m, area)) DrawRectangleRounded(area, .25f, 6, C(g_pal.gold, .07f));
    DrawTexture(tx, snap(x), snap(y), WHITE);
    hits.push_back({ id, wide ? area : Rectangle{ (float)snap(x), (float)snap(y), 18, 18 }, -1, true });
}

// ───────────────────────────── SETTINGS ─────────────────────────────
void Ui::settings() {
    DrawTexture(homeBg(W, H, false, true), 0, 0, WHITE);
    { // back button (top-left)
        TextStyle bs = TS(16.8f); std::string lab = t("back"); float w = textWidth(lab, bs) + 32 + 2, h = lh(lab, bs) + 16 + 2;
        Rectangle r{ 18, 18, (float)snap(18 + w) - 18, (float)snap(18 + h) - 18 };
        bool hov = CheckCollisionPointRec(M, r);
        DrawTexture(boxTex(std::string("back") + (hov ? "h" : "n") + std::to_string((int)r.width) + "x" + std::to_string((int)r.height), r.width, r.height, 8,
                           rgb(0, hov ? .5f : .25f), rgb(g_pal.gold, .4f), 1), 18, 18, WHITE);
        textTop(lab, bs, 18 + 17, 18 + 9, C(g_pal.cream)); hits.push_back({ "btn-back", r, -1, true });
    }
    const bool twoCol = W >= 1000;   // wide windows: two columns, no scrolling at 1280x720
    const float gap = clampf(H * .022f, 12, 22), pad = clampf(W * .03f, 16, 34), pw = twoCol ? std::min(1020.f, W * .94f) : std::min(560.f, W * .92f), maxH = H * .92f;
    const float gutter = 32.f, inner = pw - 4 - 2 * pad, colInner = twoCol ? (inner - gutter) / 2 : inner;
    const float colW = (colInner - 12) / 2, rowFS = clampf(W * .016f, 13.6f, 16.f);
    TextStyle rl = TS(rowFS);
    struct Row { std::string key; float h; };
    auto labelH = [&](const std::string& s) { float w = textWidth(s, rl); return w > colW ? 2 * lh(s, rl) : lh(s, rl); };
    // Keys starting with '#' are section headers (translation key = the rest).
    std::vector<Row> rows = { {"#secAudio", 0}, {"music", 22}, {"sfx", 22},
        {"#secGame", 0}, {"speed", 42}, {"language", 37},
        {"#secPlayers", 0}, {"yourName", 40}, {"westName", 40}, {"northName", 40}, {"eastName", 40},
        {"#secRules", 0}, {"startingDealer", 42}, {"dealerRotation", 42}, {"tieRule", 42}, {"matchLength", 0}, {"mustHoldTrump", 24}, {"requireFaceCard", 0},
        {"#secAI", 0}, {"aiDifficulty", 42}, {"aiMemory", 42} };
    size_t splitIdx = rows.size();   // first row of the right-hand column
    for (size_t i = 0; i < rows.size(); ++i) if (rows[i].key == "#secRules") splitIdx = i;
    TextStyle secS = TS(12.f, true, 12.f * .18f);
    const float secH = (float)lh("A", secS) + 6.f;
    TextStyle h2s = TS(clampf(W * .026f, 19.2f, 27.2f), true, clampf(W * .026f, 19.2f, 27.2f) * .14f);
    float h2h = (float)lh(t("settings"), h2s), content = h2h + 6 + gap;
    float colH[2] = { 0.f, 0.f };   // per-column content height
    for (size_t i = 0; i < rows.size(); ++i) { Row& r = rows[i];
        const int cc = (twoCol && i >= splitIdx) ? 1 : 0;
        const bool colTop = i == 0 || (twoCol && i == splitIdx);
        if (r.key[0] == '#') { r.h = secH + (colTop ? 0.f : gap * .7f); colH[cc] += r.h + 6.f; continue; }   // header: extra air above all but a column's first
        float lhh = labelH(t(r.key)); if (r.h == 0) r.h = std::max(lhh, (r.key == "matchLength" ? 42.f : 24.f)); else r.h = std::max(r.h, lhh); colH[cc] += r.h + gap; }
    content += twoCol ? std::max(colH[0], colH[1]) : colH[0] + colH[1];
    float btnH = 2 + 20 + lh(t("reset"), TS(16, false, 1.28f));
    const float askH = (float)lh(t("resetAsk"), TS(16)) + 10.f;   // always reserved, so the panel never jumps
    content += btnH + askH;
    float ph = std::min(maxH, content + 4 + 2 * pad), px_ = (W - pw) / 2.f, py = (H - ph) / 2.f;
    Rectangle pr{ (float)snap(px_), (float)snap(py), (float)(snap(px_ + pw) - snap(px_)), (float)(snap(py + ph) - snap(py)) };
    Texture2D& panel = cached("setpanel" + std::to_string((int)pr.width) + "x" + std::to_string((int)pr.height), [&] {
        Canvas c((int)pr.width + 160, (int)pr.height + 200); float x = 80, y = 60;
        shadowRR(c, x, y, pr.width, pr.height, 14, 0, 24, 60, 0, rgb(0, .55f), false, x, y, pr.width, pr.height, 14);
        fillRR(c, x, y, pr.width, pr.height, 14, solid(rgb(g_pal.panel, .96f)));
        shadowRR(c, x, y, pr.width, pr.height, 14, 0, 1, 0, 0, rgb(g_pal.highlight, .1f), true, x + 2, y + 2, pr.width - 4, pr.height - 4, 12);
        ringRR(c, x, y, pr.width, pr.height, 14, 2, rgb(g_pal.border)); return c; });
    DrawTexture(panel, (int)pr.x - 80, (int)pr.y - 60, WHITE);
    // The title stays pinned; only the rows below it scroll. The scroll limit is
    // derived from the real content height instead of a hard-coded constant.
    const float sTop = py + 2 + pad + h2h + 6;                         // top of the scrolling viewport
    const float sH = std::max(0.f, py + ph - 2 - sTop);                // its height
    const float scrollMax = std::max(0.f, (content - h2h - 6) + pad - sH);
    const float scroll = clampf(S->settingsScroll, 0.f, scrollMax);
    settingsScrollMax = scrollMax;
    const Rectangle view{ pr.x + 2, std::round(sTop), pr.width - 4, std::round(sH) };
    settingsView = view;
    textCenter(t("settings"), h2s, W / 2.f, py + 2 + pad, C(0xE8C98A));
    BeginScissorMode((int)view.x, (int)view.y, (int)view.width, (int)view.height);
    const float xBase = px_ + 2 + pad;
    float y = sTop + gap - scroll;
    float yc[2] = { y, y };          // running y of the left / right column
    const size_t hitStart = hits.size();
    const char* speeds[] = { "Slow", "Normal", "Fast" }; const char* speedIcons[] = { "turtle", "walk", "run" }; const char* dealers[] = { "South", "West", "North", "East" };
    const char* rots[] = { "House", "Clockwise", "Anti-clockwise", "None" };
    std::string diffs[] = { t("easy"), t("normal"), t("hard") }, ties[] = { t("sameDealer"), t("rotateDealer") };
    std::string mlen = S->matchSelect == 0 ? t("unlimited") : std::to_string(S->matchSelect);
    for (size_t i = 0; i < rows.size(); ++i) {
        const Row& r = rows[i];
        const bool rightCol = twoCol && i >= splitIdx;
        float& y = yc[rightCol ? 1 : 0];                                   // this row's column cursor
        const float x0 = xBase + (rightCol ? colInner + gutter : 0.f), cx0 = x0 + colW + 12;
        if (r.key[0] == '#') {   // section header: small gold caps + hairline to the right edge
            const std::string sec = upper(t(r.key.substr(1)));
            const float sy = y + r.h - secH, tw = textWidth(sec, secS);
            textTop(sec, secS, x0, sy + 3.f, C(g_pal.gold, .85f));
            DrawRectangle((int)(x0 + tw + 10), (int)(sy + secH / 2.f), std::max(0, (int)(colInner - tw - 10)), 1, C(g_pal.border, .7f));
            y += r.h + 6.f; continue;
        }
        std::string lab = t(r.key); int lines = textWidth(lab, rl) > colW ? 2 : 1;
        float ly = y + (r.h - lines * lh(lab, rl)) / 2.f;
        if (lines == 1) textTop(lab, rl, x0, ly, C(0xE8C98A));
        else { // wrap at the last space that fits
            std::string a = lab, b; size_t cut = lab.size(); while (cut > 0 && textWidth(lab.substr(0, cut), rl) > colW) cut = lab.rfind(' ', cut - 1);
            a = lab.substr(0, cut); b = lab.substr(cut + 1); textTop(a, rl, x0, ly, C(0xE8C98A)); textTop(b, rl, x0, ly + lh(a, rl), C(0xE8C98A)); }
        float cy = y + r.h / 2.f; const std::string& k = r.key;
        if (k == "music") rangeInput(hits, "music", cx0 + 2, std::ceil(cy - 10), S->music, colW - 4 - 46, cx0 + colW);
        else if (k == "sfx") rangeInput(hits, "sfx", cx0 + 2, std::ceil(cy - 10), S->sfx, colW - 4 - 46, cx0 + colW);
        else if (k == "speed") selectBox(hits, "speed", cx0, cy - 21, colW, 42, speeds[S->speed], M, speedIcons[S->speed]);
        else if (k == "language") {
            TextStyle ls = TS(13.333f, true), lr = TS(13.333f); float wE = textWidth("English", ls) + 30, wN = textWidth("नेपाली", TS(13.333f, !S->nepali ? false : true)) + 30;
            float xN = cx0 + colW - wN, xE = xN - 10 - wE; bool en = !S->nepali; float bh = 37;
            auto btn = [&](const std::string& id, float x, float w, bool act, const std::string& txt) {
                Rectangle rr{ (float)snap(x), (float)snap(cy - bh / 2), (float)(snap(x + w) - snap(x)), bh };
                DrawTexture(boxTex(std::string("lang") + (act ? "a" : "n") + std::to_string((int)rr.width), rr.width, rr.height, 6, act ? rgb(g_pal.gold) : rgb(g_pal.panel), act ? rgb(g_pal.gold) : rgb(g_pal.border), 1), (int)rr.x, (int)rr.y, WHITE);
                TextStyle ts = TS(13.333f, act); float tw = textWidth(txt, ts);
                drawTextAt(txt, ts, rr.x + (rr.width - tw) / 2, std::round(rr.y + 1 + 8 + std::max(lineAsc("English", ts), lineAsc(txt, ts)) + (bh - 2 - 16 - std::max(lh("English", ts), lh(txt, ts))) / 2), act ? C(0x1A0A00) : C(g_pal.cream));
                hits.push_back({ id, rr, -1, true }); };
            btn("lang-en", xE, wE, en, "English"); btn("lang-ne", xN, wN, !en, "नेपाली");
        }
        else if (k == "yourName" || k == "westName" || k == "northName" || k == "eastName") { int ni = k == "yourName" ? 0 : k == "westName" ? 1 : k == "northName" ? 2 : 3;
            textInput(hits, "name-" + std::to_string(ni), cx0, cy - 20, colW, 40, S->names[ni], S->focusName == ni, 20, S->time); }
        else if (k == "startingDealer") selectBox(hits, "dealer", cx0, cy - 21, colW, 42, dealers[S->startDealer], M);
        else if (k == "dealerRotation") selectBox(hits, "rotation", cx0, cy - 21, colW, 42, rots[S->rotation], M);
        else if (k == "tieRule") selectBox(hits, "tie", cx0, cy - 21, colW, 42, ties[S->tie], M);
        else if (k == "mustHoldTrump") checkbox(hits, "must-hold", cx0 + colW - 18 - 3, cy - 9, S->mustHoldTrump, { x0 - 8, y - 4, colInner + 16, r.h + 8 }, M);
        else if (k == "requireFaceCard") checkbox(hits, "require-face", cx0 + colW - 18 - 3, cy - 9, S->requireFace, { x0 - 8, y - 4, colInner + 16, r.h + 8 }, M);
        else if (k == "aiDifficulty") selectBox(hits, "difficulty", cx0, cy - 21, colW, 42, diffs[S->difficulty], M);
        else if (k == "aiMemory") selectBox(hits, "memory", cx0, cy - 21, colW, 42,
                                            std::to_string(S->aiMemoryTricks) + " " + t("tricks"), M);
        else if (k == "matchLength") selectBox(hits, "match", cx0, cy - 21, colW, 42, mlen, M);
        y += r.h + gap;
    }
    y = std::max(yc[0], yc[1]);   // the Reset block sits below both columns
    // Reset is a quiet secondary button and asks before wiping anything.
    auto smallBtn = [&](const std::string& hid, float bx, float by, float bw, float bh2, const std::string& label, P fill, P hoverFill, P border) {
        Rectangle rr{ (float)snap(bx), (float)snap(by), (float)(snap(bx + bw) - snap(bx)), (float)(snap(by + bh2) - snap(by)) };
        const bool hov = CheckCollisionPointRec(M, rr);
        DrawTexture(boxTex("rstb" + hid + (hov ? "h" : "n") + std::to_string((int)rr.width) + "x" + std::to_string((int)rr.height),
                           rr.width, rr.height, 8, hov ? hoverFill : fill, border, 1.5f), (int)rr.x, (int)rr.y, WHITE);
        TextStyle bts = TS(16, false, 16 * .08f); const float btw = textWidth(label, bts);
        textTop(label, bts, rr.x + (rr.width - btw) / 2.f, rr.y + (rr.height - lh(label, bts)) / 2.f, C(g_pal.buttonText));
        hits.push_back({ hid, rr, -1, true }); };
    TextStyle rs = TS(16, false, 16 * .08f);
    if (!S->confirmReset) {
        const float rw = textWidth(t("reset"), rs) + 56 + 4;
        smallBtn("btn-reset", (W - rw) / 2.f, y, rw, btnH, t("reset"), rgb(0, .22f), rgb(0, .45f), rgb(g_pal.border));
    } else {
        const std::string ask = t("resetAsk");
        textCenter(ask, TS(16), W / 2.f, y, C(0xE8C98A));
        const float by2 = y + askH, noW = textWidth(t("no"), rs) + 56, yesW = textWidth(t("yes"), rs) + 56, gap2 = 14.f;
        const float bx = (W - (noW + gap2 + yesW)) / 2.f;
        smallBtn("btn-reset-no", bx, by2, noW, btnH, t("no"), rgb(0, .22f), rgb(0, .45f), rgb(g_pal.border));
        smallBtn("btn-reset-yes", bx + noW + gap2, by2, yesW, btnH, t("yes"), rgb(0x7a1f2b), rgb(0x9a2a38), rgb(0xC9553F));
    }
    // Rows scrolled out of the viewport must not be clickable: clip each hit to
    // the viewport and drop the ones that are completely hidden.
    for (size_t i = hits.size(); i-- > hitStart;) {
        const Rectangle c = GetCollisionRec(hits[i].r, view);
        if (c.width <= 0.f || c.height <= 0.f) hits.erase(hits.begin() + (long)i);
        else hits[i].r = c;
    }
    // Edge fades + thin scrollbar: the list visibly continues past the panel edge.
    if (scroll > 0.5f)
        DrawRectangleGradientV((int)view.x, (int)view.y, (int)view.width, 16, C(g_pal.panel, 1.f), C(g_pal.panel, 0.f));
    if (scroll < scrollMax - 0.5f)
        DrawRectangleGradientV((int)view.x, (int)(view.y + view.height - 16), (int)view.width, 16, C(g_pal.panel, 0.f), C(g_pal.panel, 1.f));
    if (scrollMax > 0.f) {
        const float th = std::max(24.f, view.height * view.height / (view.height + scrollMax));
        const float ty = view.y + (view.height - th) * (scroll / scrollMax);
        DrawRectangleRounded({ view.x + view.width - 7, ty, 3.f, th }, 1.f, 4, C(g_pal.gold, .5f));
    }
    EndScissorMode();
}

// ───────────────────────────── STATS ─────────────────────────────
void Ui::stats() {
    DrawTexture(homeBg(W, H, false, true), 0, 0, WHITE);
    { TextStyle bs = TS(16.8f); std::string lab = t("back"); float w = textWidth(lab, bs) + 34, h = lh(lab, bs) + 18;
      Rectangle r{ 18, 18, (float)snap(18 + w) - 18, (float)snap(18 + h) - 18 }; bool hov = CheckCollisionPointRec(M, r);
      DrawTexture(boxTex(std::string("back") + (hov ? "h" : "n") + std::to_string((int)r.width) + "x" + std::to_string((int)r.height), r.width, r.height, 8, rgb(0, hov ? .5f : .25f), rgb(g_pal.gold, .4f), 1), 18, 18, WHITE);
      textTop(lab, bs, 35, 27, C(g_pal.cream)); hits.push_back({ "btn-stats-back", r, -1, true }); }
    const float pad = clampf(W * .03f, 16, 30), pw = std::min(620.f, W * .92f), maxH = H * .86f, inner = pw - 4 - 2 * pad;
    TextStyle h2 = TS(24, true, 2.4f), h3 = TS(18.72f, true, 1.872f), gs = TS(clampf(W * .016f, 12.8f, 15.2f)), hs = TS(clampf(W * .015f, 12.f, 14.4f)), bs = TS(24, false, 1.92f);
    const int gl = lh("Ag", gs), hl = lh("Ag", hs);
    float decided = (float)(S->stWin0 + S->stWin1);
    std::string rate = decided > 0 ? std::to_string((int)std::lround(100.f * S->stWin0 / decided)) + "%" : "–";
    std::vector<std::pair<std::string, std::string>> items = {
        { t("roundsPlayed"), std::to_string(S->stRounds) }, { t("yourWins"), std::to_string(S->stWin0) }, { t("opponentWins"), std::to_string(S->stWin1) },
        { t("winRate"), rate }, { t("ties"), std::to_string(S->stTies) }, { t("sweeps"), std::to_string(S->stSweeps) },
        { t("matchesWon"), std::to_string(S->stMatch0) + " : " + std::to_string(S->stMatch1) } };
    int gridRows = ((int)items.size() + 1) / 2; float cell = 5 + gl + 5 + 1, gridH = gridRows * cell + (gridRows - 1) * 8;
    float listMax = H * .30f, listH = std::min(listMax, (float)S->history.size() * (5 + hl + 5 + 1));
    float btnH = 4 + 16 + lh(t("resetStats"), bs);
    float content = lh(t("statsTitle"), h2) + 12 + gridH + 14 + lh(t("recentRounds"), h3) + 12 + listH + 14 + btnH;
    float ph = std::min(maxH, content + 4 + 2 * pad), px_ = (W - pw) / 2.f, py = (H - ph) / 2.f;
    Rectangle pr{ (float)snap(px_), (float)snap(py), (float)(snap(px_ + pw) - snap(px_)), (float)(snap(py + ph) - snap(py)) };
    Texture2D& panel = cached("stpanel" + std::to_string((int)pr.width) + "x" + std::to_string((int)pr.height), [&] {
        Canvas c((int)pr.width + 160, (int)pr.height + 200); float x = 80, y = 60;       // stats-panel has no outer shadow
        fillRR(c, x, y, pr.width, pr.height, 14, solid(rgb(g_pal.panel, .96f))); ringRR(c, x, y, pr.width, pr.height, 14, 2, rgb(g_pal.border)); return c; });
    DrawTexture(panel, (int)pr.x - 80, (int)pr.y - 60, WHITE);
    float x0 = px_ + 2 + pad, y = py + 2 + pad; Color cream = C(g_pal.cream);
    textCenter(t("statsTitle"), h2, W / 2.f, y, C(0xE8C98A)); y += lh(t("statsTitle"), h2) + 12;
    float cw = (inner - 18) / 2.f;
    for (size_t i = 0; i < items.size(); ++i) {
        int col = (int)(i % 2), row = (int)(i / 2); float x = x0 + col * (cw + 18), yy = y + row * (cell + 8);
        textTop(items[i].first, gs, x + 2, yy + 5, cream); float vw = textWidth(items[i].second, TS(gs.size, true));
        textTop(items[i].second, TS(gs.size, true), x + cw - 2 - vw, yy + 5, C(g_pal.cyan));
        drawDashRow(x, yy + cell - 1, cw, rgb(g_pal.border, .4f));
    }
    y += gridH + 14; textCenter(t("recentRounds"), h3, W / 2.f, y, C(0xE8C98A)); y += lh(t("recentRounds"), h3) + 12;
    BeginScissorMode((int)x0, (int)y, (int)inner, (int)std::max(listH, 1.f));
    float ly = y;
    for (int k = (int)S->history.size() - 1; k >= 0; --k) {
        const auto& r = S->history[k]; std::string lab = r.winnerTeam == -1 ? t("tie") : r.winnerTeam == 0 ? t("yourTeam") : t("opponents");
        Color lc = r.winnerTeam == -1 ? C(0xC4A882) : r.winnerTeam == 0 ? C(g_pal.cyan) : C(0xE8C98A);
        std::string left = "R" + std::to_string(r.round) + " · ";
        float w1 = textTop(left, hs, x0 + 4, ly + 5, cream); textTop(lab, hs, x0 + 4 + w1, ly + 5, lc);
        std::string det = t("tens") + " " + std::to_string(r.tens0) + ":" + std::to_string(r.tens1) + (r.sweep ? " · " + t("sweepShort") : "");
        float dw = textWidth(det, hs); textTop(det, hs, x0 + inner - 4 - dw, ly + 5, cream);
        drawDashRow(x0, ly + 5 + hl + 5, inner, rgb(g_pal.border, .35f)); ly += 5 + hl + 5 + 1;
    }
    EndScissorMode(); y += listH + 14;
    float bw = textWidth(t("resetStats"), bs) + 44 + 4; woodButton("btn-reset-stats", hits, (W - bw) / 2.f, y, bw, btnH, t("resetStats"), bs, M, Down);
}

// ───────────────────────────── HOW TO PLAY (#9) ─────────────────────────────
namespace {
// Greedy word wrap. Splitting on ASCII spaces keeps every UTF-8 sequence (and
// therefore every shaped Devanagari cluster from the #38 atlas) intact.
std::vector<std::string> wrapLines(const std::string& text, const TextStyle& s,
                                   float maxWidth) {
    std::vector<std::string> lines;
    std::istringstream words(text);
    std::string word, line;
    while (words >> word) {
        const std::string candidate = line.empty() ? word : line + " " + word;
        if (!line.empty() && textWidth(candidate, s) > maxWidth) {
            lines.push_back(line);
            line = word;
        } else {
            line = candidate;
        }
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}
} // namespace

void Ui::howTo() {
    DrawTexture(homeBg(W, H, false, true), 0, 0, WHITE);
    { // back button (top-left), same widget idiom as settings and stats
        TextStyle bs = TS(16.8f); std::string lab = t("back"); float w = textWidth(lab, bs) + 34, h = lh(lab, bs) + 18;
        Rectangle r{ 18, 18, (float)snap(18 + w) - 18, (float)snap(18 + h) - 18 }; bool hov = CheckCollisionPointRec(M, r);
        DrawTexture(boxTex(std::string("back") + (hov ? "h" : "n") + std::to_string((int)r.width) + "x" + std::to_string((int)r.height), r.width, r.height, 8,
                           rgb(0, hov ? .5f : .25f), rgb(g_pal.gold, .4f), 1), 18, 18, WHITE);
        textTop(lab, bs, 35, 27, C(g_pal.cream)); hits.push_back({ "btn-howto-back", r, -1, true }); }
    const float pad = clampf(W * .03f, 16, 30), pw = std::min(960.f, W * .92f), maxH = H * .88f, inner = pw - 4 - 2 * pad;
    TextStyle h2 = TS(clampf(W * .022f, 19.2f, 26.f), true, 2.6f), h3 = TS(clampf(W * .015f, 14.f, 17.f), true, 1.7f),
               ps = TS(clampf(W * .0135f, 12.f, 15.2f));
    struct Item { const char* title; const char* body; };
    const Item items[] = {
        { "howToGoal", "howToGoalBody" }, { "howToTeams", "howToTeamsBody" },
        { "howToDeal", "howToDealBody" }, { "howToPlay", "howToPlayBody" },
        { "howToWin", "howToWinBody" }, { "howToMatch", "howToMatchBody" } };
    std::vector<std::vector<std::string>> wrapped;
    float content = lh(t("howTo"), h2) + 14, lineH = lh("Ag", ps);
    for (const Item& it : items) {
        std::vector<std::string> lines = wrapLines(t(it.body), ps, inner - 20);
        wrapped.push_back(lines);
        content += lh(t(it.title), h3) + 5 + static_cast<float>(lines.size()) * lineH + 10;
    }
    content += lh(t("howToTip"), ps) + 12;
    float ph = std::min(maxH, content + 4 + 2 * pad), px_ = (W - pw) / 2.f, py = (H - ph) / 2.f;
    Rectangle pr{ (float)snap(px_), (float)snap(py), (float)(snap(px_ + pw) - snap(px_)), (float)(snap(py + ph) - snap(py)) };
    Texture2D& panel = cached("htpanel" + std::to_string((int)pr.width) + "x" + std::to_string((int)pr.height), [&] {
        Canvas c((int)pr.width + 160, (int)pr.height + 200); float x = 80, y = 60;
        shadowRR(c, x, y, pr.width, pr.height, 14, 0, 24, 60, 0, rgb(0, .55f), false, x, y, pr.width, pr.height, 14);
        fillRR(c, x, y, pr.width, pr.height, 14, solid(rgb(g_pal.panel, .96f)));
        shadowRR(c, x, y, pr.width, pr.height, 14, 0, 1, 0, 0, rgb(g_pal.highlight, .1f), true, x + 2, y + 2, pr.width - 4, pr.height - 4, 12);
        ringRR(c, x, y, pr.width, pr.height, 14, 2, rgb(g_pal.border)); return c; });
    DrawTexture(panel, (int)pr.x - 80, (int)pr.y - 60, WHITE);
    float x0 = px_ + 2 + pad, y = py + 2 + pad;
    textCenter(t("howTo"), h2, W / 2.f, y, C(0xE8C98A)); y += lh(t("howTo"), h2) + 14;
    for (size_t i = 0; i < 6; ++i) {
        const std::string title = t(items[i].title);
        textTop(title, h3, x0, y, C(g_pal.gold)); y += lh(title, h3) + 5;
        for (const std::string& line : wrapped[i]) { textTop(line, ps, x0 + 16, y, C(g_pal.cream, .95f)); y += lineH; }
        drawDashRow(x0, y + 4, inner, rgb(g_pal.border, .35f)); y += 10;
    }
    textCenter(t("howToTip"), ps, W / 2.f, y, C(0xC4A882));
}

// ───────────────────────── HOST SCREEN (#12) ──────────────────────────
void Ui::hostScreen() {
    DrawTexture(homeBg(W, H, false, true), 0, 0, WHITE);
    {  // back button (top-left), same control as the other secondary screens
        TextStyle bs = TS(16.8f); std::string lab = t("back");
        float w = textWidth(lab, bs) + 34, h = lh(lab, bs) + 18;
        Rectangle r{ 18, 18, (float)snap(18 + w) - 18, (float)snap(18 + h) - 18 };
        bool hov = CheckCollisionPointRec(M, r);
        DrawTexture(boxTex(std::string("back") + (hov ? "h" : "n") + std::to_string((int)r.width) + "x" + std::to_string((int)r.height), r.width, r.height, 8,
                           rgb(0, hov ? .5f : .25f), rgb(g_pal.gold, .4f), 1), 18, 18, WHITE);
        textTop(lab, bs, 35, 27, C(g_pal.cream)); hits.push_back({ "btn-back", r, -1, true });
    }
    const float pw = std::min(460.f, W * .88f);
    const float maxQr = std::min(280.f, H * .40f);
    hostPanel((W - pw) / 2.f, std::max(70.f, H * .115f), pw, maxQr);
}

void Ui::hostPanel(float x, float y, float pw, float maxQr) {
    TextStyle hs = TS(clampf(pw * .055f, 15, 22), true, 1.5f),
              ips = TS(clampf(pw * .032f, 10.5f, 15.f)),
              small = TS(clampf(pw * .026f, 9.f, 12.f));
    nepali::QrCode qr;
    const bool ok = S->hasHost && nepali::encodeQr(S->hostUrl, qr);
    const int quiet = 3;
    int scale = 2, texSize = 0;
    if (ok) {
        const int cells = qr.size + 2 * quiet;
        scale = std::max(2, std::min(static_cast<int>((pw - 36) / cells),
                                     static_cast<int>(maxQr / cells)));
        texSize = cells * scale;
    }
    // #34: hotspot status and setup steps share the card with the QR. App
    // rechecks the AP interface every second, so a live toggle is reflected.
    std::vector<std::string> hot;
    if (S->hotspotActive) {
        hot.push_back(t("hotspotOn"));
        const std::string ip = S->hotspotIp.empty() ? S->hostIp : S->hotspotIp;
        if (!ip.empty()) hot.push_back(t("hotspotIp") + " " + ip);
    } else {
        hot.push_back(t("hotspotOff"));
        hot.push_back(t("hotspotStep1"));
        hot.push_back(t("hotspotStep2"));
        hot.push_back(t("hotspotStep3"));
    }
    hot.push_back(t("hotspotWarn"));
    std::vector<std::string> hotLines;
    for (const auto& s : hot)
        for (const auto& line : wrapLines(s, small, pw - 20)) hotLines.push_back(line);
    const float ph = 44 + (ok ? static_cast<float>(texSize) : 30.f) + 92.f
                   + (hotLines.empty() ? 0.f : 12.f + hotLines.size() * lh("A", small));
    Rectangle pr{ (float)snap(x), (float)snap(y), (float)snap(pw), (float)snap(ph) };
    Texture2D& panel = cached("hostpanel" + std::to_string((int)pr.width) + "x" + std::to_string((int)pr.height), [&] {
        Canvas c((int)pr.width + 40, (int)pr.height + 40); float ox = 20, oy = 20;
        shadowRR(c, ox, oy, pr.width, pr.height, 12, 0, 16, 44, 0, rgb(0, .55f), false, ox, oy, pr.width, pr.height, 12);
        fillRR(c, ox, oy, pr.width, pr.height, 12, solid(rgb(g_pal.panel, .96f)));
        ringRR(c, ox, oy, pr.width, pr.height, 12, 2, rgb(g_pal.border)); return c; });
    DrawTexture(panel, snap(x) - 20, snap(y) - 20, WHITE);
    float cx = x + pw / 2.f, yy = y + 12;
    textCenter(t("host"), hs, cx, yy, C(g_pal.gold)); yy += lh(t("host"), hs) + 8;
    if (!ok) {
        textCenter(t("noLan"), ips, cx, yy, C(g_pal.cream, .7f));
        yy += lh(t("noLan"), ips) + 8;
    } else {
        textCenter(S->hostIp, ips, cx, yy, C(g_pal.cyan)); yy += lh(S->hostIp, ips) + 2;
        for (const std::string& line : wrapLines(S->hostUrl, small, pw - 24)) {
            textCenter(line, small, cx, yy, C(g_pal.cream, .8f)); yy += lh(line, small);
        }
        yy += 8;
        Texture2D& qrt = cached("qr" + S->hostUrl + "_" + std::to_string(scale), [&] {
            Canvas c(texSize, texSize);
            fillRR(c, 0, 0, (float)texSize, (float)texSize, 0, solid(rgb(0xFFFFFF)));
            for (int my = 0; my < qr.size; ++my)
                for (int mx = 0; mx < qr.size; ++mx)
                    if (qr.dark(mx, my))
                        fillRR(c, (float)((mx + quiet) * scale), (float)((my + quiet) * scale),
                               (float)scale, (float)scale, 0, solid(rgb(0x000000)));
            return c; });
        DrawTexture(qrt, snap(cx - texSize / 2.f), snap(yy), WHITE);
        yy += texSize + 8;
        textCenter(t("scanToJoin"), small, cx, yy, C(g_pal.cream, .7f));
        yy += lh(t("scanToJoin"), small) + 4;
        const std::string tcp = upper(t("nativeTcp")) + " " + S->hostIp + ":" + std::to_string(S->hostTcpPort);
        textCenter(tcp, small, cx, yy, C(g_pal.cream, .55f));
    }
    yy += 8;
    drawDashRow(x + 12, yy, pw - 24, rgb(g_pal.border, .4f));
    yy += 8;
    for (std::size_t i = 0; i < hotLines.size(); ++i) {
        const bool warn = i + 1 == hotLines.size();
        const uint32_t col = warn ? 0xE8A05A : (S->hotspotActive ? g_pal.cyan : g_pal.cream);
        textCenter(hotLines[i], small, cx, yy, C(col, warn ? .95f : .8f));
        yy += lh(hotLines[i], small);
    }
}

// ───────────────────────── JOIN BY IP / CODE (#24) ─────────────────────
// Local-only screen: it never sends a scene command to the host. The app owns
// the typed text and switches its NetLink to TcpLink on CONNECT.
void Ui::join() {
    TextStyle bg = TS(clampf(W * .012f, 10.f, 14.f));
    Texture2D& bgTex = cached("joinbg" + std::to_string(W), [&] {
        Canvas c(W, H);
        fillRR(c, 0, 0, (float)W, (float)H, 0,
               radialGradient(W * .5f, H * .42f, W * .7f, H * .8f,
                              {{rgb(g_pal.feltDark), 0}, {rgb(g_pal.feltDeep), 1}}));
        return c; });
    DrawTexture(bgTex, 0, 0, WHITE);

    // #35: grow the panel for the paired-device list when Bluetooth exists.
    const int shownRows = std::min(3, (int)S->tables.size()) +
                          (S->btAvailable ? (S->btDevices.empty() ? 1 : std::min(3, (int)S->btDevices.size())) : 0);
    const float pw = clampf(W * .46f, 360, 620),
                ph = clampf(H * .50f + shownRows * 38.f, 360, 640);
    const float x = (W - pw) / 2.f, y = (H - ph) / 2.f;
    Texture2D& panel = cached("joinpanel" + std::to_string((int)pw) + "x" + std::to_string((int)ph), [&] {
        Canvas c((int)pw + 40, (int)ph + 40); float ox = 20, oy = 20;
        shadowRR(c, ox, oy, pw, ph, 14, 0, 18, 48, 0, rgb(0, .55f), false, ox, oy, pw, ph, 14);
        fillRR(c, ox, oy, pw, ph, 14, solid(rgb(g_pal.panel, .97f)));
        ringRR(c, ox, oy, pw, ph, 14, 2, rgb(g_pal.border)); return c; });
    DrawTexture(panel, snap(x) - 20, snap(y) - 20, WHITE);

    TextStyle hs = TS(clampf(W * .026f, 20.f, 31.f), true, 1.5f),
               hint = TS(clampf(W * .0135f, 11.f, 16.f)),
               lab = TS(clampf(W * .016f, 13.f, 19.f), true),
               field = TS(clampf(W * .021f, 16.f, 25.f));
    const float cx = W / 2.f;
    float yy = y + 22;
    textCenter(t("joinTitle"), hs, cx, yy, C(g_pal.gold)); yy += lh(t("joinTitle"), hs) + 12;
    for (const auto& line : wrapLines(t("joinHint"), hint, pw - 48)) {
        textCenter(line, hint, cx, yy, C(g_pal.cream, .78f)); yy += lh(line, hint);
    }
    yy += 14;
    textTop(t("joinAddress"), lab, x + 28, yy, C(0xE8C98A)); yy += lh(t("joinAddress"), lab) + 6;

    const float fw = pw - 56, fh = 4 + 18 + lh("A", field);
    Rectangle fr{ (float)snap(x + 28), (float)snap(yy), (float)snap(fw), (float)snap(fh) };
    Texture2D& box = boxTex("joinfield" + std::to_string((int)fr.width) + "x" + std::to_string((int)fr.height),
                            fr.width, fr.height, 8, rgb(0x140A04, .95f),
                            rgb(S->joinFocus ? g_pal.cyan : g_pal.border), S->joinFocus ? 2.5f : 1.5f);
    DrawTexture(box, (int)fr.x, (int)fr.y, WHITE);
    hits.push_back({ "join-field", fr, 0, true });
    const std::string shown = S->joinText.empty() ? std::string("192.168.1.4") : S->joinText;
    const uint32_t col = S->joinText.empty() ? 0x8B7459 : g_pal.cream;
    std::string view = shown;
    if (S->joinFocus) view += "|";
    textTop(view, field, fr.x + 12, fr.y + 5, C(col));
    yy += fh + 18;

    const float bh = 4 + 18 + lh("CONNECT", hint);
    const std::string connect = t("joinConnect"), back = t("back");
    const float bw = std::max(150.f, textWidth(connect, hint) + 48);
    woodButton("btn-join-connect", hits, cx - bw - 10, yy, bw, bh, connect, hint, M, Down);
    const float bw2 = std::max(150.f, textWidth(back, hint) + 48);
    woodButton("btn-join-back", hits, cx + 10, yy, bw2, bh, back, hint, M, Down);

    // #33: tables heard over UDP, tap one to join without typing an address.
    yy += bh + 18;
    textTop(t("tablesTitle"), hint, x + 28, yy, C(g_pal.gold));
    yy += lh(t("tablesTitle"), hint) + 8;
    if (S->tables.empty()) {
        textTop(t("scanning"), hint, x + 28, yy, C(g_pal.cream, .6f));
    } else {
        for (std::size_t i = 0; i < S->tables.size() && i < 3; ++i) {
            const auto& tb = S->tables[i];
            const std::string label = tb.label + "  ·  " + tb.host + ":" + std::to_string(tb.port);
            Rectangle r{ (float)snap(x + 28), (float)snap(yy),
                         (float)snap(pw - 56), (float)snap(32) };
            const bool hov = CheckCollisionPointRec(M, r);
            DrawTexture(boxTex("jointable" + std::to_string(i) + (hov ? "h" : "n") +
                               std::to_string((int)r.width) + "x" + std::to_string((int)r.height),
                               r.width, r.height, 8,
                               rgb(hov ? g_pal.cyan : g_pal.panel, .65f),
                               rgb(g_pal.border), 1), (int)r.x, (int)r.y, WHITE);
            textTop(label, hint, r.x + 10, r.y + 8, C(g_pal.cream));
            hits.push_back({ "join-table-" + std::to_string(i), r, (int)i, true });
            yy += 38;
        }
    }

    // #35: paired Bluetooth devices on Android; tap one to join over RFCOMM.
    if (S->btAvailable) {
        yy += 10;
        const std::string head = t("btDevices");
        textTop(head, hint, x + 28, yy, C(g_pal.gold));
        yy += lh(head, hint) + 8;
        if (S->btDevices.empty()) {
            textTop(t("btNone"), hint, x + 28, yy, C(g_pal.cream, .6f));
        } else {
            for (std::size_t i = 0; i < S->btDevices.size() && i < 3; ++i) {
                const auto& dev = S->btDevices[i];
                const std::string label = dev.label + "  ·  " + dev.host;
                Rectangle r{ (float)snap(x + 28), (float)snap(yy),
                             (float)snap(pw - 56), (float)snap(32) };
                const bool hov = CheckCollisionPointRec(M, r);
                DrawTexture(boxTex("btjoin" + std::to_string(i) + (hov ? "h" : "n") +
                                   std::to_string((int)r.width) + "x" + std::to_string((int)r.height),
                                   r.width, r.height, 8,
                                   rgb(hov ? g_pal.cyan : g_pal.panel, .65f),
                                   rgb(g_pal.border), 1), (int)r.x, (int)r.y, WHITE);
                textTop(label, hint, r.x + 10, r.y + 8, C(g_pal.cream));
                hits.push_back({ "join-bt-" + std::to_string(i), r, (int)i, true });
                yy += 38;
            }
        }
    }
}

// ───────────────────────────── LOBBY (#23) ─────────────────────────────
void Ui::lobby() {
    DrawTexture(homeBg(W, H, false, true), 0, 0, WHITE);
    { // back button (top-left), same widget idiom as settings / how-to
        TextStyle bs = TS(16.8f); std::string lab = t("back"); float w = textWidth(lab, bs) + 34, h = lh(lab, bs) + 18;
        Rectangle r{ 18, 18, (float)snap(18 + w) - 18, (float)snap(18 + h) - 18 };
        bool hov = CheckCollisionPointRec(M, r);
        DrawTexture(boxTex(std::string("lobbyback") + (hov ? "h" : "n") + std::to_string((int)r.width) + "x" + std::to_string((int)r.height), r.width, r.height, 8,
                           rgb(0, hov ? .5f : .25f), rgb(g_pal.gold, .4f), 1), 18, 18, WHITE);
        textTop(lab, bs, 35, 27, C(g_pal.cream)); hits.push_back({ "btn-lobby-back", r, -1, true });
    }
    const float pad = clampf(W * .03f, 16, 30), pw = std::min(860.f, W * .92f),
                maxH = H * .9f, inner = pw - 4 - 2 * pad;
    TextStyle h2 = TS(clampf(W * .024f, 19.2f, 27.2f), true, 2.6f),
              ps = TS(clampf(W * .0135f, 12.f, 15.2f)),
              cs = TS(clampf(W * .017f, 13.6f, 18.f), true, 1.f),
              sts = TS(clampf(W * .0115f, 10.f, 13.f));
    const std::vector<std::string> body = wrapLines(t("lobbyBody"), ps, inner);
    const float lineH = lh("Ag", ps);
    int joined = 0; for (bool b : S->seats) if (b) ++joined;
    const std::string count = upper(t("players")) + "  " + std::to_string(joined) + " / 4";
    const std::string status = S->local ? t("hostLocal") : t("waiting");
    const float cardH = clampf(H * .20f, 108, 152);
    const float btnH = 2 + 20 + lh(t("startGame"), TS(16, false, 1.28f));
    float content = lh(t("lobby"), h2) + 10 + static_cast<float>(body.size()) * lineH + 12
                  + lh(count, cs) + 8 + cardH + 12 + lh(status, ps) + 16 + btnH;
    float ph = std::min(maxH, content + 4 + 2 * pad), px_ = (W - pw) / 2.f, py = (H - ph) / 2.f;
    Rectangle pr{ (float)snap(px_), (float)snap(py), (float)(snap(px_ + pw) - snap(px_)), (float)(snap(py + ph) - snap(py)) };
    Texture2D& panel = cached("lobpanel" + std::to_string((int)pr.width) + "x" + std::to_string((int)pr.height), [&] {
        Canvas c((int)pr.width + 160, (int)pr.height + 200); float x = 80, y = 60;
        shadowRR(c, x, y, pr.width, pr.height, 14, 0, 24, 60, 0, rgb(0, .55f), false, x, y, pr.width, pr.height, 14);
        fillRR(c, x, y, pr.width, pr.height, 14, solid(rgb(g_pal.panel, .96f)));
        shadowRR(c, x, y, pr.width, pr.height, 14, 0, 1, 0, 0, rgb(g_pal.highlight, .1f), true, x + 2, y + 2, pr.width - 4, pr.height - 4, 12);
        ringRR(c, x, y, pr.width, pr.height, 14, 2, rgb(g_pal.border)); return c; });
    DrawTexture(panel, (int)pr.x - 80, (int)pr.y - 60, WHITE);

    float x0 = px_ + 2 + pad, y = py + 2 + pad;
    textCenter(t("lobby"), h2, W / 2.f, y, C(0xE8C98A)); y += lh(t("lobby"), h2) + 10;
    for (const std::string& line : body) { textCenter(line, ps, W / 2.f, y, C(g_pal.cream, .8f)); y += lineH; }
    y += 12;
    textCenter(count, cs, W / 2.f, y, C(g_pal.cyan)); y += lh(count, cs) + 8;

    const char* dirs[4] = { "south", "west", "north", "east" };
    const float gap = 10.f, cw = (inner - gap * 3) / 4.f;
    for (int i = 0; i < 4; ++i) {
        float cx = x0 + i * (cw + gap);
        const bool mine = S->seats[i] && i == S->mySeat;
        const bool taken = S->seats[i];
        const bool canJoin = !S->local && S->connected && !taken;
        const std::string head = upper(t(dirs[i]));
        std::string stateText = mine ? upper(t("you"))
                               : taken ? (S->names[i].empty() ? upper(t("joined")) : S->names[i])
                               : S->local ? upper(t("ai")) : t("open");
        const std::vector<std::string> lines = wrapLines(stateText, sts, cw - 16);
        Rectangle r{ (float)snap(cx), (float)snap(y), (float)(snap(cx + cw) - snap(cx)), (float)(snap(y + cardH) - snap(y)) };
        bool hov = canJoin && CheckCollisionPointRec(M, r);
        Texture2D& tx = cached("lobbyseat" + std::to_string(i) + (mine ? "m" : taken ? "t" : S->local ? "a" : "o") +
                               (hov ? "h" : "") + std::to_string((int)r.width) + "x" + std::to_string((int)r.height), [&] {
            Canvas c((int)r.width, (int)r.height);
            fillRR(c, 0, 0, r.width, r.height, 10, solid(rgb(g_pal.panel, .96f)));
            ringRR(c, 0, 0, r.width, r.height, 10, mine ? 2.f : 1.f,
                   mine ? rgb(g_pal.gold) : hov ? rgb(g_pal.cyan) : rgb(g_pal.border)); return c; });
        DrawTexture(tx, (int)r.x, (int)r.y, WHITE);
        float blockH = lh(head, cs) + 8;
        for (const std::string& line : lines) blockH += lh(line, sts);
        float base = y + (cardH - blockH) / 2.f;
        textCenter(head, cs, cx + cw / 2.f, base, mine ? C(g_pal.gold) : C(g_pal.cream));
        float ly = base + lh(head, cs) + 8;
        for (const std::string& line : lines) {
            textCenter(line, sts, cx + cw / 2.f, ly, mine ? C(g_pal.cyan) : C(g_pal.cream, .78f));
            ly += lh(line, sts);
        }
        hits.push_back({ "seat-" + std::to_string(i), r, i, canJoin });
    }
    y += cardH + 12;
    textCenter(status, ps, W / 2.f, y, C(g_pal.cream, .66f)); y += lh(status, ps) + 16;
    TextStyle bs = TS(16, false, 1.28f); float bw = textWidth(t("startGame"), bs) + 56 + 4;
    woodButton("btn-start", hits, (W - bw) / 2.f, y, bw, btnH, t("startGame"), bs, M, Down);
}

// ───────────────────────────── GAMEPLAY ─────────────────────────────
namespace {
CardLook look(const UiCard& c, float w, float h, int variant /*0 normal 1 hover 2 hint 3 won 4 trumpdlg*/) {
    CardLook l; l.w = w; l.h = h; l.label = rankLabel(c.rank); l.suit = c.suit; l.black = !isRed(c.suit); l.border = 1.5f; l.radius = 7;
    if (variant == 0) l.outer = { { -3, 0, 6, 0, rgb(0, .22f) }, { 2, 3, 8, 0, rgb(0, SHADOW_A) } };
    if (variant == 1) l.outer = { { 0, 0, 0, 2, rgb(g_pal.gold) }, { 0, 12, 22, 0, rgb(0, .55f) } };
    if (variant == 2) l.outer = { { 0, 0, 0, 3, rgb(g_pal.cyan) }, { 0, 10, 22, 0, rgb(0, .55f) } };
    if (variant == 3) l.outer = { { 0, 0, 0, 3, rgb(g_pal.gold) }, { 0, 0, 22, 0, rgb(g_pal.gold, .85f) }, { 2, 3, 12, 0, rgb(0, SHADOW_A) } };
    if (variant == 4) l.outer = { { 0, 6, 16, 0, rgb(0, .45f) } };
    if (variant == 5) l.outer = { { 2, 3, 8, 0, rgb(0, SHADOW_A) } };      // trick card
    return l;
}
UiCard cardFromId(const std::string& id) {
    UiCard c;
    if (id.size() >= 2) { c.suit = id[0]; c.rank = std::atoi(id.c_str() + 1); }
    return c;
}
std::string cardId(const UiCard& c) { return std::string(1, c.suit) + std::to_string(c.rank); }
std::string cardKey(const UiCard& c, float w, float h, int v, bool dim) { return std::string("card") + c.suit + std::to_string(c.rank) + "_" + std::to_string(snap(w * 100)) + "_" + std::to_string(snap(h * 100)) + "_" + std::to_string(v) + (dim ? "d" : ""); }
Texture2D& cardTex(const UiCard& c, float w, float h, int v, bool dim = false) {
    w = std::round(w); h = std::round(h);     // Chromium paints the pixel-snapped border box
    return cached(cardKey(c, w, h, v, dim), [&] { Canvas cv = makeCard(look(c, w, h, v)); if (dim) filterBrightnessSaturate(cv, 1.f, .7f); return cv; });
}
Texture2D& backTex(float w, float h) {
    w = std::round(w); h = std::round(h);
    return cached("back_" + std::to_string(snap(w * 100)) + "_" + std::to_string(snap(h * 100)), [&] {
        CardLook l; l.w = w; l.h = h; l.back = true; l.border = 2; l.radius = 7; l.outer = { { 2, 3, 8, 0, rgb(0, SHADOW_A) } }; return makeCard(l); });
}
Texture2D& backTexWon(float w, float h) {   // won trick slot can only be a face; kept for symmetry
    return backTex(w, h);
}
void drawCardTex(Texture2D& tx, float w, float h, float cx, float cy, float deg,
                 Color tint = WHITE, float scaleX = 1.0f) {
    // layout box is w x h (fractional); the painted box is the pixel-snapped one
    float sw = std::round(w), sh = std::round(h);
    int pad = (tx.width - (int)sw) / 2; w = sw; h = sh;
    int dq = (int)std::lround(deg); if (dq % 90 == 0) {                 // axis-aligned: snap the visual rect to whole pixels
        bool sideways = (std::abs(dq) / 90) % 2 == 1; float hx = sideways ? h / 2 : w / 2, hy = sideways ? w / 2 : h / 2;
        cx = std::round(cx - hx) + hx; cy = std::round(cy - hy) + hy; }
    scaleX = clampf(scaleX, 0.0f, 1.0f);
    // #47: squash the destination rect about the card centre to fake a card
    // turning about its vertical axis; the origin moves in step so rotation
    // still pivots on the same point.
    const float dw = tx.width * scaleX;
    Rectangle src{ 0, 0, (float)tx.width, (float)tx.height }, dst{ cx, cy, dw, (float)tx.height };
    DrawTexturePro(tx, src, dst, { (pad + w / 2.f) * scaleX, pad + h / 2.f }, deg, tint);
}
Texture2D& miniTex(bool vertical, float w, float h) {
    return cached(std::string("mini") + (vertical ? "v" : "h") + std::to_string(snap(w * 100)), [&] {
        Canvas c((int)std::ceil(w) + 12, (int)std::ceil(h) + 12); float x = 6, y = 6;
        shadowRR(c, x, y, w, h, 3, 0, 1, 3, 0, rgb(0, .5f), false, x, y, w, h, 3);
        fillRR(c, x, y, w, h, 3, vertical ? stripes(90, w - 2, h - 2, rgb(0x7a1f2b), 4, rgb(0x5e1620), 4) : stripes(45, w - 2, h - 2, rgb(0x7a1f2b), 3, rgb(0x5e1620), 3), 1, 1);
        ringRR(c, x, y, w, h, 3, 1, rgb(0xE8D7A8)); return c; });
}
} // namespace

void Ui::drawDragCard(char suit, int rank, Vector2 center, float w, float h,
                      float rotation) {
    Texture2D& tx = cardTex(UiCard{suit, rank}, w, h, 1);
    drawCardTex(tx, w, h, center.x, center.y, rotation);
}

// #1: soft radial glow behind the active fan. Rasterised once; the frame loop
// only varies the tint alpha, so the pulse costs one textured quad per frame.
static Texture2D& turnGlowTex(int w, int h) {
    return cached(std::string("turnglow") + std::to_string(w) + "x" + std::to_string(h), [=] {
        Canvas c(w, h);
        fillRR(c, 0, 0, (float)w, (float)h, 0,
               radialGradient(w * .5f, h * .5f, w * .5f, h * .5f,
                              { { rgb(g_pal.cyan, .30f), 0 },
                                { rgb(g_pal.cyan, .10f), .55f },
                                { P{}, 1 } }));
        return c;
    });
}

// ───────────────────────────── #47 shaders ─────────────────────────────
// Two tiny fragment shaders: an additive halo for turn/ten glow, and a soft
// drop shadow derived from a card texture's alpha. Both ship a GLSL ES 100
// variant for Android; if neither compiles the CPU-rasterised fallbacks are
// used instead, so a shader failure never blanks the UI.
static const char* kGlowFs330 = R"GLSL(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec4 glowTint;
uniform float glowTime;
out vec4 finalColor;
void main() {
    vec2 d = fragTexCoord - vec2(0.5);
    float r = clamp(1.0 - length(d) * 2.0, 0.0, 1.0);
    float halo = r * r;
    float shimmer = 0.86 + 0.14 * sin(glowTime * 3.14159265);
    float a = texture(texture0, fragTexCoord).a * (0.65 + 0.7 * halo) * shimmer;
    finalColor = vec4(glowTint.rgb, clamp(a * glowTint.a, 0.0, 1.0));
})GLSL";
static const char* kGlowFs100 = R"GLSL(#version 100
precision mediump float;
varying vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec4 glowTint;
uniform float glowTime;
void main() {
    vec2 d = fragTexCoord - vec2(0.5);
    float r = clamp(1.0 - length(d) * 2.0, 0.0, 1.0);
    float halo = r * r;
    float shimmer = 0.86 + 0.14 * sin(glowTime * 3.14159265);
    float a = texture2D(texture0, fragTexCoord).a * (0.65 + 0.7 * halo) * shimmer;
    gl_FragColor = vec4(glowTint.rgb, clamp(a * glowTint.a, 0.0, 1.0));
})GLSL";
static const char* kShadowFs330 = R"GLSL(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec4 shadowColor;
uniform vec2 texel;
out vec4 finalColor;
void main() {
    float a = 0.0, ws = 0.0;
    for (int y = -4; y <= 4; ++y) {
        for (int x = -4; x <= 4; ++x) {
            float wgt = exp(-0.5 * float(x * x + y * y) / 4.0);
            a += texture(texture0, fragTexCoord + vec2(float(x), float(y)) * texel).a * wgt;
            ws += wgt;
        }
    }
    finalColor = vec4(shadowColor.rgb, clamp(a / ws * shadowColor.a, 0.0, 1.0));
})GLSL";
static const char* kShadowFs100 = R"GLSL(#version 100
precision mediump float;
varying vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec4 shadowColor;
uniform vec2 texel;
void main() {
    float a = 0.0, ws = 0.0;
    for (int y = -4; y <= 4; ++y) {
        for (int x = -4; x <= 4; ++x) {
            float wgt = exp(-0.5 * float(x * x + y * y) / 4.0);
            a += texture2D(texture0, fragTexCoord + vec2(float(x), float(y)) * texel).a * wgt;
            ws += wgt;
        }
    }
    gl_FragColor = vec4(shadowColor.rgb, clamp(a / ws * shadowColor.a, 0.0, 1.0));
})GLSL";

static bool loadFxShader(Shader& out, const char* fs330, const char* fs100) {
    out = LoadShaderFromMemory(nullptr, fs330);
    if (out.id == 0) out = LoadShaderFromMemory(nullptr, fs100);
    return out.id != 0;
}
void Ui::ensureFxShaders() {
    if (glowTried) return;
    glowTried = true;
    if (loadFxShader(glow, kGlowFs330, kGlowFs100)) {
        glowTintLoc = GetShaderLocation(glow, "glowTint");
        glowTimeLoc = GetShaderLocation(glow, "glowTime");
    }
    if (loadFxShader(shadow, kShadowFs330, kShadowFs100)) {
        shadowColorLoc = GetShaderLocation(shadow, "shadowColor");
        shadowTexelLoc = GetShaderLocation(shadow, "texel");
    }
}

void Ui::drawGlow(float x, float y, float w, float h, Color tint) {
    ensureFxShaders();
    const bool shaded = glow.id != 0;
    if (shaded) {
        const float c[4] = { tint.r / 255.f, tint.g / 255.f, tint.b / 255.f, tint.a / 255.f };
        SetShaderValue(glow, glowTintLoc, c, SHADER_UNIFORM_VEC4);
        const float seconds = S ? S->time : 0.0f;
        SetShaderValue(glow, glowTimeLoc, &seconds, SHADER_UNIFORM_FLOAT);
        BeginShaderMode(glow);
    }
    BeginBlendMode(BLEND_ADDITIVE);
    DrawTexture(turnGlowTex(snap(w), snap(h)), snap(x), snap(y), tint);
    EndBlendMode();
    if (shaded) EndShaderMode();
}

void Ui::drawCardShadow(Texture2D& tx, float w, float h, float cx, float cy, float deg) {
    ensureFxShaders();
    if (shadow.id != 0) {
        const float c[4] = { 0.f, 0.f, 0.f, .55f };
        const float texel[2] = { 1.f / std::max(1, tx.width), 1.f / std::max(1, tx.height) };
        SetShaderValue(shadow, shadowColorLoc, c, SHADER_UNIFORM_VEC4);
        SetShaderValue(shadow, shadowTexelLoc, texel, SHADER_UNIFORM_VEC2);
        BeginShaderMode(shadow);
        drawCardTex(tx, w, h, cx, cy, deg);  // shader turns the card silhouette into a soft shadow
        EndShaderMode();
    } else {
        // CPU fallback: a dark silhouette under the lifted card.
        drawCardTex(tx, w, h, cx, cy, deg, C(0, .35f));
    }
}

void Ui::drawParticles() {
    if (!S || S->particles.empty()) return;
    Texture2D& dot = cached("fxdot", [] {
        Canvas c(32, 32);
        fillRR(c, 0, 0, 32, 32, 0,
               radialGradient(16, 16, 16, 16,
                              { { rgb(0xFFFFFF, 1.f), 0 }, { P{}, 1 } }));
        return c;
    });
    BeginBlendMode(BLEND_ADDITIVE);
    for (const FxParticle& p : S->particles) {
        const float a = fxAlpha(p);
        if (a <= 0.001f) continue;
        if (p.kind == FxKind::Confetti) {
            // DrawRectanglePro rotates about an explicit origin, so no rlgl
            // matrix stack is needed (and the px lib stays raylib.h-only).
            const float cw = std::max(2.f, p.size), ch = cw * 2.f;
            DrawRectanglePro({ p.x - cw / 2, p.y - ch / 2, cw, ch },
                             { cw / 2, ch / 2 }, p.angle, C(p.color, a * .9f));
        } else {
            const int d = std::max(2, snap(p.size * 2));
            DrawTexture(dot, snap(p.x - d / 2.f), snap(p.y - d / 2.f), C(p.color, a));
        }
    }
    EndBlendMode();
}

void Ui::transitionLayer() {
    if (!S || S->fade <= 0.001f) return;
    // Plain fade through black. S->fade is a linear 0..1 ramp driven by App, so
    // the layer reaches exactly full opacity (a = 1) before the scene swap and the
    // old screen never ghosts through. smoothstep only shapes the in/out feel.
    // The old diagonal stripe wipe is gone: 45-degree stripes on the CPU
    // rasteriser are un-antialiased, and they read as scratches over a half-dark frame.
    const float f = clampf(S->fade, 0.f, 1.f);
    const float a = f * f * (3.f - 2.f * f);
    DrawRectangle(0, 0, W, H, C(0, a));
}

void Ui::gameplay() {
    const float pulse = 0.5f + 0.5f * std::sin(S->time * 3.2f);  // #1 breathing
    const float breath = 0.6f + 0.4f * pulse;
    DrawTexture(cached("gpbg" + std::to_string(W), [&] {
        Canvas c(W, H); float cx = W * .5f, cy = H * .3f, rad = std::hypot(std::max(cx, W - cx), std::max(cy, H - cy));
        fillRR(c, 0, 0, (float)W, (float)H, 0, radialGradient(cx, cy, rad, rad, { { rgb(g_pal.feltDark), 0 }, { rgb(g_pal.feltMid), .7f }, { rgb(g_pal.feltDeep), 1 } })); return c; }), 0, 0, WHITE);
    const float tw = std::min(W * .96f, H * .94f * 1.6f), th = tw / 1.6f, tx = (W - tw) / 2.f, ty = (H - th) / 2.f;
    const float ix = tx + 2, iy = ty + 2, iw = tw - 4, ih = th - 4, cwid = clampf(W * .046f, 44, 64), chei = cwid * 1.42f, hcw = clampf(W * .062f, 52, 84), hch = hcw * 1.42f;
    // static table
    const int tp = 160; Rectangle tr{ (float)snap(tx), (float)snap(ty), (float)(snap(tx + tw) - snap(tx)), (float)(snap(ty + th) - snap(ty)) };
    Texture2D& table = cached("table" + std::to_string((int)tr.width) + "x" + std::to_string((int)tr.height), [&] {
        Canvas c((int)tr.width + 2 * tp, (int)tr.height + 2 * tp); float x = tp, y = tp, w = tr.width, h = tr.height, r = clampf(W * .024f, 16, 30);
        shadowRR(c, x, y, w, h, r, 0, 30, 80, 0, rgb(0, .62f), false, x, y, w, h, r);
        float ex = 2 + (w - 4) * .5f, ey = 2 + (h - 4) * .36f, rx = std::max(ex - 2, w - 2 - ex) * 1.41421356f, ry = std::max(ey - 2, h - 2 - ey) * 1.41421356f;
        fillRR(c, x, y, w, h, r, radialGradient(ex, ey, rx, ry, { { rgb(g_pal.felt), 0 }, { rgb(g_pal.feltInner), .44f }, { rgb(g_pal.feltInnerDark), 1 } }));
        shadowRR(c, x, y, w, h, r, 0, 0, 0, 6, rgb(0, .16f), true, x + 2, y + 2, w - 4, h - 4, r - 2);
        shadowRR(c, x, y, w, h, r, 0, 0, 80, 0, rgb(0, .5f), true, x + 2, y + 2, w - 4, h - 4, r - 2);
        ringRR(c, x, y, w, h, r, 2, rgb(g_pal.gold, .28f));
        // connectors (opacity .35)
        for (int i = 0; i < (int)((w - 4) * .92f); ++i) { float u = i / ((w - 4) * .92f); float a = (u < .5f ? u * 2 : (1 - u) * 2) * .16f * .35f;
            c.over((int)(x + 2 + (w - 4) * .04f) + i, (int)(y + 2 + (h - 4) * .5f), rgb(g_pal.gold, a)); }
        for (int j = 0; j < (int)((h - 4) * .92f); ++j) { float u = j / ((h - 4) * .92f); float a = (u < .5f ? u * 2 : (1 - u) * 2) * .16f * .35f;
            c.over((int)(x + 2 + (w - 4) * .5f), (int)(y + 2 + (h - 4) * .04f) + j, rgb(g_pal.gold, a)); }
        // dashed circle (42% wide)
        { float cx = x + w / 2, cy = y + h / 2, rr = (w - 4) * .42f / 2 - .5f; float circ = 6.2831853f * rr; int n = (int)(circ / 6);
          std::vector<char> hit((size_t)c.w * c.h, 0);
          for (int k = 0; k < n; ++k) for (float a = k * 6.f; a < k * 6.f + 3.f; a += .2f) { float th_ = a / rr; int X = (int)(cx + rr * std::cos(th_)), Y = (int)(cy + rr * std::sin(th_)); if (!hit[(size_t)Y * c.w + X]) { hit[(size_t)Y * c.w + X] = 1; c.over(X, Y, rgb(g_pal.gold, .13f)); } } }
        return c; });
    DrawTexture(table, (int)tr.x - tp, (int)tr.y - tp, WHITE);

    // trick area (300x210 centred; shrinks on short screens like the CSS media query)
    const float aw = 300, ah = 210, acx = ix + iw / 2, acy = iy + ih / 2, al = acx - aw / 2, at = acy - ah / 2;
    struct Slot { int seat; float cx, cy, rot; } slots[4] = { { 2, acx, at + chei / 2, 180 }, { 3, al + aw - cwid / 2, acy, -90 }, { 1, al + cwid / 2, acy, 90 }, { 0, acx, at + ah - chei / 2, 0 } };
    if (S->poses.empty()) for (auto& sl : slots) {
        if (S->trickHas[sl.seat]) { int v = S->winnerSeat == sl.seat ? 3 : 5; Texture2D& tx_ = cardTex(S->trick[sl.seat], cwid, chei, v); drawCardTex(tx_, cwid, chei, std::round(sl.cx * 100) / 100, sl.cy, sl.rot); }
        else drawCardTex(backTex(cwid, chei), cwid, chei, sl.cx, sl.cy, sl.rot);
    }
    { TextStyle ts = TS(8.8f, false, 8.8f * .14f); const std::string label = t("trickArea"); textCenter(label, ts, acx, acy - lh(label, ts) / 2.f, C(g_pal.cream, .22f)); }
    if (S->tenFlash > 0.001f)  // #47: gold flash on a captured ten
        drawGlow(acx - 180, acy - 130, 360, 260, C(0xF5C542, S->tenFlash * .9f));

    // zones
    auto seatLabel = [&](int s) { return S->names[s].empty() ? std::string(s == 0 ? t("you") : s == 1 ? t("p1") : s == 2 ? t("p2") : t("p3")) : S->names[s]; };
    static const char* DIR[] = { "South", "West", "North", "East" };
    TextStyle zl = TS(clampf(W * .0115f, 9.28f, 12.48f), false, clampf(W * .0115f, 9.28f, 12.48f) * .1f);
    auto zoneLabel = [&](int s) { return upper(seatLabel(s) + " (" + DIR[s] + ")"); };
    auto zcol = [&](int s) {
        const bool act = S->turn == s && S->phase == "playing";
        return (s == 0 || act) ? C(g_pal.cyan, act ? breath : 1.f)
                              : C(g_pal.cream, .66f);
    };
    auto glow = [&](int s, float cx, float cy, float w, float h) {
        if (!(S->phase == "playing" && S->turn == s && !S->busy && S->connected)) return;
        drawGlow(cx - w / 2.f, cy - h / 2.f, w, h,
                 C(g_pal.cyan, .55f + .45f * pulse));  // #47: shader halo + pulse
    };
    // north
    if (S->poses.empty()) { int n = S->counts[2]; float lt = iy + ih * .045f, lw = textWidth(zoneLabel(2), zl), lhh = (float)lh("A", zl), pw_ = n * 13.4375f + std::max(0, n - 1) * 3.f;
      textTop(zoneLabel(2), zl, W / 2.f - lw / 2, lt, zcol(2));
      float py = lt + lhh + 7; float x = W / 2.f - pw_ / 2; int ty0 = snap(py), th0 = snap(py + 20.46875f) - ty0;
      BeginScissorMode(snap(x), ty0, (int)std::ceil(pw_), th0);
      for (int i = 0; i < n; ++i) { int l = snap(x + i * 16.4375f), r = snap(x + i * 16.4375f + 13.4375f); Texture2D& m = miniTex(false, (float)(r - l), (float)th0); DrawTexture(m, l - 6, ty0 - 6, WHITE); }
      EndScissorMode(); }
    // west / east
    if (S->poses.empty()) for (int s : { 1, 3 }) {
        int n = S->counts[s]; float ph_ = n * 7.f + std::max(0, n - 1) * 1.f, pw_ = 26.875f; std::string lab = zoneLabel(s);
        float lw = textWidth(lab, zl), lhh = (float)lh("A", zl), zh = std::max(lw, ph_), zw = lhh + 7 + pw_, zt = iy + ih * .5f - zh / 2;
        float zx = s == 1 ? ix + iw * .026f : ix + iw - iw * .026f - zw;
        float labX = s == 1 ? zx : zx + pw_ + 7, prvX = s == 1 ? zx + lhh + 7 : zx;
        // vertical-rl label, glyph tops to the right
        TextTex& tt = getText(lab, zl); float baseX = labX + lhh - lineAsc(lab, zl), top = zt + (zh - lw) / 2;
        Color c_ = zcol(s); Rectangle src{ 0, 0, (float)tt.tex.width, (float)tt.tex.height };
        DrawTexturePro(tt.tex, src, { std::round(baseX), std::round(top), src.width, src.height }, { (float)tt.ox, (float)tt.oy }, 90, c_);
        float py = zt + (zh - ph_) / 2 - .05f; int lx = snap(prvX), mw = snap(prvX + pw_) - lx; Texture2D& m = miniTex(true, (float)mw, 7.f);   // -.05 above: text-width noise must not tip a .5 rounding
        BeginScissorMode(lx, snap(py), (int)std::ceil(pw_), (int)std::ceil(ph_));
        for (int i = 0; i < n; ++i) DrawTexture(m, lx - 6, snap(py + i * 8.f) - 6, WHITE);
        EndScissorMode();
    }
    // south zone + fan
    {
        std::string lab = zoneLabel(0); float lw = textWidth(lab, zl), lhh = (float)lh("A", zl), fanH = hch + 46, fanW = std::min(iw * .72f, 800.f);
        float zb = iy + ih - ih * .02f, fanBottom = zb, fanTop = zb - fanH, lt = fanTop - 7 - lhh;
        glow(0, W / 2.f, fanBottom - fanH * .26f, fanW, fanH * .82f);  // #1: under your fan
        textTop(lab, zl, W / 2.f - lw / 2, lt, C(g_pal.cyan));
        int n = (int)S->hand.size();
        if (S->poses.empty()) {
            float spacing = hcw * (1 - .27f), total = n ? spacing * (n - 1) + hcw : 0, fcx = W / 2.f;
            std::vector<bool> playable(n, false); bool decision = false;
            for (int i = 0; i < n; ++i) { playable[i] = S->phase == "playing" && S->turn == 0 && !S->busy && S->connected && (!S->ledSuit || S->hand[i].suit == S->ledSuit || [&] { for (auto& c : S->hand) if (c.suit == S->ledSuit) return false; return true; }()); decision |= playable[i]; }
            struct Pos { float cx, cy, ang; };
            std::vector<Pos> base(n); int hovered = -1;
            for (int i = 0; i < n; ++i) { float tt_ = n > 1 ? (2.f * i) / (n - 1) - 1 : 0, ang = tt_ * 8;
                base[i] = { fcx - total / 2 + i * spacing, fanBottom - hch / 2, ang }; }
            auto center = [&](int i, float extra) { float tt_ = n > 1 ? (2.f * i) / (n - 1) - 1 : 0, lift = 26 * (tt_ * tt_ - 1) + extra, a = base[i].ang * 3.14159265f / 180.f;
                return Vector2{ base[i].cx - lift * std::sin(a), base[i].cy + lift * std::cos(a) }; };
            auto inside = [&](int i, float extra) { Vector2 c = center(i, extra); float a = -base[i].ang * 3.14159265f / 180.f, dx = M.x - c.x, dy = M.y - c.y;
                float lx = dx * std::cos(a) - dy * std::sin(a), ly = dx * std::sin(a) + dy * std::cos(a); return std::fabs(lx) <= hcw / 2 && std::fabs(ly) <= hch / 2; };
            for (int i = n - 1; i >= 0; --i) if (playable[i] && inside(i, -24)) { hovered = i; break; }
            if (S->hoverIndex >= 0) hovered = S->hoverIndex;
            std::vector<int> order; for (int i = 0; i < n; ++i) order.push_back(i);
            auto z = [&](int i) { return i == hovered ? 99 : (i == S->hintIndex ? 98 : 10 + i); };
            std::sort(order.begin(), order.end(), [&](int a, int b) { return z(a) < z(b); });
            for (int i : order) {
                bool isH = i == hovered, isHint = i == S->hintIndex && !isH; bool dim = decision && !playable[i];
                int v = isH ? 1 : isHint ? 2 : 0; Vector2 c = center(i, isH ? -24.f : isHint ? -18.f : 0.f);
                Texture2D& tx_ = cardTex(S->hand[i], hcw, hch, v, dim);
                if (isH || isHint) drawCardShadow(tx_, hcw, hch, c.x + 4, c.y + 9, base[i].ang);  // #47
                drawCardTex(tx_, hcw, hch, c.x, c.y, base[i].ang, dim ? C(0xFFFFFF, .45f) : WHITE);
                Vector2 cc = center(i, 0); hits.push_back({ "card", { cc.x - hcw / 2, cc.y - hch / 2, hcw, hch }, i, playable[i] });
            }
        }
    }
    // #18: draw every card from the client's tween poses when supplied. This
    // keeps deal / play / sweep animations identical under the px renderer.
    if (!S->poses.empty()) {
        for (const auto& pose : S->poses) {
            if (pose.w <= 0 || pose.h <= 0) continue;
            float cx = pose.x, cy = pose.y;
            if (pose.faceDown) { drawCardTex(backTex(pose.w, pose.h), pose.w, pose.h, cx, cy, pose.rotation, WHITE, pose.flipScale); continue; }
            const UiCard card = cardFromId(pose.id);
            int handIdx = -1;
            for (std::size_t i = 0; i < S->hand.size(); ++i)
                if (S->hand[i].suit == card.suit && S->hand[i].rank == card.rank) { handIdx = (int)i; break; }
            int variant = 5; bool dim = false;
            if (handIdx >= 0) {
                bool decision = false, playable = S->phase == "playing" && S->turn == 0 && !S->busy && S->connected;
                if (playable && S->ledSuit) {
                    bool hasLed = false;
                    for (const auto& c : S->hand) if (c.suit == S->ledSuit) { hasLed = true; break; }
                    playable = !hasLed || S->hand[handIdx].suit == S->ledSuit;
                    decision = true;
                }
                dim = decision && !playable;
                float a = pose.rotation * 3.14159265f / 180.f;
                if (handIdx == S->hoverIndex) { variant = 1; cx += 24.f * std::sin(a); cy -= 24.f * std::cos(a); }
                else if (handIdx == S->hintIndex) { variant = 2; cx += 18.f * std::sin(a); cy -= 18.f * std::cos(a); }
                hits.push_back({ "card", { cx - pose.w / 2, cy - pose.h / 2, pose.w, pose.h }, handIdx, !dim });
            } else if (S->winnerSeat >= 0 && cardId(S->trick[S->winnerSeat]) == pose.id) {
                variant = 3;
            }
            Texture2D& tx_ = cardTex(card, pose.w, pose.h, variant, dim);
            drawCardTex(tx_, pose.w, pose.h, cx, cy, pose.rotation,
                        dim ? C(0xFFFFFF, .45f) : WHITE, pose.flipScale);  // #47: 3D flip
        }
    }
    drawParticles();  // #47: sweep dust, ten sparks and win confetti over the table
    // turn banner
    if (S->phase == "playing" && S->turn == 0 && !S->busy && S->connected) {
        TextStyle bs = TS(clampf(W * .0135f, 10.56f, 14.4f), false, clampf(W * .0135f, 10.56f, 14.4f) * .18f); std::string txt = upper(t("yourTurn"));
        if (S->turnSeconds > 0) txt += "  " + std::to_string(S->turnSeconds) + "s";  // #41
        float w = textWidth(txt, bs) + 32 + 2, h = lh(txt, bs) + 8 + 2, bx = W / 2.f - w / 2, bb = iy + ih - (ih * .04f + hch + 74), by = bb - h;
        Texture2D& tx_ = cached("banner" + std::to_string(snap(w)) + "x" + std::to_string(snap(h)), [&] { Canvas c((int)std::ceil(w) + 80, (int)std::ceil(h) + 80);
            shadowRR(c, 40, 40, w, h, 999, 0, 0, 18, 0, rgb(g_pal.cyan, .18f), false, 40, 40, w, h, 999); fillRR(c, 40, 40, w, h, 999, solid(rgb(0x041612, .55f)));
            ringRR(c, 40, 40, w, h, 999, 1, rgb(g_pal.cyan, .45f)); return c; });
        const Color bTint = C(0xFFFFFF, breath);  // #1: breathing banner
        DrawTexture(tx_, snap(bx) - 40, snap(by) - 40, bTint);
        textTop(txt, bs, bx + 17, by + 5, C(g_pal.cyan, breath));
    }
    // chips
    TextStyle cs = TS(clampf(W * .0105f, 9.6f, 11.84f), false, clampf(W * .0105f, 9.6f, 11.84f) * .04f);
    struct Chip { int seat; float x, y; bool right, bottom; } chips[4] = { { 2, ix + iw * .03f, iy + ih * .04f, false, false }, { 0, ix + iw - iw * .03f, iy + ih - ih * .04f, true, true },
        { 1, ix + iw - iw * .03f, iy + ih * .15f, true, false }, { 3, ix + iw * .03f, iy + ih - ih * .04f, false, true } };
    for (auto& c : chips) {
        std::string txt = seatLabel(c.seat) + " · T" + std::to_string(c.seat % 2); float w = textWidth(txt, cs) + 22, h = lh(txt, cs) + 8;
        float x = c.right ? c.x - w : c.x, y = c.bottom ? c.y - h : c.y; bool me = c.seat == 0;
        DrawTexture(boxTex("chip" + std::to_string(snap(w)) + "x" + std::to_string(snap(h)) + (me ? "m" : "n"), (float)snap(w), (float)snap(h), 12, rgb(0, .38f), me ? rgb(g_pal.cyan, .35f) : rgb(g_pal.gold, .18f), 1), snap(x), snap(y), WHITE);
        textTop(txt, cs, x + 11, y + 4, me ? C(g_pal.cyan) : C(g_pal.cream)); }
    // scoreboard
    { TextStyle s1 = TS(11.2f, false, 11.2f * .12f), s2 = TS(20.8f, false, 2.08f), s3 = TS(13.12f), s4 = TS(10.88f);
      std::string a = t("roundLabel") + " " + std::to_string(S->round), b = std::to_string(S->tens[0]) + " " + upper(t("tens")) + " " + std::to_string(S->tens[1]);
      std::string m = t("match") + " " + std::to_string(S->matchWins[0]) + " : " + std::to_string(S->matchWins[1]) + (S->matchTarget ? " · " + t("firstTo") + " " + std::to_string(S->matchTarget) : "");
      std::string d = t("teamVs") + " " + seatLabel(S->dealer);
      float cw_ = std::max({ textWidth(a, s1), textWidth(b, s2), textWidth(m, s3), textWidth(d, s4) }), w = std::max(190.f, cw_ + 28 + 2);
      float h = 2 + 20 + lh(a, s1) + 4 + lh(b, s2) + 2 + lh(m, s3) + 4 + lh(d, s4), x = ix + iw * .03f, y = iy + ih * .16f;
      DrawTexture(boxTex("sb" + std::to_string(snap(w)) + "x" + std::to_string(snap(h)), (float)snap(w), (float)snap(h), 10, rgb(0, .4f), rgb(g_pal.gold, .4f), 1), snap(x), snap(y), WHITE);
      float cy = y + 11; textCenter(a, s1, x + w / 2, cy, C(0xE8C98A)); cy += lh(a, s1) + 4; textCenter(b, s2, x + w / 2, cy, C(g_pal.cream)); cy += lh(b, s2) + 2;
      textCenter(m, s3, x + w / 2, cy, C(g_pal.cyan)); cy += lh(m, s3) + 4; textCenter(d, s4, x + w / 2, cy, C(0xC4A882)); }
    // trump badge
    { float fs = clampf(W * .019f, 16.f, 21.6f); TextStyle l = TS(fs, true, fs * .14f), sf = TS(fs * 1.7f, true, 0); std::string sg = S->trump ? suitGlyph(S->trump) : "?";
      const std::string trumpWord = upper(t("trump"));
      float lw = textWidth(trumpWord, l), sw = textWidth(sg, sf), w = 2 + 40 + lw + 12 + sw, h = 2 + 20 + fs * 1.7f, x = ix + iw - iw * .03f - w, y = iy + ih * .04f;
      Texture2D& tx_ = cached("badge" + std::to_string(snap(w)) + "x" + std::to_string(snap(h)), [&] { Canvas c((int)std::ceil(w) + 80, (int)std::ceil(h) + 80);
          shadowRR(c, 40, 40, w, h, 14, 0, 6, 18, 0, rgb(0, .4f), false, 40, 40, w, h, 14); fillRR(c, 40, 40, w, h, 14, solid(rgb(0, .62f))); ringRR(c, 40, 40, w, h, 14, 1, rgb(g_pal.gold, .55f)); return c; });
      DrawTexture(tx_, snap(x) - 40, snap(y) - 40, WHITE);
      float cy = y + 1 + 10, lx = x + 1 + 20, lt = cy + (fs * 1.7f - fs) / 2; float lbase = std::round(lt + std::floor((fs - (lineAsc(trumpWord, l) + lineDesc(trumpWord, l))) / 2.f) + lineAsc(trumpWord, l));
      drawTextAt(trumpWord, l, lx, lbase + 1, C(0, .6f)); drawTextAt(trumpWord, l, lx, lbase, C(0xE8C98A));
      float sbase = std::round(cy + std::floor((fs * 1.7f - (lineAsc("A", sf) + lineDesc("A", sf))) / 2.f) + lineAsc("A", sf)); Color sc = !S->trump ? C(0xE8C98A) : isRed(S->trump) ? C(0xE74C3C) : C(0xECF0F1);
      drawTextAt(sg, sf, lx + lw + 12, sbase + 1, C(0, .6f)); drawTextAt(sg, sf, lx + lw + 12, sbase, sc); }
    // leave / game-log / hint buttons
    TextStyle bs2 = TS(clampf(W * .0105f, 9.92f, 13.12f), false, clampf(W * .0105f, 9.92f, 13.12f) * .06f);
    const char* ids[3] = { "btn-leave", "btn-log", "btn-hint" };
    for (int k = 0; k < 3; ++k) {
        std::string lab = k == 0 ? t("leave") : k == 1 ? t("log") : t("hint");
        float w = textWidth(lab, bs2) + 30, h = lh(lab, bs2) + 14;
        float x = k == 0 ? ix + iw * .03f : k == 1 ? ix + iw / 2.f - w / 2 : ix + iw - iw * .03f - w;
        float y = iy + ih * .10f;
        bool en = k != 2 || (S->phase == "playing" && S->turn == 0 && !S->busy && S->connected);
        Rectangle r{ (float)snap(x), (float)snap(y), (float)(snap(x + w) - snap(x)), (float)(snap(y + h) - snap(y)) }; bool hov = en && CheckCollisionPointRec(M, r);
        DrawTexture(boxTex(std::string("lh") + (hov ? "h" : "n") + std::to_string((int)r.width), r.width, r.height, 8, rgb(0, hov ? .58f : .34f), hov ? rgb(g_pal.gold) : rgb(g_pal.gold, .45f), 1), (int)r.x, (int)r.y, en ? WHITE : C(0xFFFFFF, .35f));
        textTop(lab, bs2, x + 15, y + 7, en ? C(g_pal.cream) : C(g_pal.cream, .35f)); hits.push_back({ ids[k], r, -1, en });
    }
}

// ───────────────────────────── MODALS ─────────────────────────────
namespace {
Rectangle modalBox(int W, int H, float contentW, float contentH, float minW) {
    float w = std::max(minW, contentW + 72), h = contentH + 56; float x = (W - w) / 2.f, y = (H - h) / 2.f;
    return { (float)snap(x), (float)snap(y), (float)(snap(x + w) - snap(x)), (float)(snap(y + h) - snap(y)) };
}
void drawModalBox(Rectangle r) {
    Texture2D& tx = cached("mbox" + std::to_string((int)r.width) + "x" + std::to_string((int)r.height), [&] {
        Canvas c((int)r.width + 200, (int)r.height + 240); float x = 100, y = 80;
        shadowRR(c, x, y, r.width, r.height, 12, 0, 20, 60, 0, rgb(0, .65f), false, x, y, r.width, r.height, 12);
        fillRR(c, x, y, r.width, r.height, 12, solid(rgb(g_pal.panel)));
        shadowRR(c, x, y, r.width, r.height, 12, 0, 1, 0, 0, rgb(g_pal.highlight, .1f), true, x + 2, y + 2, r.width - 4, r.height - 4, 10);
        ringRR(c, x, y, r.width, r.height, 12, 2, rgb(g_pal.border)); return c; });
    DrawTexture(tx, (int)r.x - 100, (int)r.y - 80, WHITE);
}
}

void Ui::modalTrump() {
    DrawRectangle(0, 0, W, H, C(0, .12f));
    TextStyle h3 = TS(20, true, 2.f), ps = TS(16); std::string title = t("pickTrump"), body = t("pickTrumpBody");
    int n = (int)S->hand.size(); float cw = 60, ch = cw * 1.42f, handW = n * cw + std::max(0, n - 1) * 8.f, btnRow = 4 * 64 + 3 * 16.f;
    float contentW = std::max({ textWidth(title, h3), textWidth(body, ps), handW, btnRow });
    float contentH = lh(title, h3) + 10 + lh(body, ps) + 16 + ch + 18 + 64;
    Rectangle r = modalBox(W, H, contentW, contentH, std::min(420.f, W * .9f)); drawModalBox(r);
    float cx = r.x + r.width / 2, y = r.y + 2 + 26;
    textCenter(title, h3, cx, y, C(0xE8C98A)); y += lh(title, h3) + 10; textCenter(body, ps, cx, y, C(g_pal.cream, .82f)); y += lh(body, ps) + 16;
    float x = cx - handW / 2; for (int i = 0; i < n; ++i) { Texture2D& tx_ = cardTex(S->hand[i], cw, ch, 4); drawCardTex(tx_, cw, ch, x + cw / 2 + i * (cw + 8), y + ch / 2, 0); }
    y += ch + 18; x = cx - btnRow / 2; const char suits[4] = { 'S', 'H', 'D', 'C' };
    for (int i = 0; i < 4; ++i) {
        bool held = false; for (auto& c : S->hand) held |= c.suit == suits[i]; bool en = !(S->mustHoldTrump && !held);
        Rectangle br{ (float)snap(x + i * 80), (float)snap(y), 64, 64 }; bool hov = en && CheckCollisionPointRec(M, br), act = hov && Down;
        Texture2D& tx_ = cached(std::string("tbtn") + (act ? "a" : "n"), [&] { Canvas c(80, 80); float o = 8;
            shadowRR(c, o, o, 64, 64, 12, act ? 1.f : 4.f, act ? 1.f : 5.f, 0, 0, rgb(0, .35f), false, o, o, 64, 64, 12);
            fillRR(c, o, o, 64, 64, 12, linearGradient(145, 60, 60, { { rgb(0xFDF6E3), 0 }, { rgb(0xE8D9B0), 1 } }), 2, 2); ringRR(c, o, o, 64, 64, 12, 2, rgb(g_pal.border)); return c; });
        float off = act ? 2.f : 0.f; DrawTexture(tx_, (int)br.x - 8 + (int)off, (int)br.y - 8 + (int)off, en ? WHITE : C(0xFFFFFF, .3f));
        TextStyle gs = TS(32); std::string g = suitGlyph(suits[i]); float gw = textWidth(g, gs);
        float base = std::round(br.y + 2 + (60 - lh(g, gs)) / 2.f + lineAsc(g, gs));
        drawTextAt(g, gs, br.x + off + (64 - gw) / 2, base + off, (isRed(suits[i]) ? C(0xC0392B) : C(0x1A1A1A, 1)));
        hits.push_back({ "trump-btn", br, i, en });
    }
}
void Ui::modalConfirm() {
    DrawRectangle(0, 0, W, H, C(0, .58f));
    TextStyle h3 = TS(20, true, 2.f), ps = TS(16), bs = TS(16, false, 1.28f);
    std::string title = t("leaveTitle"), body = t("leaveBody"), a = t("yes"), b = t("no");
    float bh = 2 + 20 + lh(a, bs), wa = textWidth(a, bs) + 56, wb = textWidth(b, bs) + 56, row = wa + wb + 14;
    float contentW = std::max({ textWidth(title, h3), textWidth(body, ps), row }), contentH = lh(title, h3) + 10 + lh(body, ps) + 20 + bh;
    Rectangle r = modalBox(W, H, contentW, contentH, std::min(360.f, W * .8f)); drawModalBox(r);
    float cx = r.x + r.width / 2, y = r.y + 28;
    textCenter(title, h3, cx, y, C(0xE8C98A)); y += lh(title, h3) + 10; textCenter(body, ps, cx, y, C(g_pal.cream, .82f)); y += lh(body, ps) + 20;
    woodButton("btn-leave-yes", hits, cx - row / 2, y, wa, bh, a, bs, M, Down); woodButton("btn-leave-no", hits, cx - row / 2 + wa + 14, y, wb, bh, b, bs, M, Down);
}
void Ui::modalRound() {
    DrawRectangle(0, 0, W, H, C(0, .58f));
    TextStyle h3 = TS(20, true, 2.f), ls = TS(15.2f), bs = TS(16, false, 1.28f);
    std::string title = S->ro.tie ? t("tie") : S->ro.mine ? t("yourTeamWins") : t("opponentsWin");
    std::vector<std::string> lines;
    if (S->ro.tie) lines.push_back(t("sameDealer"));
    else { lines.push_back(g_ne ? t("tens") + " — " + t("you") + " " + std::to_string(S->ro.tens[0]) + " : " + std::to_string(S->ro.tens[1]) + " " + t("opponents")
                              : "Tens — Your team " + std::to_string(S->ro.tens[0]) + " : " + std::to_string(S->ro.tens[1]) + " Opponents"); if (S->ro.sweep) lines.push_back(t("sweep")); }
    std::string a = t("nextRound"), b = t("home"); float bh = 2 + 20 + lh(a, bs), wa = textWidth(a, bs) + 56, wb = textWidth(b, bs) + 56, row = wa + wb + 14;
    float liH = 6 + lh("A", ls) + 6 + 1, listH = lines.size() * liH - 1, listW = 0; for (auto& l : lines) listW = std::max(listW, textWidth(l, ls) + 8);
    float contentW = std::max({ textWidth(title, h3), listW, row }), contentH = lh(title, h3) + 14 + listH + 20 + bh;   // h3 margin-bottom (10) collapses into ul margin-top (14)
    Rectangle r = modalBox(W, H, contentW, contentH, std::min(360.f, W * .8f)); drawModalBox(r);
    float cx = r.x + r.width / 2, y = r.y + 28, lx = r.x + 2 + 34;
    textCenter(title, h3, cx, y, S->ro.tie ? C(0xE8C98A) : S->ro.mine ? C(g_pal.cyan) : C(0xE8C98A)); y += lh(title, h3) + 14;
    float inner = r.width - 72;
    for (size_t i = 0; i < lines.size(); ++i) { textTop(lines[i], ls, lx + 4, y + 6, C(0xE8C98A)); if (i + 1 < lines.size()) drawDashRow(lx, y + 6 + lh("A", ls) + 6, inner, rgb(g_pal.border, .4f)); y += liH; }
    y += 20 - 1 + 0; woodButton("btn-again", hits, cx - row / 2, y, wa, bh, a, bs, M, Down); woodButton("btn-home", hits, cx - row / 2 + wa + 14, y, wb, bh, b, bs, M, Down);
}
void Ui::modalMatch() {
    DrawRectangle(0, 0, W, H, C(0, .58f));
    TextStyle h3 = TS(20, true, 2.f), ps = TS(16), bs = TS(16, false, 1.28f);
    std::string title = S->matchOverMine ? t("youWonMatch") : t("opponentsWonMatch");
    std::string body = g_ne ? t("matchOver") : "Rounds won — You " + std::to_string(S->matchWins[0]) + " : " + std::to_string(S->matchWins[1]) + " Opponents · first to " + std::to_string(S->matchTarget);
    std::string a = t("newMatch"), b = t("home"); float bh = 2 + 20 + lh(a, bs), wa = textWidth(a, bs) + 56, wb = textWidth(b, bs) + 56, row = wa + wb + 14;
    float contentW = std::max({ textWidth(title, h3), textWidth(body, ps), row }), contentH = lh(title, h3) + 10 + lh(body, ps) + 20 + bh;
    Rectangle r = modalBox(W, H, contentW, contentH, std::min(360.f, W * .8f)); drawModalBox(r);
    float cx = r.x + r.width / 2, y = r.y + 28;
    textCenter(title, h3, cx, y, S->matchOverMine ? C(g_pal.cyan) : C(0xE8C98A)); y += lh(title, h3) + 10; textCenter(body, ps, cx, y, C(g_pal.cream, .82f)); y += lh(body, ps) + 20;
    woodButton("btn-newmatch", hits, cx - row / 2, y, wa, bh, a, bs, M, Down); woodButton("btn-match-home", hits, cx - row / 2 + wa + 14, y, wb, bh, b, bs, M, Down);
}

// #19: scrollable in-game log, built from public host events only.
void Ui::modalLog() {
    DrawRectangle(0, 0, W, H, C(0, .58f));
    TextStyle h3 = TS(20, true, 2.f), ls = TS(clampf(W * .0125f, 11.f, 14.f)), bs = TS(16, false, 1.28f);
    const std::string title = t("gameLog");
    const float lineH = lh("Ag", ls) + 10, listH = clampf(H * .5f, 180, 360);
    const int n = static_cast<int>(S->log.size());
    const std::string closeLab = t("close");
    const float contentH = lh(title, h3) + 14 + listH + 16 + 2 + 20 + lh(closeLab, bs);
    Rectangle r = modalBox(W, H, std::min(720.f, W * .88f), contentH, std::min(460.f, W * .9f));
    drawModalBox(r);
    float cx = r.x + r.width / 2.f, y = r.y + 26;
    textCenter(title, h3, cx, y, C(0xE8C98A)); y += lh(title, h3) + 14;
    const float lx = r.x + 36, lw = r.width - 72;
    const float maxScroll = std::max(0.f, n * lineH - listH);
    const float scroll = std::clamp(S->logScroll, 0.f, maxScroll);
    auto seatLabel = [&](int s) {
        if (s < 0 || s > 3) return std::string("–");
        return S->names[s].empty()
                   ? std::string(s == 0 ? t("you") : s == 1 ? t("p1") : s == 2 ? t("p2") : t("p3"))
                   : std::string(S->names[s]);
    };
    auto cardLabel = [&](const std::string& id) {
        if (id.size() < 2) return id;
        return suitGlyph(id[0]) + rankLabel(std::atoi(id.c_str() + 1));
    };
    BeginScissorMode(snap(lx), snap(y), snap(lw), snap(listH));
    if (n == 0) textCenter(t("logEmpty"), ls, cx, y + 10, C(g_pal.cream, .6f));
    for (int i = n - 1; i >= 0; --i) {  // newest first
        const float ly = y + (n - 1 - i) * lineH - scroll;
        if (ly + lineH < y || ly > y + listH) continue;
        const LogRow& e = S->log[static_cast<std::size_t>(i)];
        std::string text;
        Color col = C(g_pal.cream, .9f);
        if (e.kind == 0) {
            text = seatLabel(e.seat) + " " + t("namedTrump") + " " + e.card;
            col = C(0xE8C98A);
        } else if (e.kind == 1) {
            text = seatLabel(e.seat) + " " + t("played") + " " + cardLabel(e.card);
            col = e.seat % 2 == 0 ? C(g_pal.cyan) : C(0xE8C98A);
        } else if (e.kind == 2) {
            text = t("trick") + " " + std::to_string(e.trick) + ": " + seatLabel(e.seat) +
                   " " + t("wonWith") + " " + cardLabel(e.card);
        } else {
            text = t("round") + " " + std::to_string(e.round) + ": " +
                   (e.winnerTeam == 0 ? t("yourTeam") : e.winnerTeam == 1 ? t("opponents") : t("tie")) +
                   " " + t("won") + " " + std::to_string(e.tens[0]) + " : " + std::to_string(e.tens[1]);
        }
        textTop(text, ls, lx + 4, ly + 4, col);
        drawDashRow(lx, ly + lineH - 4, lw, rgb(g_pal.border, .3f));
    }
    EndScissorMode();
    y += listH + 16;
    float bw = textWidth(closeLab, bs) + 56 + 4;
    woodButton("btn-log-close", hits, cx - bw / 2.f, y, bw, 2 + 20 + lh(closeLab, bs),
               closeLab, bs, M, Down);
}

void setAssetDir(const std::string& d) { g_assetDir = d; }
void Ui::scene() {
    if (S->scene == "join") join();
    else if (S->scene == "home") home(); else if (S->scene == "lobby") lobby();
    else if (S->scene == "settings") settings(); else if (S->scene == "stats") stats();
    else if (S->scene == "howto") howTo(); else if (S->scene == "host") hostScreen(); else gameplay();
}
void Ui::overlays() {
    if (S->scene == "gameplay") {
        if (S->trumpModal) modalTrump(); if (S->leaveModal) modalConfirm(); if (S->roundOverModal) modalRound(); if (S->matchOverModal) modalMatch();
        if (S->logOpen) modalLog();
    }
    transitionLayer();  // plain black fade; reaches full opacity before the scene swap
    toastLayer(); statusDot();
}
void Ui::draw(const UiState& s, Vector2 mouse, bool mouseDown) {
    S = &s; M = mouse; Down = mouseDown; g_ne = s.nepali; hits.clear(); scene(); overlays();
}
Ui::~Ui() {
    if (ready) { UnloadRenderTexture(rtA); UnloadRenderTexture(rtB); UnloadShader(blur); }
    if (glow.id != 0) UnloadShader(glow);     // #47
    if (shadow.id != 0) UnloadShader(shadow);
}
void Ui::render(RenderTexture2D target, const UiState& s, Vector2 mouse, bool mouseDown) {
    S = &s; M = mouse; Down = mouseDown; g_ne = s.nepali; hits.clear();
    bool blurModal = s.scene == "gameplay" && (s.leaveModal || s.roundOverModal || s.matchOverModal);   // #trump-modal: backdrop-filter none
    if (blurModal && !ready) {
        rtA = LoadRenderTexture(W, H); rtB = LoadRenderTexture(W, H);
        SetTextureWrap(rtA.texture, TEXTURE_WRAP_CLAMP); SetTextureWrap(rtB.texture, TEXTURE_WRAP_CLAMP);
        blur = LoadShaderFromMemory(nullptr, "#version 330\nin vec2 fragTexCoord; uniform sampler2D texture0; uniform vec2 dir; out vec4 finalColor;\n"
            "void main(){ float s = 2.0; vec4 sum = vec4(0.0); float ws = 0.0; for (int i = -6; i <= 6; i++) { float w = exp(-0.5 * float(i * i) / (s * s));\n"
            "sum += texture(texture0, fragTexCoord + dir * float(i)) * w; ws += w; } finalColor = sum / ws; }");
        dirLoc = GetShaderLocation(blur, "dir"); ready = true;
    }
    Rectangle src{ 0, 0, (float)W, -(float)H };
    if (blurModal) {
        BeginTextureMode(rtA); ClearBackground(BLANK); scene(); EndTextureMode();
        BeginTextureMode(rtB); BeginShaderMode(blur); float d1[2] = { 1.f / W, 0 }; SetShaderValue(blur, dirLoc, d1, SHADER_UNIFORM_VEC2);
        DrawTextureRec(rtA.texture, src, { 0, 0 }, WHITE); EndShaderMode(); EndTextureMode();
        BeginTextureMode(target); BeginShaderMode(blur); float d2[2] = { 0, 1.f / H }; SetShaderValue(blur, dirLoc, d2, SHADER_UNIFORM_VEC2);
        DrawTextureRec(rtB.texture, src, { 0, 0 }, WHITE); EndShaderMode();
    } else { BeginTextureMode(target); scene(); }
    overlays(); EndTextureMode();
}
} // namespace px
