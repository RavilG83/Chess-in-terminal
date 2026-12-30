#include "chess.hpp"

#include <iostream>
#include <stdexcept>

using namespace chess;

std::uint64_t perft(const Position& p, int depth) {
    if (depth == 0) {
        return 1;
    }

    auto moves = legal_moves(p);

    if (depth == 1) {
        return moves.size();
    }

    std::uint64_t count = 0;

    for (Move m : moves) {
        count += perft(p.after(m), depth - 1);
    }

    return count;
}

void require(bool ok, const char* name) {
    if (!ok) {
        throw std::runtime_error(name);
    }
}

Position play(Position p, std::string text) {
    for (Move m : legal_moves(p)) {
        if (m.uci() == text) {
            return p.after(m);
        }
    }

    throw std::runtime_error(text);
}

int main() {
    Position start = Position::start();

    // Perft
    int depth = 0;

    for (int expected : {20, 400, 8902, 197281, 4865609}) {
        auto count = perft(start, ++depth);

        std::cout << depth << " " << count << std::endl;

        require(
            count == static_cast<unsigned>(expected),
            "perft"
        );
    }

    // Взятие на проходе
    Position p = start;

    for (auto s : {"e2e4", "a7a6", "e4e5", "d7d5", "e5d6"}) {
        p = play(p, s);
    }

    require(
        p.at(Black, 35) == Empty &&
        p.at(White, 43) == Pawn,
        "en passant"
    );

    // Мат
    p = start;

    for (auto s : {"f2f3", "e7e5", "g2g4", "d8h4"}) {
        p = play(p, s);
    }

    require(
        legal_moves(p).empty() && in_check(p, White),
        "mate"
    );

    // Рокировки
    p = {};

    p.pieces[White][King] = bit(4);
    p.pieces[Black][King] = bit(60);
    p.pieces[White][Rook] = bit(0) | bit(7);

    p.rights = WK | WQ;

    require(
        play(p, "e1c1").at(White, 3) == Rook,
        "long castle"
    );

    require(
        play(p, "e1g1").at(White, 5) == Rook,
        "short castle"
    );

    // Запрет рокировки через шах
    p.pieces[Black][Rook] = bit(61);

    for (auto m : legal_moves(p)) {
        require(
            m.uci() != "e1g1",
            "castle through check"
        );
    }

    // Превращение пешки
    p = {};

    p.pieces[White][King] = bit(4);
    p.pieces[Black][King] = bit(60);
    p.pieces[White][Pawn] = bit(48);

    for (auto piece : {Queen, Rook, Bishop, Knight}) {
        Move promotion{48, 56, piece};

        require(
            play(p, promotion.uci()).at(White, 56) == piece,
            "promotion"
        );
    }

    // Пат
    p = {};

    p.pieces[White][King] = bit(42);
    p.pieces[White][Queen] = bit(41);
    p.pieces[Black][King] = bit(56);

    p.turn = Black;

    require(
        legal_moves(p).empty() && !in_check(p, Black),
        "stalemate"
    );

    std::cout << "All tests passed!\n";
}
