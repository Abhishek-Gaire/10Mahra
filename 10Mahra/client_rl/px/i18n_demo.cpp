// Renders the px home screen in Nepali to PNG, to verify the #38 shaped-text
// bridge without a window or pointer automation.
#include <cstdio>
#include <string>

#include "i18n.hpp"
#include "px/px_core.hpp"
#include "px/px_ui.hpp"
#include "px_text_bridge.hpp"

using namespace px;

int main(int argc, char** argv) {
    const std::string out = argc > 1 ? argv[1] : "/tmp/opencode/px_ne_home.png";
    const std::string fonts = argc > 2 ? argv[2] : "client_rl/assets/fonts";
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(1280, 720, "px i18n");
    initFonts(fonts);
    if (argc > 3 && std::string(argv[3]) == "midnight") {
        px::Palette pal;
        pal.gold = 0xE1C478;
        pal.border = 0x8A7648;
        pal.panel = 0x161E34;
        pal.cream = 0xF0F0F8;
        pal.cyan = 0x82D6FA;
        pal.woodLight = 0x3E3A2A;
        pal.woodDark = 0x141B2E;
        pal.highlight = 0xE1C478;
        pal.buttonText = 0xF0F0F8;
        pal.felt = 0x18264A;
        pal.feltInner = 0x111B37;
        pal.feltInnerDark = 0x0C1428;
        pal.feltDark = 0x0C1630;
        pal.feltMid = 0x080E20;
        pal.feltDeep = 0x050A14;
        px::setPalette(pal);
    }
    setTranslator([](const std::string& key) { return nepali::rl::tr("Nepali", key); });
    nepali::rl::installPxTextAtlas();
    RenderTexture2D rt = LoadRenderTexture(1280, 720);
    Ui ui;
    UiState s;
    s.nepali = true;
    s.scene = "home";
    s.connected = false;
    ui.render(rt, s, {-1, -1}, false);
    Image img = LoadImageFromTexture(rt.texture);
    ImageFlipVertical(&img);
    ExportImage(img, out.c_str());
    UnloadImage(img);
    UnloadRenderTexture(rt);
    clearCaches();
    CloseWindow();
    std::printf("wrote %s\n", out.c_str());
    return 0;
}
