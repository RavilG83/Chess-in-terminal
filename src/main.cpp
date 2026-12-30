#include "chess.hpp"

#include <algorithm>
#include <iostream>
#include <cstdlib>
#include <unistd.h>

using namespace chess;
using std::cout;
using std::string;

struct State {
    Position pos;
    Move last;
    string san;
};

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
            // При взятии пешкой указываем вертикаль
            if (capture) {
                s += file;
            }
        } else {
            s += "PNBRQK"[type];

            // Проверяем неоднозначность хода
            bool ambiguous = false;
            bool sameFile = false;
            bool sameRank = false;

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

    // Проверяем шах и мат
    Position next = p.after(m);

    if (in_check(next, next.turn)) {
        s += legal_moves(next).empty() ? '#' : '+';
    }

    return s;
}

void draw(const State& state, bool color, bool check) {
    const Position& p = state.pos;

    const char* icons[] = {
        "♟", "♞", "♝", "♜", "♛", "♚", " "
    };

    const char* files = "    a  b  c  d  e  f  g  h\n";

    // Очистка терминала
    if (color) {
        cout << "\033[2J\033[H";
    }

    cout << files;

    for (int y = 7; y >= 0; --y) {
        cout << y + 1 << "  ";

        for (int x = 0; x < 8; ++x) {
            int sq = 8 * y + x;

            Color c = (p.occupied(White) & bit(sq))
                ? White
                : Black;

            Piece piece = p.at(c, sq);

            // Режим без цветного отображения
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

            // Подсветка шаха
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

        draw(state, color, check);

        if (history.size() > 1) {
            cout << "Последний ход: "
                 << state.san << '\n';
        }

        cout << "moves  history  undo  quit\n";

        if (moves.empty()) {
            cout << (check ? "Мат\n" : "Пат\n");
        } else if (check) {
            cout << "Шах!\n";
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

            // Отмена хода
            if (input == "undo") {
                if (history.size() > 1) {
                    history.pop_back();
                }

                break;
            }

            // История партии
            if (input == "history") {
                for (size_t i = 1; i < history.size(); ++i) {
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

                cout << '\n';

                continue;
            }

            // Все допустимые ходы в SAN
            if (input == "moves") {
                for (Move m : moves) {
                    cout << san(p, m, moves) << ' ';
                }

                cout << '\n';

                continue;
            }

            // Разрешаем 0-0 вместо O-O
            std::replace(
                input.begin(),
                input.end(),
                '0',
                'O'
            );

            bool found = false;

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

            cout << "Ход не распознан. Введи moves.\n";
        }
    }
}
