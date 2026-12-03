// core/name_rules.hpp — which characters a player name may contain (#38).
//
// Names are typed at runtime, but Devanagari only renders correctly from the
// offline shaped-text atlas, which cannot contain strings nobody has written
// yet. Rather than ship broken conjuncts, names are limited to ASCII letters,
// digits and spaces. Every place that accepts a name (the typing field, the
// host, saved settings and incoming settings) goes through the same rule.
#pragma once

#include <cstddef>
#include <string>

namespace nepali {

constexpr std::size_t kMaxPlayerNameLength = 20;

inline bool isPlayerNameChar(int cp) {
    return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') ||
           (cp >= '0' && cp <= '9') || cp == ' ';
}

// Drops every disallowed byte (this includes all non-ASCII text), trims the
// ends and cuts to kMaxPlayerNameLength. Returns "" if nothing usable is left.
inline std::string cleanPlayerName(const std::string& raw) {
    std::string out;
    for (const char ch : raw) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (!isPlayerNameChar(c)) continue;
        if (out.empty() && c == ' ') continue;            // leading spaces
        if (out.size() == kMaxPlayerNameLength) break;
        out.push_back(static_cast<char>(c));
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

}  // namespace nepali
