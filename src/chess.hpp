#pragma once

#include <array>
#include <bit>
#include <cstdint>
#include <string>
#include <vector>

namespace chess {

using Bitboard = std::uint64_t;
using Square = int;

constexpr Square none = -1;

constexpr Bitboard bit(Square s) {
    return Bitboard{1} << s;
}

enum Color {
    White,
    Black
};

constexpr Color other(Color c) {
    return c == White ? Black : White;
}

enum Piece {
    Pawn,
    Knight,
    Bishop,
    Rook,
    Queen,
    King,
    Empty
};

enum Right {
    WK = 1,
    WQ = 2,
    BK = 4,
    BQ = 8
};

struct Move {
    Square from, to;
    Piece promotion = Empty;

    std::string uci() const;
};

struct Position {
    std::array<std::array<Bitboard, 6>, 2> pieces{};

    Color turn = White;

    int rights = 0;
    Square ep = none;

    int halfmove = 0;
    int fullmove = 1;

    static Position start();

    Bitboard occupied(Color c) const;

    Piece at(Color c, Square s) const;

    Position after(Move m) const;
};

bool attacked(const Position& p, Square s, Color by);

bool in_check(const Position& p, Color c);

std::vector<Move> legal_moves(const Position& p);

}
