// sim/sim_main.cpp — CLI for the headless AI-vs-AI simulator (#40).
#include <cstdlib>
#include <iostream>
#include <stdexcept>

#include "simulator.hpp"

int main(int argc, char** argv) {
    int games = 1000;
    if (argc > 1) games = std::atoi(argv[1]);
    if (argc > 2) {
        std::cerr << "usage: nepali_sim [games]\n";
        return 2;
    }
    try {
        const nepali::sim::Stats st = nepali::sim::run(games);
        std::cout << nepali::sim::format(st) << '\n';
    } catch (const std::exception& e) {
        std::cerr << "simulation failed: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
