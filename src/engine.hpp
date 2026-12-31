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

// Остановка поиска по времени
struct Timeout {};

struct Limits {
    Clock::time_point deadline;

    std::uint64_t nodes = 0;
};

// Оценки для миттельшпиля и эндшпиля
struct Score {
    int mg;
    int eg;
};

// Piece-Square Tables
inline constexpr auto pst = [] {
    std::array<std::array<Score, 64>, 6> table{};

    for (int s = 0; s < 64; ++s) {
        int x = s % 8;
        int y = s / 8;

        int f = std::min(x, 7 - x);
        int r = std::min(y, 7 - y);

        int center = f + r;

        table[Pawn][s] = {
            4 * f + (f == 3 && y >= 3 ? 18 : 0),
            6 * y
        };

        table[Knight][s] = {
            10 * center - 35,
            7 * center - 25
        };

        table[Bishop][s] = {
            4 * center - 14,
            4 * center - 12
        };

        table[Rook][s] = {
            y == 6 ? 22 : 0,
            3 * y
        };

        table[Queen][s] = {
            2 * center - 4 * y,
            4 * center
        };

        table[King][s] = {
            -12 * y - 9 * f,
            12 * center - 36
        };
    }

    return table;
}();

// Маска вертикали
inline Bitboard file_mask(int x) {
    return x < 0 || x > 7
        ? 0
        : 0x0101010101010101ULL << x;
}

// Поля, атакуемые фигурой
inline Bitboard area(
    Piece t,
    int s,
    Color c,
    Bitboard all
) {
    constexpr int dirs[][2] = {
        {1, 0},
        {-1, 0},
        {0, 1},
        {0, -1},

        {1, 1},
        {1, -1},
        {-1, 1},
        {-1, -1},

        {2, 1},
        {2, -1},
        {-2, 1},
        {-2, -1},
        {1, 2},
        {1, -2},
        {-1, 2},
        {-1, -2}
    };

    int first = t == Knight ? 8
        : (t == Pawn || t == Bishop) ? 4
        : 0;

    int end = t == Knight ? 16
        : t == Rook ? 4
        : 8;

    Bitboard mask = 0;

    for (int i = first; i < end; ++i) {
        auto [dx, dy] = dirs[i];

        if (t == Pawn && dy != (c == White ? 1 : -1)) {
            continue;
        }

        int x = s % 8 + dx;
        int y = s / 8 + dy;

        while (x >= 0 && x < 8 && y >= 0 && y < 8) {
            auto b = bit(8 * y + x);

            mask |= b;

            if ((b & all) ||
                t == Pawn ||
                t == Knight ||
                t == King) {
                break;
            }

            x += dx;
            y += dy;
        }
    }

    return mask;
}

