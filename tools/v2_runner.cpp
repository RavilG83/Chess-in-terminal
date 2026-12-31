// Adapt the earlier engine.hpp to the same batch interface as v3.
#include "engine.hpp"
#include <iostream>
using namespace chess;
int main(int argc, char **argv) {
    if (argc != 4 || std::string(argv[1]) != "--batch")
        return 2;
    int ms = std::stoi(argv[2]), depth = std::stoi(argv[3]);
    std::string row;
    while (std::getline(std::cin, row)) {
        auto p = Position::start();
        std::istringstream input(row);
        std::string token;
        while (input >> token) {
            bool ok = false;
            for (auto m : legal_moves(p))
                if (m.uci() == token) {
                    p = p.after(m);
                    ok = true;
                    break;
                }
            if (!ok)
                return 2;
        }
        auto start = engine::Clock::now();
        engine::Limits limits{start + std::chrono::milliseconds(ms)};
        std::vector<engine::Line> best;
        int done = 0;
        try {
            for (int d = 1; d <= depth; ++d) {
                auto a = engine::analyze(p, d, limits, best, 3);
                if (engine::Clock::now() >= limits.deadline)
                    break;
                best = std::move(a);
                done = d;
                if (best.empty() || std::abs(best.front().score) == engine::MATE - 1)
                    break;
            }
        } catch (const engine::Timeout &) {
        }
        auto us =
            std::chrono::duration_cast<std::chrono::microseconds>(engine::Clock::now() - start)
                .count();
        if (best.empty())
            return 3;
        std::cout << best.front().pv.front().uci() << " " << best.front().score << " " << done
                  << " " << limits.nodes << " " << us << std::endl;
    }
}
