// net/audio_manager.hpp — AudioManager.cs, volume-state half.
#pragma once

#include "settings_store.hpp"

namespace nepali {

class AudioManager {
public:
    void applySettings(const Settings& s) {
        musicVolume_ = s.music;
        sfxVolume_ = s.sfx;
    }
    double musicVolume() const { return musicVolume_; }
    double sfxVolume() const { return sfxVolume_; }

private:
    double musicVolume_ = 0.8;
    double sfxVolume_ = 1.0;
};

}  // namespace nepali
