// client_rl/sound.hpp — the full sound pack (#8) for the native client.
// All 21 effects and the music loop come from net/embedded_sounds.h, so the
// same binary works on Linux, Windows, macOS and Android without file assets.
#pragma once

#include <string>
#include <vector>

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
    // pitchJitter is a fraction (0.05 = ±5%), matching the browser client.
    void playVariation(const char* prefix, int count, float volume,
                       float pitchJitter = 0.0f);

    // Delay a sound by `delay` seconds (e.g. the ten blip after a trick win).
    void playLater(SoundKind kind, float volume, float delay);
    void playVariationLater(const char* prefix, int count, float volume,
                            float delay);

    // Streaming BGM from the embedded OGG (WAV fallback); tick() must run every
    // frame to keep it playing and to fire delayed effects.
    void startMusic(float volume);
    void stopMusic();
    void updateMusic();
    void tick(float dt);
    void setMusicVolume(float volume);

private:
    struct PendingSound {
        SoundKind kind;
        float volume;
        float remaining;
    };

    static constexpr int kCount = 21;
    Sound sounds_[kCount]{};
    Music music_{};
    // raylib's WAV music context reads directly from the buffer passed to
    // LoadMusicStreamFromMemory() on every UpdateMusicStream(), so the decoded
    // bytes must outlive the stream (a local std::string caused a use-after-free
    // crash). Kept here for the lifetime of `music_`.
    std::string musicBytes_;
    std::vector<PendingSound> pending_;
    bool loaded_ = false;
    bool musicLoaded_ = false;
};

SoundBank& soundBank();  // process-wide bank, loaded once at startup

}  // namespace rl
}  // namespace nepali
