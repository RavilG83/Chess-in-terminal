#include "chess.hpp"

namespace chess {
namespace {
constexpr int steps[][2] = {{1, 0}, {-1, 0}, {0, 1},  {0, -1},  // ладья
                            {1, 1}, {-1, 1}, {1, -1}, {-1, -1}, // слон
                            {1, 2}, {-1, 2}, {1, -2}, {-1, -2}, // конь
                            {2, 1}, {-2, 1}, {2, -1}, {-2, -1}};

Square pop(Bitboard &mask) {
    Square s = std::countr_zero(mask);
    mask &= mask - 1;
    return s;
}

struct Tables {
    Bitboard rays[8][64]{}, knight[64]{}, king[64]{}, pawn[2][64]{};
    constexpr Tables() {
        for (int s = 0; s < 64; ++s)
            for (int i = 0; i < 16; ++i) {
                auto [dx, dy] = steps[i];
                int x = s % 8 + dx, y = s / 8 + dy;
                for (int d = 1; x >= 0 && x < 8 && y >= 0 && y < 8; ++d, x += dx, y += dy) {
                    auto b = bit(8 * y + x);
                    if (i >= 8) {
                        knight[s] |= b;
                        break;
                    }
                    rays[i][s] |= b;
                    if (d == 1) {
                        king[s] |= b;
                        if (i >= 4)
                            pawn[dy > 0 ? White : Black][s] |= b;
                    }
                }
            }
    }
};
constexpr Tables tab;

// Убираем продолжение луча за первой занятой клеткой.
inline Bitboard ray(int i, int s, Bitboard all) {
    auto r = tab.rays[i][s], blockers = r & all;
    if (!blockers)
        return r;
    int first = (i == 0 || i == 2 || i == 4 || i == 5) ? std::countr_zero(blockers)
                                                       : 63 - std::countl_zero(blockers);
    return r ^ tab.rays[i][first];
}
inline Bitboard straight(int s, Bitboard all) {
    return ray(0, s, all) | ray(1, s, all) | ray(2, s, all) | ray(3, s, all);
}
inline Bitboard diagonal(int s, Bitboard all) {
    return ray(4, s, all) | ray(5, s, all) | ray(6, s, all) | ray(7, s, all);
}
} // namespace
Bitboard attacks(Piece t, Square s, Color c, Bitboard all) {
    switch (t) {
    case Pawn:
        return tab.pawn[c][s];
    case Knight:
        return tab.knight[s];
    case King:
        return tab.king[s];
    case Rook:
        return straight(s, all);
    case Bishop:
        return diagonal(s, all);
    case Queen:
        return straight(s, all) | diagonal(s, all);
    default:
        return 0;
    }
}
namespace {
void castles(const Position &p, Bitboard occupied, MoveList &moves) {
    Color c = p.turn;
    int k = c == White ? 4 : 60;
    if (!(p.pieces[c][King] & bit(k)) || in_check(p, c))
        return;
    for (int d : {1, -1}) {
        int right = c == White ? (d == 1 ? WK : WQ) : (d == 1 ? BK : BQ);
        int rook = d == 1 ? k + 3 : k - 4;
        if (!(p.rights & right) || !(p.pieces[c][Rook] & bit(rook)))
            continue;
        Bitboard path = bit(k + d) | bit(k + 2 * d);
        if (d == -1)
            path |= bit(k - 3);
        if (occupied & path)
            continue;
        if (in_check(p.after({k, k + d}), c))
            continue;
        moves.push_back({k, k + 2 * d});
    }
}
} // namespace

bool attacked(const Position &p, Square s, Color by) {
    Bitboard all = p.occupied(White) | p.occupied(Black);
    const auto &a = p.pieces[by];
    return (tab.pawn[other(by)][s] & a[Pawn]) || (tab.knight[s] & a[Knight]) ||
           (tab.king[s] & a[King]) || (straight(s, all) & (a[Rook] | a[Queen])) ||
           (diagonal(s, all) & (a[Bishop] | a[Queen]));
}

bool in_check(const Position &p, Color c) {
    return attacked(p, std::countr_zero(p.pieces[c][King]), other(c));
}

MoveList legal_moves(const Position &p) {
    MoveList moves;
    Color c = p.turn;
    Bitboard own = p.occupied(c), enemy = p.occupied(other(c));
    Bitboard all = own | enemy;
    int step = c == White ? 8 : -8;
    for (Piece piece : {Pawn, Knight, Bishop, Rook, Queen, King}) {
        Bitboard sources = p.pieces[c][piece];
        while (sources) {
            Square from = pop(sources);
            Bitboard targets = attacks(piece, from, c, all) & ~own;
            if (piece == Pawn) {
                targets &= enemy | (p.ep == none ? 0 : bit(p.ep));
                if (!(all & bit(from + step))) {
                    targets |= bit(from + step);
                    if (from / 8 == (c == White ? 1 : 6) && !(all & bit(from + 2 * step)))
                        targets |= bit(from + 2 * step);
                }
            }
            while (targets) {
                Square to = pop(targets);
                if (piece == Pawn && (to / 8 == 0 || to / 8 == 7)) {
                    for (Piece choice : {Queen, Rook, Bishop, Knight})
                        moves.push_back({from, to, choice});
                } else {
                    moves.push_back({from, to});
                }
            }
        }
    }
    if (p.rights)
        castles(p, all, moves);

    // Без шаха проверка нужна только королю, потенциально связанным фигурам и взятию на проходе.
    int k = std::countr_zero(p.pieces[c][King]);
    Bitboard risky = (straight(k, all) | diagonal(k, all) | bit(k)) & own;
    if (in_check(p, c))
        risky = own;
    int n = 0;
    for (auto m : moves) {
        if (((bit(m.from) & risky) || m.to == p.ep) && in_check(p.after(m), c))
            continue;
        moves[n++] = m;
    }
    moves.n = n;
    return moves;
}
} // namespace chess
