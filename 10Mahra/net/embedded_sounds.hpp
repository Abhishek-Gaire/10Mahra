// net/embedded_sounds.hpp — cross-platform access to the generated sound bank.
//
// tools/embed_sounds.py writes net/embedded_sounds.h from ui/sounds/. When that
// header is present, findSound()/decodeSound() serve every asset straight from
// the binary: the browser gets it over HTTP (Linux/Windows/macOS/Android), and
// the raylib client loads the same bytes through raylib's *FromMemory APIs.
// No filesystem access, so single-binary and APK builds work unchanged.
#pragma once

namespace nepali {

struct SoundAsset {
    const char* name;  // "sfx/card_play_1.wav", "music/bgm_loop.ogg", ...
    const char* type;  // MIME type for HTTP responses
    const char* ext;   // ".wav" / ".ogg", for raylib's fileType argument
    const char* b64;   // base64 payload
};

}  // namespace nepali

#if __has_include("embedded_sounds.h")
#include "embedded_sounds.h"
#else
// Only the fallback definitions need these directly; the generated header
// includes them itself for the normal (embedded) build.
#include <string>
#include <vector>

namespace nepali {

// Builds without the generated header still compile; the server falls back to
// reading ui/sounds/ from disk and the raylib client keeps its old 4-WAV bank.
inline const std::vector<SoundAsset>& embeddedSounds() {
    static const std::vector<SoundAsset> none;
    return none;
}
inline const SoundAsset* findSound(const std::string&) { return nullptr; }
inline std::string decodeSound(const SoundAsset&) { return {}; }

}  // namespace nepali
#endif
