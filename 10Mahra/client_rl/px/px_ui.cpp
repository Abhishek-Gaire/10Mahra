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
    {"play","PLAY"},{"singlePlayer","SINGLE PLAYER"},{"localMulti","LOCAL MULTIPLAYER"},{"spSub","You + AI partner vs 2 AI opponents"},{"lmSub","Wi-Fi, hotspot or Bluetooth with friends"},{"hintHost","Show your address and QR code to friends"},{"hintJoin","Enter a code or pick a table nearby"},{"hintBt","Host a table over Bluetooth"},{"hintLobby","Choose seats and start the game"},{"join","JOIN"},{"howTo","HOW TO PLAY"},{"settings","SETTINGS"},{"stats","STATS"},{"back","← Back"},{"leave","Leave Game"},{"leaveTitle","Leave Game?"},
    {"leaveBody","Are you sure you want to return to the main menu?"},
    {"resumeTitle","Unfinished game"},{"resumeBody","Pick up where you left off?"},{"resumeContinue","Continue previous game"},{"resumeNew","New game"},{"cancel","Cancel"},{"yes","Yes"},{"no","No"},{"reset","Reset to Defaults"},
    {"music","Music Volume"},{"sfx","Sound FX"},{"speed","Game Speed"},{"language","Language"},{"yourName","Your name"},
    {"nameHint","Letters and numbers only (A-Z, 0-9)"},{"westName","West (AI)"},{"northName","North (partner)"},{"eastName","East (AI)"},{"yourTurn","YOUR TURN"},{"playAgain","Play Again"},
    {"home","Home"},{"hint","Hint"},{"pickTrump","Pick Trump"},{"pickTrumpBody","Choose the trump suit from your 5 cards."},
    {"tie","Tie"},{"sameDealer","Same dealer deals again"},{"yourTeamWins","Your team wins!"},{"opponentsWin","Opponents win"},
    {"sweep","All four 10s — sweep!"},{"nextRound","Next Round"},{"matchLength","Rounds to win (a sweep counts as one)"},{"unlimited","Unlimited"},{"startingDealer","Starting Dealer"},{"dealerRotation","Dealer Rotation"},
    {"tieRule","On Tie"},{"rotateDealer","Rotate dealer"},{"mustHoldTrump","Hold suit to name trump"},
    {"requireFaceCard","Redeal if a player has no J/Q/K/A"},{"aiDifficulty","AI difficulty"},{"aiMemory","AI memory (tricks)"},{"tricks","tricks"},{"easy","Easy (random)"},{"normal","Normal"},{"hard","Hard"},
    {"match","MATCH"},{"firstTo","first to"},{"matchOver","Match Over"},{"newMatch","New Match"},{"youWonMatch","You won the match!"},
    {"opponentsWonMatch","Opponents won the match"},{"statsTitle","Statistics"},{"roundsPlayed","Rounds played"},{"yourWins","Your wins"},
    {"opponentWins","Opponent wins"},{"winRate","Your win rate"},{"ties","Ties"},{"sweeps","Sweeps"},{"matchesWon","Matches won (you : opponents)"},
    {"recentRounds","Recent rounds"},{"noRounds","No rounds played yet"},{"resetStats","Reset Stats"},{"yourTeam","Your team"},{"opponents","Opponents"},{"tens","Tens"},{"sweepShort","sweep"},{"cardsWon","Cards won"},
    {"you","You"},{"p1","Player 1"},{"p2","Player 2"},{"p3","Player 3"},
    {"roundLabel","ROUND"},{"trickArea","TRICK AREA"},
    {"teamVs","Your Team vs Opponents · dealer:"},{"trump","TRUMP"},
    {"lobby","LOBBY"},{"lobbyBody","Empty seats are played by AI. Friends can join from another device."},
    {"startGame","START GAME"},{"open","OPEN · TAP TO JOIN"},{"seatOpen","Open"},{"joined","JOINED"},
    {"ai","AI"},{"friend","Friend"},{"waiting","Waiting for players…"},{"waitingPlayers","Waiting for players"},{"hostLocal","HOSTING ON THIS DEVICE"},
    {"players","PLAYERS"},
    {"log","LOG"},{"gameLog","GAME LOG"},{"logEmpty","No plays yet"},{"close","CLOSE"},
    {"played","played"},{"wonWith","won with"},{"namedTrump","named trump"},
    {"won","won"},{"trick","Trick"},
    {"host","HOST"},{"scanToJoin","Scan to join"},{"joinScan","SCAN QR"},{"copyIp","Copy IP"},{"copyUrl","Copy URL"},{"copied","Copied to clipboard"},{"noLan","No LAN address"},
    {"nativeTcp","Native TCP"},
    {"tablesTitle","Tables on your network"},{"scanning","Scanning for tables…"},
    {"reconnecting","Reconnecting…"},{"turnSeconds","s"},
    {"btHost","BLUETOOTH HOST"},{"btDevices","Bluetooth devices"},
    {"btNone","No paired devices"},{"btHosting","Hosting over Bluetooth"},
    {"comingSoon","Coming soon"},{"hotspotSoon","HOTSPOT · COMING SOON"}};
const Dict NE = {
    {"secAudio","AUDIO"},{"secGame","GAME"},{"secPlayers","PLAYERS"},{"secRules","RULES"},{"secAI","AI"},{"resetAsk","Reset all settings to defaults?"},
    {"play","खेल सुरु"},{"singlePlayer","एक खेलाडी"},{"localMulti","स्थानीय मल्टिप्लेयर"},{"spSub","तपाईं र कम्प्युटर साथी बनाम २ कम्प्युटर"},{"lmSub","वाइफाइ, हटस्पट वा ब्लुटुथमा साथीहरूसँग खेल्नुहोस्"},{"hintHost","साथीहरूका लागि ठेगाना र QR कोड देखाउनुहोस्"},{"hintJoin","कोड हाल्नुहोस् वा नेटवर्कमा टेबल छान्नुहोस्"},{"hintBt","ब्लुटुथमा टेबल होस्ट गर्नुहोस्"},{"hintLobby","सिट छान्नुहोस् र खेल सुरु गर्नुहोस्"},{"join","जोड्नुहोस्"},{"howTo","कसरी खेल्ने"},{"settings","सेटिङ"},{"stats","तथ्याङ्क"},{"back","← फर्कनुहोस्"},{"leave","खेल छोड्नुहोस्"},{"leaveTitle","खेल छोड्नुहोस्?"},
    {"leaveBody","के तपाईं मुख्य मेनुमा फर्कन चाहनुहुन्छ?"},
    {"resumeTitle","अधुरो खेल"},{"resumeBody","जहाँ छोड्नुभएको थियो त्यहीँबाट जारी राख्ने?"},{"resumeContinue","अघिल्लो खेल जारी राख्नुहोस्"},{"resumeNew","नयाँ खेल"},{"cancel","रद्द गर्नुहोस्"},{"yes","हो"},{"no","होइन"},{"reset","पूर्वनिर्धारितमा फर्काउनुहोस्"},
    {"music","सङ्गीत भोल्युम"},{"sfx","ध्वनि प्रभाव"},{"speed","खेल गति"},{"language","भाषा"},{"yourName","तपाईंको नाम"},
    {"nameHint","A-Z and 0-9 only"},{"westName","पश्चिम (कम्प्युटर)"},{"northName","उत्तर (साथी)"},{"eastName","पूर्व (कम्प्युटर)"},{"yourTurn","तपाईंको पालो"},
    {"playAgain","फेरि खेल्नुहोस्"},{"home","गृह"},{"hint","सुझाव"},{"pickTrump","ट्रम्प छान्नुहोस्"},{"pickTrumpBody","ट्रम्प रंग छान्नुहोस्।"},
    {"tie","बराबरी"},{"sameDealer","उही डिलरले फेरि बाँड्छ"},{"yourTeamWins","तपाईंको टोली विजयी!"},{"opponentsWin","प्रतिद्वन्द्वी विजयी"},
    {"sweep","चारै दस — स्वीप!"},{"nextRound","अर्को राउन्ड"},{"matchLength","जित्नुपर्ने राउन्ड (स्वीप पनि एक जित)"},
    {"unlimited","असीमित"},{"startingDealer","सुरुको डिलर"},{"dealerRotation","डिलर घुमाइ"},{"tieRule","बराबरीमा"},{"rotateDealer","डिलर घुमाउनुहोस्"},
    {"mustHoldTrump","भएको रंग मात्र ट्रम्प"},{"requireFaceCard","J/Q/K/A नभए फेरि बाँड्नुहोस्"},{"aiDifficulty","कम्प्युटर स्तर"},{"aiMemory","कम्प्युटर सम्झना"},{"tricks","ट्रिक"},
    {"easy","सजिलो (अनियमित)"},{"normal","सामान्य"},{"hard","कठिन"},{"match","म्याच"},{"firstTo","पहिले"},{"matchOver","म्याच समाप्त"},
    {"newMatch","नयाँ म्याच"},{"youWonMatch","तपाईंले म्याच जित्नुभयो!"},{"opponentsWonMatch","प्रतिद्वन्द्वीले म्याच जिते"},{"statsTitle","तथ्याङ्क"},
    {"roundsPlayed","खेलेको राउन्ड"},{"yourWins","तपाईंको जित"},{"opponentWins","प्रतिद्वन्द्वीको जित"},{"winRate","तपाईंको जित दर"},{"ties","बराबरी"},
    {"sweeps","स्वीप"},{"matchesWon","जितेको म्याच (तपाईं : प्रतिद्वन्द्वी)"},{"recentRounds","हालका राउन्ड"},{"resetStats","तथ्याङ्क मेटाउनुहोस्"},
    {"yourTeam","तपाईंको टोली"},{"opponents","प्रतिद्वन्द्वी"},{"tens","दस"},{"sweepShort","स्वीप"},{"cardsWon","कार्ड"},{"you","तपाईं"},{"p1","खेलाडी १"},{"p2","खेलाडी २"},{"p3","खेलाडी ३"},
    {"roundLabel","राउन्ड"},{"trickArea","ट्रिक क्षेत्र"},
    {"teamVs","तपाईंको टोली बनाम प्रतिद्वन्द्वी · डिलर:"},{"trump","ट्रम्प"},
    {"lobby","लबी"},{"lobbyBody","खाली सिट कम्प्युटरले खेल्छ। साथीहरू अर्को यन्त्रबाट जोडिन सक्छन्।"},
    {"startGame","खेल सुरु गर्नुहोस्"},{"open","खाली — जोड्न ट्याप गर्नुहोस्"},{"joined","जोडियो"},
    {"ai","कम्प्युटर"},{"waiting","खेलाडीहरूको प्रतीक्षामा…"},{"hostLocal","यस यन्त्रमा होस्ट गर्दै"},
    {"players","खेलाडी"},
    {"log","विवरण"},{"gameLog","खेल विवरण"},{"logEmpty","अहिलेसम्म केही खेलिएको छैन"},{"close","बन्द"},
    {"played","खेले"},{"wonWith","सँग जित्यो"},{"namedTrump","ट्रम्प छाने"},
    {"won","जित्यो"},{"trick","ट्रिक"},
    {"host","होस्ट"},{"scanToJoin","जोड्न स्क्यान गर्नुहोस्"},{"joinScan","QR स्क्यान"},{"copyIp","IP प्रतिलिपि"},{"copyUrl","URL प्रतिलिपि"},{"copied","क्लिपबोर्डमा प्रतिलिपि भयो"},
    {"waitingPlayers","खेलाडीहरूको प्रतीक्षामा"},{"friend","साथी"},{"seatOpen","खाली"},
    {"noLan","LAN ठेगाना छैन"},{"nativeTcp","नेटिभ TCP"},
    {"tablesTitle","तपाईंको नेटवर्कमा भएका टेबलहरू"},{"scanning","टेबलहरू खोज्दै…"},
    {"reconnecting","पुन: जोड्दै…"},{"turnSeconds","से."},
    {"btHost","ब्लुटुथ होस्ट"},{"btDevices","ब्लुटुथ उपकरणहरू"},
    {"btNone","कुनै जोडिएको उपकरण छैन"},{"btHosting","ब्लुटुथमा होस्ट गर्दै"},
    // Temporary labels: kept in Latin until the atlas is regenerated.
    {"comingSoon","Coming soon"},{"hotspotSoon","HOTSPOT · COMING SOON"}};
bool g_ne = false;
static Palette g_pal;
// #22: inset-free area (design px), copied from Ui::safe at the start of every draw.
static Rectangle g_safe{0, 0, 1280, 720};
// Menu screens lay out on the full canvas (bg.x == 0): the larger of the two side insets.
static float safeSide(float W) { return std::max(g_safe.x, W - (g_safe.x + g_safe.width)); }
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

// ───────────────────────── raster-scale aware texture helpers ─────────────────────────
static std::string rasterKey() { return "s" + std::to_string((int)std::lround(shapeScale() * 100)); }
// Large panels are capped at 2×: a 3× padded panel would cost too much texture
// memory, and 2× already covers the common HiDPI/fullscreen window sizes.
static float panelScale() { return std::min(shapeScale(), 2.f); }
// Canvas texture rasterised at the current shape scale; draw it with drawScaledTex.
static Texture2D& boxTex(const std::string& key, float w, float h, float r, P bg, P border, float bw) {
    const float s = shapeScale();
    return cached(key + "_" + rasterKey(), [=] {
        const float W = std::max(1.f, std::round(w * s)), H = std::max(1.f, std::round(h * s));
        Canvas c((int)W, (int)H);
        fillRR(c, 0, 0, W, H, r * s, solid(bg));
        if (bw > 0) ringRR(c, 0, 0, W, H, r * s, bw * s, border);
        return c; });
}
// Draw a scaled canvas texture (e.g. boxTex) at its design-space size.
static void drawScaledTex(Texture2D& t, float x, float y, float w, float h, Color tint = WHITE) {
    DrawTexturePro(t, { 0, 0, (float)t.width, (float)t.height },
                   { std::round(x), std::round(y), w, h }, { 0, 0 }, 0.f, tint);
}
// boxTex + draw in one call.
static void drawBox(const std::string& key, float x, float y, float w, float h, float r,
                    P bg, P border, float bw, Color tint = WHITE) {
    drawScaledTex(boxTex(key, w, h, r, bg, border, bw), x, y, w, h, tint);
}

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

// wooden button (CSS .wood-btn): returns a canvas with its 14px shadow margin,
// rasterised at `s` so the border and labels stay crisp.
static Canvas woodCanvas(float w, float h, int variant /*0 normal 1 hover 2 active*/, float s) {
    const float pad = 14 * s; Canvas c((int)std::lround((w + 28) * s), (int)std::lround((h + 28) * s));
    float x = pad, y = pad, bw = 2 * s, r = 10 * s, ww = w * s, hh = h * s; bool act = variant == 2;
    if (act) shadowRR(c, x, y, ww, hh, r, 2 * s, 3 * s, 0, 0, rgb(0, .35f), false, x, y, ww, hh, r);
    else shadowRR(c, x, y, ww, hh, r, 6 * s, 8 * s, 0, 0, rgb(0, .35f), false, x, y, ww, hh, r);
    fillRR(c, x, y, ww, hh, r, linearGradient(145, ww - 2 * bw, hh - 2 * bw, { { rgb(g_pal.woodLight), 0 }, { rgb(g_pal.woodDark), 1 } }), bw, bw);
    shadowRR(c, x, y, ww, hh, r, 0, 1 * s, 0, 0, rgb(g_pal.highlight, .18f), true, x + bw, y + bw, ww - 2 * bw, hh - 2 * bw, r - bw);
    ringRR(c, x, y, ww, hh, r, bw, rgb(g_pal.border));
    if (variant == 1) for (auto& p : c.d) { p.r = std::min(p.a, p.r * 1.12f); p.g = std::min(p.a, p.g * 1.12f); p.b = std::min(p.a, p.b * 1.12f); }
    return c;
}
static void woodButton(const std::string& id, std::vector<HitRect>& hits, float x, float y, float w, float h, const std::string& label, const TextStyle& ts,
                       Vector2 m, bool down, bool enabled = true) {
    Rectangle r{ (float)snap(x), (float)snap(y), (float)(snap(x + w) - snap(x)), (float)(snap(y + h) - snap(y)) };
    bool hov = enabled && CheckCollisionPointRec(m, r), act = hov && down;
    const int v = act ? 2 : hov ? 1 : 0;
    Texture2D& tex = cached("wood" + std::to_string((int)r.width) + "x" + std::to_string((int)r.height) + "v" + std::to_string(v) + "_" + rasterKey(),
                            [&] { return woodCanvas(r.width, r.height, v, shapeScale()); });
    float off = act ? 4.f : 0.f;
    drawScaledTex(tex, r.x - 14 + off, r.y - 14 + off, r.width + 28, r.height + 28);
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
    const float s = shapeScale();
    return cached("cornerfan" + std::string(1, suit) + std::to_string(snap(cw)) + "x" + std::to_string(snap(ch)) + "_" + rasterKey(), [=] {
        const float pad = 36 * s;  // room for the rotated cards and their group shadow
        const int fw = (int)std::ceil((cw * 2.6f + ch * 1.0f) * s + 2 * pad);
        const int fh = (int)std::ceil(ch * 1.4f * s + 2 * pad);
        Canvas grp(fw, fh), out(fw, fh);
        const float ox = fw / 2.f, oy = fh - pad - 2 * s;  // pivot at the fan's base
        // Sorted hand, low to high, each card overlapping the one before it, so every
        // rank index (top-left corner) stays visible. The tens are what the game is about.
        struct D { float a, ty; int rank; } ds[5] = { { -26, -6, 10 }, { -13, -17, 11 }, { 0, -22, 12 }, { 13, -17, 13 }, { 26, -6, 14 } };
        for (int i = 0; i < 5; ++i) {
            CardLook l; l.w = cw; l.h = ch; l.radius = 7; l.back = false;     // makeCard applies `s` itself
            l.border = 1.5f; l.label = rankLabel(ds[i].rank); l.suit = suit; l.black = !isRed(suit);
            l.outer = { { 2, 3, 10, 0, rgb(0, .5f) } };
            const Canvas card = makeCard(l);
            const float vx = (i - 2) * cw * .32f * s, vy = (-ch / 2.f + ds[i].ty) * s;   // sideways spread keeps every rank index clear
            const float a = ds[i].a * 3.14159265f / 180.f;
            const float fx = ox + vx * std::cos(a) - vy * std::sin(a);
            const float fy = oy + vx * std::sin(a) + vy * std::cos(a);
            blitRot(grp, card, fx, fy, ds[i].a);
        }
        // group drop shadow: shift the union alpha down, blur, tint black
        const int drop = (int)std::lround(pad / 2);
        std::vector<float> sh((size_t)fw * fh, 0.f);
        for (int y = drop; y < fh; ++y)
            for (int x = 0; x < fw; ++x)
                sh[(size_t)y * fw + x] = grp.d[(size_t)(y - drop) * fw + x].a;
        blurAlpha(sh, fw, fh, 10.f * s);
        for (int i = 0; i < fw * fh; ++i) if (sh[i] > 0) out.over(i % fw, i / fw, rgb(0, .45f), sh[i]);
        blit(out, grp, 0, 0);
        return out;
    });
}

static void goldButton(const std::string& id, std::vector<HitRect>& hits, float x, float y, float w, float h, const std::string& label,
                       const TextStyle& ts, Vector2 m, bool down);   // defined below (shared polish helpers)
static void backButton(std::vector<HitRect>& hits, const std::string& id, Vector2 m);   // defined below (shared polish helpers)
static void drawPanelLogo(Ui& ui, Rectangle r, bool corner);
static void homeIcon(const std::string& key, float x, float y, float box);
static void menuButton(const std::string& id, std::vector<HitRect>& hits, float x, float y, float w, float h,
                       const std::string& label, const std::string& sub, char suit, const TextStyle& ts,
                       const TextStyle& subTs, Vector2 m, bool down, bool primary, float time);
static void iconButton(const std::string& id, std::vector<HitRect>& hits, float x, float y, float w, float h,
                       const std::string& label, const std::string& iconKey, const TextStyle& ts, float ico,
                       Vector2 m, bool down);

