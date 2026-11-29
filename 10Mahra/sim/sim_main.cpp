// sim/sim_main.cpp — CLI for the headless AI-vs-AI simulator (#40).
#include <cmath>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>

#include "simulator.hpp"

int main(int argc, char** argv) {
    try {
        // #17: `nepali_sim compare [games] [seed]` runs the same seeded deals
        // twice — once per trump picker — to isolate the trump choice.
        if (argc > 1 && std::string(argv[1]) == "compare") {
            int games = 10000;
            unsigned seed = 17u;
            if (argc > 2) games = std::atoi(argv[2]);
            if (argc > 3) seed = static_cast<unsigned>(std::strtoul(argv[3], nullptr, 10));
            if (argc > 4) {
                std::cerr << "usage: nepali_sim compare [games] [seed]\n";
                return 2;
            }
            std::cout << nepali::sim::format(
                nepali::sim::compareTrumpPickers(games, seed)) << '\n';
            return 0;
        }

        // #39: `nepali_sim smart [games] [seed]` runs identical seeded deals
        // under Hard and Normal to isolate the smart decisions.
        if (argc > 1 && std::string(argv[1]) == "smart") {
            int games = 1000;
            unsigned seed = 39u;
            if (argc > 2) games = std::atoi(argv[2]);
            if (argc > 3) seed = static_cast<unsigned>(std::strtoul(argv[3], nullptr, 10));
            if (argc > 4) {
                std::cerr << "usage: nepali_sim smart [games] [seed]\n";
                return 2;
            }
            std::cout << nepali::sim::format(
                nepali::sim::compareSmartAi(games, seed)) << '\n';
            return 0;
        }

        // #16: `nepali_sim difficulty [games] [seed]` exercises all three
        // AI levels through the same invariant-checked round driver.
        if (argc > 1 && std::string(argv[1]) == "difficulty") {
            int games = 1000;
            unsigned seed = 17u;
            if (argc > 2) games = std::atoi(argv[2]);
            if (argc > 3) seed = static_cast<unsigned>(std::strtoul(argv[3], nullptr, 10));
            if (argc > 4) {
                std::cerr << "usage: nepali_sim difficulty [games] [seed]\n";
                return 2;
            }
            for (nepali::AiDifficulty d : {nepali::AiDifficulty::Easy,
                                           nepali::AiDifficulty::Normal,
                                           nepali::AiDifficulty::Hard}) {
                nepali::Rules r;
                r.aiDifficulty = d;
                const char* name = d == nepali::AiDifficulty::Easy   ? "Easy"
                                 : d == nepali::AiDifficulty::Normal ? "Normal" : "Hard";
                std::cout << name << ": "
                          << nepali::sim::format(
                                 nepali::sim::runWithRules(games, r, "difficulty", seed))
                          << '\n';
            }
            return 0;
        }

        // #42: `nepali_sim match <games> <seed> <candDiff> <candFlags> <baseDiff>
        // <baseFlags>` plays paired mixed-team deals to compare two policies.
        if (argc > 1 && std::string(argv[1]) == "match") {
            if (argc > 8) {
                std::cerr << "usage: nepali_sim match [games] [seed] [candDiff] "
                             "[candFlags] [baseDiff] [baseFlags]\n";
                return 2;
            }
            int games = argc > 2 ? std::atoi(argv[2]) : 10000;
            unsigned seed = argc > 3 ? std::strtoul(argv[3], nullptr, 10) : 1u;
            auto diff = [&](int i, int def) {
                return static_cast<nepali::AiDifficulty>(argc > i ? std::atoi(argv[i]) : def);
            };
            unsigned cf = argc > 5 ? std::strtoul(argv[5], nullptr, 10) : 0;
            unsigned bf = argc > 7 ? std::strtoul(argv[7], nullptr, 10) : 0;
            const auto r = nepali::sim::mixedMatch(games, seed, diff(4, 2), cf,
                                                   diff(6, 1), bf);
            const double n = r.games / 2.0;            // deals
            const double mean = r.score / n / 2.0;     // candidate score per game (0..1)
            const double var = (r.score2 / n - (r.score / n) * (r.score / n)) / 4.0;
            const double se = std::sqrt(var / n);
            std::cout << "cand score " << mean * 100 << "% +/- " << 1.96 * se * 100
                      << " (95% CI)  wins " << r.candWins << " vs " << r.baseWins
                      << "  tens " << r.candTens << " vs " << r.baseTens << "\n";
            return 0;
        }

        int games = 1000;
        if (argc > 1) games = std::atoi(argv[1]);
        if (argc > 2) {
            std::cerr << "usage: nepali_sim [games] | nepali_sim compare [games] [seed]"
                         " | nepali_sim difficulty [games] [seed]"
                         " | nepali_sim smart [games] [seed]"
                         " | nepali_sim match [games] [seed] [candDiff] [candFlags]"
                         " [baseDiff] [baseFlags]\n";
            return 2;
        }
        const nepali::sim::Stats st = nepali::sim::run(games);
        std::cout << nepali::sim::format(st) << '\n';
    } catch (const std::exception& e) {
        std::cerr << "simulation failed: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
