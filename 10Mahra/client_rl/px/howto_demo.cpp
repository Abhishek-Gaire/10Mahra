// Renders the #9 how-to scene in both languages to PNG, so the bilingual
// layout (including the #38 shaped-text bridge) can be checked without a
// window or pointer automation. Usage:
//   howto_demo [out-dir] [fonts-dir]
#include <cstdio>
#include <string>

#include "i18n.hpp"
#include "px/px_core.hpp"
#include "px/px_ui.hpp"
#include "px_text_bridge.hpp"

using namespace px;

int main(int argc, char** argv) {
    const std::string out = argc > 1 ? argv[1] : "/tmp/opencode/howto";
    const std::string fonts = argc > 2 ? argv[2] : "client_rl/assets/fonts";
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(1280, 720, "px how-to");
    initFonts(fonts);
    nepali::rl::installPxTextAtlas();

    RenderTexture2D rt = LoadRenderTexture(1280, 720);
    Ui ui;
    UiState s;
    s.scene = "howto";
    s.connected = false;
    const char* names[2] = {"howto_en.png", "howto_ne.png"};
    for (int i = 0; i < 2; ++i) {
        s.nepali = i != 0;
        setTranslator([i](const std::string& key) {
            return nepali::rl::tr(i == 0 ? "English" : "Nepali", key);
        });
        ui.render(rt, s, {-1, -1}, false);
        Image img = LoadImageFromTexture(rt.texture);
        ImageFlipVertical(&img);
        const std::string path = out + "/" + names[i];
        ExportImage(img, path.c_str());
        UnloadImage(img);
        std::printf("wrote %s\n", path.c_str());
    }
    UnloadRenderTexture(rt);
    clearCaches();
    CloseWindow();
    return 0;
}
