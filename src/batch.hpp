#pragma once
#include "engine.hpp"
#include <iostream>
namespace chess {
inline int batch(int ms, int depth) {
    engine::Engine e;
    std::string row;
    while (std::getline(std::cin, row)) {
        auto p = Position::start();
        std::vector<engine::Key> past;
        std::istringstream input(row);
        std::string token;
        while (input >> token) {
            bool ok = false;
            for (auto m : legal_moves(p))
                if (m.uci() == token) {
                    past.push_back(zobrist(p));
                    p = p.after(m);
                    ok = true;
                    break;
                }
            if (!ok) {
                std::cerr << "Illegal: " << token << '\n';
                return 2;
            }
        }
        e.clear();
        auto r = e.run(p, past, ms, depth, 3, [](const auto &) {});
        if (r.lines.empty()) {
            std::cerr << "No completed analysis\n";
            return 3;
        }
        auto &best = r.lines.front();
        std::cout << best.pv.front().uci() << " " << best.score << " " << r.depth << " " << r.nodes
                  << " " << r.us << std::endl;
    }
    return 0;
}
} // namespace chess
