// client_rl/sound.cpp — #8: runtime side of the generated sound bank.
#include "sound.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdio>

#include <raylib.h>

namespace nepali {
namespace rl {
namespace {

const char* const kFiles[] = {
    "card_play.wav", "trick_win.wav", "ten_captured.wav", "round_win.wav",
};

#ifdef PLATFORM_ANDROID
// Gradle packs client_rl/assets/ at the root of the APK, so the WAVs are at
// "sounds/...". APK assets are invisible to access()/FileExists(), so load
// through raylib's wrapped fopen() and check the resulting sample instead.
const char* const kDirs[] = {"sounds/", "assets/sounds/"};
#else
const char* const kDirs[] = {
    "client_rl/assets/sounds/",
    "../client_rl/assets/sounds/",
    "assets/sounds/",
    "sounds/",
};
#endif

bool loadFile(const char* file, Sound& out) {
    for (const char* dir : kDirs) {
        char path[256];
        std::snprintf(path, sizeof(path), "%s%s", dir, file);
#ifndef PLATFORM_ANDROID
        if (!FileExists(path)) continue;
#endif
        Sound sound = LoadSound(path);
        if (sound.frameCount > 0) {
            out = sound;
            return true;
        }
    }
    return false;
}

}  // namespace

bool SoundBank::load() {
    if (loaded_) return true;
    for (int i = 0; i < 4; ++i) loadFile(kFiles[i], sounds_[i]);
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
