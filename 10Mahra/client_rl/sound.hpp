// client_rl/sound.hpp — #8: the four distinct UI sounds, replacing the HTML
// client's two WebAudio blips. Assets are tiny generated WAVs in assets/sounds.
#pragma once

#include <raylib.h>

namespace nepali {
namespace rl {

enum class SoundKind { CardPlay, TrickWin, TenCaptured, RoundWin };

class SoundBank {
public:
    // Call after InitAudioDevice(); returns false (silently) if assets are
    // missing or audio is unavailable, in which case play() is a no-op.
    bool load();
    void unload();
    void play(SoundKind kind, float volume);

private:
    Sound sounds_[4]{};
    bool loaded_ = false;
};

SoundBank& soundBank();  // process-wide bank, loaded once at startup

}  // namespace rl
}  // namespace nepali
