// net/settings_store.cpp
#include "settings_store.hpp"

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
        if (j.contains("rules")) settings_.rules = Rules::fromJson(j["rules"], settings_.rules);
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

}  // namespace nepali
