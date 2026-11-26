// net/settings_store.hpp — PlayerPrefs replacement (settings.json).
#pragma once

#include <array>
#include <cstddef>
#include <string>

#include <nlohmann/json.hpp>

#include "rules.hpp"

namespace nepali {

struct Settings {
    static constexpr std::size_t kMaxNameLength = 20;  // UTF-8 code points
    static constexpr const char* kDefaultNames[4] = {"You", "Hari", "Sita", "Ram"};

    double music = 0.8;
    double sfx = 1.0;
    std::string speed = "Normal";      // Slow | Normal | Fast
    std::string language = "English";  // English | Nepali
    // #4: South(0), West(1), North(2), East(3). Seat 0 is the local player;
    // the other three default to friendly AI opponents/partner.
    std::array<std::string, 4> playerNames{{kDefaultNames[0], kDefaultNames[1],
                                            kDefaultNames[2], kDefaultNames[3]}};
    Rules rules;                       // #13/#14, chosen before the game starts

    nlohmann::json toJson() const {
        return {{"music", music}, {"sfx", sfx}, {"speed", speed},
                {"language", language}, {"playerNames", playerNames},
                {"rules", rules.toJson()}};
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
    void setPlayerName(int seat, const std::string& v);  // #4: trimmed, capped
    void setRules(const Rules& r) { settings_.rules = r; save(); }
    void resetToDefaults() { settings_ = Settings(); save(); }

private:
    static double clamp01(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }
    static std::string cleanName(const std::string& raw);

    std::string path_;
    Settings settings_;
};

}  // namespace nepali
