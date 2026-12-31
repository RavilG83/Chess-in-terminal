#pragma once

#include "chess.hpp"

#include <algorithm>
#include <cstdlib>
#include <iomanip>
#include <sstream>

namespace chess::engine {

constexpr int INF = 32000;
constexpr int MATE = 30000;

constexpr int value[] = {
    100, 320, 330, 500, 900, 0, 0
};

struct Line {
    int score;
    std::vector<Move> pv;
};

// Статическая оценка позиции
inline int evaluate(const Position& p) {
    int total = 0;

    for (Color c : {White, Black}) {
        int side = 0;

        for (Piece t : {Pawn, Knight, Bishop, Rook, Queen, King}) {
            Bitboard b = p.pieces[c][t];

            while (b) {
                int s = std::countr_zero(b);

                b &= b - 1;

                int x = s % 8;
                int y = c == White ? s / 8 : 7 - s / 8;

                int center = 14
                    - std::abs(2 * x - 7)
                    - std::abs(2 * y - 7);

                // Материал
                side += value[t];

                // Продвижение и централизация пешек
                if (t == Pawn) {
                    side += 6 * y + 2 * center;
                }

                // Централизация коней
                if (t == Knight) {
                    side += 5 * center;
                }

                // Централизация слонов
                if (t == Bishop) {
                    side += 2 * center;
                }

                // Положение короля после рокировки
                if (t == King && y == 0 && (x == 6 || x == 2)) {
                    side += 30;
                }
            }
        }

        total += c == White ? side : -side;
    }

    return total;
}

// Приоритет хода для сортировки
inline int priority(const Position& p, Move m) {
    Piece victim = p.at(other(p.turn), m.to);
    Piece attacker = p.at(p.turn, m.from);

    if (attacker == Pawn && m.to == p.ep) {
        victim = Pawn;
    }

    int gain = value[m.promotion];

    if (victim != Empty) {
        gain += 10 * value[victim] - value[attacker];
    }

    return gain;
}

// Negamax + Alpha-Beta + Quiescence Search
inline Line search(
    const Position& p,
    int depth,
    int alpha,
    int beta,
    int ply
) {
    auto moves = legal_moves(p);

    bool check = in_check(p, p.turn);

    // Мат или пат
    if (moves.empty()) {
        return {
            check ? -MATE + ply : 0,
            {}
        };
    }

    Line best{-INF, {}};

    // Quiescence Search
    if (depth <= 0) {
        int score = p.turn == White
            ? evaluate(p)
            : -evaluate(p);

        // Ограничиваем дополнительную глубину
        if (depth <= -4) {
            return {score, {}};
        }

        if (!check) {
            best.score = score;

            alpha = std::max(alpha, score);

            if (alpha >= beta) {
                return best;
            }

            // Оставляем взятия и превращения
            std::erase_if(moves, [&](Move m) {
                return priority(p, m) == 0;
            });
        }
    }

    // Сортировка ходов
    std::sort(
        moves.begin(),
        moves.end(),
        [&](Move a, Move b) {
            return priority(p, a) > priority(p, b);
        }
    );

    for (Move m : moves) {
        auto child = search(
            p.after(m),
            depth - 1,
            -beta,
            -alpha,
            ply + 1
        );

        int score = -child.score;

        if (score > best.score) {
            best = {score, {m}};

            best.pv.insert(
                best.pv.end(),
                child.pv.begin(),
                child.pv.end()
            );
        }

        alpha = std::max(alpha, score);

        // Alpha-Beta отсечение
        if (alpha >= beta) {
            break;
        }
    }

    return best;
}

// Поиск и сортировка лучших вариантов
inline std::vector<Line> analyze(
    const Position& p,
    int depth
) {
    std::vector<Line> lines;

    for (Move m : legal_moves(p)) {
        auto line = search(
            p.after(m),
            depth - 1,
            -INF,
            INF,
            1
        );

        line.score = -line.score;

        line.pv.insert(line.pv.begin(), m);

        lines.push_back(line);
    }

    std::stable_sort(
        lines.begin(),
        lines.end(),
        [](const Line& a, const Line& b) {
            return a.score > b.score;
        }
    );

    // Переводим оценки к точке зрения белых
    for (auto& line : lines) {
        if (p.turn == Black) {
            line.score = -line.score;
        }
    }

    return lines;
}

// Форматирование оценки
inline std::string format(int score) {
    if (std::abs(score) > MATE - 100) {
        int n = (MATE - std::abs(score) + 1) / 2;

        return (score > 0 ? "+M" : "-M")
            + std::to_string(n);
    }

    std::ostringstream out;

    out << std::showpos
        << std::fixed
        << std::setprecision(2)
        << score / 100.0;

    return out.str();
}

}
