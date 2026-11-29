// Renders the fixed reference states to PNG so they can be diffed against the browser render.
#include "px_core.hpp"
#include "px_ui.hpp"
#include <cstdio>
using namespace px;

static UiCard C_(char s, int r) { return { s, r }; }
int main(int argc, char** argv) {
    std::string out = argc > 1 ? argv[1] : "out";
    std::string fonts = argc > 2 ? argv[2] : "/home/claude/w/fonts";
    SetConfigLevel: SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_HIDDEN); InitWindow(1280, 720, "px"); 
    initFonts(fonts); setAssetDir(argc > 3 ? argv[3] : "assets");
    RenderTexture2D rt = LoadRenderTexture(1280, 720); SetTextureFilter(rt.texture, TEXTURE_FILTER_BILINEAR);
    Ui* uip = new Ui; Ui& ui = *uip;
    std::vector<UiCard> H13 = { C_('S',14),C_('S',13),C_('S',10),C_('S',7),C_('H',12),C_('H',9),C_('D',14),C_('D',11),C_('D',5),C_('C',13),C_('C',8),C_('C',3),C_('C',2) };
    auto shot = [&](const char* name, const UiState& s) {
        ui.render(rt, s, { -1, -1 }, false);
        Image img = LoadImageFromTexture(rt.texture); ImageFlipVertical(&img); std::string p = out + "/" + name + ".png"; ExportImage(img, p.c_str()); UnloadImage(img);
        std::printf("wrote %s\n", p.c_str());
    };
    UiState s; s.connected = false; s.scene = "home"; shot("home", s);
    s.scene = "settings"; shot("settings", s);
    s.scene = "stats"; s.stRounds = 12; s.stWin0 = 7; s.stWin1 = 4; s.stTies = 1; s.stSweeps = 2; s.stMatch0 = 1; s.stMatch1 = 0;
    s.history = { {1,0,3,1,false}, {2,1,1,3,false}, {3,-1,2,2,false}, {4,0,4,0,true} }; shot("stats", s);
    // gameplay (state persists across the later scenes exactly like the page did)
    s = UiState(); s.connected = true; s.scene = "gameplay"; s.phase = "playing"; s.turn = 0; s.trump = 'H'; s.round = 3; s.tens[0] = 1; s.tens[1] = 2; s.matchWins[0] = 1; s.dealer = 3;
    s.hand.assign(H13.begin(), H13.begin() + 9); for (int i = 0; i < 4; ++i) s.counts[i] = 9; s.ledSuit = 0;
    s.trickHas[1] = true; s.trick[1] = C_('D', 12); s.trickHas[2] = true; s.trick[2] = C_('S', 10); s.winnerSeat = 2; s.hintIndex = 6; shot("table", s);
    { UiState f = s; f.ledSuit = 'D'; f.trickHas[2] = false; f.winnerSeat = -1; f.hintIndex = -1; shot("follow", f); }
    UiState t = s; t.phase = "trump"; t.hand.assign(H13.begin(), H13.begin() + 5); for (int i = 0; i < 4; ++i) t.counts[i] = 5; t.trickHas[1] = t.trickHas[2] = false; t.winnerSeat = -1; t.hintIndex = -1; t.trumpModal = true; shot("trump", t);
    UiState r = t; r.trumpModal = false; r.hand.assign(H13.begin(), H13.begin() + 3); for (int i = 0; i < 4; ++i) r.counts[i] = 3; r.roundOverModal = true; r.ro = { false, true, {3,1}, true }; shot("roundover", r);
    UiState l = r; l.roundOverModal = false; l.leaveModal = true; shot("leave", l);
    // #47: one reference frame with particles, a ten flash, a mid-flip card and
    // a partial transition wipe (all shader/quad effects exercised together).
    UiState fx = s;
    fx.fade = 0.35f;
    fx.tenFlash = 0.8f;
    fx.poses.push_back({"S14", 640, 340, 86, 124, 12, false, 0.25f});
    for (int i = 0; i < 12; ++i) {
        FxParticle p;
        p.kind = i % 3 == 0 ? FxKind::Spark : FxKind::Dust;
        p.x = 540 + i * 22; p.y = 300 - (i % 4) * 18;
        p.size = 5 + (i % 3) * 2;
        p.color = i % 3 == 0 ? 0xF5C542 : 0xD4A843;
        p.life = p.maxLife = 1.0f;
        fx.particles.push_back(p);
    }
    shot("fx", fx);
    delete uip; UnloadRenderTexture(rt); clearCaches(); CloseWindow(); return 0;
}
