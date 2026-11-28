// Renders Home with the #12 host card (and the no-LAN state) so the QR panel
// can be checked without a running host. Usage: home_demo [out-dir] [fonts-dir]
#include <cstdio>
#include <string>

#include "i18n.hpp"
#include "px/px_core.hpp"
#include "px/px_ui.hpp"
#include "px_text_bridge.hpp"

using namespace px;

int main(int argc, char** argv) {
    const std::string out = argc > 1 ? argv[1] : "/tmp/opencode/home";
    const std::string fonts = argc > 2 ? argv[2] : "client_rl/assets/fonts";
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(1280, 720, "px home");
    initFonts(fonts);
    nepali::rl::installPxTextAtlas();

    RenderTexture2D rt = LoadRenderTexture(1280, 720);
    Ui ui;
    struct Case { const char* name; bool nepali; bool host; bool hotspot; bool join; };
    const Case cases[] = {
        {"home_host_en.png", false, true, false, false},
        {"home_host_ne.png", true, true, false, false},
        {"home_nolan_en.png", false, false, false, false},
        // #34: AP interface detected vs. the "turn on hotspot" steps.
        {"home_hotspot_on_en.png", false, true, true, false},
        {"home_hotspot_off_ne.png", true, true, false, false},
        // #24: typed join screen (local override, never a host scene).
        {"home_join_en.png", false, true, false, true},
    };
    for (const Case& c : cases) {
        UiState s;
        s.scene = "home";
        s.nepali = c.nepali;
        s.connected = true;
        s.hasHost = c.host;
        s.hostIp = c.host ? "192.168.43.1" : "";
        s.hostUrl = c.host ? "http://192.168.43.1:8080/" : "";
        s.hostTcpPort = 8081;
        s.hotspotActive = c.hotspot;
        s.hotspotIp = c.hotspot ? "192.168.43.1" : "";
        if (c.join) {
            s.scene = "join";  // app maps sceneOverride here via toPxState()
            s.joinText = "192.168.1.4";
            s.joinFocus = true;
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
