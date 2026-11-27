// client_rl/sound.cpp — #8: runtime side of the generated sound bank.
#include "sound.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>

#include <raylib.h>

namespace nepali {
namespace rl {
namespace {

const char* const kFiles[] = {
    "card_play.wav", "trick_win.wav", "ten_captured.wav", "round_win.wav",
};

bool resolvePath(const char* file, char* out, std::size_t size) {
    static const char* const kDirs[] = {
        "client_rl/assets/sounds/",
        "../client_rl/assets/sounds/",
        "assets/sounds/",
        "sounds/",
    };
    for (const char* dir : kDirs) {
        std::snprintf(out, size, "%s%s", dir, file);
        if (FileExists(out)) return true;
    }
    return false;
}

}  // namespace

bool SoundBank::load() {
    if (loaded_) return true;
    char path[256];
    for (int i = 0; i < 4; ++i) {
        if (!resolvePath(kFiles[i], path, sizeof(path))) continue;
        sounds_[i] = LoadSound(path);
    }
    loaded_ = sounds_[0].frameCount > 0 && sounds_[1].frameCount > 0 &&
              sounds_[2].frameCount > 0 && sounds_[3].frameCount > 0;
    if (!loaded_) unload();
    return loaded_;
}

void SoundBank::unload() {
    for (Sound& sound : sounds_) {
        if (sound.frameCount > 0) UnloadSound(sound);
        sound = Sound{};
    }
    loaded_ = false;
}

void SoundBank::play(SoundKind kind, float volume) {
    if (!loaded_ || volume <= 0.001f) return;
    const int index = static_cast<int>(kind);
    if (index < 0 || index >= 4) return;
    Sound& sound = sounds_[index];
    if (sound.frameCount == 0) return;
    SetSoundVolume(sound, std::clamp(volume, 0.0f, 1.0f));
    PlaySound(sound);
}

SoundBank& soundBank() {
    static SoundBank bank;
    return bank;
}

}  // namespace rl
}  // namespace nepali