void Ui::home() {
    drawBg(homeBg(W, H, true, false));
    // decorative fans in all four corners; the centre is left clear for the
    // title, menu, match label and picker (#47-layout).
    {
        const float cw = clampf(W * .045f, 40, 66), ch = cw * 1.42f;
        // #47-layout: each corner fan drifts slowly (bob + sway + tilt) and
        // leans a few pixels toward the pointer for a soft parallax. Amplitude
        // stays small so the middle of the screen is unaffected.
        const float t = S->time;
        float parX = 0.f, parY = 0.f;
        if (M.x >= 0.f && M.y >= 0.f) {
            parX = clampf((M.x - W / 2.f) / (W / 2.f), -1.f, 1.f);
            parY = clampf((M.y - H / 2.f) / (H / 2.f), -1.f, 1.f);
        }
        auto fanAt = [&](float cx, float cy, float deg, char suit, float phase) {
            Texture2D& fan = cornerFanTex(cw, ch, suit);
            const float pad = 36.f;   // design-space fan canvas (texture is rasterised larger)
            const float fw = std::ceil(cw * 2.6f + ch * 1.0f) + 2 * pad;
            const float fh = std::ceil(ch * 1.4f) + 2 * pad;
            const float bob = std::sin(t * .42f + phase) * 4.5f;
            const float sway = std::cos(t * .31f + phase * 1.7f) * 3.0f;
            const float tilt = std::sin(t * .24f + phase) * 2.0f;
            DrawTexturePro(fan, { 0, 0, (float)fan.width, (float)fan.height },
                           { cx + sway + parX * 6.f, cy + bob + parY * 4.f, fw, fh },
                           { fw / 2.f, fh / 2.f }, deg + tilt, WHITE);
        };
        const float fx = std::max(100.f, cw * 1.75f);   // wider hands need more room from the window edge
        fanAt(fx, 152, 180.f, 'S', 0.0f);        // top-left
        fanAt(W - fx, 152, 180.f, 'H', 1.9f);    // top-right
        fanAt(fx, H - 118, 0.f, 'D', 3.4f);      // bottom-left
        fanAt(W - fx, H - 118, 0.f, 'C', 5.1f);  // bottom-right
    }

    // title
    TextStyle tt = TS(clampf(W * .07f, 33.6f, 76.8f), true, clampf(W * .07f, 33.6f, 76.8f) * .06f);
    const std::string title = "दस — 10 Mahra";
    float tw = textWidth(title, tt), tx = (W - tw) / 2, base = std::round(H * .10f + lineAsc(title, tt));
    Texture2D& ttex = cached("title" + std::to_string(W), [&] { return textShadowCanvas(title, tt, tx, base, W, H); });
    DrawTexture(ttex, 0, 0, WHITE);
    // Subtle shimmer: a soft highlight band slides across the title. It is drawn
    // as additive slices of the title texture, so the light only lands on glyph
    // pixels and never on the background.
    {
        const int slices = 30;
        const float top = std::round(H * .10f), lineH = (float)lh(title, tt);
        const float phase = std::fmod(S->time * .55f + .35f, 1.f);
        BeginBlendMode(BLEND_ADDITIVE);
        for (int i = 0; i < slices; ++i) {
            const float u = (i + .5f) / slices;
            float d = std::fabs(u - phase); d = std::min(d, 1.f - d);   // wrap around
            const float a = clamp01(1.f - d * 5.f) * .30f;
            if (a < .01f) continue;
            const float sx = tx + tw * i / slices;
            Rectangle src{ sx, top, tw / slices + .5f, lineH };
            DrawTextureRec(ttex, src, { sx, top }, C(0xFFF3CE, a));
        }
        EndBlendMode();
    }
    float titleBottom = H * .10f + lh(title, tt);
    // tagline
    const float tgSize = clampf(W * .0165f, 12.5f, 17.f);
    TextStyle tg = TS(tgSize, false, tgSize * .22f);
    const std::string tag = upper("Nepali Card Game · 2v2 · Three Tens Win");
    float tgTop = titleBottom + 10; textCenter(tag, tg, W / 2.f, tgTop, C(0xE8C98A, .95f));
    float menuTop = tgTop + lh(tag, tg) + clampf(H * .04f, 20, 40), gap = clampf(H * .012f, 6, 10);
    TextStyle bs = TS(clampf(W * .022f, 15.2f, 24.f), true, clampf(W * .022f, 15.2f, 24.f) * .07f);
    const bool multi = S->scene == "multi";
    const float bandH_ = clampf(H * .08f, 40, 96);
    const float availH = (H - bandH_ - 24.f) - menuTop + 10.f;
    if (multi) {
        backButton(hits, "btn-multi-back", M);
        struct Item { const char* id; const char* key; const char* hint; char suit; };
        const Item all[4] = { { "btn-host", "host", "hintHost", 'S' }, { "btn-join", "join", "hintJoin", 'H' },
                              { "btn-bt-host", "btHost", "comingSoon", 'D' }, { "btn-mp-lobby", "lobby", "hintLobby", 'C' } };
        Item items[4]; int n = 0;
        for (int i = 0; i < 4; ++i) if (i != 2 || S->btAvailable) items[n++] = all[i];
        const float pw = clampf(W * .46f, 420.f, 620.f), pad = clampf(W * .018f, 14.f, 24.f), inner = pw - 4 - 2 * pad;
        TextStyle h2 = TS(clampf(W * .022f, 18.f, 26.f), true, 2.4f), sub = TS(clampf(W * .0135f, 12.f, 15.f));
        TextStyle ls = TS(bs.size, true, bs.size * .07f);
        const std::string head = t("localMulti");
        const float headH = lh(head, h2) + 10 + 1 + 12;
        float pv = 13.f;
        auto bH = [&](float v) { return 2 * v + lh("A", ls) + 3 + lh("Ag", sub); };
        auto panelH = [&](float v) { return 4 + 2 * pad + headH + n * bH(v) + (n - 1) * gap; };
        while (panelH(pv) > availH && pv > 6.f) pv -= 1.f;
        const float ph = panelH(pv), bhh = bH(pv);
        const float px_ = (W - pw) / 2.f, py = menuTop - 6.f + std::max(0.f, (availH - ph) * .3f);
        const Rectangle pr{ (float)snap(px_), (float)snap(py), (float)(snap(px_ + pw) - snap(px_)), (float)(snap(py + ph) - snap(py)) };
        drawBox("mppanel" + std::to_string((int)pr.width) + "x" + std::to_string((int)pr.height), pr.x, pr.y, pr.width, pr.height, 14,
                rgb(g_pal.panel, .94f), rgb(g_pal.border), 2);
        drawPanelLogo(*this, pr, true);
        float y = py + 2 + pad;
        textCenter(head, h2, W / 2.f, y, C(0xE8C98A)); y += lh(head, h2) + 10;
        DrawRectangle(snap(px_ + 2 + pad), snap(y), (int)inner, 1, C(g_pal.gold, .35f)); y += 1 + 12;
        for (int k = 0; k < n; ++k) {
            menuButton(items[k].id, hits, px_ + 2 + pad, y, inner, bhh, t(items[k].key), t(items[k].hint), items[k].suit,
                       ls, sub, M, Down, k == 0, S->time);
            y += bhh + gap;
        }
    } else {
        const float heroW = clampf(W * .44f, 360.f, 620.f), g1 = gap + 4.f, g2 = 20.f;
        TextStyle hs = TS(bs.size * 1.18f, true, bs.size * 1.18f * .07f), ms = TS(bs.size * 1.05f, true, bs.size * 1.05f * .07f),
                  sub = TS(clampf(W * .0135f, 12.f, 15.f));
        const float ico = clampf(W * .0185f, 22.f, 28.f), smallW = (heroW - 2 * g1) / 3.f;
        const char* sk[3] = { "settings", "stats", "howTo" };
        const char* si[3] = { "btn-settings", "btn-stats", "btn-howto" };
        const char* sic[3] = { "homeSettings", "homeStats", "homeHowTo" };
        float sfs = clampf(W * .0128f, 11.5f, 15.f);
        for (int i = 0; i < 3; ++i) while (sfs > 10.f && textWidth(t(sk[i]), TS(sfs, true, .8f)) > smallW - 14.f) sfs -= .5f;
        const TextStyle ss = TS(sfs, true, .8f);
        float pv = 15.f;
        auto heroH = [&](float v) { return 2 * v + lh("A", hs) + 3 + lh("Ag", sub); };
        auto lmH = [&](float v) { return 1.8f * v + lh("A", ms) + 3 + lh("Ag", sub); };
        auto smH = [&](float v) { return 1.6f * v + ico + 6 + lh("Ag", ss); };
        auto total = [&](float v) { return heroH(v) + g1 + lmH(v) + g2 + smH(v); };
        while (total(pv) > availH && pv > 6.f) pv -= 1.f;
        const float x0 = W / 2.f - heroW / 2.f;
        float y = menuTop + std::max(0.f, (availH - total(pv)) * .3f);
        menuButton("btn-play", hits, x0, y, heroW, heroH(pv), t("singlePlayer"), t("spSub"), 'S', hs, sub, M, Down, true, S->time);
        y += heroH(pv) + g1;
        menuButton("btn-multi", hits, x0, y, heroW, lmH(pv), t("localMulti"), t("lmSub"), 'H', ms, sub, M, Down, false, S->time);
        y += lmH(pv) + g2;
        for (int k = 0; k < 3; ++k)
            iconButton(si[k], hits, x0 + k * (smallW + g1), y, smallW, smH(pv), t(sk[k]), sic[k], ss, ico, M, Down);
    }
    // #12: the LAN address / join QR lives on its own Host screen, not on Home.
    // Latin part goes through the crisp font; only the Devanagari word uses the
    // baked atlas (which has no "(c)" / nbsp glyphs and is downscaled to ~13 px).
    // Android only: modalScale is 1.0 on desktop and 1.4 on phones (set per frame by
    // the app), so the footer grows on phones and stays 13.5 px on desktop.
    const float fm = std::max(1.f, modalScale);
    TextStyle vs = TS(13.5f * fm, false, 13.5f * fm * .06f);
    const std::string verLatin = "v1.0.0  |  \u00a9 2026  |  ", verDev = "नेपाली तास";
    const float wLat = textWidth(verLatin, vs), wDev = textWidth(verDev, vs);
    const int fAsc = std::max(lineAsc(verLatin, vs), lineAsc(verDev, vs));
    const int fH = fAsc + std::max(lineDesc(verLatin, vs), lineDesc(verDev, vs));
    const float bandH = clampf(H * .08f, 40, 96);                    // same height as the striped bottom band
    // #22: the home-gesture indicator is drawn over the bottom edge; lift the pill clear of it (half the
    // bottom inset, at most 30 px). Zero on desktop, where bg and safe coincide.
    const float insetB = std::max(0.f, (bg.y + bg.height) - (g_safe.y + g_safe.height));
    const float vtop = H - bandH / 2.f - fH / 2.f - std::min(insetB * .5f, 30.f), vx = W / 2.f - (wLat + wDev) / 2.f;
    DrawRectangleRounded({ vx - 16, vtop - 6, wLat + wDev + 32, (float)fH + 12 }, .5f, 8, C(0, .55f));   // calm backdrop over the stripes
    const float vbase = std::round(vtop + fAsc);                      // one shared baseline: Latin and Devanagari line up
    drawTextAt(verLatin, vs, vx, vbase, C(0xF0E0C0));
    drawTextAt(verDev, vs, vx + wLat, vbase, C(0xF0E0C0));
}

