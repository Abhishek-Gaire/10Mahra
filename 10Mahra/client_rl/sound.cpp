// client_rl/sound.cpp — runtime side of the embedded sound bank.
#include "sound.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include <raylib.h>

#include "embedded_sounds.hpp"

namespace nepali {
namespace rl {
namespace {

struct Mapping {
    SoundKind kind;
    const char* name;
};

// Order matches SoundKind; every name exists in ui/sounds/ (21 effects).
const Mapping kMap[] = {
    {SoundKind::CardDeal1,   "sfx/card_deal_1.wav"},
    {SoundKind::CardDeal2,   "sfx/card_deal_2.wav"},
    {SoundKind::CardDeal3,   "sfx/card_deal_3.wav"},
    {SoundKind::CardPlay,    "sfx/card_play_1.wav"},
    {SoundKind::CardPlay2,   "sfx/card_play_2.wav"},
    {SoundKind::CardPlay3,   "sfx/card_play_3.wav"},
    {SoundKind::Shuffle,     "sfx/shuffle.wav"},
    {SoundKind::TrumpPicked, "sfx/trump_picked.wav"},
    {SoundKind::YourTurn,    "sfx/your_turn.wav"},
    {SoundKind::TrickWin,    "sfx/trick_win.wav"},
    {SoundKind::TrickLost,   "sfx/trick_lost.wav"},
    {SoundKind::TenCaptured, "sfx/ten_captured.wav"},
    {SoundKind::RoundWin,    "sfx/round_win.wav"},
    {SoundKind::RoundLose,   "sfx/round_lose.wav"},
    {SoundKind::MatchWin,    "sfx/match_win.wav"},
    {SoundKind::MatchLose,   "sfx/match_lose.wav"},
    {SoundKind::Error,       "sfx/error.wav"},
    {SoundKind::Toast,       "sfx/toast.wav"},
    {SoundKind::UiClick,     "sfx/ui_click.wav"},
    {SoundKind::UiBack,      "sfx/ui_back.wav"},
    {SoundKind::UiToggle,    "sfx/ui_toggle.wav"},
};

int indexOf(SoundKind kind) { return static_cast<int>(kind); }

int indexOfName(const char* name) {
    if (!name) return -1;
    for (const auto& m : kMap)
        if (std::string(name) == m.name) return indexOf(m.kind);
    return -1;
}

// Builds without the generated header keep the original four WAVs (loaded from
// the asset directory) so non-Python builds are not left silent.
bool loadFallback(Sound& out, const char* file) {
#ifdef PLATFORM_ANDROID
    const char* const dirs[] = {"sounds/", "assets/sounds/"};
#else
    const char* const dirs[] = {"client_rl/assets/sounds/",
                                "../client_rl/assets/sounds/",
                                "assets/sounds/", "sounds/"};
#endif
    for (const char* dir : dirs) {
        char path[256];
        std::snprintf(path, sizeof(path), "%s%s", dir, file);
#ifndef PLATFORM_ANDROID
        if (!FileExists(path)) continue;
#endif
        Sound s = LoadSound(path);
        if (s.frameCount > 0) { out = s; return true; }
    }
    return false;
}

}  // namespace

bool SoundBank::load() {
    if (loaded_) return true;
    for (const auto& m : kMap) {
        const SoundAsset* asset = findSound(m.name);
        if (!asset) continue;
        const std::string bytes = decodeSound(*asset);
        Wave wave = LoadWaveFromMemory(asset->ext,
                                       reinterpret_cast<const unsigned char*>(bytes.data()),
                                       static_cast<int>(bytes.size()));
        if (wave.frameCount > 0) {
            sounds_[indexOf(m.kind)] = LoadSoundFromWave(wave);
            UnloadWave(wave);
        }
    }
    if (embeddedSounds().empty()) {
        // No generated bank: keep the original four-disk-sound behaviour.
        loadFallback(sounds_[indexOf(SoundKind::CardPlay)], "card_play.wav");
        loadFallback(sounds_[indexOf(SoundKind::TrickWin)], "trick_win.wav");
        loadFallback(sounds_[indexOf(SoundKind::TenCaptured)], "ten_captured.wav");
        loadFallback(sounds_[indexOf(SoundKind::RoundWin)], "round_win.wav");
    }
    loaded_ = true;  // silence is graceful if an individual asset was missing
    return true;
}

void SoundBank::unload() {
    for (Sound& sound : sounds_) {
        if (sound.frameCount > 0) UnloadSound(sound);
        sound = Sound{};
    }
    stopMusic();
    pending_.clear();
    loaded_ = false;
}

void SoundBank::play(SoundKind kind, float volume) {
    if (!loaded_ || volume <= 0.001f) return;
    const int i = indexOf(kind);
    if (i < 0 || i >= kCount || sounds_[i].frameCount == 0) return;
    SetSoundVolume(sounds_[i], std::clamp(volume, 0.0f, 1.0f));
    PlaySound(sounds_[i]);
}

void SoundBank::play(const char* name, float volume) {
    const int i = indexOfName(name);
    if (i >= 0) play(static_cast<SoundKind>(i), volume);
}

void SoundBank::playVariation(const char* prefix, int count, float volume,
                              float pitchJitter) {
    if (count <= 0) return;
    char name[64];
    std::snprintf(name, sizeof(name), "sfx/%s_%d.wav", prefix,
                  1 + (std::rand() % count));
    const int i = indexOfName(name);
    if (i < 0 || !loaded_ || volume <= 0.001f || sounds_[i].frameCount == 0) return;
    if (pitchJitter > 0.0f) {
        // Same ±5% pitch spread the browser applies to card plays.
        const float r = static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
        SetSoundPitch(sounds_[i], 1.0f + (2.0f * r - 1.0f) * pitchJitter);
    }
    play(static_cast<SoundKind>(i), volume);
}

void SoundBank::playLater(SoundKind kind, float volume, float delay) {
    if (volume <= 0.001f) return;
    pending_.push_back({kind, volume, std::max(0.0f, delay)});
}

void SoundBank::playVariationLater(const char* prefix, int count, float volume,
                                   float delay) {
    if (count <= 0) return;
    char name[64];
    std::snprintf(name, sizeof(name), "sfx/%s_%d.wav", prefix,
                  1 + (std::rand() % count));
    const int i = indexOfName(name);
    if (i >= 0) playLater(static_cast<SoundKind>(i), volume, delay);
}

void SoundBank::tick(float dt) {
    for (auto it = pending_.begin(); it != pending_.end();) {
        it->remaining -= dt;
        if (it->remaining <= 0.0f) {
            play(it->kind, it->volume);
            it = pending_.erase(it);
        } else {
            ++it;
        }
    }
    updateMusic();
}

void SoundBank::startMusic(float volume) {
    if (musicLoaded_) {
        setMusicVolume(volume);
        if (!IsMusicStreamPlaying(music_)) PlayMusicStream(music_);
        return;
    }
    auto loadFrom = [this](const char* name, const char* ext) {
        const SoundAsset* asset = findSound(name);
        if (!asset) return false;
        // Keep the decoded bytes alive for as long as raylib streams them.
        musicBytes_ = decodeSound(*asset);
        music_ = LoadMusicStreamFromMemory(
            ext, reinterpret_cast<const unsigned char*>(musicBytes_.data()),
            static_cast<int>(musicBytes_.size()));
        return music_.ctxData != nullptr;
    };
    // The embedded WAV is the native default: raylib's OGG stream uses
    // stb_vorbis, whose sample converter asserts on some Vorbis bitstreams
    // (seen as a hard abort inside UpdateMusicStream). drwav has no such
    // failure mode and the WAV is already embedded in the same binary. The
    // browser still serves the compact OGG; it is only a native fallback.
    if (!loadFrom("music/bgm_loop.wav", ".wav"))
        loadFrom("music/bgm_loop.ogg", ".ogg");
    if (music_.ctxData == nullptr) return;
    music_.looping = true;
    musicLoaded_ = true;
    setMusicVolume(volume);
    PlayMusicStream(music_);
}

void SoundBank::stopMusic() {
    if (!musicLoaded_) return;
    StopMusicStream(music_);
    UnloadMusicStream(music_);
    music_ = Music{};
    musicBytes_.clear();  // safe once the decoder no longer references it
    musicLoaded_ = false;
}

void SoundBank::updateMusic() {
    if (musicLoaded_) UpdateMusicStream(music_);
}

void SoundBank::setMusicVolume(float volume) {
    if (musicLoaded_) SetMusicVolume(music_, std::clamp(volume, 0.0f, 1.0f));
}

SoundBank& soundBank() {
    static SoundBank bank;
    return bank;
}

}  // namespace rl
}  // namespace nepali
