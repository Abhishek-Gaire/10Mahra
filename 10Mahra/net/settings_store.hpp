// net/settings_store.hpp — PlayerPrefs replacement (settings.json).
#pragma once

#include <string>

#include <nlohmann/json.hpp>

namespace nepali {

struct Settings {
    double music = 0.8;
    double sfx = 1.0;
    std::string speed = "Normal";      // Slow | Normal | Fast
    std::string language = "English";  // English | Nepali

    nlohmann::json toJson() const {
        return {{"music", music}, {"sfx", sfx}, {"speed", speed}, {"language", language}};
    }
};

class SettingsStore {
public:
    explicit SettingsStore(std::string path);

    void load();                       // call once at startup
    void save() const;
    const Settings& get() const { return settings_; }

    void setMusic(double v)      { settings_.music = clamp01(v); save(); }
    void setSfx(double v)        { settings_.sfx = clamp01(v); save(); }
    void setSpeed(const std::string& v);     // ignored unless Slow/Normal/Fast
    void setLanguage(const std::string& v);  // ignored unless English/Nepali
    void resetToDefaults() { settings_ = Settings(); save(); }

private:
    static double clamp01(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }

    std::string path_;
    Settings settings_;
};

}  // namespace nepali