// ───────────────────────────── small canvas widgets ─────────────────────────────
static void strokeSeg(Canvas& c, float x0, float y0, float x1, float y1, float w, P col) {
    for (int j = (int)std::min(y0, y1) - 3; j <= (int)std::max(y0, y1) + 3; ++j) for (int i = (int)std::min(x0, x1) - 3; i <= (int)std::max(x0, x1) + 3; ++i) {
        float px_ = i + .5f, py = j + .5f, dx = x1 - x0, dy = y1 - y0, tt = clamp01(((px_ - x0) * dx + (py - y0) * dy) / (dx * dx + dy * dy));
        float d = std::hypot(px_ - (x0 + tt * dx), py - (y0 + tt * dy)); c.over(i, j, col, clamp01(w / 2 + .5f - d));
    }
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
// Game-logo watermark for the table (white disc with the 10 Mahra marks cut out; tinted at draw time).
static Texture2D* logoTex() {
    static Texture2D t{}; static bool tried = false;
    if (!tried) {
        tried = true;
        const std::string path = (g_assetDir.empty() ? std::string() : g_assetDir + "/") + "logo_watermark.png";
        t = LoadTexture(path.c_str());
        if (t.id != 0) { GenTextureMipmaps(&t); SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR); }
    }
    return t.id != 0 ? &t : nullptr;
}
// Full-colour app icon used by the splash; separate from the tintable table watermark.
static Texture2D* brandTex() {
    static Texture2D t{}; static bool tried = false;
    if (!tried) {
        tried = true;
        const std::string path = (g_assetDir.empty() ? std::string() : g_assetDir + "/") + "icon_1024_rounded.png";
        t = LoadTexture(path.c_str());
        if (t.id != 0) { GenTextureMipmaps(&t); SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR); }
    }
    return t.id != 0 ? &t : nullptr;
}
// Logo watermark inside a panel: call right after the panel's fill is drawn and before its text,
// so the order is panel colour -> logo -> text. Dense panels use `corner`: a larger, partly
// cropped bleed at the bottom-right edge that frames the panel instead of sitting under text.
static void drawPanelLogo(Ui& ui, Rectangle r, bool corner = false) {
    Texture2D* wm = logoTex(); if (!wm) return;
    float d, cx, cy, alpha;
    if (corner) {
        d = clampf(std::max(r.width, r.height) * .95f, 260.f, 640.f);
        cx = r.x + r.width + d * .16f; cy = r.y + r.height + d * .16f; alpha = .07f;
        ui.beginClip(r.x, r.y, r.width, r.height);
    } else {
        d = clampf(std::min(r.width, r.height) * .78f, 120.f, 440.f);
        cx = r.x + r.width / 2; cy = r.y + r.height / 2; alpha = .10f;
    }
    DrawTexturePro(*wm, { 0, 0, (float)wm->width, (float)wm->height }, { std::round(cx - d / 2), std::round(cy - d / 2), d, d }, { 0, 0 }, 0.f, C(g_pal.cream, alpha));
    if (corner) EndScissorMode();
}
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
static void selectBox(std::vector<HitRect>& hits, const std::string& id, float x, float y, float w, float h, const std::string& text, Vector2 m, const char* icon = nullptr, float fontSize = 0.f) {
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
    TextStyle ts = fontSize > 0.f ? TS(fontSize, true) : TS(16);   // settings passes a size: bolder, larger values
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
static void textInput(std::vector<HitRect>& hits, const std::string& id, float x, float y, float w, float h, const std::string& text, bool focus, int maxLen = 0, float time = 0.f, float fontSize = 0.f, int index = -1) {
    Rectangle r{ (float)snap(x), (float)snap(y), (float)(snap(x + w) - snap(x)), (float)(snap(y + h) - snap(y)) };
    drawBox(std::string(focus ? "txtf" : "txt") + std::to_string((int)r.width) + "x" + std::to_string((int)r.height), r.x, r.y, r.width, r.height, 6,
            focus ? rgb(0x1A0F07) : rgb(g_pal.panel), focus ? rgb(g_pal.gold) : rgb(g_pal.border), focus ? 2.f : 1.f);
    TextStyle ts = TS(fontSize > 0.f ? fontSize : 16.f); float tw = textTop(text, ts, r.x + 11, r.y + (r.height - lh(text, ts)) / 2.f, C(g_pal.cream));
    if (focus && std::fmod(time, 1.f) < .6f) DrawRectangle((int)(r.x + 11 + tw), (int)(r.y + 10), 1, (int)r.height - 20, C(g_pal.cream));   // blinking caret
    if (focus && maxLen > 0) {
        const std::string cnt = std::to_string((int)text.size()) + "/" + std::to_string(maxLen);
        TextStyle cs = TS(11.f); const float cw = textWidth(cnt, cs);
        textTop(cnt, cs, r.x + r.width - cw - 8, r.y + (r.height - lh(cnt, cs)) / 2.f, C(g_pal.cream, text.size() >= (size_t)maxLen ? .95f : .45f));
    }
    hits.push_back({ id, r, index, true });
}
// Slider of width `w` (box height 20): 8px track, 19px gold thumb with a dark rim.
// If `readoutRight` > 0 the value is printed as a percentage, right-aligned to that x.
static void rangeInput(std::vector<HitRect>& hits, const std::string& id, float x, float y, float v, float w = 238.f, float readoutRight = -1.f, float fontSize = 14.f) {
    const int iw = (int)std::lround(w);
    Texture2D& tx = cached("range" + std::to_string(iw) + "_" + std::to_string(snap(v * 1000)), [&] {
        Canvas c(iw, 20); float tx0 = 1, tw = w - 2, ty = 6, th = 8; float cx = 10 + v * (w - 20);
        fillRR(c, tx0, ty, tw, th, 4, solid(rgb(0x858585))); fillRR(c, tx0 + 1, ty + 1, tw - 2, th - 2, 3, [=](float px_, float) { return (px_ + tx0 + 1 < cx) ? rgb(g_pal.gold) : rgb(0x3B3B3B); });
        fillEllipse(c, cx, 10, 9.5f, 9.5f, rgb(0x1A0A00)); fillEllipse(c, cx, 10, 8, 8, rgb(g_pal.gold)); return c; });
    DrawTexture(tx, snap(x), snap(y), WHITE);
    if (readoutRight > 0.f) {
        const std::string pct = std::to_string((int)std::lround(v * 100.f)) + "%";
        TextStyle ts = TS(fontSize); const float tw = textWidth(pct, ts);
        textTop(pct, ts, readoutRight - tw, snap(y) + (20 - lh(pct, ts)) / 2.f, C(g_pal.cream, .9f));
    }
    hits.push_back({ id, { (float)snap(x), (float)snap(y), (float)iw, 20 }, -1, true });
}
// Real toggle switch (a pill with a sliding knob) instead of a tick box.
// `area` (optional) is the clickable region, e.g. the whole settings row; it also
// gets a faint hover highlight. The hit id stays the same as the old checkbox.
static void toggleSwitch(std::vector<HitRect>& hits, const std::string& id, float x, float y, bool on, Rectangle area = { 0, 0, 0, 0 }, Vector2 m = { -1, -1 }) {
    const float w = 44, h = 24;
    Rectangle tr{ (float)snap(x), (float)snap(y), w, h };
    const bool wide = area.width > 0.f;
    if (wide && CheckCollisionPointRec(m, area)) DrawRectangleRounded(area, .25f, 6, C(g_pal.gold, .07f));
    drawBox(std::string("toggle") + (on ? "on" : "off"), tr.x, tr.y, tr.width, tr.height, h / 2,
            on ? rgb(g_pal.gold) : rgb(0x1A0F07), on ? rgb(g_pal.gold) : rgb(g_pal.border), 1.5f);
    const float kx = on ? tr.x + tr.width - 12.f : tr.x + 12.f;
    DrawCircle((int)kx, (int)(tr.y + tr.height / 2.f), 8.5f, on ? C(0x1A0A00) : C(g_pal.border));
    DrawCircle((int)(kx - 1), (int)(tr.y + tr.height / 2.f - 1), 4.f, on ? C(g_pal.gold, .55f) : C(g_pal.cream, .18f));
    hits.push_back({ id, wide ? area : tr, -1, true });
}

// Small vector icons beside the settings row labels, baked into a canvas at the
// current shape scale so they stay crisp on HiDPI. `key` is the row's rule key.
static Texture2D& settingsIconTex(const std::string& key, float size = 18.f) {
    const float s = shapeScale(); const int S = (int)std::lround(size * s);
    return cached("sico_" + key + "_" + std::to_string((int)std::lround(size)) + "_" + rasterKey(), [=] {
        Canvas c(S, S); P col = rgb(g_pal.gold);
        auto seg = [&](float x0, float y0, float x1, float y1, float w = .09f) { strokeSeg(c, x0 * S, y0 * S, x1 * S, y1 * S, w * S, col); };
        auto arc = [&](float cx, float cy, float r, float a0, float a1, float w = .09f) {
            float px = 0, py = 0;
            for (int i = 0; i <= 12; ++i) {
                const float a = a0 + (a1 - a0) * i / 12.f;
                const float x = (cx + std::cos(a) * r) * S, y = (cy + std::sin(a) * r) * S;
                if (i) strokeSeg(c, px, py, x, y, w * S, col);
                px = x; py = y;
            }
        };
        auto dot = [&](float x, float y, float r) { fillEllipse(c, x * S, y * S, r * S, r * S, col); };
        auto rect = [&](float x, float y, float w, float h, float r) { fillRR(c, x * S, y * S, w * S, h * S, r * S, solid(col)); };
        auto poly = [&](std::initializer_list<std::pair<float, float>> pts) {
            std::vector<Poly> polys(1);
            for (const auto& p : pts) polys[0].pts.push_back({ p.first * S, p.second * S });
            fillPolys(c, polys, 1, 0, 0, 1, 0, 0, col);
        };
        if (key == "music") { dot(.33f, .73f, .12f); seg(.44f, .22f, .44f, .73f, .08f); seg(.44f, .22f, .66f, .32f, .08f); }
        else if (key == "sfx") {
            rect(.14f, .38f, .14f, .24f, .02f);
            poly({{ .28f, .30f }, { .28f, .70f }, { .48f, .82f }, { .48f, .18f }});
            arc(.52f, .5f, .20f, -.9f, .9f); arc(.52f, .5f, .33f, -.8f, .8f);
        }
        else if (key == "speed") { seg(.15f, .34f, .50f, .34f); seg(.15f, .50f, .66f, .50f); seg(.15f, .66f, .42f, .66f); seg(.72f, .40f, .86f, .50f); seg(.86f, .50f, .72f, .60f); }
        else if (key == "language") { arc(.5f, .5f, .34f, 0, 6.2832f); seg(.16f, .5f, .84f, .5f); arc(.5f, .5f, .34f, 2.6f, 3.68f); arc(.5f, .5f, .34f, -.54f, .54f); }
        else if (key == "yourName" || key == "westName" || key == "northName" || key == "eastName") { dot(.5f, .33f, .15f); arc(.5f, .78f, .26f, 3.35f, 6.07f, .11f); }
        else if (key == "startingDealer") { arc(.5f, .5f, .29f, .6f, 5.4f); seg(.71f, .25f, .71f, .45f); seg(.71f, .25f, .52f, .30f); dot(.5f, .5f, .10f); }
        else if (key == "dealerRotation") { arc(.5f, .5f, .30f, .4f, 5.9f); seg(.80f, .25f, .80f, .46f); seg(.80f, .25f, .60f, .29f); }
        else if (key == "tieRule") { seg(.24f, .40f, .76f, .40f, .11f); seg(.24f, .60f, .76f, .60f, .11f); }
        else if (key == "matchLength") { seg(.28f, .16f, .28f, .84f, .08f); poly({{ .28f, .18f }, { .78f, .30f }, { .28f, .44f }}); }
        else if (key == "mustHoldTrump") { poly({{ .5f, .18f }, { .80f, .48f }, { .62f, .64f }, { .70f, .78f }, { .30f, .78f }, { .38f, .64f }, { .20f, .48f }}); }
        else if (key == "requireFaceCard") { fillRR(c, .26f * S, .16f * S, .48f * S, .68f * S, .08f * S, solid(P{})); ringRR(c, .26f * S, .16f * S, .48f * S, .68f * S, .08f * S, .08f * S, col); dot(.5f, .50f, .09f); }
        else if (key == "homeSettings") {
            seg(.14f, .28f, .86f, .28f); dot(.34f, .28f, .11f);
            seg(.14f, .50f, .86f, .50f); dot(.66f, .50f, .11f);
            seg(.14f, .72f, .86f, .72f); dot(.42f, .72f, .11f);
        }
        else if (key == "homeHowTo") {
            arc(.5f, .5f, .38f, 0, 6.2832f, .07f);
            arc(.5f, .40f, .12f, 3.3f, 6.9f, .08f); seg(.60f, .45f, .5f, .56f, .08f); seg(.5f, .56f, .5f, .62f, .08f); dot(.5f, .75f, .05f);
        }
        else if (key == "aiDifficulty" || key == "homeStats") { rect(.18f, .58f, .16f, .26f, .03f); rect(.42f, .42f, .16f, .42f, .03f); rect(.66f, .24f, .16f, .60f, .03f); }
        else if (key == "aiMemory") { ringRR(c, .18f * S, .26f * S, .48f * S, .56f * S, .07f * S, .07f * S, col); ringRR(c, .34f * S, .16f * S, .48f * S, .56f * S, .07f * S, .07f * S, col); }
        return c; });
}
static void settingsIcon(const std::string& key, float x, float y, float box) {
    drawScaledTex(settingsIconTex(key), x, y, box, box, WHITE);
}
static void homeIcon(const std::string& key, float x, float y, float box) {
    drawScaledTex(settingsIconTex(key, box), x, y, box, box, WHITE);
}

// Segmented selector for short choices: one dark pill with N options, the active
// one gold. Every segment is its own hit (`<id>-<i>`) so a tap sets the value
// directly; the base `<id>` keeps cycling for keyboard/tests (see px_hits.cpp).
static void segmented(std::vector<HitRect>& hits, const std::string& id, float x, float y, float w, float h,
                      const std::vector<std::string>& labels, int selected, Vector2 m, float fontSize = 0.f) {
    const int n = (int)labels.size(); if (n <= 0) return;
    const float sw = w / n;
    drawBox("segc" + id + std::to_string(snap(w)) + "x" + std::to_string(snap(h)) + "_" + std::to_string(n),
            x, y, w, h, 8, rgb(0, .28f), rgb(g_pal.border), 1);
    TextStyle ts = TS(fontSize > 0.f ? fontSize : std::clamp(h * .36f, 11.f, 15.f));
    for (int i = 0; i < n; ++i) {
        Rectangle sr{ x + i * sw + 2.f, y + 2.f, sw - 4.f, h - 4.f };
        const bool act = i == selected, hov = CheckCollisionPointRec(m, sr);
        if (act) drawBox("sega" + id + std::to_string(snap(sr.width)) + "x" + std::to_string(snap(sr.height)),
                         sr.x, sr.y, sr.width, sr.height, 6, rgb(g_pal.gold), rgb(g_pal.gold), 1);
        else if (hov) drawBox("segh" + id + std::to_string(snap(sr.width)) + "x" + std::to_string(snap(sr.height)),
                              sr.x, sr.y, sr.width, sr.height, 6, rgb(g_pal.gold, .14f), rgb(g_pal.gold, .55f), 1);
        const std::string& lab = labels[(size_t)i];
        TextStyle ls = TS(ts.size, act);
        textTop(lab, ls, sr.x + (sr.width - textWidth(lab, ls)) / 2.f,
                sr.y + (sr.height - lh(lab, ls)) / 2.f, act ? C(0x1A0A00) : C(g_pal.cream, .92f));
        hits.push_back({ id + "-" + std::to_string(i), sr, i, true });
    }
}

// ───────────────────────────── SETTINGS ─────────────────────────────
void Ui::settings() {
    drawBg(homeBg(W, H, false, true), false);   // logo is drawn inside the panel
    // Landscape-only: two columns of section "cards". Text is larger than on the other screens because this
    // is the screen with the most labels; "(hint)" parts of a label go on a small second line.
    float gap = clampf(H * .017f, 10, 18); const float pad = clampf(W * .022f, 14, 26), pw = std::min({1180.f, W * .94f, W - 2 * (safeSide(W) + 8.f)}), maxH = H * .94f;
    const float gutter = 40.f, inner = pw - 4 - 2 * pad, colInner = (inner - gutter) / 2;
    const float colW = (colInner - 12) / 2, rowFS = clampf(W * .0150f, 16.f, 19.f), ctlFS = rowFS - 1.5f, hintFS = rowFS - 4.5f;
    const float ctlW = colW + 30.f, iconW = 27.f;                 // controls get the wider share of each column
    const float segH = 40.f, boxH = 44.f, inH = 44.f;
    const Color labCol = C(0xF6E7C8), hintCol = C(0xF6E7C8, .62f);   // brighter than the old dim gold
    TextStyle nl = TS(rowFS - 3.5f);                              // caption above a name field
    const float nameRowH = lh("Ag", nl) + 4.f + inH;
    // Toggles only need room for the switch; every other row shares its column with a control.
    auto labAvail = [&](const std::string& key) { return (key == "mustHoldTrump" || key == "requireFaceCard" ? colInner - 44.f - 20.f : colW - 24.f) - iconW; };
    struct Lab { std::string main, hint; float mfs = 0, hfs = 0, h = 0; };
    auto labelOf = [&](const std::string& key) {
        Lab L; const std::string full = t(key); const size_t p = full.find(" (");
        L.main = p == std::string::npos ? full : full.substr(0, p);
        L.hint = p == std::string::npos ? std::string() : full.substr(p + 1);   // "(sweep = one)"
        const float av = labAvail(key);
        L.mfs = rowFS; while (L.mfs > 12.f && textWidth(L.main, TS(L.mfs)) > av) L.mfs -= .5f;
        L.hfs = hintFS; while (L.hfs > 11.f && !L.hint.empty() && textWidth(L.hint, TS(L.hfs)) > av) L.hfs -= .5f;
        L.h = (float)lh(L.main, TS(L.mfs)) + (L.hint.empty() ? 0.f : (float)lh(L.hint, TS(L.hfs)) + 1.f);
        return L; };
    struct Row { std::string key; float h; };
    // Keys starting with '#' are section headers (translation key = the rest).
    std::vector<Row> rows = { {"#secAudio", 0}, {"music", 28}, {"sfx", 28},
        {"#secGame", 0}, {"speed", 46}, {"language", 46},
        {"#secPlayers", 0}, {"nameRow1", 0}, {"nameRow2", 0}, {"nameHint", 0},
        {"#secRules", 0}, {"startingDealer", 46}, {"dealerRotation", 48}, {"tieRule", 48}, {"matchLength", 48}, {"mustHoldTrump", 30}, {"requireFaceCard", 30},
        {"#secAI", 0}, {"aiDifficulty", 46}, {"aiMemory", 48} };
    size_t splitIdx = rows.size();   // first row of the right-hand column
    for (size_t i = 0; i < rows.size(); ++i) if (rows[i].key == "#secRules") splitIdx = i;
    TextStyle secS = TS(16.f, true, 16.f * .16f);
    const float secH = (float)lh("A", secS) + 6.f;
    TextStyle h2s = TS(clampf(W * .026f, 19.2f, 27.2f), true, clampf(W * .026f, 19.2f, 27.2f) * .14f);
    // Reset lives in the title row (top right) so it no longer eats height at the bottom.
    TextStyle rs = TS(15, false, 15 * .06f);
    const float btnH = 2 + 14 + lh(t("reset"), rs);
    const float h2h = (float)lh(t("settings"), h2s), hdrH = std::max(h2h, btnH);
    float content = 0.f;
    auto measure = [&]() {   // idempotent: row heights depend on labels, not on the gap
        float colH[2] = { 0.f, 0.f };   // per-column content height
        for (size_t i = 0; i < rows.size(); ++i) { Row& r = rows[i];
            const int cc = i >= splitIdx ? 1 : 0;
            const bool colTop = i == 0 || i == splitIdx;
            if (r.key[0] == '#') { r.h = secH + (colTop ? 0.f : 14.f); colH[cc] += r.h + 6.f; continue; }   // header: extra air above all but a column's first
            if (r.key.rfind("nameRow", 0) == 0) { r.h = nameRowH; colH[cc] += r.h + gap; continue; }
            if (r.key == "nameHint") { r.h = (float)lh("Ag", TS(hintFS)); colH[cc] += r.h + gap; continue; }   // #38
            r.h = std::max(r.h, labelOf(r.key).h); colH[cc] += r.h + gap; }
        return hdrH + 6 + gap + std::max(colH[0], colH[1]); };
    content = measure();
    while (content + 4 + 2 * pad > maxH && gap > 6.f) { gap -= 1.f; content = measure(); }   // fit the window before resorting to scrolling
    float ph = std::min(maxH, content + 4 + 2 * pad), px_ = (W - pw) / 2.f, py = (H - ph) / 2.f;
    Rectangle pr{ (float)snap(px_), (float)snap(py), (float)(snap(px_ + pw) - snap(px_)), (float)(snap(py + ph) - snap(py)) };
    Texture2D& panel = cached("setpanel" + std::to_string((int)pr.width) + "x" + std::to_string((int)pr.height) + "_" + rasterKey(), [&] {
        const float s = panelScale(); Canvas c((int)std::lround((pr.width + 160) * s), (int)std::lround((pr.height + 200) * s));
        float x = 80 * s, y = 60 * s, w = pr.width * s, h = pr.height * s, r = 14 * s;
        shadowRR(c, x, y, w, h, r, 0, 24 * s, 60 * s, 0, rgb(0, .55f), false, x, y, w, h, r);
        fillRR(c, x, y, w, h, r, solid(rgb(g_pal.panel, .96f)));
        shadowRR(c, x, y, w, h, r, 0, 1 * s, 0, 0, rgb(g_pal.highlight, .1f), true, x + 2 * s, y + 2 * s, w - 4 * s, h - 4 * s, r - 2 * s);
        ringRR(c, x, y, w, h, r, 2 * s, rgb(g_pal.border)); return c; });
    drawScaledTex(panel, pr.x - 80, pr.y - 60, pr.width + 160, pr.height + 200);
    drawPanelLogo(*this, pr);
    // The title row stays pinned; only the rows below it scroll. The scroll limit is
    // derived from the real content height instead of a hard-coded constant.
    const float sTop = py + 2 + pad + hdrH + 6;                        // top of the scrolling viewport
    const float sH = std::max(0.f, py + ph - 2 - sTop);                // its height
    const float scrollMax = std::max(0.f, (content - hdrH - 6) + pad - sH);
    const float scroll = clampf(S->settingsScroll, 0.f, scrollMax);
    settingsScrollMax = scrollMax;
    const Rectangle view{ pr.x + 2, std::round(sTop), pr.width - 4, std::round(sH) };
    settingsView = view;
    const float hy = py + 2 + pad, hRight = px_ + pw - 2 - pad;
    textCenter(t("settings"), h2s, W / 2.f, hy + (hdrH - h2h) / 2.f, C(0xE8C98A));
    // Reset is a quiet secondary button and asks before wiping anything.
    auto smallBtn = [&](const std::string& hid, float bx, float by, float bw, float bh2, const std::string& label, P fill, P hoverFill, P border) {
        Rectangle rr{ (float)snap(bx), (float)snap(by), (float)(snap(bx + bw) - snap(bx)), (float)(snap(by + bh2) - snap(by)) };
        const bool hov = CheckCollisionPointRec(M, rr);
        drawBox("rstb" + hid + (hov ? "h" : "n") + std::to_string((int)rr.width) + "x" + std::to_string((int)rr.height),
                rr.x, rr.y, rr.width, rr.height, 8, hov ? hoverFill : fill, border, 1.5f);
        TextStyle bts = TS(15, true, 15 * .06f); const float btw = textWidth(label, bts);
        textTop(label, bts, rr.x + (rr.width - btw) / 2.f, rr.y + (rr.height - lh(label, bts)) / 2.f, C(g_pal.buttonText));
        hits.push_back({ hid, rr, -1, true }); };
    const float btnY = hy + (hdrH - btnH) / 2.f;
    if (!S->confirmReset) {
        const float rw = textWidth(t("reset"), rs) + 36 + 4;
        smallBtn("btn-reset", hRight - rw, btnY, rw, btnH, t("reset"), rgb(0, .22f), rgb(0, .45f), rgb(g_pal.border));
    } else {
        const float noW = textWidth(t("no"), rs) + 36, yesW = textWidth(t("yes"), rs) + 36, gap2 = 10.f;
        const float yesX = hRight - yesW, noX = yesX - gap2 - noW;
        smallBtn("btn-reset-no", noX, btnY, noW, btnH, t("no"), rgb(0, .22f), rgb(0, .45f), rgb(g_pal.border));
        smallBtn("btn-reset-yes", yesX, btnY, yesW, btnH, t("yes"), rgb(0x7a1f2b), rgb(0x9a2a38), rgb(0xC9553F));
        const std::string ask = t("resetAsk");
        const float askAvail = (noX - 14.f) - (W / 2.f + textWidth(t("settings"), h2s) / 2.f + 20.f);   // keep clear of the title
        TextStyle as = TS(15.f); while (as.size > 11.f && textWidth(ask, as) > askAvail) as.size -= .5f;
        textTop(ask, as, noX - 14.f - textWidth(ask, as), hy + (hdrH - lh(ask, as)) / 2.f, C(0xE8C98A));
    }
    beginClip((int)view.x, (int)view.y, (int)view.width, (int)view.height);
    const float xBase = px_ + 2 + pad;
    float y = sTop + gap - scroll;
    // Section cards: dark rounded plates behind each section. A first pass walks the rows exactly like
    // the draw loop below (same cursor rules) to find where each section starts and ends.
    {
        float cy2[2] = { y, y }, cardTop[2] = { 0, 0 }; bool open[2] = { false, false };
        auto closeCard = [&](int cc) {
            if (!open[cc]) return;
            open[cc] = false;
            const float cxl = xBase + cc * (colInner + gutter) - 12.f, bottom = cy2[cc] - gap + 8.f;
            const Rectangle cr{ std::round(cxl), std::round(cardTop[cc]), colInner + 24.f, std::round(bottom - cardTop[cc]) };
            const float rr = 20.f / std::min(cr.width, cr.height);   // 10px corner radius
            DrawRectangleRounded(cr, rr, 8, C(0, .16f));
            DrawRectangleRoundedLinesEx(cr, rr, 8, 1.f, C(g_pal.border, .55f)); };
        for (size_t i = 0; i < rows.size(); ++i) {
            const int cc = i >= splitIdx ? 1 : 0;
            if (rows[i].key[0] == '#') { closeCard(cc); cardTop[cc] = cy2[cc] + (rows[i].h - secH) - 8.f; open[cc] = true; cy2[cc] += rows[i].h + 6.f; }
            else cy2[cc] += rows[i].h + gap;
        }
        closeCard(0); closeCard(1);
    }
    float yc[2] = { y, y };          // running y of the left / right column
    const size_t hitStart = hits.size();
    const char* speeds[] = { "Slow", "Normal", "Fast" }; const char* dealers[] = { "South", "West", "North", "East" };
    const char* rots[] = { "House", "Clockwise", "Anti-clockwise", "None" };
    std::string diffs[] = { t("easy"), t("normal"), t("hard") }, ties[] = { t("sameDealer"), t("rotateDealer") };
    std::string mlen = S->matchSelect == 0 ? t("unlimited") : std::to_string(S->matchSelect);
    for (size_t i = 0; i < rows.size(); ++i) {
        const Row& r = rows[i];
        const bool rightCol = i >= splitIdx;
        float& y = yc[rightCol ? 1 : 0];                                   // this row's column cursor
        const float x0 = xBase + (rightCol ? colInner + gutter : 0.f), cx0 = x0 + colInner - ctlW;
        if (r.key[0] == '#') {   // section header: gold caps + hairline to the right edge
            const std::string sec = upper(t(r.key.substr(1)));
            const float sy = y + r.h - secH, tw = textWidth(sec, secS);
            textTop(sec, secS, x0, sy + 3.f, C(g_pal.gold));
            DrawRectangle((int)(x0 + tw + 10), (int)(sy + secH / 2.f), std::max(0, (int)(colInner - tw - 10)), 1, C(g_pal.border, .9f));
            y += r.h + 6.f; continue;
        }
        if (r.key == "nameHint") {   // #38: names are Latin letters/digits only
            textTop(t("nameHint"), TS(hintFS), x0, y, hintCol);
            y += r.h + gap; continue;
        }
        if (r.key.rfind("nameRow", 0) == 0) {   // 2x2 name grid: caption above each field (You | North, West | East)
            const bool first = r.key == "nameRow1";
            const int idxs[2] = { first ? 0 : 1, first ? 2 : 3 };
            const float cell = (colInner - 14.f) / 2.f, capH = (float)lh("Ag", nl);
            for (int c2 = 0; c2 < 2; ++c2) {
                const int ni = idxs[c2]; const float cxl = x0 + c2 * (cell + 14.f);
                const std::string kk = ni == 0 ? "yourName" : ni == 1 ? "westName" : ni == 2 ? "northName" : "eastName";
                settingsIcon(kk, cxl, y + (capH - 16.f) / 2.f, 16.f);
                textTop(t(kk), nl, cxl + 22.f, y, labCol);
                textInput(hits, "name-" + std::to_string(ni), cxl, y + capH + 4.f, cell, inH, S->names[ni], S->focusName == ni, 20, S->time, ctlFS, ni);
            }
            y += r.h + gap; continue;
        }
        settingsIcon(r.key, x0, y + (r.h - 18.f) / 2.f, 18.f);   // small icon beside every value row
        { const Lab L = labelOf(r.key); float ly = y + (r.h - L.h) / 2.f;
          textTop(L.main, TS(L.mfs), x0 + iconW, ly, labCol);
          if (!L.hint.empty()) textTop(L.hint, TS(L.hfs), x0 + iconW, ly + lh(L.main, TS(L.mfs)) + 1.f, hintCol); }
        float cy = y + r.h / 2.f; const std::string& k = r.key;
        if (k == "music") rangeInput(hits, "music", cx0 + 2, std::ceil(cy - 10), S->music, ctlW - 4 - 58, cx0 + ctlW, ctlFS);
        else if (k == "sfx") rangeInput(hits, "sfx", cx0 + 2, std::ceil(cy - 10), S->sfx, ctlW - 4 - 58, cx0 + ctlW, ctlFS);
        else if (k == "speed") segmented(hits, "speed", cx0, cy - segH / 2, ctlW, segH,
                                         { speeds[0], speeds[1], speeds[2] }, S->speed, M, ctlFS);
        else if (k == "language") {
            TextStyle ls = TS(ctlFS, true); float wE = textWidth("English", ls) + 34, wN = textWidth("नेपाली", TS(ctlFS, S->nepali)) + 34;
            float xN = cx0 + ctlW - wN, xE = xN - 10 - wE; bool en = !S->nepali; float bh = 40;
            auto btn = [&](const std::string& id, float x, float w, bool act, const std::string& txt) {
                Rectangle rr{ (float)snap(x), (float)snap(cy - bh / 2), (float)(snap(x + w) - snap(x)), bh };
                drawBox(std::string("lang") + (act ? "a" : "n") + std::to_string((int)rr.width), rr.x, rr.y, rr.width, rr.height, 6, act ? rgb(g_pal.gold) : rgb(g_pal.panel), act ? rgb(g_pal.gold) : rgb(g_pal.border), 1);
                TextStyle ts = TS(ctlFS, act); float tw = textWidth(txt, ts);
                drawTextAt(txt, ts, rr.x + (rr.width - tw) / 2, std::round(rr.y + 1 + 8 + std::max(lineAsc("English", ts), lineAsc(txt, ts)) + (bh - 2 - 16 - std::max(lh("English", ts), lh(txt, ts))) / 2), act ? C(0x1A0A00) : C(g_pal.cream));
                hits.push_back({ id, rr, -1, true }); };
            btn("lang-en", xE, wE, en, "English"); btn("lang-ne", xN, wN, !en, "नेपाली");
        }
        else if (k == "startingDealer") segmented(hits, "dealer", cx0, cy - segH / 2, ctlW, segH,
                                                  { dealers[0], dealers[1], dealers[2], dealers[3] }, S->startDealer, M, ctlFS);
        else if (k == "dealerRotation") selectBox(hits, "rotation", cx0, cy - boxH / 2, ctlW, boxH, rots[S->rotation], M, nullptr, ctlFS);
        else if (k == "tieRule") selectBox(hits, "tie", cx0, cy - boxH / 2, ctlW, boxH, ties[S->tie], M, nullptr, ctlFS);
        else if (k == "mustHoldTrump") toggleSwitch(hits, "must-hold", cx0 + ctlW - 44 - 3, cy - 12, S->mustHoldTrump, { x0 - 8, y - 4, colInner + 16, r.h + 8 }, M);
        else if (k == "requireFaceCard") toggleSwitch(hits, "require-face", cx0 + ctlW - 44 - 3, cy - 12, S->requireFace, { x0 - 8, y - 4, colInner + 16, r.h + 8 }, M);
        else if (k == "aiDifficulty") segmented(hits, "difficulty", cx0, cy - segH / 2, ctlW, segH,
                                                 { diffs[0], diffs[1], diffs[2] }, S->difficulty, M, ctlFS);
        else if (k == "aiMemory") selectBox(hits, "memory", cx0, cy - boxH / 2, ctlW, boxH,
                                            std::to_string(S->aiMemoryTricks) + " " + t("tricks"), M, nullptr, ctlFS);
        else if (k == "matchLength") selectBox(hits, "match", cx0, cy - boxH / 2, ctlW, boxH, mlen, M, nullptr, ctlFS);
        y += r.h + gap;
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
    backButton(hits, "btn-back", M);   // draw above the settings panel
}

// ───────────────────────────── STATS ─────────────────────────────
// ───────────────────────── shared polish helpers (secondary screens) ─────────────────────────
using Segs = std::vector<std::pair<std::string, Color>>;
// Text pieces drawn one after another. Keeping Devanagari and ASCII (digits,
// addresses) in separate draw calls matters: the #38 atlas only knows whole
// baked strings, so a mixed string would lose its ASCII part.
static float segWidth(const Segs& segs, const TextStyle& s) {
    float w = 0; for (const auto& g : segs) w += textWidth(g.first, s); return w; }
static void segDraw(const Segs& segs, const TextStyle& s, float x, float top) {
    for (const auto& g : segs) x += textTop(g.first, s, x, top, g.second); }

// Back button shared by stats / how-to / host: bigger target, clearer border.
static void backButton(std::vector<HitRect>& hits, const std::string& id, Vector2 m) {
    TextStyle bs = TS(18.f, true, .4f); const std::string lab = t("back");
    const float w = textWidth(lab, bs) + 40, h = lh(lab, bs) + 20;
    const float x0 = std::round(std::max(18.f, g_safe.x + 8.f));   // #22: clear of a side notch (the top/bottom insets are gesture zones, not obstructions)
    Rectangle r{ x0, 18, (float)snap(x0 + w) - x0, (float)snap(18 + h) - 18 };
    const bool hov = CheckCollisionPointRec(m, r);
    drawBox(std::string("back2") + (hov ? "h" : "n") + std::to_string((int)r.width) + "x" + std::to_string((int)r.height),
            r.x, r.y, r.width, r.height, 10, rgb(0, hov ? .55f : .38f), rgb(g_pal.gold, hov ? .9f : .6f), 1.5f);
    textTop(lab, bs, r.x + (r.width - textWidth(lab, bs)) / 2.f, r.y + (r.height - lh(lab, bs)) / 2.f, C(hov ? g_pal.highlight : g_pal.cream));
    hits.push_back({ id, r, -1, true });
}

// Primary call-to-action (gold) so the main button is obvious next to the wooden ones.
static void goldButton(const std::string& id, std::vector<HitRect>& hits, float x, float y, float w, float h, const std::string& label,
                       const TextStyle& ts, Vector2 m, bool down) {
    Rectangle r{ (float)snap(x), (float)snap(y), (float)(snap(x + w) - snap(x)), (float)(snap(y + h) - snap(y)) };
    const bool hov = CheckCollisionPointRec(m, r), act = hov && down;
    const int v = act ? 2 : hov ? 1 : 0;
    Texture2D& tex = cached("gold" + std::to_string((int)r.width) + "x" + std::to_string((int)r.height) + "v" + std::to_string(v) + "_" + rasterKey(), [&] {
        const float s = shapeScale(), pad = 14 * s; Canvas c((int)std::lround((r.width + 28) * s), (int)std::lround((r.height + 28) * s));
        const float bx = pad, by = pad, bw = r.width * s, bh = r.height * s, rad = 10 * s;
        if (act) shadowRR(c, bx, by, bw, bh, rad, 2 * s, 3 * s, 0, 0, rgb(0, .35f), false, bx, by, bw, bh, rad);
        else shadowRR(c, bx, by, bw, bh, rad, 5 * s, 7 * s, 0, 0, rgb(0, .35f), false, bx, by, bw, bh, rad);
        fillRR(c, bx, by, bw, bh, rad, linearGradient(160, bw, bh, { { rgb(v == 1 ? 0xF8DC92 : 0xF0CB70), 0 }, { rgb(v == 1 ? 0xD8A63C : 0xC08F2E), 1 } }));
        shadowRR(c, bx, by, bw, bh, rad, 0, 1 * s, 0, 0, rgb(0xFFFFFF, .35f), true, bx + 2 * s, by + 2 * s, bw - 4 * s, bh - 4 * s, rad - 2 * s);
        ringRR(c, bx, by, bw, bh, rad, 2 * s, rgb(0x7A5420));
        return c; });
    const float off = act ? 3.f : 0.f;
    drawScaledTex(tex, r.x - 14 + off, r.y - 14 + off, r.width + 28, r.height + 28);
    textTop(label, ts, r.x + off + (r.width - textWidth(label, ts)) / 2.f, r.y + off + (r.height - lh(label, ts)) * .5f, C(0x2A1A0E));
    hits.push_back({ id, r, -1, true });
}

static void menuButton(const std::string& id, std::vector<HitRect>& hits, float x, float y, float w, float h,
                       const std::string& label, const std::string& sub, char suit, const TextStyle& ts,
                       const TextStyle& subTs, Vector2 m, bool down, bool primary, float time) {
    const Rectangle r{ (float)snap(x), (float)snap(y), (float)(snap(x + w) - snap(x)), (float)(snap(y + h) - snap(y)) };
    const bool hov = CheckCollisionPointRec(m, r), act = hov && down;
    if (primary) {
        Texture2D& gl = cached("menuglow" + std::to_string((int)r.width) + "x" + std::to_string((int)r.height) + "_" + rasterKey(), [&] {
            const float s = shapeScale(), pad = 40 * s;
            Canvas c((int)std::lround((r.width + 80) * s), (int)std::lround((r.height + 80) * s));
            shadowRR(c, pad, pad, r.width * s, r.height * s, 10 * s, 0, 0, 26 * s, 4 * s, rgb(g_pal.gold, .95f), false, pad, pad, r.width * s, r.height * s, 10 * s);
            return c; });
        const float pulse = .5f + .5f * std::sin(time * 2.2f);
        drawScaledTex(gl, r.x - 40, r.y - 40, r.width + 80, r.height + 80, C(0xFFFFFF, .25f + .45f * pulse));
        goldButton(id, hits, x, y, w, h, " ", ts, m, down);
    } else {
        woodButton(id, hits, x, y, w, h, " ", ts, m, down);
    }
    const float off = act ? (primary ? 3.f : 4.f) : 0.f;
    const Color ink = primary ? C(0x2A1A0E) : C(g_pal.buttonText);
    const Color inkSub = primary ? C(0x2A1A0E, .74f) : C(g_pal.cream, .72f);
    const Color inkSuit = primary ? C(0x2A1A0E, .85f) : C(g_pal.gold);
    TextStyle gs = TS(ts.size * 1.55f);
    const std::string glyph = suitGlyph(suit);
    const float gw = textWidth(glyph, gs), gap = 14.f;
    float sz = subTs.size;
    const float avail = r.width - 36.f - gw - gap;
    while (sz > 10.f && textWidth(sub, TS(sz)) > avail) sz -= .5f;
    const TextStyle st = TS(sz);
    const float blockW = std::min(avail, std::max(textWidth(label, ts), textWidth(sub, st)));
    const float groupW = gw + gap + blockW, gx = r.x + off + (r.width - groupW) / 2.f;
    const float textH = lh(label, ts) + 3 + lh(sub, st), top = r.y + off + (r.height - textH) / 2.f;
    textTop(glyph, gs, gx, r.y + off + (r.height - lh(glyph, gs)) / 2.f, inkSuit);
    const float tx = gx + gw + gap;
    textTop(label, ts, tx + (blockW - textWidth(label, ts)) / 2.f, top, ink);
    textTop(sub, st, tx + (blockW - textWidth(sub, st)) / 2.f, top + lh(label, ts) + 3, inkSub);
}
static void iconButton(const std::string& id, std::vector<HitRect>& hits, float x, float y, float w, float h,
                       const std::string& label, const std::string& iconKey, const TextStyle& ts, float ico,
                       Vector2 m, bool down) {
    woodButton(id, hits, x, y, w, h, " ", ts, m, down);
    const Rectangle r{ (float)snap(x), (float)snap(y), (float)(snap(x + w) - snap(x)), (float)(snap(y + h) - snap(y)) };
    const bool act = CheckCollisionPointRec(m, r) && down;
    const float off = act ? 4.f : 0.f, inGap = 6.f, top = r.y + off + (r.height - (ico + inGap + lh(label, ts))) / 2.f;
    homeIcon(iconKey, r.x + off + (r.width - ico) / 2.f, top, ico);
    textTop(label, ts, r.x + off + (r.width - textWidth(label, ts)) / 2.f, top + ico + inGap, C(g_pal.buttonText));
}

void Ui::stats() {
    drawBg(homeBg(W, H, false, true), false);   // logo is drawn inside the panel
    backButton(hits, "btn-stats-back", M);
    const float pad = clampf(W * .03f, 16, 30), pw = std::min({680.f, W * .94f, W - 2 * (safeSide(W) + 8.f)}), maxH = H * .92f, inner = pw - 4 - 2 * pad;
    // Bigger, higher-contrast type: a stat is a big number with a readable caption under it.
    TextStyle h2 = TS(28, true, 2.8f), h3 = TS(19, true, 1.9f), cap = TS(clampf(W * .0115f, 13.5f, 15.5f)),
              big = TS(32, true), wide = TS(24, true), rowTs = TS(clampf(W * .0125f, 14.f, 16.f)), rowB = TS(clampf(W * .0125f, 14.f, 16.f), true),
              bs = TS(17, true, 1.2f);
    const int rowL = lh("Ag", rowTs);
    float decided = (float)(S->stWin0 + S->stWin1);
    std::string rate = decided > 0 ? std::to_string((int)std::lround(100.f * S->stWin0 / decided)) + "%" : "–";
    struct Stat { std::string label, value; uint32_t col; };
    const std::vector<Stat> tiles = {
        { t("roundsPlayed"), std::to_string(S->stRounds), g_pal.cream }, { t("yourWins"), std::to_string(S->stWin0), g_pal.cyan },
        { t("opponentWins"), std::to_string(S->stWin1), 0xE8C98A },      { t("winRate"), rate, g_pal.cyan },
        { t("ties"), std::to_string(S->stTies), 0xC4A882 },              { t("sweeps"), std::to_string(S->stSweeps), g_pal.gold } };
    const std::string matchLab = t("matchesWon"), matchVal = std::to_string(S->stMatch0) + " : " + std::to_string(S->stMatch1);
    const float gap = 12.f, cw = (inner - 2 * gap) / 3.f, cardH = 10 + lh("0", big) + 2 + lh("Ag", cap) + 12, wideH = 14 + lh("0", wide) + 14;
    const float rowH = rowL + 14.f, listMax = H * .26f;
    const int nRows = std::min<int>((int)S->history.size(), std::max(1, (int)(listMax / rowH)));
    const float listH = S->history.empty() ? rowH + 4 : nRows * rowH;
    const float btnH = 4 + 14 + lh(t("resetStats"), bs);
    float content = lh(t("statsTitle"), h2) + 18 + 2 * cardH + gap + gap + wideH + 22 + lh(t("recentRounds"), h3) + 10 + listH + 20 + btnH;
    float ph = std::min(maxH, content + 4 + 2 * pad), px_ = (W - pw) / 2.f, py = (H - ph) / 2.f;
    Rectangle pr{ (float)snap(px_), (float)snap(py), (float)(snap(px_ + pw) - snap(px_)), (float)(snap(py + ph) - snap(py)) };
    Texture2D& panel = cached("stpanel" + std::to_string((int)pr.width) + "x" + std::to_string((int)pr.height) + "_" + rasterKey(), [&] {
        const float s = panelScale(); Canvas c((int)std::lround((pr.width + 160) * s), (int)std::lround((pr.height + 200) * s));
        float x = 80 * s, y = 60 * s, w = pr.width * s, h = pr.height * s, r = 14 * s;
        shadowRR(c, x, y, w, h, r, 0, 20 * s, 50 * s, 0, rgb(0, .5f), false, x, y, w, h, r);
        fillRR(c, x, y, w, h, r, solid(rgb(g_pal.panel, .97f))); ringRR(c, x, y, w, h, r, 2 * s, rgb(g_pal.border)); return c; });
    drawScaledTex(panel, pr.x - 80, pr.y - 60, pr.width + 160, pr.height + 200);
    drawPanelLogo(*this, pr);
    float x0 = px_ + 2 + pad, y = py + 2 + pad;
    textCenter(t("statsTitle"), h2, W / 2.f, y, C(0xE8C98A)); y += lh(t("statsTitle"), h2) + 18;
    // 3 x 2 grid of stat cards
    for (size_t i = 0; i < tiles.size(); ++i) {
        const int col = (int)(i % 3), row = (int)(i / 3);
        const float x = x0 + col * (cw + gap), yy = y + row * (cardH + gap);
        drawBox("stcard" + std::to_string((int)cw) + "x" + std::to_string((int)cardH), x, yy, cw, cardH, 10, rgb(0, .30f), rgb(g_pal.border, .6f), 1);
        const float vw = textWidth(tiles[i].value, big);
        textTop(tiles[i].value, big, x + (cw - vw) / 2.f, yy + 10, C(tiles[i].col));
        TextStyle cs = cap; const float lw = textWidth(tiles[i].label, cs);
        if (lw > cw - 12) cs.size = std::max(11.f, cs.size * (cw - 12) / lw);      // long Nepali captions shrink instead of overflowing
        textTop(tiles[i].label, cs, x + (cw - textWidth(tiles[i].label, cs)) / 2.f, yy + 10 + lh("0", big) + 2, C(g_pal.cream, .92f));
    }
    y += 2 * cardH + gap + gap;
    // full-width "matches won" card: caption left, score right
    drawBox("stwide" + std::to_string((int)inner) + "x" + std::to_string((int)wideH), x0, y, inner, wideH, 10, rgb(0, .30f), rgb(g_pal.border, .6f), 1);
    textTop(matchLab, cap, x0 + 16, y + (wideH - lh(matchLab, cap)) / 2.f, C(g_pal.cream, .92f));
    textTop(matchVal, wide, x0 + inner - 16 - textWidth(matchVal, wide), y + (wideH - lh(matchVal, wide)) / 2.f, C(g_pal.cyan));
    y += wideH + 22;
    textCenter(t("recentRounds"), h3, W / 2.f, y, C(0xE8C98A)); y += lh(t("recentRounds"), h3) + 10;
    if (S->history.empty()) {
        textCenter(t("noRounds"), rowTs, W / 2.f, y + (listH - lh(t("noRounds"), rowTs)) / 2.f, C(g_pal.cream, .7f));
    } else {
        for (int i = 0; i < nRows; ++i) {                       // newest first
            const auto& r = S->history[S->history.size() - 1 - i]; const float ly = y + i * rowH;
            if (i % 2 == 0) DrawRectangleRounded({ x0, ly, inner, rowH }, .25f, 4, C(0, .22f));
            const std::string lab = r.winnerTeam == -1 ? t("tie") : r.winnerTeam == 0 ? t("yourTeam") : t("opponents");
            const uint32_t lc = r.winnerTeam == -1 ? 0xC4A882 : r.winnerTeam == 0 ? g_pal.cyan : 0xE8C98A;
            const float ty = ly + (rowH - rowL) / 2.f;
            const std::string rn = "R" + std::to_string(r.round);
            textTop(rn, rowB, x0 + 12, ty, C(g_pal.cream, .75f)); textTop(lab, rowB, x0 + 12 + 48, ty, C(lc));
            Segs det = { { t("tens"), C(g_pal.cream, .85f) }, { " " + std::to_string(r.tens0) + " : " + std::to_string(r.tens1), C(g_pal.cream) } };
            if (r.sweep) { det.push_back({ "  ·  ", C(g_pal.cream, .6f) }); det.push_back({ t("sweepShort"), C(g_pal.gold) }); }
            segDraw(det, rowTs, x0 + inner - 12 - segWidth(det, rowTs), ty);
        }
    }
    y += listH + 20;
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
// A picture for one How-to-Play row, replacing the old numbered badge. The
// plate + simple shapes keep the panel readable in both languages (no text
// baked into the art, so it needs no translation).
static void howToArt(int idx, float x, float y, float w, float h) {
    DrawRectangleRounded({ x, y, w, h }, .22f, 8, C(0, .22f));
    DrawRectangleRoundedLinesEx({ x, y, w, h }, .22f, 8, 1, C(g_pal.gold, .45f));
    // The same card faces / backs as the table (makeCard), just small. Centre (cx,cy), height ch, rotated by deg.
    auto realCard = [&](float cx, float cy, float ch, const std::string& lab, char suit, float deg, bool back = false) {
        const float cw = std::round(ch / 1.42f); ch = std::round(ch);
        CardLook l; l.w = cw; l.h = ch; l.label = lab; l.suit = suit; l.black = !isRed(suit); l.back = back;
        l.border = back ? 1.5f : 1.f; l.radius = 3.5f; l.outer = { { 1, 1, 3, 0, rgb(0, .5f) } };
        Texture2D& tx = cached("htcard" + lab + std::string(1, suit) + (back ? "b" : "f") + std::to_string((int)cw) + "x" + std::to_string((int)ch) + "_" + rasterKey(),
                               [&] { return makeCard(l); });
        const float inv = 1.f / shapeScale(), tw = tx.width * inv, th = tx.height * inv;   // padded texture in design units
        DrawTexturePro(tx, { 0, 0, (float)tx.width, (float)tx.height }, { cx, cy, tw, th }, { tw / 2.f, th / 2.f }, deg, WHITE);
    };
    const float ch = h * .80f;
    if (idx == 0) {            // three of the four tens
        realCard(x + w * .34f, y + h * .54f, ch, "10", 'S', -14.f);
        realCard(x + w * .66f, y + h * .54f, ch, "10", 'D', 14.f);
        realCard(x + w * .50f, y + h * .48f, ch, "10", 'H', 0.f);
    } else if (idx == 1) {     // partners (N-S, cyan) and opponents (W-E, gold), seated round the table
        const float nx = x + w * .5f, ny = y + h * .25f, sx = x + w * .5f, sy = y + h * .75f;
        const float wx = x + w * .20f, wy = y + h * .5f, ex = x + w * .80f, ey = y + h * .5f;
        DrawLineEx({ nx, ny }, { sx, sy }, 2.f, C(g_pal.cyan, .7f));
        DrawLineEx({ wx, wy }, { ex, ey }, 2.f, C(g_pal.gold, .7f));
        const float r = h * .27f;
        DrawCircleV({ nx, ny }, r, C(g_pal.cyan, .28f)); DrawCircleV({ sx, sy }, r, C(g_pal.cyan, .28f));
        DrawCircleV({ wx, wy }, r, C(g_pal.gold, .28f)); DrawCircleV({ ex, ey }, r, C(g_pal.gold, .28f));
        realCard(nx, ny, h * .40f, "A", 'S', 0.f, true); realCard(sx, sy, h * .40f, "A", 'S', 0.f, true);
        realCard(wx, wy, h * .40f, "A", 'S', 90.f, true); realCard(ex, ey, h * .40f, "A", 'S', 90.f, true);
    } else if (idx == 2) {     // a card and the named trump suit
        realCard(x + w * .36f, y + h * .52f, ch, "A", 'S', 0.f);
        TextStyle gs = TS(h * .46f);
        const std::string g = suitGlyph('H');
        textTop(g, gs, x + w * .60f, y + h * .27f, C(0xB3323A));
    } else if (idx == 3) {     // A K Q ranking
        realCard(x + w * .30f, y + h * .54f, ch, "A", 'S', -12.f);
        realCard(x + w * .70f, y + h * .54f, ch, "Q", 'S', 12.f);
        realCard(x + w * .50f, y + h * .48f, ch, "K", 'S', 0.f);
    } else if (idx == 4) {     // all four tens
        const char su[4] = { 'S', 'H', 'D', 'C' };
        for (int i = 0; i < 4; ++i)
            realCard(x + w * (.20f + i * .20f), y + h * (.54f - (i == 1 || i == 2 ? .05f : 0.f)), ch, "10", su[i], -9.f + i * 6.f);
    } else if (idx == 6) {     // a hand fanned out, the middle card lifted: "tap a card to play it"
        realCard(x + w * .28f, y + h * .58f, ch * .88f, "7", 'D', -16.f);
        realCard(x + w * .72f, y + h * .58f, ch * .88f, "J", 'C', 16.f);
        realCard(x + w * .50f, y + h * .40f, ch, "Q", 'H', 0.f);
        DrawCircleLines((int)(x + w * .50f), (int)(y + h * .86f), h * .09f, C(g_pal.gold, .9f));
    } else {                   // match target: first to N (target ring behind a card back)
        const float cx = x + w * .5f, cy = y + h * .5f, rr = std::min(w, h) * .40f;
        DrawCircleV({ cx, cy }, rr, C(g_pal.gold, .14f));
        DrawCircleLines((int)cx, (int)cy, rr, C(g_pal.gold, .55f));
        DrawCircleLines((int)cx, (int)cy, rr * .62f, C(g_pal.gold, .35f));
        realCard(cx, cy, ch * .85f, "A", 'S', 0.f, true);
    }
}

} // namespace

void Ui::howTo() {
    drawBg(homeBg(W, H, false, true), false);   // logo is drawn inside the panel
    backButton(hits, "btn-howto-back", M);
    // Landscape-only: two columns of three rows (fits without cropping).
    const float pad = clampf(W * .03f, 16, 30), pw = std::min({1040.f, W * .94f, W - 2 * (safeSide(W) + 8.f)}), maxH = H * .92f, inner = pw - 4 - 2 * pad;
    const float gut = 32.f, colInner = (inner - gut) / 2.f;   // one column's width
    const int perCol = 3;
    struct Item { const char* title; const char* body; };
    const Item items[] = {
        { "howToGoal", "howToGoalBody" }, { "howToTeams", "howToTeamsBody" },
        { "howToDeal", "howToDealBody" }, { "howToPlay", "howToPlayBody" },
        { "howToWin", "howToWinBody" }, { "howToMatch", "howToMatchBody" } };
    const float artW = 68.f, artH = 50.f, indent = artW + 12.f;   // illustration plate instead of a numbered circle
    // Layout at a given body size; the loop below steps the size down until it fits the window.
    struct Layout { TextStyle h2, h3, ps, btn; std::vector<std::vector<std::string>> wrapped; float lineH = 0, content = 0, btnH = 0; };   // content = whole panel body
    auto build = [&](float body) {
        Layout L; L.h2 = TS(body + 10, true, 2.6f); L.h3 = TS(body + 2.5f, true, 1.5f); L.ps = TS(body);
        L.lineH = lh("Ag", L.ps) + 4.f;
        L.content = lh(t("howTo"), L.h2) + 24;
        float colSum[2] = { 0, 0 };
        for (size_t i = 0; i < 6; ++i) {
            const Item& it = items[i];
            L.wrapped.push_back(wrapLines(t(it.body), L.ps, colInner - indent - 8));
            colSum[i / perCol] += std::max((float)lh(t(it.title), L.h3), artH) + 6 + L.wrapped.back().size() * L.lineH + 16;
        }
        L.content += std::max(colSum[0], colSum[1]);                    // the taller column decides the height
        L.content += lh(t("howToTip"), L.ps) + 14 + 4;
        L.btn = TS(std::max(14.f, body), false, 1.28f);
        L.btnH = (2 + 20) + lh(t("howToTutorial"), L.btn);
        L.content += 14 + L.btnH;                                       // "Watch the tutorial" under the tip
        return L; };
    float body = clampf(W * .0145f, 13.f, 18.5f);
    Layout L = build(body);
    while (L.content + 4 + 2 * pad > maxH && body > 13.f) { body = std::max(13.f, body - .5f); L = build(body); }
    float ph = std::min(maxH, L.content + 4 + 2 * pad), px_ = (W - pw) / 2.f, py = (H - ph) / 2.f;
    Rectangle pr{ (float)snap(px_), (float)snap(py), (float)(snap(px_ + pw) - snap(px_)), (float)(snap(py + ph) - snap(py)) };
    Texture2D& panel = cached("htpanel" + std::to_string((int)pr.width) + "x" + std::to_string((int)pr.height) + "_" + rasterKey(), [&] {
        const float s = panelScale(); Canvas c((int)std::lround((pr.width + 160) * s), (int)std::lround((pr.height + 200) * s));
        float x = 80 * s, y = 60 * s, w = pr.width * s, h = pr.height * s, r = 14 * s;
        shadowRR(c, x, y, w, h, r, 0, 24 * s, 60 * s, 0, rgb(0, .55f), false, x, y, w, h, r);
        fillRR(c, x, y, w, h, r, solid(rgb(g_pal.panel, .97f)));
        shadowRR(c, x, y, w, h, r, 0, 1 * s, 0, 0, rgb(g_pal.highlight, .1f), true, x + 2 * s, y + 2 * s, w - 4 * s, h - 4 * s, r - 2 * s);
        ringRR(c, x, y, w, h, r, 2 * s, rgb(g_pal.border)); return c; });
    drawScaledTex(panel, pr.x - 80, pr.y - 60, pr.width + 160, pr.height + 200);
    drawPanelLogo(*this, pr);
    float x0 = px_ + 2 + pad, y = py + 2 + pad;
    textCenter(t("howTo"), L.h2, W / 2.f, y, C(0xE8C98A)); y += lh(t("howTo"), L.h2) + 8;
    DrawRectangle((int)(W / 2.f - 36), (int)y, 72, 2, C(g_pal.gold, .7f)); y += 16;
    const float yTop = y;
    float yc[2] = { y, y };                                              // running y of each column
    for (size_t i = 0; i < 6; ++i) {
        const int c = (int)(i / perCol);
        const float xc = x0 + c * (colInner + gut);
        float yy = yc[c];
        const std::string title = t(items[i].title);
        const float titleH = std::max((float)lh(title, L.h3), artH);
        howToArt((int)i, xc, yy + (titleH - artH) / 2.f, artW, artH);   // small illustration: reading order at a glance
        textTop(title, L.h3, xc + indent, yy + (titleH - lh(title, L.h3)) / 2.f, C(g_pal.gold)); yy += titleH + 6;
        for (const std::string& line : L.wrapped[i]) { textTop(line, L.ps, xc + indent, yy, C(g_pal.cream)); yy += L.lineH; }
        if (i + 1 < 6 && (int)((i + 1) / perCol) == c) drawDashRow(xc, yy + 6, colInner, rgb(g_pal.border, .4f));
        yc[c] = yy + 16;
    }
    y = std::max(yc[0], yc[1]);
    DrawRectangle((int)std::lround(x0 + colInner + gut / 2.f), (int)yTop, 1, (int)(y - 16 - yTop), C(g_pal.border, .5f));   // column divider
    const std::string tip = t("howToTip");
    const float tw = textWidth(tip, L.ps) + 40, th = lh(tip, L.ps) + 14;
    drawBox("httip" + std::to_string((int)tw) + "x" + std::to_string((int)th), W / 2.f - tw / 2.f, y - 2, tw, th, th / 2, rgb(g_pal.gold, .12f), rgb(g_pal.gold, .5f), 1);   // closing tip as a pill
    textCenter(tip, L.ps, W / 2.f, y - 2 + (th - lh(tip, L.ps)) / 2.f, C(0xE8C98A));
    // Replay the guided tutorial any time (it also opens by itself on the first PLAY).
    const std::string tl = t("howToTutorial");
    const float bw = textWidth(tl, L.btn) + 56.f;
    goldButton("btn-howto-tutorial", hits, W / 2.f - bw / 2.f, y - 2 + th + 14, bw, L.btnH, tl, L.btn, M, Down);
}

// ───────────────────────── HOST SCREEN (#12) ──────────────────────────
void Ui::hostScreen() {
    drawBg(homeBg(W, H, false, true), false);   // logo is drawn inside the panel
    backButton(hits, "btn-back", M);   // same control as the other secondary screens
    // Landscape-only: two sections side by side (details + hotspot | QR).
    const float pw = std::min({1040.f, W * .94f, W - 2 * (safeSide(W) + 8.f)});
    const float maxQr = std::min(340.f, H * .52f);
    hostPanel((W - pw) / 2.f, -1.f, pw, maxQr);   // y < 0: centre vertically
}

void Ui::hostPanel(float x, float y, float pw, float maxQr) {
    // Floor of 13px (was 9px): every line on this card has to be readable at arm's length.
    // Landscape gets a roomier card: more padding, text up to 1.3x, extra spacing. All of it scales with the
    // available height (fs == 1 on short screens), so phones held sideways do not overflow.
    const float fs = clampf((H - 140.f) / 460.f, 1.f, 1.3f);
    const float g2 = (fs - 1.f) * 30.f;                         // extra vertical breathing room between blocks
    const float padC = 36.f;                                    // outer padding and gutter
    const float cw = (pw - 3 * padC) / 2.f;                    // width of one content column
    const float fpw = 520.f;                                    // font sizing reference
    const float lx = x + padC;                                   // left column origin
    TextStyle hs = TS(clampf(fpw * .05f, 18, 26) * fs, true, 2.f),
              ips = TS(clampf(fpw * .048f, 18, 24) * fs, true),
              small = TS(clampf(fpw * .03f, 13.f, 15.f) * fs),
              smallB = TS(clampf(fpw * .03f, 13.f, 15.f) * fs, true);
    nepali::QrCode qr;
    // The QR is a join link: the in-app Scan button and the phone's own Scanner/camera
    // app (which offers to open 10 Mahra) both understand it.
    const std::string qrPayload = "mahra://join?ip=" + S->hostIp + "&port=" + std::to_string(S->hostTcpPort);
    const bool ok = S->hasHost && nepali::encodeQr(qrPayload, qr);
    const int quiet = 3;
    int scale = 2, texSize = 0;
    if (ok) {
        const int cells = qr.size + 2 * quiet;
        scale = std::max(2, std::min(static_cast<int>((cw - 40) / cells),
                                     static_cast<int>((maxQr - 18) / cells)));
        texSize = cells * scale;
    }
    // #34: hotspot status / setup steps. kind: 0 heading, 1 step or info, 2 warning.
    struct HRow { std::string text, value; int kind; std::vector<std::string> lines; float h = 0; };
    // Hotspot hosting is not enabled yet; say so instead of the setup steps.
    std::vector<HRow> rows;
    rows.push_back({ t("hotspotSoon"), "", 0, {}, 0 });
    rows.push_back({ t("hotspotWarn"), "", 2, {}, 0 });
    const float stepX = 40.f;
    float hotH = 0;
    for (auto& r : rows) {
        const float wrapW = r.kind == 1 ? cw - 2 * stepX : r.kind == 2 ? cw - 24 - 40 : cw - 28;
        r.lines = wrapLines(r.text, r.kind == 0 ? smallB : small, wrapW);
        const float lineH = lh("Ag", small) + (r.kind == 1 ? 4.f + g2 * .5f : 1.f);   // roomier steps in landscape
        r.h = r.kind == 2 ? 12.f + r.lines.size() * lineH + 12.f + 10.f      // amber box + gap above it
            : r.kind == 0 ? r.lines.size() * lineH + 6.f
            : r.lines.size() * lineH;
        hotH += r.h;
    }
    const std::string tcpLab = upper(t("nativeTcp")), tcpVal = S->hostIp + ":" + std::to_string(S->hostTcpPort);
    const std::string copyIp = upper(t("copyIp")), copyUrl = upper(t("copyUrl"));
    const float copyH = lh("Ag", small) + 12.f;
    const float copyIpW = std::max(94.f, textWidth(copyIp, smallB) + 24.f);
    const float copyUrlW = std::max(108.f, textWidth(copyUrl, smallB) + 24.f);
    const float qrCardSize = texSize + 18.f;
    const float qrBlockH = qrCardSize + 10 + lh("Ag", small);   // QR card + "scan to join" caption
    float colH = 0;                                              // left column (details + hotspot)
    if (ok) colH += lh(S->hostIp, ips) + 4 + (float)wrapLines(S->hostUrl, small, cw - 24).size() * lh("Ag", small)
                  + 10 + g2 + copyH + 8 + g2
                  + lh(t("waitingPlayers"), small) + 6 + lh("Ag", small) + g2;
    else    colH += lh(t("noLan"), ips) + 8;
    colH += 12 + 1 + 12 + hotH;
    if (ok) colH = std::max(colH, qrBlockH);              // right column (QR) may be the taller one
    float ph = 14 + lh(t("host"), hs) + 10 + g2 + colH + 20 + g2;
    if (y < 0) y = std::max(56.f, (H - ph) / 2.f);               // centre vertically when asked
    Rectangle pr{ (float)snap(x), (float)snap(y), (float)snap(pw), (float)snap(ph) };
    Texture2D& panel = cached("hostpanel" + std::to_string((int)pr.width) + "x" + std::to_string((int)pr.height) + "_" + rasterKey(), [&] {
        const float s = panelScale(); Canvas c((int)std::lround((pr.width + 40) * s), (int)std::lround((pr.height + 40) * s));
        float ox = 20 * s, oy = 20 * s, w = pr.width * s, h = pr.height * s, r = 12 * s;
        shadowRR(c, ox, oy, w, h, r, 0, 16 * s, 44 * s, 0, rgb(0, .55f), false, ox, oy, w, h, r);
        fillRR(c, ox, oy, w, h, r, solid(rgb(g_pal.panel, .97f)));
        ringRR(c, ox, oy, w, h, r, 2 * s, rgb(g_pal.border)); return c; });
    drawScaledTex(panel, pr.x - 20, pr.y - 20, pr.width + 40, pr.height + 40);
    drawPanelLogo(*this, pr, true);
    float cx = lx + cw / 2.f, yy = y + 14;                       // cx = centre of the left / only column
    textCenter(t("host"), hs, x + pw / 2.f, yy, C(g_pal.gold)); yy += lh(t("host"), hs) + 10 + g2;
    const float colTop = yy;
    DrawRectangle(snap(x + pw / 2.f), snap(colTop + 4), 1, snap(colH - 8), C(g_pal.border, .5f));   // divider
    if (!ok) {
        textCenter(t("noLan"), ips, cx, yy, C(g_pal.cream, .85f));
        yy += lh(t("noLan"), ips) + 8;
    } else {
        textCenter(S->hostIp, ips, cx, yy, C(g_pal.cyan)); yy += lh(S->hostIp, ips) + 4;
        for (const std::string& line : wrapLines(S->hostUrl, small, cw - 24)) {
            textCenter(line, small, cx, yy, C(g_pal.cream, .92f)); yy += lh("Ag", small);
        }
        yy += 10 + g2;
        const float copyGap = 8.f, copyTotal = copyIpW + copyUrlW + copyGap;
        const float copyX = cx - copyTotal / 2.f;
        const Rectangle ipCopy{(float)snap(copyX), (float)snap(yy), (float)snap(copyX + copyIpW) - snap(copyX), (float)snap(yy + copyH) - snap(yy)};
        const float urlX = copyX + copyIpW + copyGap;
        const Rectangle urlCopy{(float)snap(urlX), (float)snap(yy), (float)snap(urlX + copyUrlW) - snap(urlX), (float)snap(yy + copyH) - snap(yy)};
        auto copyButton = [&](const std::string& id, const Rectangle& r, const std::string& label) {
            const bool hov = CheckCollisionPointRec(M, r);
            drawBox("hostcopy" + id + std::to_string((int)r.width) + (hov ? "h" : ""), r.x, r.y, r.width, r.height, 7,
                    rgb(g_pal.gold, hov ? .24f : .12f), rgb(g_pal.gold, .72f), 1);
            textCenter(label, smallB, r.x + r.width / 2.f, r.y + (r.height - lh(label, smallB)) / 2.f, C(g_pal.cream));
            hits.push_back({id, r, -1, true});
        };
        copyButton("host-copy-ip", ipCopy, copyIp);
        copyButton("host-copy-url", urlCopy, copyUrl);
        yy += copyH + 8 + g2;
        auto drawQr = [&](float qcx, float qy) {                  // QR card + caption, centred on qcx
            float yy = qy;
        Texture2D& qrt = cached("qr" + qrPayload + "_" + std::to_string(scale), [&] {
            Canvas c(texSize, texSize);
            fillRR(c, 0, 0, (float)texSize, (float)texSize, 0, solid(rgb(0xFFFFFF)));
            for (int my = 0; my < qr.size; ++my)
                for (int mx = 0; mx < qr.size; ++mx)
                    if (qr.dark(mx, my))
                        fillRR(c, (float)((mx + quiet) * scale), (float)((my + quiet) * scale),
                               (float)scale, (float)scale, 0, solid(rgb(0x000000)));
            return c; });
        Texture2D& qrCard = cached("qrcard" + std::to_string((int)qrCardSize) + "_" + rasterKey(), [&] {
            const float s = panelScale(), pad = 14 * s, size = qrCardSize * s, rad = 10 * s;
            Canvas c((int)std::lround((qrCardSize + 28) * s), (int)std::lround((qrCardSize + 28) * s));
            shadowRR(c, pad, pad, size, size, rad, 0, 5 * s, 12 * s, 0, rgb(0, .42f), false, pad, pad, size, size, rad);
            fillRR(c, pad, pad, size, size, rad, solid(rgb(0xFFFFFF)));
            ringRR(c, pad, pad, size, size, rad, 1.5f * s, rgb(g_pal.gold));
            return c;
        });
        drawScaledTex(qrCard, qcx - qrCardSize / 2.f - 14, yy - 14, qrCardSize + 28, qrCardSize + 28);
        DrawTexture(qrt, snap(qcx - texSize / 2.f), snap(yy + 9), WHITE);
        yy += qrCardSize + 10;
        textCenter(t("scanToJoin"), small, qcx, yy, C(g_pal.cream, .92f));
        };
        drawQr(x + pw - padC - cw / 2.f, colTop + (colH - qrBlockH) / 2.f);   // QR sits in the right column
        textCenter(t("waitingPlayers"), small, cx, yy, C(g_pal.cream, .72f));
        const float dotsX = cx + textWidth(t("waitingPlayers"), small) / 2.f + 9.f;
        for (int d = 0; d < 3; ++d)
            DrawCircle(snap(dotsX + d * 9.f), snap(yy + lh("Ag", small) / 2.f), 2.5f,
                       C(g_pal.gold, .45f + .55f * (.5f + .5f * std::sin(S->time * 4.f - d * .8f))));
        yy += lh("Ag", small) + 6;
        const Segs tcp = { { tcpLab + " ", C(g_pal.cream, .8f) }, { tcpVal, C(g_pal.cyan, .95f) } };   // label dim, address highlighted
        segDraw(tcp, small, cx - segWidth(tcp, small) / 2.f, yy);
        yy += lh("Ag", small) + g2;
    }
    yy += 12;
    drawDashRow(lx + 12, yy, cw - 24, rgb(g_pal.border, .5f));
    yy += 1 + 12;
    int hotspotStep = 0;
    for (const auto& r : rows) {
        if (r.kind == 2) {                                              // warning: amber callout box instead of tiny orange text
            yy += 10;
            const float bh = r.h - 10.f;
            drawBox("hostwarn" + std::to_string((int)(cw - 24)) + "x" + std::to_string((int)bh), lx + 12, yy, cw - 24, bh, 8,
                    rgb(0xE8A05A, .13f), rgb(0xE8A05A, .55f), 1);
            DrawCircle(snap(lx + 27), snap(yy + bh / 2.f), 9.f, C(0xE8A05A, .24f));
            DrawCircleLines(snap(lx + 27), snap(yy + bh / 2.f), 9.f, C(0xE8A05A, .8f));
            textCenter("!", smallB, lx + 27, yy + bh / 2.f - lh("!", smallB) / 2.f, C(0xF2B87A));
            float ly = yy + 12;
            for (const auto& l : r.lines) { textTop(l, small, lx + 42, ly, C(0xF2B87A)); ly += lh("Ag", small) + 1; }
            yy += bh;
        } else if (r.kind == 0) {
            float ly = yy;
            for (const auto& l : r.lines) { textCenter(l, smallB, cx, ly, C(g_pal.cream)); ly += lh("Ag", small) + 1; }
            yy += r.h;
        } else {                                                        // steps: left-aligned so they read as a list
            const bool numberedStep = r.kind == 1;
            if (numberedStep) {
                ++hotspotStep;
                DrawCircle(snap(lx + 16), snap(yy + lh("Ag", small) / 2.f), 10.f, C(g_pal.gold, .2f));
                DrawCircleLines(snap(lx + 16), snap(yy + lh("Ag", small) / 2.f), 10.f, C(g_pal.gold, .85f));
                const std::string badge = std::to_string(hotspotStep);
                textCenter(badge, smallB, lx + 16, yy + (lh("Ag", small) - lh(badge, smallB)) / 2.f, C(g_pal.gold));
            }
            float ly = yy;
            for (const auto& l : r.lines) { textTop(l, small, lx + stepX, ly, C(g_pal.cream, .95f)); ly += lh("Ag", small) + 4 + g2 * .5f; }
            if (!r.value.empty()) {                                     // "IP  192.168.x.x" on one line, value highlighted
                const float lw = textWidth(r.text, small) + 8;
                textTop(r.value, smallB, lx + stepX + lw, yy, C(g_pal.cyan));
            }
            yy += r.h;
        }
    }
}

// ───────────────────────── JOIN BY IP / CODE (#24) ─────────────────────
// Local-only screen: it never sends a scene command to the host. The app owns
// the typed text and switches its NetLink to TcpLink on CONNECT.
void Ui::join() {
    // Same dimmed blue→red gradient as Settings / How to Play / Lobby: the old
    // green felt made Join look like a different app.
    drawBg(homeBg(W, H, false, true), false);
    backButton(hits, "btn-join-back", M);   // after the background: same top-left Back as the other screens

    const float pw = clampf(W * .52f, 460, 720);   // wider panel leaves less empty felt
    TextStyle hs = TS(clampf(W * .026f, 20.f, 31.f), true, 1.5f),
               hint = TS(clampf(W * .0145f, 13.f, 17.f)),
               lab = TS(clampf(W * .0165f, 14.f, 19.f), true, .8f),
               sec = TS(clampf(W * .0145f, 13.f, 16.5f), true, .8f),
               rowTs = TS(clampf(W * .0145f, 13.5f, 16.5f)),
               field = TS(clampf(W * .021f, 17.f, 26.f)),
               btn = TS(clampf(W * .0155f, 14.f, 18.f), true, 1.f);
    const std::vector<std::string> hintLines = wrapLines(t("joinHint"), hint, pw - 56);
    const float fh = 22 + lh("A", field), bh = 22 + lh("CONNECT", btn), rowH = 36.f, rowGap = 6.f;
    // Section boxes ("tables on your network", "bluetooth devices") size themselves.
    auto boxH = [&](const std::string& head, int n, const std::string& empty) {
        return 14.f + lh(head, sec) + 10.f + (n > 0 ? n * (rowH + rowGap) - rowGap : (float)lh(empty, hint)) + 14.f; };
    const int nT = std::min<int>(3, (int)S->tables.size());
    const float tablesH = boxH(t("tablesTitle"), nT, t("scanning"));
    // Bluetooth join is not enabled yet: the section only says so.
    const float btH = S->btAvailable ? boxH(t("btDevices"), 0, t("comingSoon")) : 0.f;
    const float needed = 24 + lh(t("joinTitle"), hs) + 12 + hintLines.size() * lh("Ag", hint) + 16 + lh(t("joinAddress"), lab) + 8 + fh + 20 + bh
                       + 20 + tablesH + (S->btAvailable ? 12 + btH : 0.f) + 24;
    const float ph = clampf(needed, 340, H * .96f);
    const float x = (W - pw) / 2.f, y = (H - ph) / 2.f;
    Texture2D& panel = cached("joinpanel" + std::to_string((int)pw) + "x" + std::to_string((int)ph) + "_" + rasterKey(), [&] {
        const float s = panelScale(); Canvas c((int)std::lround((pw + 40) * s), (int)std::lround((ph + 40) * s));
        float ox = 20 * s, oy = 20 * s, w = pw * s, h = ph * s, r = 14 * s;
        shadowRR(c, ox, oy, w, h, r, 0, 18 * s, 48 * s, 0, rgb(0, .55f), false, ox, oy, w, h, r);
        fillRR(c, ox, oy, w, h, r, solid(rgb(g_pal.panel, .97f)));
        ringRR(c, ox, oy, w, h, r, 2 * s, rgb(g_pal.border)); return c; });
    drawScaledTex(panel, x - 20, y - 20, pw + 40, ph + 40);
    drawPanelLogo(*this, { (float)snap(x), (float)snap(y), pw, ph }, true);

    const float cx = W / 2.f;
    float yy = y + 24;
    textCenter(t("joinTitle"), hs, cx, yy, C(g_pal.gold)); yy += lh(t("joinTitle"), hs) + 12;
    for (const auto& line : hintLines) {
        textCenter(line, hint, cx, yy, C(g_pal.cream, .92f)); yy += lh("Ag", hint);
    }
    yy += 16;
    textTop(t("joinAddress"), lab, x + 28, yy, C(0xE8C98A)); yy += lh(t("joinAddress"), lab) + 8;

    // Address field. Empty = dim "e.g." placeholder with the caret in front of it,
    // so it no longer looks like an already-typed address.
    const float fw = pw - 56;
    Rectangle fr{ (float)snap(x + 28), (float)snap(yy), (float)snap(fw), (float)snap(fh) };
    drawBox("joinfield" + std::to_string((int)fr.width) + "x" + std::to_string((int)fr.height) + (S->joinFocus ? "f" : "n"),
            fr.x, fr.y, fr.width, fr.height, 8, rgb(0x140A04, .95f),
            rgb(S->joinFocus ? g_pal.cyan : g_pal.border), S->joinFocus ? 2.5f : 1.5f);
    const bool empty = S->joinText.empty();
    const std::string shown = empty ? std::string("e.g. 192.168.1.4") : S->joinText;
    const float tx = fr.x + 14, ty = fr.y + (fr.height - lh("A", field)) / 2.f;
    const float phGap = empty ? 8.f : 0.f;                          // placeholder sits right of the caret, not under it
    const float tw = textTop(shown, field, tx + phGap, ty, empty ? C(0x9C8668) : C(g_pal.cream));
    if (S->joinFocus) {
        // Clear (x) and paste buttons inside the focused field, right of the text.
        const float ib = 28.f, gap2 = 6.f, bx2 = fr.x + fr.width - 8.f - ib;
        auto iconButton = [&](const std::string& id, const Rectangle& br, bool paste) {
            if (CheckCollisionPointRec(M, br)) DrawRectangleRounded(br, .32f, 6, C(g_pal.cyan, .16f));
            const float icx = br.x + br.width / 2, icy = br.y + br.height / 2;
            if (paste) {                                             // clipboard
                DrawRectangleRoundedLinesEx({ icx - 6, icy - 7, 12, 14 }, .16f, 4, 1.4f, C(g_pal.cyan, .9f));
                DrawRectangleRounded({ icx - 2.5f, icy - 9, 5, 4 }, .3f, 4, C(g_pal.cyan, .9f));
            } else {                                                 // x
                DrawLineEx({ icx - 5, icy - 5 }, { icx + 5, icy + 5 }, 1.8f, C(g_pal.cyan, .95f));
                DrawLineEx({ icx - 5, icy + 5 }, { icx + 5, icy - 5 }, 1.8f, C(g_pal.cyan, .95f));
            }
            hits.push_back({ id, br, -1, true });
        };
        const Rectangle pasteBr{ bx2, fr.y + (fr.height - ib) / 2, ib, ib };
        iconButton("join-paste", pasteBr, true);
        if (!empty) iconButton("join-clear", { bx2 - ib - gap2, fr.y + (fr.height - ib) / 2, ib, ib }, false);
    }
    if (S->joinFocus && std::fmod(S->time, 1.f) < .6f)
        DrawRectangle((int)(empty ? tx : tx + tw + 2), (int)(fr.y + 9), 2, (int)fr.height - 18, C(g_pal.cyan));
    hits.push_back({ "join-field", fr, 0, true });   // last: the field must not swallow the in-field buttons
    yy += fh + 20;

    // CONNECT is the only in-panel action; Back lives in the shared top-left slot.
    const std::string connect = t("joinConnect");
    const float bw = std::max(160.f, textWidth(connect, btn) + 56);
    const std::string scan = t("joinScan");
    const float sw = std::max(160.f, textWidth(scan, btn) + 56), btnGap = 14.f;
    const float rowX = cx - (sw + btnGap + bw) / 2.f;
    goldButton("btn-join-scan", hits, rowX, yy, sw, bh, scan, btn, M, Down);
    goldButton("btn-join-connect", hits, rowX + sw + btnGap, yy, bw, bh, connect, btn, M, Down);
    yy += bh + 20;

    // One list section: framed box, gold heading, tappable rows. `rowsFn(i)` draws row i.
    auto section = [&](const std::string& head, int n, const std::string& emptyText, bool scanning, const std::string& idPrefix,
                       const std::function<std::pair<std::string, std::string>(int)>& rowText) {
        const float h = boxH(head, n, emptyText), bx = x + 20, bwid = pw - 40;
        drawBox("joinsec" + std::to_string((int)bwid) + "x" + std::to_string((int)h), bx, yy, bwid, h, 10, rgb(0, .26f), rgb(g_pal.border, .6f), 1);
        float ry = yy + 14;
        textTop(head, sec, bx + 16, ry, C(g_pal.gold)); ry += lh(head, sec) + 10;
        if (n == 0) {
            float tx0 = bx + 16;
            if (scanning) {                                              // a small spinner = "still looking"
                const float scx = bx + 22, scy = ry + lh(emptyText, hint) / 2.f;
                for (int d = 0; d < 8; ++d) {
                    const float a = S->time * 3.2f + d * 0.785398f;
                    const float al = .16f + .84f * (d / 8.f);            // fading tail
                    DrawCircle((int)(scx + std::cos(a) * 7.f), (int)(scy + std::sin(a) * 7.f), 2.4f, C(g_pal.cyan, al));
                }
                tx0 += 30;
            }
            textTop(emptyText, hint, tx0, ry, C(g_pal.cream, .78f));
        } else {
            for (int i = 0; i < n; ++i) {
                Rectangle r{ (float)snap(bx + 12), (float)snap(ry), (float)snap(bwid - 24), (float)snap(rowH) };
                const bool hov = CheckCollisionPointRec(M, r);
                drawBox(idPrefix + (hov ? "h" : "n") + std::to_string((int)r.width) + "x" + std::to_string((int)r.height), r.x, r.y, r.width, r.height, 8,
                        rgb(hov ? g_pal.cyan : g_pal.woodDark, hov ? .22f : .55f), rgb(hov ? g_pal.cyan : g_pal.border, hov ? .9f : .7f), 1);
                const auto txt = rowText(i);                             // {name, address}
                const float ty2 = r.y + (r.height - lh("Ag", rowTs)) / 2.f;
                // Signal dot: LAN tables fade as the discovery packet ages (TTL 4 s).
                float fresh = 1.f;
                if (idPrefix == "jt" && i < (int)S->tables.size())
                    fresh = clampf(1.f - S->tables[(size_t)i].age / 4.f, .25f, 1.f);
                const float pulse = .78f + .22f * std::sin(S->time * 3.f + i);
                DrawCircle((int)(r.x + 16), (int)(r.y + r.height / 2.f), 3.6f, C(g_pal.cyan, fresh * pulse));
                textTop(txt.first, rowTs, r.x + 30, ty2, C(g_pal.cream));
                textTop(txt.second, rowTs, r.x + r.width - 30 - textWidth(txt.second, rowTs), ty2, C(g_pal.cyan, .95f));
                const float chx = r.x + r.width - 17.f, chy = r.y + r.height / 2.f;   // "tap to join" chevron
                DrawLineEx({ chx - 4, chy - 5 }, { chx + 1, chy }, 1.6f, C(g_pal.gold, .75f));
                DrawLineEx({ chx + 1, chy }, { chx - 4, chy + 5 }, 1.6f, C(g_pal.gold, .75f));
                hits.push_back({ idPrefix == "jt" ? "join-table-" + std::to_string(i) : "join-bt-" + std::to_string(i), r, i, true });
                ry += rowH + rowGap;
            }
        }
        yy += h;
    };
    // #33: tables heard over UDP, tap one to join without typing an address.
    section(t("tablesTitle"), nT, t("scanning"), true, "jt", [&](int i) {
        return std::make_pair(S->tables[i].label, S->tables[i].host + ":" + std::to_string(S->tables[i].port)); });
    // Bluetooth join is coming soon; the underlying RFCOMM path stays in the
    // codebase, but the UI does not offer it yet.
    if (S->btAvailable) {
        yy += 12;
        section(t("btDevices"), 0, t("comingSoon"), false, "jb", [&](int i) {
            return std::make_pair(S->btDevices[i].label, S->btDevices[i].host); });
    }
}

// ───────────────────────────── LOBBY (#23) ─────────────────────────────
void Ui::lobby() {
    drawBg(homeBg(W, H, false, true), false);
    backButton(hits, "btn-lobby-back", M);
    const float pad = clampf(W * .03f, 16, 30), pw = std::min(860.f, W * .92f),
                maxH = H * .9f, inner = pw - 4 - 2 * pad;
    TextStyle h2 = TS(clampf(W * .024f, 19.2f, 27.2f), true, 2.6f),
              ps = TS(clampf(W * .0135f, 12.f, 15.2f)),
              cs = TS(clampf(W * .017f, 13.6f, 18.f), true, 1.f),
              sts = TS(clampf(W * .0115f, 10.f, 13.f)),
              chipStyle = TS(clampf(W * .0108f, 11.f, 13.f), true),     // role chip (YOU / AI / कम्प्युटर)
              headStyle = TS(clampf(W * .0118f, 12.f, 14.f), true, 1.f); // seat direction (उत्तर, NORTH, ...)
    const std::vector<std::string> body = wrapLines(t("lobbyBody"), ps, inner);
    const float lineH = lh("Ag", ps), tableH = 214.f, legendH = lh("Ag", sts) + 4.f;
    const float pulse = 0.5f + 0.5f * std::sin(S->time * 3.2f);
    const std::string status = S->local ? t("hostLocal") : t("waiting");
    const float btnH = 2 + 20 + lh(t("startGame"), TS(16, false, 1.28f));
    const float indicatorH = lh(t("players"), cs) + 8;
    float content = lh(t("lobby"), h2) + 10 + static_cast<float>(body.size()) * lineH + 12
                  + indicatorH + 10 + tableH + 10 + legendH + 10 + lh(status, ps) + 16 + btnH;
    float ph = std::min(maxH, content + 4 + 2 * pad), px_ = (W - pw) / 2.f, py = (H - ph) / 2.f;
    Rectangle pr{ (float)snap(px_), (float)snap(py), (float)(snap(px_ + pw) - snap(px_)), (float)(snap(py + ph) - snap(py)) };
    Texture2D& panel = cached("lobpanel" + std::to_string((int)pr.width) + "x" + std::to_string((int)pr.height) + "_" + rasterKey(), [&] {
        const float s = panelScale(); Canvas c((int)std::lround((pr.width + 160) * s), (int)std::lround((pr.height + 200) * s));
        float x = 80 * s, y = 60 * s, w = pr.width * s, h = pr.height * s, r = 14 * s;
        shadowRR(c, x, y, w, h, r, 0, 24 * s, 60 * s, 0, rgb(0, .55f), false, x, y, w, h, r);
        fillRR(c, x, y, w, h, r, solid(rgb(g_pal.panel, .96f)));
        shadowRR(c, x, y, w, h, r, 0, 1 * s, 0, 0, rgb(g_pal.highlight, .1f), true, x + 2 * s, y + 2 * s, w - 4 * s, h - 4 * s, r - 2 * s);
        ringRR(c, x, y, w, h, r, 2 * s, rgb(g_pal.border)); return c; });
    drawScaledTex(panel, pr.x - 80, pr.y - 60, pr.width + 160, pr.height + 200);
    drawPanelLogo(*this, pr, true);

    const float x0 = px_ + 2 + pad;
    float y = py + 2 + pad;
    textCenter(t("lobby"), h2, W / 2.f, y, C(0xE8C98A)); y += lh(t("lobby"), h2) + 10;
    for (const std::string& line : body) { textCenter(line, ps, W / 2.f, y, C(g_pal.cream, .8f)); y += lineH; }
    y += 12;
    const std::string playersLabel = upper(t("players"));
    const float dotsGap = 16.f, dotR = 5.f, dotsW = 4 * dotR * 2 + 3 * dotsGap;
    const float labelW = textWidth(playersLabel, sts), indicatorW = labelW + 16 + dotsW;
    const float indicatorX = W / 2.f - indicatorW / 2.f;
    textTop(playersLabel, sts, indicatorX, y + (indicatorH - lh(playersLabel, sts)) / 2.f, C(g_pal.cream, .82f));
    const float dotY = y + indicatorH / 2.f;
    const float dotsX = indicatorX + labelW + 16 + dotR;
    for (int seat = 0; seat < 4; ++seat) {
        const bool joined = S->seats[seat];
        DrawCircle(snap(dotsX + seat * (dotR * 2 + dotsGap)), snap(dotY), dotR,
                   joined ? C(seat % 2 == 0 ? g_pal.cyan : g_pal.gold) : C(g_pal.cream, .18f));
        DrawCircleLines(snap(dotsX + seat * (dotR * 2 + dotsGap)), snap(dotY), dotR,
                       C(seat % 2 == 0 ? g_pal.cyan : g_pal.gold, joined ? .9f : .35f));
    }
    y += indicatorH + 10;

    const float tableY = y, midY = tableY + tableH / 2.f, centerX = x0 + inner / 2.f;
    const float seatW = clampf(inner * .235f, 150.f, 188.f), seatH = 76.f;
    const float northX = centerX - seatW / 2.f, northY = tableY + 1.f;
    const float southX = centerX - seatW / 2.f, southY = tableY + tableH - seatH - 1.f;
    const float westX = x0 + 2.f, westY = midY - seatH / 2.f;
    const float eastX = x0 + inner - seatW - 2.f, eastY = westY;
    const float rx = std::max(40.f, (inner - 2 * seatW - 20.f) / 2.f), ry = tableH * .27f;
    // Felt: a gradient capsule with a soft drop shadow, a gold rim and an inner highlight ring.
    Texture2D& felt = cached("lobfelt" + std::to_string(snap(rx)) + "x" + std::to_string(snap(ry)) + "_" + rasterKey(), [=] {
        const float sc = shapeScale(); const float fw = 2 * rx * sc, fh = 2 * ry * sc, r = std::min(rx, ry) * sc;
        Canvas c((int)std::lround(fw + 40 * sc), (int)std::lround(fh + 40 * sc));
        const float x = 20 * sc, y = 20 * sc;
        shadowRR(c, x, y, fw, fh, r, 0, 6 * sc, 18 * sc, 0, rgb(0, .5f), false, x, y, fw, fh, r);
        fillRR(c, x, y, fw, fh, r, radialGradient(fw / 2, fh * .4f, fw * .55f, fh * .9f,
               { { rgb(g_pal.feltInner), 0 }, { rgb(g_pal.felt), .55f }, { rgb(g_pal.feltInnerDark), 1 } }));
        ringRR(c, x, y, fw, fh, r, 2 * sc, rgb(g_pal.gold, .5f));
        ringRR(c, x + 5 * sc, y + 5 * sc, fw - 10 * sc, fh - 10 * sc, std::max(1.f, r - 5 * sc), 1 * sc, rgb(g_pal.cream, .14f));
        return c; });
    drawScaledTex(felt, centerX - rx - 20, midY - ry - 20, 2 * rx + 40, 2 * ry + 40);
    // Partner links: North/South share cyan; West/East share gold.
    DrawLineEx({centerX, northY + seatH + 2.f}, {centerX, southY - 2.f}, 3.f, C(g_pal.cyan, .55f));
    DrawLineEx({westX + seatW + 3.f, midY}, {eastX - 3.f, midY}, 3.f, C(g_pal.gold, .55f));
    DrawCircle(snap(centerX), snap(northY + seatH + 3.f), 4.f, C(g_pal.cyan));
    DrawCircle(snap(centerX), snap(southY - 3.f), 4.f, C(g_pal.cyan));
    DrawCircle(snap(westX + seatW + 3.f), snap(midY), 4.f, C(g_pal.gold));
    DrawCircle(snap(eastX - 3.f), snap(midY), 4.f, C(g_pal.gold));

    const char* dirs[4] = { "south", "west", "north", "east" };
    auto firstGlyph = [](const std::string& value) {
        if (value.empty()) return std::string("?");
        const unsigned char lead = static_cast<unsigned char>(value[0]);
        const std::size_t n = lead < 0x80 ? 1 : (lead & 0xE0) == 0xC0 ? 2 : (lead & 0xF0) == 0xE0 ? 3 : 4;
        return value.substr(0, std::min(n, value.size()));
    };
    const int myTeam = S->mySeat >= 0 ? S->mySeat % 2 : 0;
    auto drawSeat = [&](int seat, float sx, float sy) {
        const bool mine = S->seats[seat] && seat == S->mySeat;
        const bool taken = S->seats[seat];
        const bool canJoin = !S->local && S->connected && !taken;
        const bool ai = S->local && !taken;
        const uint32_t team = seat % 2 == 0 ? g_pal.cyan : g_pal.gold;
        const std::string head = upper(t(dirs[seat]));
        const std::string chip = mine ? upper(t("you")) : taken ? upper(t("friend"))
                                    : ai ? upper(t("ai")) : upper(t("seatOpen"));
        const std::string teamLabel = seat % 2 == myTeam ? t("yourTeam") : t("opponents");
        // Real name when there is one (Hari, Sita, ...); fall back like the table does. If the
        // name would just repeat the role chip, show the team instead of saying it twice.
        std::string name = !S->names[seat].empty() ? S->names[seat]
                         : mine ? t("you") : taken ? t("friend")
                         : ai ? t(seat == 1 ? "p1" : seat == 2 ? "p2" : "p3") : t("seatOpen");
        // The stock "You" name is not a real name: show the team instead, in any language.
        const bool stockMine = mine && (S->names[seat].empty() || S->names[seat] == "You" || S->names[seat] == t("you"));
        if (stockMine || upper(name) == chip) name = teamLabel;
        Rectangle r{(float)snap(sx), (float)snap(sy), (float)(snap(sx + seatW) - snap(sx)),
                    (float)(snap(sy + seatH) - snap(sy))};
        const bool hov = canJoin && CheckCollisionPointRec(M, r);
        if (mine) drawGlow(r.x - 14, r.y - 14, r.width + 28, r.height + 28, C(team, .30f + .18f * pulse));
        Texture2D& card = cached("lobseat" + std::to_string(team) + (mine ? "m" : "") + (hov ? "h" : "") +
                                 ((taken || ai) ? "t" : "o") + std::to_string((int)r.width) + "x" + std::to_string((int)r.height) + "_" + rasterKey(), [=] {
            const float sc = shapeScale(); const float w = r.width * sc, h = r.height * sc, rad = 10 * sc;
            Canvas c((int)std::lround(w), (int)std::lround(h));
            fillRR(c, 0, 0, w, h, rad, solid(rgb(g_pal.panel, .98f)));
            fillRR(c, 0, 0, w, h, rad, linearGradient(125, w, h,
                   { { rgb(team, (taken || ai) ? .24f : .10f), 0 }, { rgb(team, .03f), 1 } }));
            ringRR(c, 0, 0, w, h, rad, (mine ? 2.f : 1.25f) * sc, rgb(team, hov ? 1.f : mine ? .95f : (taken || ai) ? .7f : .42f));
            return c; });
        drawScaledTex(card, r.x, r.y, r.width, r.height);
        DrawRectangleRounded({r.x + 1.f, r.y + 12.f, 3.f, r.height - 24.f}, 1.f, 4, C(team, (taken || ai) ? .9f : .4f));  // team accent bar
        textCenter(head, headStyle, sx + seatW / 2.f, sy + 5.f, C(team));
        const float avatarX = sx + 31.f, avatarY = sy + 46.f;
        DrawCircle(snap(avatarX), snap(avatarY), 17.f, C(team, (taken || ai) ? .22f : .10f));
        DrawCircleLines(snap(avatarX), snap(avatarY), 17.f, C(team, (taken || ai) ? .9f : .5f));
        if (ai) {  // little bot face instead of the letters "AI"
            DrawRectangleRounded({avatarX - 8.f, avatarY - 4.f, 16.f, 12.f}, .35f, 6, C(team, .95f));
            DrawCircle(snap(avatarX - 3.f), snap(avatarY + 2.f), 1.7f, C(g_pal.panel));
            DrawCircle(snap(avatarX + 3.f), snap(avatarY + 2.f), 1.7f, C(g_pal.panel));
            DrawLineEx({avatarX, avatarY - 4.f}, {avatarX, avatarY - 9.f}, 1.5f, C(team, .95f));
            DrawCircle(snap(avatarX), snap(avatarY - 10.f), 2.f, C(team));
        } else if (!taken) {  // open seat: a plus sign
            DrawLineEx({avatarX - 7.f, avatarY}, {avatarX + 7.f, avatarY}, 2.f, C(team, hov ? 1.f : .7f));
            DrawLineEx({avatarX, avatarY - 7.f}, {avatarX, avatarY + 7.f}, 2.f, C(team, hov ? 1.f : .7f));
        } else {
            const std::string avatar = firstGlyph(stockMine ? t("you") : !S->names[seat].empty() ? S->names[seat] : t("friend"));
            textCenter(avatar, cs, avatarX, avatarY - lh(avatar, cs) / 2.f, C(team));
        }
        if (taken) DrawCircle(snap(avatarX + 12.f), snap(avatarY + 12.f), 4.f, C(0x2ECC71));  // joined indicator
        const float textX = sx + 54.f, textW = seatW - 62.f;
        // The role chip (AI / YOU / FRIEND) sits to the right of the name on one row, centred on
        // the avatar. When the card is too narrow for both (small windows), it falls back to the
        // old stacked layout with the chip under the name.
        const float chipGap = 6.f;
        const float chipW = std::min(textW, textWidth(chip, chipStyle) + 14.f), chipH = lh("Ag", chipStyle) + 3.f;
        const float nameRoom = textW - chipW - chipGap;
        const bool inlineChip = nameRoom >= std::min(textWidth(name, ps), 44.f);
        std::string displayName = wrapLines(name, ps, textW).empty() ? name : wrapLines(name, ps, textW).front();
        if (inlineChip && textWidth(displayName, ps) > nameRoom) {   // one line: shorten with an ellipsis
            displayName = name;
            while (!displayName.empty() && textWidth(displayName + "…", ps) > nameRoom) {
                std::size_t cut = displayName.size() - 1;
                while (cut > 0 && (static_cast<unsigned char>(displayName[cut]) & 0xC0) == 0x80) --cut;   // whole UTF-8 glyph
                displayName.erase(cut);
            }
            displayName += "…";
        }
        textTop(displayName, ps, textX, inlineChip ? avatarY - lh(displayName, ps) / 2.f : sy + 25.f,
                C(g_pal.cream, taken || ai ? 1.f : .8f));
        const float chipX = inlineChip ? textX + textWidth(displayName, ps) + chipGap : textX;
        const float chipY = inlineChip ? avatarY - chipH / 2.f : sy + 46.f;
        // Solid team-colour pill with dark text: readable in every language, never faint.
        DrawRectangleRounded({chipX, chipY, chipW, chipH}, .5f, 6, C(team, mine || canJoin ? 1.f : .92f));
        // Devanagari ink sits high in its line box (headline on top, empty descender room below),
        // so nudge non-ASCII chips down to centre the glyphs in the pill.
        const float nudge = !chip.empty() && static_cast<unsigned char>(chip[0]) >= 0x80 ? 3.f : 0.f;
        textCenter(chip, chipStyle, chipX + chipW / 2.f, chipY + (chipH - lh(chip, chipStyle)) / 2.f + nudge, C(0x1A0F07));
        hits.push_back({"seat-" + std::to_string(seat), r, seat, canJoin});
    };
    drawSeat(2, northX, northY);
    drawSeat(1, westX, westY);
    drawSeat(3, eastX, eastY);
    drawSeat(0, southX, southY);
    y += tableH + 10;
    {   // team legend: which colour is whose side
        const std::string mineL = upper(t("yourTeam")), oppL = upper(t("opponents"));
        const uint32_t mineC = myTeam == 0 ? g_pal.cyan : g_pal.gold, oppC = myTeam == 0 ? g_pal.gold : g_pal.cyan;
        const float w1 = textWidth(mineL, sts), w2 = textWidth(oppL, sts), dr = 4.f, gap = 7.f, between = 26.f;
        float lx = W / 2.f - (dr * 2 + gap + w1 + between + dr * 2 + gap + w2) / 2.f;
        const float ly = y + legendH / 2.f;
        DrawCircle(snap(lx + dr), snap(ly), dr, C(mineC)); lx += dr * 2 + gap;
        textTop(mineL, sts, lx, ly - lh(mineL, sts) / 2.f, C(g_pal.cream, .75f)); lx += w1 + between;
        DrawCircle(snap(lx + dr), snap(ly), dr, C(oppC)); lx += dr * 2 + gap;
        textTop(oppL, sts, lx, ly - lh(oppL, sts) / 2.f, C(g_pal.cream, .75f));
    }
    y += legendH + 10;
    {   // status with a pulsing dot: green when hosting locally, amber while waiting for players
        const float sw = textWidth(status, ps), gx = W / 2.f - (sw + 16.f) / 2.f;
        const uint32_t dotCol = S->local ? 0x2ECC71 : 0xF5C542;
        DrawCircle(snap(gx + 5.f), snap(y + lh(status, ps) / 2.f), 7.f, C(dotCol, .10f + .12f * pulse));
        DrawCircle(snap(gx + 5.f), snap(y + lh(status, ps) / 2.f), 3.5f, C(dotCol, .9f));
        textTop(status, ps, gx + 16.f, y, C(g_pal.cream, .72f));
    }
    y += lh(status, ps) + 16;
    TextStyle bs = TS(16, true, 1.28f); float bw = textWidth(t("startGame"), bs) + 56 + 4;
    drawGlow((W - bw) / 2.f - 18.f, y - 12.f, bw + 36.f, btnH + 24.f, C(g_pal.gold, .16f + .12f * pulse));  // inviting pulse
    goldButton("btn-start", hits, (W - bw) / 2.f, y, bw, btnH, t("startGame"), bs, M, Down);
}

// ───────────────────────────── GAMEPLAY ─────────────────────────────
namespace {
CardLook look(const UiCard& c, float w, float h, int variant /*0 normal 1 hover 2 hint 3 won 4 trumpdlg*/) {
    CardLook l; l.w = w; l.h = h; l.label = rankLabel(c.rank); l.suit = c.suit; l.black = !isRed(c.suit); l.border = 1.5f; l.radius = 7;
    if (variant == 0) l.outer = { { -3, 0, 6, 0, rgb(0, .22f) }, { 2, 3, 8, 0, rgb(0, SHADOW_A) } };
    if (variant == 1) l.outer = { { 0, 12, 22, 0, rgb(0, .55f) } };
    if (variant == 2) l.outer = { { 0, 0, 0, 3, rgb(g_pal.cyan) }, { 0, 10, 22, 0, rgb(0, .55f) } };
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
std::string cardKey(const UiCard& c, float w, float h, int v, bool dim) { return std::string("card") + c.suit + std::to_string(c.rank) + "_" + std::to_string(snap(w * 100)) + "_" + std::to_string(snap(h * 100)) + "_" + std::to_string(v) + (dim ? "d" : "") + "_" + rasterKey(); }
Texture2D& cardTex(const UiCard& c, float w, float h, int v, bool dim = false) {
    w = std::round(w); h = std::round(h);     // Chromium paints the pixel-snapped border box
    return cached(cardKey(c, w, h, v, dim), [&] { Canvas cv = makeCard(look(c, w, h, v)); if (dim) filterBrightnessSaturate(cv, 1.f, .7f); return cv; });
}
Texture2D& backTex(float w, float h) {
    w = std::round(w); h = std::round(h);
    return cached("back_" + std::to_string(snap(w * 100)) + "_" + std::to_string(snap(h * 100)) + "_" + rasterKey(), [&] {
        CardLook l; l.w = w; l.h = h; l.back = true; l.border = 2; l.radius = 7; l.outer = { { 2, 3, 8, 0, rgb(0, SHADOW_A) } }; return makeCard(l); });
}
Texture2D& backTexWon(float w, float h) {   // won trick slot can only be a face; kept for symmetry
    return backTex(w, h);
}
void drawCardTex(Texture2D& tx, float w, float h, float cx, float cy, float deg,
                 Color tint = WHITE, float scaleX = 1.0f, float drawScale = 1.0f) {
    // Textures are rasterised shapeScale()× larger than design size; draw them back
    // at design size so their texels land 1:1 on the device framebuffer.
    const float inv = 1.f / shapeScale();
    float sw = std::round(w), sh = std::round(h);
    w = sw; h = sh;                                                     // design box; the texture pad is symmetric
    int dq = (int)std::lround(deg); if (dq % 90 == 0) {                 // axis-aligned: snap the visual rect to whole pixels
        bool sideways = (std::abs(dq) / 90) % 2 == 1; float hx = sideways ? h / 2 : w / 2, hy = sideways ? w / 2 : h / 2;
        cx = std::round(cx - hx) + hx; cy = std::round(cy - hy) + hy; }
    scaleX = clampf(scaleX, 0.0f, 1.0f);
    drawScale = std::max(0.0f, drawScale);
    const float tw = tx.width * inv, th = tx.height * inv;              // padded texture in design units
    const float dw = tw * scaleX * drawScale, dh = th * drawScale;
    Rectangle src{ 0, 0, (float)tx.width, (float)tx.height }, dst{ cx, cy, dw, dh };
    DrawTexturePro(tx, src, dst, { dw * .5f, dh * .5f }, deg, tint);
}
Texture2D& miniTex(bool vertical, float w, float h) {
    const float s = shapeScale();
    return cached(std::string("mini") + (vertical ? "v" : "h") + std::to_string(snap(w * 100)) + "_" + rasterKey(), [&] {
        Canvas c((int)std::ceil((w + 12) * s), (int)std::ceil((h + 12) * s)); float x = 6 * s, y = 6 * s, ww = w * s, hh = h * s, r = 3 * s;
        shadowRR(c, x, y, ww, hh, r, 0, 1 * s, 3 * s, 0, rgb(0, .5f), false, x, y, ww, hh, r);
        fillRR(c, x, y, ww, hh, r, vertical ? stripes(90, ww - 2 * s, hh - 2 * s, rgb(0x7a1f2b), 4 * s, rgb(0x5e1620), 4 * s)
                                             : stripes(45, ww - 2 * s, hh - 2 * s, rgb(0x7a1f2b), 3 * s, rgb(0x5e1620), 3 * s), s, s);
        ringRR(c, x, y, ww, hh, r, 1 * s, rgb(0xE8D7A8)); return c; });
}
} // namespace

// Stretch a W x H background texture over the whole render canvas (`bg`), so the
// side bands of a wide phone screen are painted instead of left black.
void Ui::beginClip(float x, float y, float w, float h) {
    const float X = (x - bg.x) * scale, Y = (y - bg.y) * scale;
    const int x0 = (int)std::floor(X), y0 = (int)std::floor(Y);
    const int x1 = (int)std::ceil(X + w * scale), y1 = (int)std::ceil(Y + h * scale);
    BeginScissorMode(x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0));
}

void Ui::drawBg(const Texture2D& t, bool logo) {
    DrawTexturePro(t, {0, 0, (float)t.width, (float)t.height}, bg, {0, 0}, 0.0f, WHITE);
    // Same logo watermark on every menu screen (the table draws its own in gameplay()).
    if (logo) if (Texture2D* wm = logoTex()) {
        const float d = bg.height * .66f, cx = bg.x + bg.width / 2, cy = bg.y + bg.height / 2;
        DrawTexturePro(*wm, { 0, 0, (float)wm->width, (float)wm->height }, { cx - d / 2, cy - d / 2, d, d }, { 0, 0 }, 0.f, C(g_pal.cream, .09f));
    }
}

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

void Ui::drawParticles(bool confetti) {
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
        if ((p.kind == FxKind::Confetti) != confetti) continue;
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
    DrawRectangleRec(bg, C(0, a));
}

void Ui::gameplay() {
    const float pulse = 0.5f + 0.5f * std::sin(S->time * 3.2f);  // #1 breathing
    const float breath = 0.6f + 0.4f * pulse;
    drawBg(cached("gpbg" + std::to_string(W), [&] {
        Canvas c(W, H); float cx = W * .5f, cy = H * .3f, rad = std::hypot(std::max(cx, W - cx), std::max(cy, H - cy));
        fillRR(c, 0, 0, (float)W, (float)H, 0, radialGradient(cx, cy, rad, rad, { { rgb(g_pal.feltDark), 0 }, { rgb(g_pal.feltMid), .7f }, { rgb(g_pal.feltDeep), 1 } })); return c; }), false);   // gameplay: the table has its own watermark
    // The table is a little shorter and starts lower so the North AI hand fits above it,
    // outside the felt (like West/East at the sides).
    // tableExtra widens only the felt (height unchanged) so wide phones use their full width.
    const float baseTw = std::min(W * .96f, H * .94f * 1.6f), tw = baseTw + tableExtra,
                th = std::min(baseTw / 1.6f, H * .86f),
                tx = (W - tw) / 2.f, ty = std::max(H * .08f, (H - th) / 2.f);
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

    // watermark: the game logo, very faint, centred on the felt under the trick cards
    if (Texture2D* wm = logoTex()) {
        const float d = clampf(std::min(iw, ih) * .50f, 180.f, 360.f), wcx = ix + iw / 2, wcy = iy + ih / 2;
        DrawTexturePro(*wm, { 0, 0, (float)wm->width, (float)wm->height }, { wcx - d / 2, wcy - d / 2, d, d }, { 0, 0 }, 0.f, C(g_pal.cream, .18f));
    }

    // trick area (300x210 centred; shrinks on short screens like the CSS media query)
    const float aw = 300, ah = 210, acx = ix + iw / 2, acy = iy + ih / 2, al = acx - aw / 2, at = acy - ah / 2;
    struct Slot { int seat; float cx, cy, rot; } slots[4] = { { 2, acx, at + chei / 2, 180 }, { 3, al + aw - cwid / 2, acy, -90 }, { 1, al + cwid / 2, acy, 90 }, { 0, acx, at + ah - chei / 2, 0 } };
    if (S->poses.empty()) for (auto& sl : slots) {
        if (S->trickHas[sl.seat]) { Texture2D& tx_ = cardTex(S->trick[sl.seat], cwid, chei, 5); drawCardTex(tx_, cwid, chei, std::round(sl.cx * 100) / 100, sl.cy, sl.rot); }
        else drawCardTex(backTex(cwid, chei), cwid, chei, sl.cx, sl.cy, sl.rot);
    }
    { TextStyle ts = TS(8.8f, false, 8.8f * .14f); const std::string label = t("trickArea"); textCenter(label, ts, acx, acy - lh(label, ts) / 2.f, C(g_pal.cream, .22f)); }
    if (S->tenFlash > 0.001f)  // #47: gold flash on a captured ten
        drawGlow(acx - 180, acy - 130, 360, 260, C(0xF5C542, S->tenFlash * .9f));

    // Phones (Android) draw gameplay text, name tags and HUD buttons modalScale times larger.
    const float ms = std::max(1.f, modalScale);
    // zones
    auto seatLabel = [&](int s) { return S->names[s].empty() ? std::string(s == 0 ? t("you") : s == 1 ? t("p1") : s == 2 ? t("p2") : t("p3")) : S->names[s]; };
    static const char* DIR[] = { "South", "West", "North", "East" };
    TextStyle zl = TS(14.f * ms, false, 14.f * ms * .1f);
    auto zoneLabel = [&](int s) { return upper(seatLabel(s) + " (" + DIR[s] + ")"); };
    auto zcol = [&](int s) {
        const bool act = S->turn == s && S->phase == "playing";
        return (s == 0 || act) ? C(g_pal.cyan, act ? breath : 1.f)
                              : C(g_pal.cream, .66f);
    };
    auto glow = [&](int s, float cx, float cy, float w, float h) {
        if (!(S->phase == "playing" && S->turn == s && (s != 0 || !S->busy) && S->connected)) return;
        drawGlow(cx - w / 2.f, cy - h / 2.f, w, h,
                 C(g_pal.cyan, .55f + .45f * pulse));  // #47: shader halo + pulse
    };
    // The live client supplies opponent hands as poses, so derive the halo
    // bounds from those same coordinates. This also keeps the cue under the
    // hand while cards are animating; the formulas are a fallback for px demos.
    auto glowPoseHand = [&](int s) {
        const std::string prefix = "back:" + std::to_string(s) + ":";
        float left = 0.f, top = 0.f, right = 0.f, bottom = 0.f;
        bool found = false;
        for (const auto& pose : S->poses) {
            if (!pose.faceDown || pose.id.compare(0, prefix.size(), prefix) != 0) continue;
            const float angle = pose.rotation * 3.14159265f / 180.f;
            const float c = std::fabs(std::cos(angle)), sn = std::fabs(std::sin(angle));
            const float w = c * pose.w + sn * pose.h, h = sn * pose.w + c * pose.h;
            const float l = pose.x - w / 2.f, t = pose.y - h / 2.f;
            const float r = pose.x + w / 2.f, b = pose.y + h / 2.f;
            if (!found) { left = l; top = t; right = r; bottom = b; found = true; }
            else { left = std::min(left, l); top = std::min(top, t);
                   right = std::max(right, r); bottom = std::max(bottom, b); }
        }
        if (found) glow(s, (left + right) / 2.f, (top + bottom) / 2.f,
                        right - left + 64.f, bottom - top + 64.f);
        return found;
    };
    for (int s : {1, 2, 3}) {
        if (!S->poses.empty() && glowPoseHand(s)) continue;
        if (s == 2) {
            int n = S->counts[2];
            float lt = iy + ih * .045f, pw_ = n * 13.4375f + std::max(0, n - 1) * 3.f;
            glow(2, W / 2.f, lt + 10.f, pw_ + 30.f, 46.f);
        } else {
            int n = S->counts[s];
            float ph_ = n * 7.f + std::max(0, n - 1) * 1.f, pw_ = 26.875f;
            std::string lab = zoneLabel(s);
            float lw = textWidth(lab, zl), lhh = (float)lh("A", zl);
            float zh = std::max(lw, ph_), zw = lhh + 7 + pw_, zt = iy + ih * .5f - zh / 2;
            float zx = s == 1 ? ix + iw * .026f : ix + iw - iw * .026f - zw;
            glow(s, zx + zw / 2.f, zt + zh / 2.f, zw + 20.f, zh + 20.f);
        }
    }
    // north
    if (S->poses.empty()) { int n = S->counts[2]; float lt = iy + ih * .045f, lw = textWidth(zoneLabel(2), zl), lhh = (float)lh("A", zl), pw_ = n * 13.4375f + std::max(0, n - 1) * 3.f;
      textTop(zoneLabel(2), zl, W / 2.f - lw / 2, lt, zcol(2));
      float py = lt + lhh + 7; float x = W / 2.f - pw_ / 2; int ty0 = snap(py), th0 = snap(py + 20.46875f) - ty0;
      beginClip(snap(x), ty0, (int)std::ceil(pw_), th0);
      for (int i = 0; i < n; ++i) { int l = snap(x + i * 16.4375f), r = snap(x + i * 16.4375f + 13.4375f); Texture2D& m = miniTex(false, (float)(r - l), (float)th0); drawScaledTex(m, l - 6, ty0 - 6, (float)(r - l) + 12, (float)th0 + 12); }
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
        const float inv_ = 1.f / tt.scale;   // raster px -> design px
        DrawTexturePro(tt.tex, src, { std::round(baseX), std::round(top), src.width * inv_, src.height * inv_ }, { tt.ox * inv_, tt.oy * inv_ }, 90, c_);
        float py = zt + (zh - ph_) / 2 - .05f; int lx = snap(prvX), mw = snap(prvX + pw_) - lx; Texture2D& m = miniTex(true, (float)mw, 7.f);   // -.05 above: text-width noise must not tip a .5 rounding
        beginClip(lx, snap(py), (int)std::ceil(pw_), (int)std::ceil(ph_));
        for (int i = 0; i < n; ++i) drawScaledTex(m, lx - 6, snap(py + i * 8.f) - 6, (float)mw + 12, 7.f + 12);
        EndScissorMode();
    }
    // south zone + fan
    {
        std::string lab = zoneLabel(0); float lw = textWidth(lab, zl), lhh = (float)lh("A", zl), fanH = hch + 46, fanW = std::min(iw * .72f, 800.f);
        float zb = iy + ih - ih * .02f, fanBottom = zb;
        // Centred in the gap between the South trick card (bottom edge y = 522) and the top of
        // the hand fan (y ~ 552), so a played card never covers the label.
        float lt = 522.f + (30.f - lhh) / 2.f;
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
                drawCardTex(tx_, hcw, hch, c.x, c.y, base[i].ang, dim ? C(0x9C9C9C) : WHITE);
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
            if (pose.faceDown) { drawCardTex(backTex(pose.w, pose.h), pose.w, pose.h, cx, cy, pose.rotation, WHITE, pose.flipScale, pose.scale); continue; }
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
            }
            Texture2D& tx_ = cardTex(card, pose.w, pose.h, variant, dim);
            // Phase 8: the trick winner gets a gold halo, a small pop and a thin
            // gold outline while the sweep is pending. Same texture, drawn larger,
            // so no per-frame re-rasterisation; rotation-aware like the card.
            const float hl = (!S->highlightId.empty() && pose.id == S->highlightId)
                                 ? clampf(S->highlightGlow, 0.f, 1.f) : 0.f;
            if (hl > 0.001f) {
                const bool sideways = std::abs(std::fmod(pose.rotation, 180.f)) > 45.f && std::abs(std::fmod(pose.rotation, 180.f)) < 135.f;
                const float bw = sideways ? pose.h : pose.w, bh = sideways ? pose.w : pose.h;
                drawGlow(cx - bw / 2 - 22, cy - bh / 2 - 22, bw + 44, bh + 44, C(0xF5C542, hl * .85f));
            }
            const float pop = 1.f + .08f * hl;
            drawCardTex(tx_, pose.w, pose.h, cx, cy, pose.rotation,
                        dim ? C(0x9C9C9C) : WHITE, pose.flipScale, pose.scale * pop);  // #47 flip + deal scale
            if (hl > 0.001f) {
                const float r = pose.rotation * 3.14159265f / 180.f, co = std::cos(r), si = std::sin(r);
                const float hw = pose.w * pop / 2 + 2, hh = pose.h * pop / 2 + 2;
                const Vector2 k[4] = { { -hw, -hh }, { hw, -hh }, { hw, hh }, { -hw, hh } };
                Vector2 q[4];
                for (int i = 0; i < 4; ++i) q[i] = { cx + k[i].x * co - k[i].y * si, cy + k[i].x * si + k[i].y * co };
                for (int i = 0; i < 4; ++i) DrawLineEx(q[i], q[(i + 1) % 4], 2.f, C(0xF5C542, hl));
            }
        }
    }
    drawParticles(false);  // #47: sweep dust and ten sparks over the table (confetti: see overlays())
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
    // Player name tags — all outside the felt: North in the strip above it (right of the North
    // hand), West / East in the side margins above their hands, You in the strip below it.
    // 15 px on desktop, modalScale times that on phones. Long names are shortened (the team
    // stays) so a tag never outgrows the space it has.
    TextStyle cs = TS(15.f * ms, false, 15.f * ms * .04f);
    {
        const float tagH = lh("Ag", cs) + 8 * ms;
        const float marginW = std::max(0.f, tx - bg.x);              // free width beside the felt
        const float tableBottom = ty + th;
        const float topY = std::max(2.f, (ty - tagH) / 2.f);          // centred in the strip above the felt
        const float botY = std::min(tableBottom + std::max(1.f, (H - tableBottom - tagH) / 2.f), H - tagH - 1.f);   // ...and below it
        const float sideY = 256.f - tagH;                             // above the West / East hands (they start at y ~ 268)
        auto tag = [&](int seat, bool rightAligned, float ax, float y, float maxW) {
            const std::string suffix = " · T" + std::to_string(seat % 2);
            std::string txt = seatLabel(seat) + suffix;
            if (textWidth(txt, cs) + 22 * ms > maxW) {
                std::string name = seatLabel(seat);
                while (name.size() > 1) {
                    std::size_t cut = name.size() - 1;
                    while (cut > 0 && (static_cast<unsigned char>(name[cut]) & 0xC0) == 0x80) --cut;   // whole UTF-8 glyph
                    name.erase(cut);
                    txt = name + "…" + suffix;
                    if (textWidth(txt, cs) + 22 * ms <= maxW) break;
                }
            }
            const float w = textWidth(txt, cs) + 22 * ms, x = rightAligned ? ax - w : ax;
            const bool me = seat == 0;
            drawBox("chip" + std::to_string(snap(w)) + "x" + std::to_string(snap(tagH)) + (me ? "m" : "n"), x, y, (float)snap(w), (float)snap(tagH), 12 * ms, rgb(0, .38f), me ? rgb(g_pal.cyan, .35f) : rgb(g_pal.gold, .18f), 1);
            textTop(txt, cs, x + 11 * ms, y + 4 * ms, me ? C(g_pal.cyan) : C(g_pal.cream));
        };
        float northHandRight = W / 2.f +
            (S->counts[2] * 13.4375f + std::max(0, S->counts[2] - 1) * 3.f) / 2.f;
        const std::string northBackPrefix = "back:2:";
        bool foundNorthPose = false;
        float posedNorthRight = 0.f;
        for (const auto& pose : S->poses) {
            if (!pose.faceDown || pose.id.compare(0, northBackPrefix.size(), northBackPrefix) != 0) continue;
            const float angle = pose.rotation * 3.14159265f / 180.f;
            const float cardW = std::fabs(std::cos(angle)) * pose.w + std::fabs(std::sin(angle)) * pose.h;
            posedNorthRight = foundNorthPose ? std::max(posedNorthRight, pose.x + cardW / 2.f)
                                             : pose.x + cardW / 2.f;
            foundNorthPose = true;
        }
        if (foundNorthPose) northHandRight = posedNorthRight;
        const float northTagX = northHandRight + 10.f * ms;
        tag(2, false, northTagX, topY, std::max(0.f, W - northTagX));  // North: follow its actual hand edge
        tag(1, false, bg.x + 4.f, sideY, marginW + 6.f);                           // West: left margin
        tag(3, true, bg.x + bg.width - 4.f, sideY, marginW + 6.f);                 // East: right margin
        tag(0, true, bg.x + bg.width - 12.f * ms, botY, W);                        // You: bottom-right corner
    }
    // scoreboard — top-left of the felt (where the North name tag used to be). Drawn larger than
    // the original design: 1.25x on desktop, modalScale on phones.
    { const float k = ms > 1.f ? ms : 1.25f;
      TextStyle s1 = TS(11.2f * k, false, 11.2f * k * .12f), s2 = TS(20.8f * k, false, 2.08f * k), s3 = TS(13.12f * k), s4 = TS(10.88f * k);
      std::string a = t("roundLabel") + " " + std::to_string(S->round), b = std::to_string(S->tens[0]) + " " + upper(t("tens")) + " " + std::to_string(S->tens[1]);
      std::string m = t("match") + " " + std::to_string(S->matchWins[0]) + " : " + std::to_string(S->matchWins[1]) + (S->matchTarget ? " · " + t("firstTo") + " " + std::to_string(S->matchTarget) : "");
      std::string d = t("teamVs") + " " + seatLabel(S->dealer);
      float cw_ = std::max({ textWidth(a, s1), textWidth(b, s2), textWidth(m, s3), textWidth(d, s4) }), w = std::max(190.f * k, cw_ + 30 * k);
      float h = (2 + 20 + 4 + 2 + 4 + 34) * k + lh(a, s1) + lh(b, s2) + lh(m, s3) + lh(d, s4), x = ix + iw * .03f, y = iy + ih * .04f;   // + tens slots + match pips
      drawBox("sb" + std::to_string(snap(w)) + "x" + std::to_string(snap(h)), x, y, (float)snap(w), (float)snap(h), 10 * k, rgb(0, .4f), rgb(g_pal.gold, .4f), 1);
      float cy = y + 11 * k; textCenter(a, s1, x + w / 2, cy, C(0xE8C98A)); cy += lh(a, s1) + 4 * k; textCenter(b, s2, x + w / 2, cy, C(g_pal.cream)); cy += lh(b, s2) + 2 * k;
      textCenter(m, s3, x + w / 2, cy, C(g_pal.cyan)); cy += lh(m, s3) + 4 * k; textCenter(d, s4, x + w / 2, cy, C(0xC4A882));
      // Four ten slots: only per-team counts are public, so captured tens fill left-to-right
      // in team colour (cyan = your team, gold = opponents) instead of claiming a suit.
      const float slotW = 17.f * k, slotH = 23.f * k, slotGap = 6.f * k, rowW = 4 * slotW + 3 * slotGap;
      const float sy = cy + lh(d, s4) + 6 * k;
      TextStyle tenTs = TS(9.f * k, true);
      for (int i = 0; i < 4; ++i) {
          const bool mine = i < S->tens[0], theirs = !mine && i < S->tens[0] + S->tens[1];
          const int st = mine ? 1 : theirs ? 2 : 0;
          const float sx = x + (w - rowW) / 2.f + i * (slotW + slotGap);
          drawBox("tenslot" + std::to_string(st) + "_" + std::to_string(snap(slotW)),
                  sx, sy, slotW, slotH, 4 * k, rgb(0, mine ? .48f : theirs ? .44f : .28f),
                  st == 1 ? rgb(g_pal.cyan, .9f) : st == 2 ? rgb(g_pal.gold, .9f) : rgb(g_pal.cream, .24f), 1);
          textTop("10", tenTs, sx + (slotW - textWidth("10", tenTs)) / 2.f, sy + 6 * k,
                  st == 1 ? C(g_pal.cyan) : st == 2 ? C(g_pal.gold) : C(g_pal.cream, .3f));
      }
      // Round-win pips (cyan = your team, gold = opponents).
      const int maxPips = S->matchTarget > 0 ? std::min(S->matchTarget, 5) : 3;
      const float py2 = sy + slotH + 8 * k, pgap = 10.f * k;
      for (int i = 0; i < maxPips; ++i) {
          const float lx = x + w * .5f - 14.f * k - (maxPips - 1 - i) * pgap, rx = x + w * .5f + 14.f * k + i * pgap;
          DrawCircle(lx, py2, 4.f * k, i < S->matchWins[0] ? C(g_pal.cyan) : C(g_pal.cream, .16f));
          DrawCircle(rx, py2, 4.f * k, i < S->matchWins[1] ? C(g_pal.gold) : C(g_pal.cream, .16f));
      } }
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
    // leave / game-log / hint buttons — all outside the felt, in the strip above it:
    // Leave and LOG in the top-left corner, Hint in the top-right corner. (The North hand
    // fan sits in the middle of the strip, the TRUMP badge is inside the felt.) Phones draw
    // them modalScale times larger; the corners follow the real screen edges (bg), so they
    // also sit in the corners on wide phones.
    TextStyle bs2 = TS(16.f * ms, false, 16.f * ms * .06f);   // 16 px on desktop, modalScale times that on phones
    const char* ids[3] = { "btn-leave", "btn-log", "btn-hint" };
    const std::string labels[3] = { t("leave"), t("log"), t("hint") };
    const float cornerPad = 12.f * ms, btnGap = 8.f * ms;
    float leftX = std::max(bg.x, g_safe.x) + cornerPad;   // #22: clear of a side notch
    for (int k = 0; k < 3; ++k) {
        std::string lab = labels[k];
        float w = textWidth(lab, bs2) + 36 * ms, h = lh(lab, bs2) + 12 * ms;
        float x, y = std::max(4.f, (ty - h) / 2.f);   // centred in the strip above the table
        if (k == 2) x = std::min(bg.x + bg.width, g_safe.x + g_safe.width) - cornerPad - w;
        else { x = leftX; leftX += w + btnGap; }
        bool en = k != 2 || (S->phase == "playing" && S->turn == 0 && !S->busy && S->connected);
        Rectangle r{ (float)snap(x), (float)snap(y), (float)(snap(x + w) - snap(x)), (float)(snap(y + h) - snap(y)) }; bool hov = en && CheckCollisionPointRec(M, r);
        drawBox(std::string("lh") + (hov ? "h" : "n") + std::to_string((int)r.width) + "x" + std::to_string((int)r.height), r.x, r.y, r.width, r.height, 8 * ms, rgb(0, hov ? .58f : .34f), hov ? rgb(g_pal.gold) : rgb(g_pal.gold, .45f), 1, en ? WHITE : C(0xFFFFFF, .35f));
        textTop(lab, bs2, x + 18 * ms, y + 6 * ms, en ? C(g_pal.cream) : C(g_pal.cream, .35f)); hits.push_back({ ids[k], r, -1, en });
    }
}

