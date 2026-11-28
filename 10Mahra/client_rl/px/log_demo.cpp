// Renders the #19 game-log overlay in both languages (plus the empty state)
// so the scroll panel and shaped Devanagari can be checked without a client.
// Usage: log_demo [out-dir] [fonts-dir]
#include <cstdio>
#include <string>

#include "i18n.hpp"
#include "px/px_core.hpp"
#include "px/px_ui.hpp"
#include "px_text_bridge.hpp"

using namespace px;

int main(int argc, char** argv) {
    const std::string out = argc > 1 ? argv[1] : "/tmp/opencode/log";
    const std::string fonts = argc > 2 ? argv[2] : "client_rl/assets/fonts";
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(1280, 720, "px log");
    initFonts(fonts);
    nepali::rl::installPxTextAtlas();

    RenderTexture2D rt = LoadRenderTexture(1280, 720);
    Ui ui;
    struct Case { const char* name; bool nepali; int extra; };
    const Case cases[] = {
        {"log_en.png", false, 0}, {"log_ne.png", true, 0},
        {"log_empty_en.png", false, -1}, {"log_scrolled_en.png", false, 30},
    };
    for (const Case& c : cases) {
        UiState s;
        s.scene = "gameplay";
        s.logOpen = true;
        s.nepali = c.nepali;
        if (c.extra >= 0) {
            s.log = {
                {0, 0, "♠", 1, 0, -1, {0, 0}},
                {1, 3, "D10", 1, 1, -1, {0, 0}},
                {1, 0, "S14", 1, 1, -1, {0, 0}},
                {2, 0, "S14", 1, 1, -1, {0, 0}},
                {3, -1, "", 1, 0, 0, {3, 1}},
            };
            for (int i = 0; i < c.extra; ++i)
                s.log.push_back({1, i % 4, "C7", 1, 2 + i / 4, -1, {0, 0}});
            if (c.extra > 0) s.logScroll = 120.0f;
        }
        setTranslator([&c](const std::string& key) {
            return nepali::rl::tr(c.nepali ? "Nepali" : "English", key);
        });
        ui.render(rt, s, {-1, -1}, false);
        Image img = LoadImageFromTexture(rt.texture);
        ImageFlipVertical(&img);
        const std::string path = out + "/" + c.name;
        ExportImage(img, path.c_str());
        UnloadImage(img);
        std::printf("wrote %s\n", path.c_str());
    }
    UnloadRenderTexture(rt);
    clearCaches();
    CloseWindow();
    return 0;
}