// Статическая оценка позиции
inline int evaluate(const Position& p) {
    // Вес фигур для определения стадии партии
    constexpr int weight[] = {
        0, 1, 1, 2, 4, 0
    };

    // Коэффициенты мобильности
    constexpr int mobility[] = {
        0, 4, 4, 2, 1, 0
    };

    // Коэффициенты атаки на короля
    constexpr int danger[] = {
        4, 5, 5, 7, 10, 0
    };

    // Бонусы проходных пешек
    constexpr int passed[] = {
        0, 0, 8, 16, 30, 55, 95, 0
    };

    auto all = p.occupied(White) | p.occupied(Black);

    int mg = 0;
    int eg = 0;
    int phase = 0;

    for (Color c : {White, Black}) {
        Color enemy = other(c);

        auto own = p.occupied(c);

        auto pawns = p.pieces[c][Pawn];
        auto foes = p.pieces[enemy][Pawn];

        int king = std::countr_zero(p.pieces[c][King]);
        int target = std::countr_zero(p.pieces[enemy][King]);

        // Клетки вокруг вражеского короля
        auto ring = area(King, target, enemy, all);

        int sign = c == White ? 1 : -1;

        int a = 0;
        int b = 0;

        int pressure = 0;
        int attackers = 0;

        // Преимущество двух слонов
        if (std::popcount(p.pieces[c][Bishop]) >= 2) {
            a += 28;
            b += 40;
        }

        // Анализ пешечной структуры
        for (int x = 0; x < 8; ++x) {
            int n = std::popcount(pawns & file_mask(x));

            // Сдвоенные пешки
            if (n > 1) {
                a -= 13 * (n - 1);
                b -= 20 * (n - 1);
            }

            // Пешечное прикрытие короля
            if (std::abs(x - king % 8) <= 1) {
                int y = king / 8 + (c == White ? 1 : -1);

                if (y >= 0 &&
                    y < 8 &&
                    (pawns & bit(8 * y + x))) {
                    a += 15;
                }

                // Отсутствие собственной пешки
                // на вертикали возле короля
                if (!(pawns & file_mask(x))) {
                    a -= 18;
                }
            }
        }

        // Анализ расположения фигур
        for (Piece t : {Pawn, Knight, Bishop, Rook, Queen, King}) {
            auto mask = p.pieces[c][t];

            while (mask) {
                int s = std::countr_zero(mask);

                mask &= mask - 1;

                // Отражение доски для чёрных
                int rel = c == White ? s : s ^ 56;

                int x = s % 8;
                int y = rel / 8;

                phase += weight[t];

                auto attacks = area(t, s, c, all);

                // Мобильность фигуры
                int active = mobility[t] *
                    std::popcount(attacks & ~own);

                // Материал, PST и мобильность
                a += value[t] + pst[t][rel].mg + active;
                b += value[t] + pst[t][rel].eg + active;

                // Атака на зону вражеского короля
                if (t != King && (attacks & ring)) {
                    pressure += danger[t] *
                        std::popcount(attacks & ring);

                    ++attackers;
                }

                // Ладьи на открытых и полуоткрытых вертикалях
                if (t == Rook && !(pawns & file_mask(x))) {
                    a += (foes & file_mask(x)) ? 12 : 24;
                }

                if (t != Pawn) {
                    continue;
                }

                auto adjacent = file_mask(x - 1) |
                                file_mask(x + 1);

                // Изолированные пешки
                if (!(adjacent & pawns)) {
                    a -= 12;
                    b -= 16;
                }

                // Поля перед пешкой
                Bitboard ahead = c == White
                    ? (~0ULL << (8 * (s / 8)) << 8)
                    : (bit(8 * (s / 8)) - 1);

                // Проходные пешки
                if (!(foes & ahead & (adjacent | file_mask(x)))) {
                    a += passed[y] / 2;
                    b += passed[y];
                }
            }
        }

        // Совместная атака нескольких фигур
        a += pressure * std::min(attackers, 4) / 2;

        mg += sign * a;
        eg += sign * b;
    }

    phase = std::min(phase, 24);

    // Плавный переход между стадиями партии
    return (mg * phase + eg * (24 - phase)) / 24;
}

// Move Ordering
inline int priority(const Position& p, Move m) {
    Piece victim = p.at(other(p.turn), m.to);
    Piece attacker = p.at(p.turn, m.from);

    // Взятие на проходе
    if (attacker == Pawn && m.to == p.ep) {
        victim = Pawn;
    }

    int gain = value[m.promotion];

    // MVV-LVA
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
    Limits& limits,
    bool evaded = false
) {
    // Контроль времени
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

    // Проверяем возможность мата в один ход
    // после ответа противника на шах
    if (evaded && depth <= 0) {
        for (Move m : moves) {
            auto q = p.after(m);

            if (in_check(q, q.turn) &&
                legal_moves(q).empty()) {

                return {
                    MATE - ply - 1,
                    {m}
                };
            }
        }
    }

    Line best{-INF, {}};

    // Quiescence Search
    if (depth <= 0 && !check) {
        best.score = p.turn == White
            ? evaluate(p)
            : -evaluate(p);

        if (depth <= -4 || best.score >= beta) {
            return best;
        }

        alpha = std::max(alpha, best.score);

        // Оставляем взятия и превращения
        std::erase_if(moves, [&](Move m) {
            return priority(p, m) == 0;
        });
    }

    // Защита от чрезмерной рекурсии
    if (ply >= 64) {
        return {0, {}};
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
            limits,
            check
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

// Поиск лучших продолжений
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

    bool check = in_check(p, p.turn);

    // Переставляем лучшие ходы прошлой итерации вперёд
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
            limits,
            check
        );

        line.score = -line.score;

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

    // Оценка с точки зрения белых
    if (p.turn == Black) {
        for (auto& line : top) {
            line.score = -line.score;
        }
    }

    return top;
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