// ───────────────────────────── MODALS ─────────────────────────────
namespace {
Rectangle modalBox(int W, int H, float contentW, float contentH, float minW, float m = 1.f) {
    float w = std::max(minW, contentW + 72 * m), h = contentH + 56 * m; float x = (W - w) / 2.f, y = (H - h) / 2.f;
    return { (float)snap(x), (float)snap(y), (float)(snap(x + w) - snap(x)), (float)(snap(y + h) - snap(y)) };
}
void drawModalBox(Rectangle r) {
    Texture2D& tx = cached("mbox" + std::to_string((int)r.width) + "x" + std::to_string((int)r.height) + "_" + rasterKey(), [&] {
        const float s = panelScale(); Canvas c((int)std::lround((r.width + 200) * s), (int)std::lround((r.height + 240) * s));
        float x = 100 * s, y = 80 * s, w = r.width * s, h = r.height * s, rad = 12 * s;
        shadowRR(c, x, y, w, h, rad, 0, 20 * s, 60 * s, 0, rgb(0, .65f), false, x, y, w, h, rad);
        fillRR(c, x, y, w, h, rad, solid(rgb(g_pal.panel)));
        shadowRR(c, x, y, w, h, rad, 0, 1 * s, 0, 0, rgb(g_pal.highlight, .1f), true, x + 2 * s, y + 2 * s, w - 4 * s, h - 4 * s, rad - 2 * s);
        ringRR(c, x, y, w, h, rad, 2 * s, rgb(g_pal.border)); return c; });
    drawScaledTex(tx, r.x - 100, r.y - 80, r.width + 200, r.height + 240);
}
}

