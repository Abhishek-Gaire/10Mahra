// net/snapshot_store.hpp — #15: durable GameSession snapshot (header-only).
// The host stores one authoritative JSON blob (all hands), written atomically
// so a killed app cannot leave a half-written save behind. An empty path
// disables persistence (handy for tests and for in-memory-only builds).
#pragma once

#include <cstdio>
#include <fstream>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

namespace nepali {

class SnapshotStore {
public:
    explicit SnapshotStore(std::string path) : path_(std::move(path)) {}

    bool load(nlohmann::json& out) const {
        if (path_.empty()) return false;
        std::ifstream in(path_, std::ios::binary);
        if (!in) return false;
        try {
            out = nlohmann::json::parse(in);
            return true;
        } catch (const std::exception&) {
            return false;  // corrupt save -> start fresh, never crash
        }
    }

    void save(const nlohmann::json& snapshot) const {
        if (path_.empty()) return;
        const std::string tmp = path_ + ".tmp";
        {
            std::ofstream out(tmp, std::ios::trunc | std::ios::binary);
            if (!out) return;
            out << snapshot.dump(2) << "\n";
            out.flush();
            if (!out) return;
        }
        // rename() replaces atomically on POSIX; fall back for platforms that
        // refuse to overwrite an existing destination.
        if (std::rename(tmp.c_str(), path_.c_str()) != 0) {
            std::remove(path_.c_str());
            std::rename(tmp.c_str(), path_.c_str());
        }
    }

private:
    std::string path_;
};

}  // namespace nepali
