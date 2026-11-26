// net/stats_store.hpp — #20: lifetime player statistics, persisted on the host.
// Separate from round history (#5, per-match, inside the snapshot): these
// counters survive new matches and app restarts. Header-only like the other
// small stores; an empty path disables persistence (tests).
#pragma once

#include <array>
#include <cstdio>
#include <fstream>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

namespace nepali {

struct Stats {
    int rounds = 0;
    std::array<int, 2> teamWins{0, 0};
    int ties = 0;
    int sweeps = 0;
    int matches = 0;
    std::array<int, 2> matchWins{0, 0};

    nlohmann::json toJson() const {
        return {{"rounds", rounds}, {"teamWins", teamWins}, {"ties", ties},
                {"sweeps", sweeps}, {"matches", matches}, {"matchWins", matchWins}};
    }

    static Stats fromJson(const nlohmann::json& j) {
        Stats defaults;
        return fromJson(j, defaults);
    }

    static Stats fromJson(const nlohmann::json& j, const Stats& fallback) {
        Stats s = fallback;
        if (!j.is_object()) return s;
        try {
            auto readInt = [&](const char* key, int& out) {
                if (j.contains(key) && j[key].is_number_integer()) {
                    const int v = j[key].get<int>();
                    if (v >= 0) out = v;
                }
            };
            auto readPair = [&](const char* key, std::array<int, 2>& out) {
                if (!j.contains(key) || !j[key].is_array() || j[key].size() != 2) return;
                for (int i = 0; i < 2; ++i) {
                    if (!j[key][i].is_number_integer()) return;
                    const int v = j[key][i].get<int>();
                    if (v < 0) return;
                    out[i] = v;
                }
            };
            readInt("rounds", s.rounds);
            readInt("ties", s.ties);
            readInt("sweeps", s.sweeps);
            readInt("matches", s.matches);
            readPair("teamWins", s.teamWins);
            readPair("matchWins", s.matchWins);
        } catch (const std::exception&) {
            return fallback;
        }
        return s;
    }
};

class StatsStore {
public:
    explicit StatsStore(std::string path) : path_(std::move(path)) {}

    void load() {
        if (path_.empty()) return;
        std::ifstream in(path_, std::ios::binary);
        if (!in) return;
        try {
            stats_ = Stats::fromJson(nlohmann::json::parse(in), stats_);
        } catch (const std::exception&) {
            stats_ = Stats();  // corrupt file -> start fresh
        }
    }

    void save() const {
        if (path_.empty()) return;
        const std::string tmp = path_ + ".tmp";
        {
            std::ofstream out(tmp, std::ios::trunc | std::ios::binary);
            if (!out) return;
            out << stats_.toJson().dump(2) << "\n";
            out.flush();
            if (!out) return;
        }
        if (std::rename(tmp.c_str(), path_.c_str()) != 0) {
            std::remove(path_.c_str());
            std::rename(tmp.c_str(), path_.c_str());
        }
    }

    const Stats& get() const { return stats_; }

    void recordRound(const nlohmann::json& ev) {
        if (!ev.is_object() || ev.value("type", std::string()) != "round_over") return;
        ++stats_.rounds;
        if (ev.value("tie", false)) {
            ++stats_.ties;
        } else {
            const int winner = ev.value("winnerTeam", -1);
            if (winner == 0 || winner == 1) ++stats_.teamWins[winner];
        }
        if (ev.value("reason", std::string()) == "four_tens") ++stats_.sweeps;
        save();
    }

    void recordMatch(const nlohmann::json& ev) {
        if (!ev.is_object() || ev.value("type", std::string()) != "match_over") return;
        ++stats_.matches;
        const int winner = ev.value("winnerTeam", -1);
        if (winner == 0 || winner == 1) ++stats_.matchWins[winner];
        save();
    }

    void reset() { stats_ = Stats(); save(); }

private:
    std::string path_;
    Stats stats_;
};

}  // namespace nepali
