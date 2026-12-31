#include "chess.hpp"
#include "engine.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <unistd.h>

using namespace chess;
using std::cout;
using std::string;

constexpr int SEARCH_DEPTH = 3;
constexpr int TOP_MOVES = 3;

struct State {
    Position pos;
    Move last;
    string san;
};

// Преобразование хода в стандартную шахматную нотацию
string san(
    const Position& p,
    Move m,
    const std::vector<Move>& moves
) {
    Piece type = p.at(p.turn, m.from);

    bool capture = p.at(other(p.turn), m.to) != Empty ||
                   (type == Pawn && m.to == p.ep);

    string s;

    char file = 'a' + m.from % 8;
    char rank = '1' + m.from / 8;

    // Рокировка
    if (type == King && std::abs(m.to - m.from) == 2) {
        s = m.to > m.from ? "O-O" : "O-O-O";
    } else {
        if (type == Pawn) {
            if (capture) {
                s += file;
            }
        } else {
            s += "PNBRQK"[type];

            bool ambiguous = false;
            bool sameFile = false;
            bool sameRank = false;

            // Проверяем неоднозначность хода
            for (Move a : moves) {
                if (a.from == m.from ||
                    a.to != m.to ||
                    p.at(p.turn, a.from) != type) {
                    continue;
                }

                ambiguous = true;

                sameFile |= a.from % 8 == m.from % 8;
                sameRank |= a.from / 8 == m.from / 8;
            }

            if (ambiguous) {
                if (!sameFile || sameRank) {
                    s += file;
                }

                if (sameFile) {
                    s += rank;
                }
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

    // Шах и мат
    Position next = p.after(m);

    if (in_check(next, next.turn)) {
        s += legal_moves(next).empty() ? '#' : '+';
    }

    return s;
}

// Отрисовка шахматной доски
void draw(const State& state, bool color, bool check) {
    const Position& p = state.pos;

    const char* icons[] = {
        "♟", "♞", "♝", "♜", "♛", "♚", " "
    };

    const char* files = "    a  b  c  d  e  f  g  h\n";

    if (color) {
        cout << "\033[2J\033[H";
    }

    cout << '\n';
    cout << files;

    Bitboard white = p.occupied(White);

    for (int y = 7; y >= 0; --y) {
        cout << y + 1 << "  ";

        for (int x = 0; x < 8; ++x) {
            int sq = 8 * y + x;

            Color c = (white & bit(sq))
                ? White
                : Black;

            Piece piece = p.at(c, sq);

            // ASCII-режим
            if (!color) {
                cout << ' '
                     << (c == White ? "PNBRQK." : "pnbrqk.")[piece]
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

            // Подсветка короля под шахом
            if (check && c == p.turn && piece == King) {
                bg = 167;
            }

            // Цвет фигуры
            int fg = c == White ? 231 : 16;

            cout << "\033[48;5;" << bg
                 << ";38;5;" << fg
                 << "m "
                 << icons[piece]
                 << " \033[0m";
        }

        cout << "  " << y + 1 << '\n';
    }

    cout << files;
    cout << '\n';
}

// Вывод истории партии
void print_history(
    const std::vector<State>& history,
    bool finished,
    bool check
) {
    cout << "\nИстория партии:\n\n";

    for (size_t i = 1; i < history.size(); ++i) {
        if (i % 2) {
            cout << (i + 1) / 2 << ". ";
        }

        cout << history[i].san << ' ';
    }

    if (finished) {
        Color turn = history.back().pos.turn;

        cout << (!check
            ? "1/2-1/2"
            : turn == White
                ? "0-1"
                : "1-0");
    }

    cout << "\n\n";
}

// Статическая оценка позиции
void print_evaluation(const Position& p) {
    int score = engine::evaluate(p);

    cout << "\nОценка позиции: "
         << engine::format(score)
         << "\n\n";
}

// Анализ позиции движком
void print_analysis(const Position& p) {
    cout << "\nАнализ позиции...\n" << std::flush;

    auto lines = engine::analyze(p, SEARCH_DEPTH);

    cout << "Глубина поиска: " << SEARCH_DEPTH << "\n\n";

    for (size_t i = 0; i < lines.size() && i < TOP_MOVES; ++i) {
        Position q = p;

        cout << i + 1 << ") "
             << engine::format(lines[i].score)
             << "  ";

        for (Move m : lines[i].pv) {
            auto moves = legal_moves(q);

            cout << san(q, m, moves) << ' ';

            q = q.after(m);
        }

        cout << '\n';
    }

    if (!lines.empty() && !lines.front().pv.empty()) {
        Move best = lines.front().pv.front();

        cout << "\nЛучший ход: "
             << san(p, best, legal_moves(p))
             << '\n';

        cout << "Оценка: "
             << engine::format(lines.front().score)
             << '\n';
    }

    cout << '\n';
}

// Вывод доступных команд
void print_help() {
    cout << "\nДоступные команды:\n\n";

    cout << "  moves    Все легальные ходы\n";
    cout << "  history  История партии\n";
    cout << "  eval     Статическая оценка позиции\n";
    cout << "  go       Анализ позиции движком\n";
    cout << "  undo     Отменить последний ход\n";
    cout << "  new      Начать новую партию\n";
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
}

int main(int argc, char** argv) {
    bool color = isatty(STDOUT_FILENO) &&
                 !std::getenv("NO_COLOR") &&
                 !(argc > 1 && string(argv[1]) == "--ascii");

    std::vector<State> history{
        {Position::start(), {none, none}, ""}
    };

    while (true) {
        const auto& state = history.back();
        const auto& p = state.pos;

        auto moves = legal_moves(p);

        bool check = in_check(p, p.turn);
        bool finished = moves.empty();

        draw(state, color, check);

        // Информация о позиции
        cout << "Ход: " << p.fullmove << '\n';

        if (history.size() > 1) {
            cout << "Последний ход: "
                 << state.san << '\n';
        }

        cout << "Легальных ходов: "
             << moves.size() << '\n';

        cout << "\n";
        cout << "moves  history  eval  go  undo  new  help  quit\n";
        cout << "\n";

        // Результат партии
        if (finished) {
            if (check) {
                cout << "Мат! Победили "
                     << (p.turn == White ? "чёрные" : "белые")
                     << ".\n\n";
            } else {
                cout << "Пат! Ничья.\n\n";
            }
        } else if (check) {
            cout << "Шах!\n\n";
        }

        while (true) {
            cout << (finished
                ? "> "
                : p.turn == White
                    ? "Белые > "
                    : "Чёрные > ");

            string input;

            if (!(std::cin >> input) || input == "quit") {
                return 0;
            }

            // Справка
            if (input == "help") {
                print_help();
                continue;
            }

            // Новая партия
            if (input == "new") {
                history.clear();

                history.push_back({
                    Position::start(),
                    {none, none},
                    ""
                });

                break;
            }

            // Отмена последнего хода
            if (input == "undo") {
                if (history.size() > 1) {
                    history.pop_back();
                }

                break;
            }

            // История партии
            if (input == "history") {
                print_history(history, finished, check);
                continue;
            }

            // Все легальные ходы
            if (input == "moves") {
                cout << "\n";

                for (Move m : moves) {
                    cout << san(p, m, moves) << ' ';
                }

                cout << "\n\n";

                continue;
            }

            // Обработка завершённой партии
            if (finished) {
                cout << "Партия завершена. "
                     << "Используй new или undo.\n";

                continue;
            }

            // Статическая оценка
            if (input == "eval") {
                print_evaluation(p);
                continue;
            }

            // Анализ движком
            if (input == "go") {
                print_analysis(p);
                continue;
            }

            // Разрешаем 0-0 и 0-0-0
            std::replace(
                input.begin(),
                input.end(),
                '0',
                'O'
            );

            bool found = false;

            // Поиск введённого хода среди легальных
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
