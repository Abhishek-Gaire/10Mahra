// client_rl/sound.hpp — the full sound pack (#8) for the native client.
// All 21 effects and the music loop come from net/embedded_sounds.h, so the
// same binary works on Linux, Windows, macOS and Android without file assets.
#pragma once

#include <raylib.h>

namespace nepali {
namespace rl {

enum class SoundKind {
    CardDeal1, CardDeal2, CardDeal3,
    CardPlay, CardPlay2, CardPlay3,
    Shuffle, TrumpPicked, YourTurn,
    TrickWin, TrickLost, TenCaptured,
    RoundWin, RoundLose, MatchWin, MatchLose,
    Error, Toast, UiClick, UiBack, UiToggle,
};

class SoundBank {
public:
    // Call after InitAudioDevice(). False if no assets were available.
    bool load();
    void unload();
    void play(SoundKind kind, float volume);

    // Name-based helpers for the event-to-sound map ("sfx/card_play_1.wav").
    void play(const char* name, float volume);
    void playVariation(const char* prefix, int count, float volume);

    // Streaming BGM from the embedded OGG; update() must run every frame.
    void startMusic(float volume);
    void stopMusic();
    void updateMusic();
    void setMusicVolume(float volume);

private:
    static constexpr int kCount = 21;
    Sound sounds_[kCount]{};
    Music music_{};
    bool loaded_ = false;
    bool musicLoaded_ = false;
};

SoundBank& soundBank();  // process-wide bank, loaded once at startup

}  // namespace rl
}  // namespace nepali