void Ui::modalTrump() {
    DrawRectangleRec(bg, C(0, .12f));
    const float m = std::max(1.f, modalScale);
    TextStyle h3 = TS(20 * m, true, 2.f * m), ps = TS(16 * m); std::string title = t("pickTrump"), body = t("pickTrumpBody");
    int n = (int)S->hand.size(); float cw = 60 * m, ch = cw * 1.42f, cgap = 8 * m, handW = n * cw + std::max(0, n - 1) * cgap, bsz = 64 * m, bgap = 16 * m, btnRow = 4 * bsz + 3 * bgap;
    float contentW = std::max({ textWidth(title, h3), textWidth(body, ps), handW, btnRow });
    float contentH = lh(title, h3) + 10 * m + lh(body, ps) + 16 * m + ch + 18 * m + bsz;
    Rectangle r = modalBox(W, H, contentW, contentH, std::min(420.f, W * .9f) * m, m); drawModalBox(r);
    float cx = r.x + r.width / 2, y = r.y + 2 * m + 26 * m;
    textCenter(title, h3, cx, y, C(0xE8C98A)); y += lh(title, h3) + 10 * m; textCenter(body, ps, cx, y, C(g_pal.cream, .82f)); y += lh(body, ps) + 16 * m;
    float x = cx - handW / 2; for (int i = 0; i < n; ++i) { Texture2D& tx_ = cardTex(S->hand[i], cw, ch, 4); drawCardTex(tx_, cw, ch, x + cw / 2 + i * (cw + cgap), y + ch / 2, 0); }
    y += ch + 18 * m; x = cx - btnRow / 2; const char suits[4] = { 'S', 'H', 'D', 'C' };
    for (int i = 0; i < 4; ++i) {
        bool held = false; for (auto& c : S->hand) held |= c.suit == suits[i]; bool en = !(S->mustHoldTrump && !held);
        Rectangle br{ (float)snap(x + i * (bsz + bgap)), (float)snap(y), bsz, bsz }; bool hov = en && CheckCollisionPointRec(M, br), act = hov && Down;
        Texture2D& tx_ = cached(std::string("tbtn") + (act ? "a" : "n"), [&] { Canvas c(80, 80); float o = 8;
            shadowRR(c, o, o, 64, 64, 12, act ? 1.f : 4.f, act ? 1.f : 5.f, 0, 0, rgb(0, .35f), false, o, o, 64, 64, 12);
            fillRR(c, o, o, 64, 64, 12, linearGradient(145, 60, 60, { { rgb(0xFDF6E3), 0 }, { rgb(0xE8D9B0), 1 } }), 2, 2); ringRR(c, o, o, 64, 64, 12, 2, rgb(g_pal.border)); return c; });
        float off = act ? 2.f * m : 0.f;
        DrawTexturePro(tx_, {0, 0, (float)tx_.width, (float)tx_.height},
                       {br.x - 8 * m + off, br.y - 8 * m + off, 80 * m, 80 * m}, {0, 0}, 0, en ? WHITE : C(0xFFFFFF, .3f));
        TextStyle gs = TS(32 * m); std::string g = suitGlyph(suits[i]); float gw = textWidth(g, gs);
        float base = std::round(br.y + 2 * m + (60 * m - lh(g, gs)) / 2.f + lineAsc(g, gs));
        drawTextAt(g, gs, br.x + off + (bsz - gw) / 2, base + off, (isRed(suits[i]) ? C(0xC0392B) : C(0x1A1A1A, 1)));
        hits.push_back({ "trump-btn", br, i, en });
    }
}
void Ui::modalConfirm() {
    DrawRectangleRec(bg, C(0, .58f));
    const float m = std::max(1.f, modalScale);   // desktop sizes times m
    TextStyle h3 = TS(20 * m, true, 2.f * m), ps = TS(16 * m), bs = TS(16 * m, false, 1.28f * m);
    std::string title = t("leaveTitle"), body = t("leaveBody"), a = t("yes"), b = t("no");
    float bh = (2 + 20) * m + lh(a, bs), wa = textWidth(a, bs) + 56 * m, wb = textWidth(b, bs) + 56 * m, bgap = 14 * m, row = wa + wb + bgap;
    float contentW = std::max({ textWidth(title, h3), textWidth(body, ps), row }), contentH = lh(title, h3) + 10 * m + lh(body, ps) + 20 * m + bh;
    Rectangle r = modalBox(W, H, contentW, contentH, std::min(360.f, W * .8f) * m, m); drawModalBox(r);
    float cx = r.x + r.width / 2, y = r.y + 28 * m;
    textCenter(title, h3, cx, y, C(0xE8C98A)); y += lh(title, h3) + 10 * m; textCenter(body, ps, cx, y, C(g_pal.cream, .82f)); y += lh(body, ps) + 20 * m;
    woodButton("btn-leave-yes", hits, cx - row / 2, y, wa, bh, a, bs, M, Down); woodButton("btn-leave-no", hits, cx - row / 2 + wa + bgap, y, wb, bh, b, bs, M, Down);
}
void Ui::modalResume() {
    DrawRectangleRec(bg, C(0, .58f));
    const float m = std::max(1.f, modalScale);   // desktop sizes times m
    TextStyle h3 = TS(20 * m, true, 2.f * m), ps = TS(16 * m), bs = TS(16 * m, false, 1.28f * m);
    std::string title = t("resumeTitle"), body = t("resumeBody");
    std::string a = t("resumeContinue"), b = t("resumeNew"), c = t("cancel");
    float bh = (2 + 20) * m + lh(a, bs), bgap = 10 * m;
    float bw = std::max({ textWidth(a, bs), textWidth(b, bs), textWidth(c, bs) }) + 56 * m;   // three equal-width stacked buttons
    float contentW = std::max({ textWidth(title, h3), textWidth(body, ps), bw });
    float contentH = lh(title, h3) + 10 * m + lh(body, ps) + 20 * m + 3 * bh + 2 * bgap;
    Rectangle r = modalBox(W, H, contentW, contentH, std::min(360.f, W * .8f) * m, m); drawModalBox(r);
    float cx = r.x + r.width / 2, y = r.y + 28 * m;
    textCenter(title, h3, cx, y, C(0xE8C98A)); y += lh(title, h3) + 10 * m; textCenter(body, ps, cx, y, C(g_pal.cream, .82f)); y += lh(body, ps) + 20 * m;
    goldButton("btn-resume-continue", hits, cx - bw / 2, y, bw, bh, a, bs, M, Down); y += bh + bgap;
    woodButton("btn-resume-new", hits, cx - bw / 2, y, bw, bh, b, bs, M, Down); y += bh + bgap;
    woodButton("btn-resume-cancel", hits, cx - bw / 2, y, bw, bh, c, bs, M, Down);
}

