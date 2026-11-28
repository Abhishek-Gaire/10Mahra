// Renders the #23 lobby in both languages, for the in-process host (empty
// seats stay AI) and for a remote joiner (empty seats can be taken). Usage:
//   lobby_demo [out-dir] [fonts-dir]
#include <cstdio>
#include <string>

#include "i18n.hpp"
#include "px/px_core.hpp"
#include "px/px_ui.hpp"
#include "px_text_bridge.hpp"

using namespace px;

int main(int argc, char** argv) {
    const std::string out = argc > 1 ? argv[1] : "/tmp/opencode/lobby";
    const std::string fonts = argc > 2 ? argv[2] : "client_rl/assets/fonts";
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(1280, 720, "px lobby");
    initFonts(fonts);
    nepali::rl::installPxTextAtlas();

    RenderTexture2D rt = LoadRenderTexture(1280, 720);
    Ui ui;
    struct Case { const char* name; bool nepali; bool local; };
    const Case cases[] = {
        {"lobby_host_en.png", false, true}, {"lobby_host_ne.png", true, true},
        {"lobby_join_en.png", false, false}, {"lobby_join_ne.png", true, false},
    };
    for (const Case& c : cases) {
        UiState s;
        s.scene = "lobby";
        s.connected = true;
        s.nepali = c.nepali;
        s.local = c.local;
        s.mySeat = 0;
        s.seats[0] = true;
        s.seats[1] = c.local ? false : true;  // West has joined in the join view
        s.names[1] = "Hari";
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
