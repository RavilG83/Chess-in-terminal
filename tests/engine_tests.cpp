#include "engine.hpp"
#include <iostream>

using namespace chess;
using namespace chess::engine;
void require(bool ok, const char *s) {
    if (!ok)
        throw std::runtime_error(s);
}
Position replay(std::string tokens, std::vector<Key> &past) {
    auto p = Position::start();
    std::istringstream input(tokens);
    std::string tok;
    while (input >> tok) {
        auto list = legal_moves(p);
        auto it = std::find_if(list.begin(), list.end(), [&](Move m) { return m.uci() == tok; });
        require(it != list.end(), "illegal test move");
        past.push_back(zobrist(p));
        p = p.after(*it);
    }
    return p;
}
void verify(const Position &p, const Result &r) {
    int prev = INF;
    for (auto &line : r.lines) {
        int score = p.turn == Black ? -line.score : line.score;
        require(score <= prev, "ordering");
        prev = score;
        auto q = p;
        for (auto m : line.pv) {
            auto legal = legal_moves(q);
            require(std::find(legal.begin(), legal.end(), m) != legal.end(), "illegal PV");
            q = q.after(m);
        }
    }
}
int main() {
    Position p = Position::start();
    require(evaluate(p) == 0, "symmetry");
    auto h = zobrist(p);
    p.turn = Black;
    require(zobrist(p) != h, "turn");
    p.turn = White;
    p.rights = WK;
    require(zobrist(p) != h, "rights");
    std::vector<Key> past;
    p = replay("e2e4", past);
    h = zobrist(p);
    p.ep = none;
    require(zobrist(p) == h, "irrelevant ep");
    past.clear();
    p = replay("e2e4 a7a6 e4e5 d7d5", past);
    h = zobrist(p);
    p.ep = none;
    require(zobrist(p) != h, "legal ep");
    p = {};
    p.turn = White;
    p.pieces[White][King] = bit(4);
    p.pieces[Black][King] = bit(56);
    p.pieces[White][Pawn] = bit(36);
    p.pieces[Black][Pawn] = bit(35);
    p.pieces[Black][Rook] = bit(60);
    p.ep = 43;
    h = zobrist(p);
    p.ep = none;
    require(zobrist(p) == h, "pinned ep");
    Engine e;
    auto silent = [](const Result &) {};
    past.clear();
    p = replay("g1f3 g8f6 f3g1 f6g8 g1f3 g8f6 f3g1 f6g8", past);
    require(e.run(p, past, 5000, 2, 3, silent).lines.empty(), "threefold");
    past.resize(4);
    p.halfmove = 4;
    require(!e.run(p, past, 5000, 2, 3, silent).lines.empty(), "twofold");
    p.halfmove = 100;
    require(e.run(p, {}, 5000, 2, 3, silent).lines.empty(), "50 moves");
    past.clear();
    p = replay("f2f3 e7e5 g2g4", past);
    auto r = e.run(p, past, 5000, 4, 3, silent);
    require(!r.lines.empty() && r.lines[0].pv[0].uci() == "d8h4" && r.lines[0].score == 1 - MATE,
            "mate");
    verify(p, r);
    require(tt_read(tt_store(MATE - 6, 4), 2) == MATE - 4, "mate distance");
    require(tt_read(tt_store(6 - MATE, 4), 2) == 4 - MATE, "negative mate distance");
    past.clear();
    p = replay("e2e4", past);
    e.clear();
    auto a = e.run(p, past, 30000, 3, 3, silent);
    auto b = e.run(p, past, 30000, 3, 20, silent);
    require(a.depth == 3 && b.depth == 3 && a.lines.size() == 3 && b.lines.size() == 20 &&
                b.hits > 0,
            "multiPV/TT");
    for (int i = 0; i < 3; i++)
        require(a.lines[i].score == b.lines[i].score, "top vs all");
    verify(p, a);
    verify(p, b);
    past.clear();
    p = replay("e2e4 e7e5 b1c3 g8f6 g1f3 b8c6 f1c4 f8b4 e1g1 b4c3 d2c3 e8g8 h2h3 d7d6 f1e1 c8e6 "
               "c4e6 f7e6 f3g5 f8e8 d1f3 h7h6 h3h4 h6g5 h4g5 f6h7 g5g6 h7f6 f3h3 a7a5 c1g5 d8d7 "
               "e1e3 d6d5 h3h4 d5e4 e3h3 g8f8 g5f6",
               past);
    auto t = e.run(p, past, 60000, 4, 31, silent);
    verify(p, t);
    require(t.lines.size() == 31 && t.depth == 4, "regression full search");
    int mates = 0;
    for (auto &line : t.lines) {
        if (line.pv[0].uci() == "d7d1") {
            require(line.score == MATE - 6, "Qd1 mate in 3");
            ++mates;
        }
        if (line.pv[0].uci() == "g7f6") {
            require(line.score == MATE - 4, "gxf6 mate in 2");
            ++mates;
        }
    }
    require(mates == 2, "both defenses");
    std::cout << "Engine tests OK\n";
}