// First-run / on-demand tutorial. One step per page: an illustration (the same
// plates as How To Play), a title, a short wrapped body, progress dots and
// Skip / Back / Next buttons. All text comes from the i18n table (tutT<n> /
// tutB<n>), so it is bilingual like the rest of the UI.
void Ui::modalTutorial() {
    DrawRectangleRec(bg, C(0, .58f));
    const float m = std::max(1.f, modalScale);
    const int n = kTutorialSteps;
    const int step = std::clamp(S->tutorialStep, 0, n - 1);
    static const int kArt[kTutorialSteps] = { 1, 0, 2, 6, 3, 4, 5 };
    TextStyle h3 = TS(21 * m, true, 2.f * m), ps = TS(16 * m), bs = TS(16 * m, false, 1.28f * m);
    const std::string title = t("tutT" + std::to_string(step)), body = t("tutB" + std::to_string(step));
    const bool first = step == 0, last = step == n - 1;
    const std::string lSkip = t("tutSkip"), lBack = t("back"), lNext = t("tutNext"),
                      lEnd = t(S->tutorialStartsGame ? "tutStart" : "tutDone");
    const float bodyW = std::min(440.f * m, W * .78f);
    const std::vector<std::string> lines = wrapLines(body, ps, bodyW);
    const float lineH = lh("Ag", ps) + 4 * m;
    const float artW = 190 * m, artH = 112 * m, dot = 5 * m, dotGap = 16 * m;
    const float bh = (2 + 20) * m + lh(lNext, bs), bgap = 10 * m;
    float bw = std::max({ textWidth(lSkip, bs), textWidth(lBack, bs), textWidth(lNext, bs), textWidth(lEnd, bs) }) + 40 * m;
    const int nb = first ? 2 : (last ? 2 : 3);                          // first: Skip Next; middle: Skip Back Next; last: Back + final
    const float rowW = nb * bw + (nb - 1) * bgap;
    const float contentW = std::max({ bodyW, rowW, artW });
    const float contentH = artH + 14 * m + lh(title, h3) + 10 * m + lines.size() * lineH + 14 * m + dot * 2 + 18 * m + bh;
    Rectangle r = modalBox(W, H, contentW, contentH, std::min(420.f, W * .8f) * m, m); drawModalBox(r);
    const float cx = r.x + r.width / 2;
    float y = r.y + 28 * m;
    howToArt(kArt[step], cx - artW / 2, y, artW, artH); y += artH + 14 * m;
    textCenter(title, h3, cx, y, C(0xE8C98A)); y += lh(title, h3) + 10 * m;
    for (const std::string& line : lines) { textCenter(line, ps, cx, y, C(g_pal.cream, .88f)); y += lineH; }
    y += 14 * m;
    const float dx0 = cx - (n - 1) * dotGap / 2.f;                      // progress dots; current one is a bigger gold dot
    for (int i = 0; i < n; ++i)
        DrawCircleV({ dx0 + i * dotGap, y + dot }, i == step ? dot : dot * .7f, i == step ? C(g_pal.gold) : C(g_pal.gold, .3f));
    y += dot * 2 + 18 * m;
    float bx = cx - rowW / 2;
    if (!last) { woodButton("btn-tut-skip", hits, bx, y, bw, bh, lSkip, bs, M, Down); bx += bw + bgap; }
    if (!first) { woodButton("btn-tut-back", hits, bx, y, bw, bh, lBack, bs, M, Down); bx += bw + bgap; }
    goldButton("btn-tut-next", hits, bx, y, bw, bh, last ? lEnd : lNext, bs, M, Down);
}
void Ui::modalRound() {
    DrawRectangleRec(bg, C(0, .58f));
    const float m = std::max(1.f, modalScale);   // desktop sizes times m
    TextStyle h3 = TS(20 * m, true, 2.f * m), ls = TS(15.2f * m), bs = TS(16 * m, false, 1.28f * m);
    std::string title = S->ro.tie ? t("tie") : S->ro.mine ? t("yourTeamWins") : t("opponentsWin");
    std::vector<std::string> lines;
    if (S->ro.tie) lines.push_back(t("sameDealer"));
    else { lines.push_back(g_ne ? t("tens") + " — " + t("you") + " " + std::to_string(S->ro.tens[0]) + " : " + std::to_string(S->ro.tens[1]) + " " + t("opponents")
                              : "Tens — Your team " + std::to_string(S->ro.tens[0]) + " : " + std::to_string(S->ro.tens[1]) + " Opponents");
        if (S->ro.cardCount) lines.push_back(g_ne ? t("cardsWon") + " — " + t("you") + " " + std::to_string(S->ro.cards[0]) + " : " + std::to_string(S->ro.cards[1]) + " " + t("opponents")
                                                   : "Cards won — Your team " + std::to_string(S->ro.cards[0]) + " : " + std::to_string(S->ro.cards[1]) + " Opponents");
        if (S->ro.sweep) lines.push_back(t("sweep")); }
    std::string a = t("nextRound"), b = t("home"); float bh = (2 + 20) * m + lh(a, bs), wa = textWidth(a, bs) + 56 * m, wb = textWidth(b, bs) + 56 * m, bgap = 14 * m, row = wa + wb + bgap;
    float liH = 12 * m + lh("A", ls) + 1, listH = lines.size() * liH - 1, listW = 0; for (auto& l : lines) listW = std::max(listW, textWidth(l, ls) + 8 * m);
    float contentW = std::max({ textWidth(title, h3), listW, row }), contentH = lh(title, h3) + 14 * m + listH + 20 * m + bh;   // h3 margin-bottom (10) collapses into ul margin-top (14)
    Rectangle r = modalBox(W, H, contentW, contentH, std::min(360.f, W * .8f) * m, m); drawModalBox(r);
    float cx = r.x + r.width / 2, y = r.y + 28 * m, lx = r.x + 2 + 34 * m;
    textCenter(title, h3, cx, y, S->ro.tie ? C(0xE8C98A) : S->ro.mine ? C(g_pal.cyan) : C(0xE8C98A)); y += lh(title, h3) + 14 * m;
    float inner = r.width - 72 * m;
    for (size_t i = 0; i < lines.size(); ++i) { textTop(lines[i], ls, lx + 4 * m, y + 6 * m, C(0xE8C98A)); if (i + 1 < lines.size()) drawDashRow(lx, y + 6 * m + lh("A", ls) + 6 * m, inner, rgb(g_pal.border, .4f)); y += liH; }
    y += 20 * m - 1; woodButton("btn-again", hits, cx - row / 2, y, wa, bh, a, bs, M, Down); woodButton("btn-home", hits, cx - row / 2 + wa + bgap, y, wb, bh, b, bs, M, Down);
}
void Ui::modalMatch() {
    DrawRectangleRec(bg, C(0, .58f));
    const float m = std::max(1.f, modalScale);   // desktop sizes times m
    TextStyle h3 = TS(20 * m, true, 2.f * m), ps = TS(16 * m), bs = TS(16 * m, false, 1.28f * m);
    std::string title = S->matchOverMine ? t("youWonMatch") : t("opponentsWonMatch");
    std::string body = g_ne ? t("matchOver") : "Rounds won — You " + std::to_string(S->matchWins[0]) + " : " + std::to_string(S->matchWins[1]) + " Opponents · first to " + std::to_string(S->matchTarget);
    std::string a = t("newMatch"), b = t("home"); float bh = (2 + 20) * m + lh(a, bs), wa = textWidth(a, bs) + 56 * m, wb = textWidth(b, bs) + 56 * m, bgap = 14 * m, row = wa + wb + bgap;
    float contentW = std::max({ textWidth(title, h3), textWidth(body, ps), row }), contentH = lh(title, h3) + 10 * m + lh(body, ps) + 20 * m + bh;
    Rectangle r = modalBox(W, H, contentW, contentH, std::min(360.f, W * .8f) * m, m); drawModalBox(r);
    float cx = r.x + r.width / 2, y = r.y + 28 * m;
    textCenter(title, h3, cx, y, S->matchOverMine ? C(g_pal.cyan) : C(0xE8C98A)); y += lh(title, h3) + 10 * m; textCenter(body, ps, cx, y, C(g_pal.cream, .82f)); y += lh(body, ps) + 20 * m;
    woodButton("btn-newmatch", hits, cx - row / 2, y, wa, bh, a, bs, M, Down); woodButton("btn-match-home", hits, cx - row / 2 + wa + bgap, y, wb, bh, b, bs, M, Down);
}

