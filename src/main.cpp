#include "chess.hpp"
#include "engine.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <utility>
#include <vector>
#include <unistd.h>

using namespace chess;
using std::cout;
using std::string;

// Настройки движка
constexpr int MAX_DEPTH = 12;
constexpr int THINK_MS = 1500;
constexpr int TOP_MOVES = 3;

static_assert(MAX_DEPTH > 0 && THINK_MS > 0 && TOP_MOVES > 0);

// Состояние партии
struct State {
    Position pos = Position::start();
    Move last{none, none};
    string san;
};

// Преобразование хода в SAN
string san(
    const Position& p,
    Move m,
    const std::vector<Move>& moves
) {
    Piece t = p.at(p.turn, m.from);

    bool capture = p.at(other(p.turn), m.to) != Empty ||
                   (t == Pawn && m.to == p.ep);

    char file = 'a' + m.from % 8;
    char rank = '1' + m.from / 8;

    string s;

    // Рокировка
    if (t == King && std::abs(m.to - m.from) == 2) {
        s = m.to > m.from ? "O-O" : "O-O-O";
    } else {
        if (t == Pawn) {
            if (capture) {
                s += file;
            }
        } else {
            s += "PNBRQK"[t];

            bool ambiguous = false;
            bool sameFile = false;
            bool sameRank = false;

            // Разрешение неоднозначности
            for (Move a : moves) {
                if (a.from == m.from ||
                    a.to != m.to ||
                    p.at(p.turn, a.from) != t) {
                    continue;
                }

                ambiguous = true;

                sameFile |= a.from % 8 == m.from % 8;
                sameRank |= a.from / 8 == m.from / 8;
            }

            if (ambiguous && (!sameFile || sameRank)) {
                s += file;
            }

            if (sameFile) {
                s += rank;
            }
        }

        // Взятие
        if (capture) {
            s += 'x';
        }

        // Конечная клетка
        s += m.uci().substr(2, 2);

        // Превращение пешки
        if (m.promotion != Empty) {
            s += '=';
            s += "PNBRQK"[m.promotion];
        }
    }

    // Шах или мат
    Position next = p.after(m);

    if (in_check(next, next.turn)) {
        s += legal_moves(next).empty() ? '#' : '+';
    }

    return s;
}

// Отрисовка шахматной доски
void draw(const State& state, bool color, bool check) {
    const auto& p = state.pos;

    const char* icons[] = {
        "♟", "♞", "♝", "♜", "♛", "♚", " "
    };

    const char* files = "    a  b  c  d  e  f  g  h\n";

    if (color) {
        cout << "\033[2J\033[H";
    }

    cout << files;

    auto white = p.occupied(White);

    for (int y = 7; y >= 0; --y) {
        cout << y + 1 << "  ";

        for (int x = 0; x < 8; ++x) {
            int sq = 8 * y + x;

            Color c = (white & bit(sq))
                ? White
                : Black;

            Piece t = p.at(c, sq);

            // ASCII-режим
            if (!color) {
                cout << ' '
                     << (c == White ? "PNBRQK." : "pnbrqk.")[t]
                     << ' ';

                continue;
            }

            // Цвет клетки
            int bg = (x + y) % 2 ? 109 : 66;

            // Подсветка последнего хода
            if (sq == state.last.from) {
                bg = 136;
            }

            if (sq == state.last.to) {
                bg = 178;
            }

            // Подсветка шаха
            if (check && c == p.turn && t == King) {
                bg = 167;
            }

            // Цвет фигуры
            int fg = c == White ? 231 : 16;

            cout << "\033[48;5;" << bg
                 << ";38;5;" << fg
                 << "m "
                 << icons[t]
                 << " \033[0m";
        }

        cout << "  " << y + 1 << '\n';
    }

    cout << files << '\n';
}

// Итеративное углубление
void print_analysis(const Position& p) {
    using namespace std::chrono;

    auto root = legal_moves(p);

    if (root.empty()) {
        return;
    }

    auto start = engine::Clock::now();

    engine::Limits limits{
        start + milliseconds(THINK_MS)
    };

    std::vector<engine::Line> best;

    cout << "\nАнализ позиции...\n\n";

    for (int d = 1; d <= MAX_DEPTH; ++d) {
        try {
            auto lines = engine::analyze(
                p,
                d,
                limits,
                best,
                TOP_MOVES
            );

            if (engine::Clock::now() >= limits.deadline) {
                break;
            }

            best = std::move(lines);

        } catch (const engine::Timeout&) {
            break;
        }

        // Результат текущей итерации
        cout << "Глубина " << d
             << "  "
             << engine::format(best.front().score)
             << "  "
             << san(p, best.front().pv.front(), root)
             << "  узлов: "
             << limits.nodes
             << std::endl;

        // Мат в один ход
        if (std::abs(best.front().score) == engine::MATE - 1) {
            break;
        }
    }

    // Статистика
    auto us = duration_cast<microseconds>(
        engine::Clock::now() - start
    ).count();

    cout << "\nВремя: " << us / 1000 << " мс";
    cout << "  Узлов: " << limits.nodes;

    if (us > 0) {
        cout << "  NPS: "
             << limits.nodes * 1000000ULL / us;
    }

    cout << '\n';

    if (best.empty()) {
        cout << "Не завершена глубина 1. Увеличь THINK_MS.\n";
        return;
    }

    // Лучшие продолжения
    cout << "\nЛучшие продолжения:\n\n";

    for (std::size_t i = 0; i < best.size(); ++i) {
        Position q = p;

        cout << i + 1 << ") "
             << engine::format(best[i].score)
             << "  ";

        for (Move m : best[i].pv) {
            cout << san(q, m, legal_moves(q))
                 << ' ';

            q = q.after(m);
        }

        cout << '\n';
    }

    cout << "\nЛучший ход: "
         << san(p, best.front().pv.front(), root)
         << "  Оценка: "
         << engine::format(best.front().score)
         << "\n\n";
}

