// net/settings_store.cpp
#include "settings_store.hpp"

#include "name_rules.hpp"

#include <fstream>

namespace nepali {

SettingsStore::SettingsStore(std::string path) : path_(std::move(path)) {}

void SettingsStore::load() {
    std::ifstream in(path_);
    if (!in) return;  // first run: keep defaults
    try {
        nlohmann::json j = nlohmann::json::parse(in);
        if (j.contains("music") && j["music"].is_number()) settings_.music = clamp01(j["music"].get<double>());
        if (j.contains("sfx") && j["sfx"].is_number()) settings_.sfx = clamp01(j["sfx"].get<double>());
        if (j.contains("speed") && j["speed"].is_string()) setSpeed(j["speed"].get<std::string>());
        if (j.contains("language") && j["language"].is_string()) setLanguage(j["language"].get<std::string>());
        bool renamed = false;   // a saved name was changed by the #38 filter
        if (j.contains("playerNames") && j["playerNames"].is_array()) {
            const auto& names = j["playerNames"];
            for (std::size_t i = 0; i < settings_.playerNames.size() && i < names.size(); ++i) {
                if (!names[i].is_string()) continue;
                const std::string saved = names[i].get<std::string>();
                const std::string cleaned = cleanName(saved);
                // Nothing usable left (e.g. a Devanagari-only name): back to the default.
                settings_.playerNames[i] = cleaned.empty() ? Settings::kDefaultNames[i] : cleaned;
                if (settings_.playerNames[i] != saved) renamed = true;
            }
        }
        if (j.contains("rules")) settings_.rules = Rules::fromJson(j["rules"], settings_.rules);
        if (renamed) save();   // persist the converted names so the file is clean from now on
    } catch (const std::exception&) {
        settings_ = Settings();  // corrupt file -> defaults
    }
}

void SettingsStore::save() const {
    std::ofstream out(path_, std::ios::trunc);
    out << settings_.toJson().dump(2) << "\n";
}

void SettingsStore::setSpeed(const std::string& v) {
    if (v == "Slow" || v == "Normal" || v == "Fast") { settings_.speed = v; save(); }
}

void SettingsStore::setLanguage(const std::string& v) {
    if (v == "English" || v == "Nepali") { settings_.language = v; save(); }
}

// #38: ASCII letters, digits and spaces only (see core/name_rules.hpp), so a typed
// name can never reach the renderer as unshaped Devanagari. Control characters,
// punctuation and every non-ASCII byte are dropped, never "repaired".
std::string SettingsStore::cleanName(const std::string& raw) {
    return cleanPlayerName(raw);
}

void SettingsStore::setPlayerName(int seat, const std::string& v) {
    if (seat < 0 || seat >= static_cast<int>(settings_.playerNames.size())) return;
    const std::string cleaned = cleanName(v);
    settings_.playerNames[seat] =
        cleaned.empty() ? Settings::kDefaultNames[seat] : cleaned;
    save();
}

}  // namespace nepali
