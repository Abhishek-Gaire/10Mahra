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
        if (j.contains("playerNames") && j["playerNames"].is_array()) {
            const auto& names = j["playerNames"];
            for (std::size_t i = 0; i < settings_.playerNames.size() && i < names.size(); ++i) {
                if (!names[i].is_string()) continue;
                const std::string cleaned = cleanName(names[i].get<std::string>());
                if (!cleaned.empty()) settings_.playerNames[i] = cleaned;
            }
        }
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

std::string SettingsStore::cleanName(const std::string& raw) {
    const auto isSpace = [](unsigned char c) {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r' ||
               c == '\f' || c == '\v';
    };
    std::size_t first = 0, last = raw.size();
    while (first < last && isSpace(static_cast<unsigned char>(raw[first]))) ++first;
    while (last > first && isSpace(static_cast<unsigned char>(raw[last - 1]))) --last;

    std::string out;
    int points = 0;
    for (std::size_t i = first; i < last; ++i) {
        const unsigned char c = static_cast<unsigned char>(raw[i]);
        if (c < 0x20 || c == 0x7f) continue;             // no control characters
        const bool tail = (c & 0xC0) == 0x80;            // UTF-8 continuation byte
        if (!tail) {
            if (points == static_cast<int>(Settings::kMaxNameLength)) break;
            ++points;
        } else if (out.empty()) {
            continue;                                    // stray continuation byte
        }
        out.push_back(static_cast<char>(c));
    }
    while (!out.empty() && isSpace(static_cast<unsigned char>(out.back()))) out.pop_back();
    return out;
}

void SettingsStore::setPlayerName(int seat, const std::string& v) {
    if (seat < 0 || seat >= static_cast<int>(settings_.playerNames.size())) return;
    const std::string cleaned = cleanName(v);
    settings_.playerNames[seat] =
        cleaned.empty() ? Settings::kDefaultNames[seat] : cleaned;
    save();
}

}  // namespace nepali