// #19: scrollable in-game log, built from public host events only.
void Ui::modalLog() {
    DrawRectangleRec(bg, C(0, .58f));
    const float m = std::max(1.f, modalScale);   // desktop sizes times m
    TextStyle h3 = TS(20 * m, true, 2.f * m), ls = TS(clampf(W * .0125f, 11.f, 14.f) * m), bs = TS(16 * m, false, 1.28f * m);
    const std::string title = t("gameLog");
    const float lineH = lh("Ag", ls) + 10 * m;
    const float listH = std::floor(clampf(H * .5f, 180, 360) / lineH) * lineH;   // whole rows only: no half-cut line at the bottom
    const int n = static_cast<int>(S->log.size());
    const std::string closeLab = t("close");
    const float contentH = lh(title, h3) + 14 * m + listH + 16 * m + (2 + 20) * m + lh(closeLab, bs);
    Rectangle r = modalBox(W, H, std::min(720.f, W * .88f) * m, contentH, std::min(460.f, W * .9f) * m, m);
    drawModalBox(r);
    float cx = r.x + r.width / 2.f, y = r.y + 26 * m;
    textCenter(title, h3, cx, y, C(0xE8C98A)); y += lh(title, h3) + 14 * m;
    const float lx = r.x + 36 * m, lw = r.width - 72 * m;
    const float maxScroll = std::max(0.f, n * lineH - listH);
    logScrollMax = maxScroll;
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
    beginClip(snap(lx), snap(y), snap(lw), snap(listH));
    if (n == 0) textCenter(t("logEmpty"), ls, cx, y + 10 * m, C(g_pal.cream, .6f));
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
        if (e.kind == 2 || e.kind == 3) {   // trick / round summaries get a tinted band
            DrawRectangleRec({ lx, ly + 1 * m, lw, lineH - 3 * m }, C(g_pal.gold, e.kind == 3 ? .16f : .07f));
            DrawRectangleRec({ lx, ly + 1 * m, 3 * m, lineH - 3 * m }, C(g_pal.gold, e.kind == 3 ? .95f : .6f));
        } else {                            // plays: a dot in the team colour
            DrawCircle(snap(lx + 8 * m), snap(ly + lineH / 2 - 1 * m), 3.f * m, col);
        }
        textTop(text, ls, lx + 20 * m, ly + 4 * m, col);
        drawDashRow(lx, ly + lineH - 4 * m, lw, rgb(g_pal.border, .3f));
    }
    EndScissorMode();
    if (maxScroll > 0.f) {   // soft fades where rows are clipped, plus a scrollbar
        const Color solid_ = C(g_pal.panel), clear_ = C(g_pal.panel, 0.f);
        if (scroll > 1.f) DrawRectangleGradientV(snap(lx), snap(y), snap(lw), 18 * m, solid_, clear_);
        if (scroll < maxScroll - 1.f) DrawRectangleGradientV(snap(lx), snap(y + listH - 18 * m), snap(lw), 18 * m, clear_, solid_);
        const float tx_ = lx + lw + 12.f * m, thumbH = std::max(28.f, listH * listH / (n * lineH));
        DrawRectangleRounded({ tx_, y, 4.f * m, listH }, 1.f, 4, C(g_pal.cream, .10f));
        DrawRectangleRounded({ tx_, y + (listH - thumbH) * (scroll / maxScroll), 4.f * m, thumbH }, 1.f, 4, C(g_pal.gold, .75f));
    }
    y += listH + 16 * m;
    float bw = textWidth(closeLab, bs) + (56 + 4) * m;
    woodButton("btn-log-close", hits, cx - bw / 2.f, y, bw, (2 + 20) * m + lh(closeLab, bs),
               closeLab, bs, M, Down);
}