int main(int argc, char** argv) {
    bool color = isatty(STDOUT_FILENO) &&
                 !std::getenv("NO_COLOR");

    // Автоматический анализ включён по умолчанию
    bool autoAnalysis = true;

    // Аргументы командной строки
    for (int i = 1; i < argc; ++i) {
        if (string(argv[i]) == "--ascii") {
            color = false;
        }

        if (string(argv[i]) == "--no-auto") {
            autoAnalysis = false;
        }
    }

    std::vector<State> history(1);

    while (true) {
        const auto& state = history.back();
        const auto& p = state.pos;

        auto moves = legal_moves(p);

        bool check = in_check(p, p.turn);

        draw(state, color, check);

        // Информация о позиции
        cout << "Ход: " << p.fullmove
             << "  Легальных ходов: "
             << moves.size() << '\n';

        if (history.size() > 1) {
            cout << "Последний ход: "
                 << state.san << '\n';
        }

        cout << "\n";
        cout << "moves  history  eval  go  auto  undo  new  help  quit\n";

        cout << "Автоанализ: "
             << (autoAnalysis ? "ON" : "OFF")
             << '\n';

        // Проверка завершения партии
        if (moves.empty()) {
            if (check) {
                cout << "Мат! Победили "
                     << (p.turn == White ? "чёрные" : "белые")
                     << '\n';
            } else {
                cout << "Пат! Ничья.\n";
            }
        } else {
            if (check) {
                cout << "Шах!\n";
            }

            // Автоматический анализ позиции
            if (autoAnalysis) {
                print_analysis(p);
            }
        }

        while (true) {
            cout << (moves.empty()
                ? "> "
                : p.turn == White
                    ? "Белые > "
                    : "Чёрные > ");

            string input;

            if (!(std::cin >> input) || input == "quit") {
                return 0;
            }

            // Переключение автоматического анализа
            if (input == "auto") {
                autoAnalysis = !autoAnalysis;

                cout << "Автоанализ: "
                     << (autoAnalysis ? "ON" : "OFF")
                     << '\n';

                if (autoAnalysis && !moves.empty()) {
                    print_analysis(p);
                }

                continue;
            }

            // Новая партия
            if (input == "new") {
                history.resize(1);
                break;
            }

            // Отмена последнего хода
            if (input == "undo") {
                if (history.size() == 1) {
                    continue;
                }

                history.pop_back();

                break;
            }

            // Справка
            if (input == "help") {
                cout << "\nДоступные команды:\n\n";

                cout << "  moves    Все легальные ходы\n";
                cout << "  history  История партии\n";
                cout << "  eval     Статическая оценка\n";
                cout << "  go       Анализ движком\n";
                cout << "  auto     Переключить автоанализ\n";
                cout << "  undo     Отменить ход\n";
                cout << "  new      Новая партия\n";
                cout << "  help     Список команд\n";
                cout << "  quit     Выход\n";

                cout << "\nПримеры ходов:\n\n";

                cout << "  e4       Ход пешки\n";
                cout << "  Nf3      Ход коня\n";
                cout << "  Bc4      Ход слона\n";
                cout << "  Qxd5     Взятие ферзём\n";
                cout << "  O-O      Короткая рокировка\n";
                cout << "  O-O-O    Длинная рокировка\n";
                cout << "  e8=Q     Превращение пешки\n";

                cout << '\n';

                continue;
            }

            // История партии
            if (input == "history") {
                cout << "\nИстория партии:\n\n";

                for (std::size_t i = 1; i < history.size(); ++i) {
                    if (i % 2) {
                        cout << (i + 1) / 2 << ". ";
                    }

                    cout << history[i].san << ' ';
                }

                if (moves.empty()) {
                    cout << (!check
                        ? "1/2-1/2"
                        : p.turn == White
                            ? "0-1"
                            : "1-0");
                }

                cout << "\n\n";

                continue;
            }

            // Все легальные ходы
            if (input == "moves") {
                cout << '\n';

                for (Move m : moves) {
                    cout << san(p, m, moves) << ' ';
                }

                cout << "\n\n";

                continue;
            }

            // Завершённая партия
            if (moves.empty()) {
                cout << "Партия завершена. "
                     << "Используй new или undo.\n";

                continue;
            }

            // Статическая оценка
            if (input == "eval") {
                cout << "\nСтатическая оценка: "
                     << engine::format(engine::evaluate(p))
                     << "\n\n";

                continue;
            }

            // Ручной анализ
            if (input == "go") {
                print_analysis(p);
                continue;
            }

            // Поддержка рокировки через ноль
            std::replace(
                input.begin(),
                input.end(),
                '0',
                'O'
            );

            bool found = false;

            // Поиск хода среди легальных
            for (Move m : moves) {
                string name = san(p, m, moves);

                string shortName = name;

                // Разрешаем не указывать шах и мат
                if (name.back() == '+' || name.back() == '#') {
                    shortName.pop_back();
                }

                if (input == name ||
                    input == shortName ||
                    input == m.uci()) {

                    history.push_back({
                        p.after(m),
                        m,
                        name
                    });

                    found = true;

                    break;
                }
            }

            if (found) {
                break;
            }

            cout << "Недопустимый ход. Введи moves.\n";
        }
    }
}
