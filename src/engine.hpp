#pragma once

#include "chess.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <utility>

namespace chess::engine {

using Clock = std::chrono::steady_clock;

constexpr int INF = 32000;
constexpr int MATE = 30000;

constexpr int value[] = {
    100, 320, 330, 500, 900, 0, 0
};

// Вариант продолжения партии
struct Line {
    int score;
    std::vector<Move> pv;
};

// Исключение для остановки поиска
struct Timeout {};

// Ограничения и статистика поиска
struct Limits {
    Clock::time_point deadline;

    std::uint64_t nodes = 0;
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

                // Материальная стоимость
                side += value[t];

                // Продвижение пешек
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

    // Взятие на проходе
    if (attacker == Pawn && m.to == p.ep) {
        victim = Pawn;
    }

    int gain = value[m.promotion];

    // Приоритет взятия дорогой фигуры дешёвой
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
    int ply,
    Limits& limits
) {
    // Проверяем ограничение времени
    if (Clock::now() >= limits.deadline) {
        throw Timeout{};
    }

    ++limits.nodes;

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

        // Ограничение дополнительной глубины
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
            ply + 1,
            limits
        );

        int score = -child.score;

        // Обновление лучшего варианта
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

// Поиск лучших продолжений на заданной глубине
inline std::vector<Line> analyze(
    const Position& p,
    int depth,
    Limits& limits,
    const std::vector<Line>& previous,
    std::size_t count
) {
    std::vector<Line> top;

    if (!count) {
        return top;
    }

    auto moves = legal_moves(p);

    // Сначала рассматриваем лучшие ходы прошлой итерации
    auto first = moves.begin();

    for (const auto& line : previous) {
        if (line.pv.empty()) {
            continue;
        }

        Move best = line.pv.front();

        auto it = std::find_if(
            first,
            moves.end(),
            [&](Move m) {
                return m.from == best.from &&
                       m.to == best.to &&
                       m.promotion == best.promotion;
            }
        );

        if (it != moves.end()) {
            std::iter_swap(first++, it);
        }
    }

    // Анализ корневых ходов
    for (Move m : moves) {
        int alpha = top.size() == count
            ? top.back().score
            : -INF;

        auto line = search(
            p.after(m),
            depth - 1,
            -INF,
            -alpha,
            1,
            limits
        );

        line.score = -line.score;

        // Ход не улучшает текущую тройку
        if (line.score <= alpha) {
            continue;
        }

        line.pv.insert(line.pv.begin(), m);

        auto it = std::find_if(
            top.begin(),
            top.end(),
            [&](const Line& a) {
                return a.score < line.score;
            }
        );

        top.insert(it, std::move(line));

        if (top.size() > count) {
            top.pop_back();
        }
    }

    // Переводим оценки к точке зрения белых
    if (p.turn == Black) {
        for (auto& line : top) {
            line.score = -line.score;
        }
    }

    return top;
}

// Форматирование оценки
inline std::string format(int score) {
    // Мат в несколько ходов
    if (std::abs(score) > MATE - 100) {
        int n = (MATE - std::abs(score) + 1) / 2;

        return (score > 0 ? "+M" : "-M")
            + std::to_string(n);
    }

    // Обычная оценка в пешках
    std::ostringstream out;

    out << std::showpos
        << std::fixed
        << std::setprecision(2)
        << score / 100.0;

    return out.str();
}

}