void setAssetDir(const std::string& d) { g_assetDir = d; }
std::string assetPath(const std::string& relative) {
    return (g_assetDir.empty() ? std::string() : g_assetDir + "/") + relative;
}
Texture2D* logoTexture() { return logoTex(); }
Texture2D* brandTexture() { return brandTex(); }
void Ui::scene() {
    if (S->scene == "join") join();
    else if (S->scene == "home" || S->scene == "multi") home(); else if (S->scene == "lobby") lobby();
    else if (S->scene == "settings") settings(); else if (S->scene == "stats") stats();
    else if (S->scene == "howto") howTo(); else if (S->scene == "host") hostScreen(); else gameplay();
}
void Ui::overlays() {
    if (S->scene == "home" && S->resumeModal) modalResume();
    if ((S->scene == "home" || S->scene == "howto") && S->tutorialModal) modalTutorial();
    if (S->scene == "gameplay") {
        if (S->trumpModal) modalTrump(); if (S->leaveModal) modalConfirm(); if (S->roundOverModal) modalRound(); if (S->matchOverModal) modalMatch();
        if (S->logOpen) modalLog();
        drawParticles(true);  // Phase 8: win confetti above the round/match dialogs, never blurred under them
    }
    transitionLayer();  // plain black fade; reaches full opacity before the scene swap
    toastLayer(); statusDot();
}
void Ui::draw(const UiState& s, Vector2 mouse, bool mouseDown) {
    S = &s; M = mouse; Down = mouseDown; g_ne = s.nepali; g_safe = safe; hits.clear(); scene(); overlays();
}
void Ui::releaseGpu() {
    // Reset every handle after unloading so a second call (or the destructor
    // running after CloseWindow) is a no-op instead of calling into a dead GL context.
    if (ready) { UnloadRenderTexture(rtA); UnloadRenderTexture(rtB); UnloadShader(blur); }
    ready = false; rtA = {}; rtB = {}; blur = {};
    if (glow.id != 0) UnloadShader(glow);     // #47
    glow = {};
    if (shadow.id != 0) UnloadShader(shadow);
    shadow = {};
}
Ui::~Ui() { releaseGpu(); }
void Ui::render(RenderTexture2D target, const UiState& s, Vector2 mouse, bool mouseDown) {
    S = &s; M = mouse; Down = mouseDown; g_ne = s.nepali; g_safe = safe; hits.clear();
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
