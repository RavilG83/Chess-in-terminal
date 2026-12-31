#pragma once

#include <array>
#include <bit>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace chess {
using Bitboard = std::uint64_t;
using Square = int; // a1 = 0, h1 = 7, a8 = 56, h8 = 63
constexpr Square none = -1;
constexpr Bitboard bit(Square s) { return Bitboard{1} << s; }

enum Color { White, Black };
constexpr Color other(Color c) { return c == White ? Black : White; }
enum Piece { Pawn, Knight, Bishop, Rook, Queen, King, Empty };
enum Right { WK = 1, WQ = 2, BK = 4, BQ = 8 };

struct Move {
    Square from = none, to = none;
    bool operator==(const Move &) const = default;
    Piece promotion = Empty;
    std::string uci() const;
};

struct Position {
    std::array<std::array<Bitboard, 6>, 2> pieces{};
    Color turn = White;
    int rights = 0;
    Square ep = none; // поле взятия на проходе
    int halfmove = 0;
    int fullmove = 1;

    static Position start();
    Bitboard occupied(Color c) const;
    Piece at(Color c, Square s) const;
    // Принимает ход генератора. Исходную позицию оставляет без изменений.
    Position after(Move m) const;
};

bool attacked(const Position &p, Square s, Color by);
bool in_check(const Position &p, Color c);
struct MoveList {
    std::array<Move, 256> data;
    int n = 0;
    void push_back(Move m) {
        if (n == 256)
            throw std::length_error("move list overflow");
        data[n++] = m;
    }
    int size() const { return n; }
    bool empty() const { return !n; }
    Move &operator[](int i) { return data[i]; }
    Move *begin() { return data.data(); }
    Move *end() { return begin() + n; }
    const Move *begin() const { return data.data(); }
    const Move *end() const { return begin() + n; }
};
Bitboard attacks(Piece t, Square sq, Color c, Bitboard occupied);
std::uint64_t zobrist(const Position &);
MoveList legal_moves(const Position &p);
} // namespace chess
