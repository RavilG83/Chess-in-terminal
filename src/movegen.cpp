#include "chess.hpp"

namespace chess {

namespace {

constexpr int steps[][2] = {
    // Ладья
    {1, 0},
    {-1, 0},
    {0, 1},
    {0, -1},

    // Слон
    {1, 1},
    {-1, 1},
    {1, -1},
    {-1, -1},

    // Конь
    {1, 2},
    {-1, 2},
    {1, -2},
    {-1, -2},
    {2, 1},
    {-2, 1},
    {2, -1},
    {-2, -1}
};

Square pop(Bitboard& mask) {
    Square s = std::countr_zero(mask);

    mask &= mask - 1;

    return s;
}

Bitboard attacks(
    Piece piece,
    Square from,
    Color c,
    Bitboard occupied
) {
    Bitboard result = 0;

    int begin = piece == Knight ? 8
        : piece == Bishop || piece == Pawn ? 4
        : 0;

    int end = piece == Knight ? 16
        : piece == Rook ? 4
        : 8;

    for (int i = begin; i < end; ++i) {
        auto [dx, dy] = steps[i];

        // Пешки атакуют только вперёд по диагонали
        if (piece == Pawn && dy != (c == White ? 1 : -1)) {
            continue;
        }

        int x = from % 8 + dx;
        int y = from / 8 + dy;

        while (x >= 0 && x < 8 && y >= 0 && y < 8) {
            Bitboard target = bit(8 * y + x);

            result |= target;

            // Останавливаемся при встрече с фигурой
            // или если фигура не является дальнобойной
            if ((target & occupied) ||
                piece == Knight ||
                piece == King ||
                piece == Pawn) {
                break;
            }

            x += dx;
            y += dy;
        }
    }

    return result;
}

void castles(
    const Position& p,
    Bitboard occupied,
    std::vector<Move>& moves
) {
    Color c = p.turn;

    int k = c == White ? 4 : 60;

    // Король должен находиться на исходной клетке
    // и не находиться под шахом
    if (!(p.pieces[c][King] & bit(k)) || in_check(p, c)) {
        return;
    }

    for (int d : {1, -1}) {
        int right = c == White
            ? (d == 1 ? WK : WQ)
            : (d == 1 ? BK : BQ);

        int rook = d == 1
            ? k + 3
            : k - 4;

        // Проверяем право на рокировку и наличие ладьи
        if (!(p.rights & right) ||
            !(p.pieces[c][Rook] & bit(rook))) {
            continue;
        }

        Bitboard path = bit(k + d) | bit(k + 2 * d);

        if (d == -1) {
            path |= bit(k - 3);
        }

        // Между королём и ладьёй нет фигур
        if (occupied & path) {
            continue;
        }

        // Король не проходит через атакованную клетку
        if (in_check(p.after({k, k + d}), c)) {
            continue;
        }

        moves.push_back({k, k + 2 * d});
    }
}

}

bool attacked(
    const Position& p,
    Square s,
    Color by
) {
    Bitboard all = p.occupied(White) | p.occupied(Black);

    for (Piece piece : {Pawn, Knight, Bishop, Rook, Queen, King}) {
        if (attacks(piece, s, other(by), all)
            & p.pieces[by][piece]) {
            return true;
        }
    }

    return false;
}

bool in_check(const Position& p, Color c) {
    Square king = std::countr_zero(p.pieces[c][King]);

    return attacked(p, king, other(c));
}

std::vector<Move> legal_moves(const Position& p) {
    std::vector<Move> moves;

    Color c = p.turn;

    Bitboard own = p.occupied(c);
    Bitboard enemy = p.occupied(other(c));
    Bitboard all = own | enemy;

    int step = c == White ? 8 : -8;

    for (Piece piece : {Pawn, Knight, Bishop, Rook, Queen, King}) {
        Bitboard sources = p.pieces[c][piece];

        while (sources) {
            Square from = pop(sources);

            Bitboard targets = attacks(piece, from, c, all) & ~own;

            // Особая логика пешек
            if (piece == Pawn) {
                // Взятия и взятие на проходе
                targets &= enemy | (p.ep == none ? 0 : bit(p.ep));

                // Ход на одну клетку
                if (!(all & bit(from + step))) {
                    targets |= bit(from + step);

                    // Ход на две клетки
                    if (from / 8 == (c == White ? 1 : 6) &&
                        !(all & bit(from + 2 * step))) {
                        targets |= bit(from + 2 * step);
                    }
                }
            }

            while (targets) {
                Square to = pop(targets);

                // Превращение пешки
                if (piece == Pawn && (to / 8 == 0 || to / 8 == 7)) {
                    for (Piece choice : {Queen, Rook, Bishop, Knight}) {
                        moves.push_back({from, to, choice});
                    }
                } else {
                    moves.push_back({from, to});
                }
            }
        }
    }

    // Добавляем возможные рокировки
    if (p.rights) {
        castles(p, all, moves);
    }

    // Удаляем ходы, после которых собственный король под шахом
    std::erase_if(moves, [&](Move m) {
        return in_check(p.after(m), c);
    });

    return moves;
}

}
