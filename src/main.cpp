#include "batch.hpp"
#include <charconv>
#include <unistd.h>

namespace {
using namespace chess;
using std::cout;
using std::string;

struct State {
    Position pos = Position::start();
    Move last{none, none};
    string san;
};

string san(const Position &p, Move m, const MoveList &moves) {
    Piece t = p.at(p.turn, m.from);
    bool capture = p.at(other(p.turn), m.to) != Empty || (t == Pawn && m.to == p.ep);
    char file = 'a' + m.from % 8, rank = '1' + m.from / 8;
    string s;
    if (t == King && std::abs(m.to - m.from) == 2)
        s = m.to > m.from ? "O-O" : "O-O-O";
    else {
        if (t == Pawn) {
            if (capture)
                s += file;
        } else {
            s += "PNBRQK"[t];
            bool ambiguous = false, sameFile = false, sameRank = false;
            for (Move a : moves) {
                if (a.from == m.from || a.to != m.to || p.at(p.turn, a.from) != t)
                    continue;
                ambiguous = true;
                sameFile |= a.from % 8 == m.from % 8;
                sameRank |= a.from / 8 == m.from / 8;
            }
            if (ambiguous && (!sameFile || sameRank))
                s += file;
            if (sameFile)
                s += rank;
        }
        if (capture)
            s += 'x';
        s += m.uci().substr(2, 2);
        if (m.promotion != Empty) {
            s += '=';
            s += "PNBRQK"[m.promotion];
        }
    }
    auto q = p.after(m);
    if (in_check(q, q.turn))
        s += legal_moves(q).empty() ? '#' : '+';
    return s;
}

void draw(const State &state, bool color, bool check) {
    const auto &p = state.pos;
    const char *icons[] = {"♟", "♞", "♝", "♜", "♛", "♚", " "};
    const char *files = "    a  b  c  d  e  f  g  h\n";
    if (color)
        cout << "\033[2J\033[H";
    cout << files;
    auto white = p.occupied(White);
    for (int y = 7; y >= 0; --y) {
        cout << y + 1 << "  ";
        for (int x = 0; x < 8; ++x) {
            int sq = 8 * y + x;
            Color c = (white & bit(sq)) ? White : Black;
            Piece t = p.at(c, sq);
            if (!color) {
                cout << ' ' << (c == White ? "PNBRQK." : "pnbrqk.")[t] << ' ';
                continue;
            }
            int bg = (x + y) % 2 ? 109 : 66;
            if (sq == state.last.from)
                bg = 136;
            if (sq == state.last.to)
                bg = 178;
            if (check && c == p.turn && t == King)
                bg = 167;
            cout << "\033[48;5;" << bg << ";38;5;" << (c == White ? 231 : 16) << "m " << icons[t]
                 << " \033[0m";
        }
        cout << "  " << y + 1 << '\n';
    }
    cout << files << '\n';
}

struct Settings {
    int ms = 1500, depth = 12, top = 3;
    bool automatic = true;
};
void analyze(engine::Engine &engine, const std::vector<State> &history, Settings cfg) {
    auto &p = history.back().pos;
    std::vector<engine::Key> past;
    for (std::size_t i = 0; i + 1 < history.size(); ++i)
        past.push_back(zobrist(history[i].pos));
    auto root = legal_moves(p);
    auto result = engine.run(p, past, cfg.ms, cfg.depth, cfg.top, [&](const engine::Result &r) {
        cout << "Глубина " << r.depth << "  " << engine::format(r.lines.front().score) << "  "
             << san(p, r.lines.front().pv.front(), root) << "  узлов: " << r.nodes << std::endl;
    });
    cout << "Время: " << result.us / 1000 << " мс  Узлов: " << result.nodes
         << "  NPS: " << result.nodes * 1000000ULL / std::max(1LL, result.us)
         << "  TT: " << result.hits << "  отсечений TT: " << result.cuts << '\n';
    if (result.lines.empty()) {
        cout << "Не завершена глубина 1. Увеличь time.\n";
        return;
    }
    int i = 0;
    for (auto &line : result.lines) {
        cout << ++i << ") " << engine::format(line.score) << "  ";
        Position q = p;
        for (auto m : line.pv) {
            cout << san(q, m, legal_moves(q)) << ' ';
            q = q.after(m);
        }
        cout << '\n';
    }
    cout << "Лучший ход: " << san(p, result.lines.front().pv.front(), root)
         << "  Оценка: " << engine::format(result.lines.front().score) << "\n";
}
int number(const string &s, int max) {
    int n = 0;
    auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), n);
    return ec == std::errc{} && ptr == s.data() + s.size() && n > 0 && n <= max ? n : 0;
}
} // namespace
int main(int argc, char **argv) {
    Settings cfg;
    bool color = isatty(STDOUT_FILENO) && !std::getenv("NO_COLOR");
    if (argc == 4 && string(argv[1]) == "--batch") {
        int ms = number(argv[2], 600000), d = number(argv[3], 60);
        if (!ms || !d)
            return 2;
        return batch(ms, d);
    }
    for (int i = 1; i < argc; ++i) {
        if (string(argv[i]) == "--ascii")
            color = false;
        else if (string(argv[i]) == "--no-auto")
            cfg.automatic = false;
        else {
            std::cerr << "Usage: chess_engine [--ascii] [--no-auto] | --batch MS DEPTH\n";
            return 2;
        }
    }
    engine::Engine ai;
    std::vector<State> history(1);
    while (true) {
        const auto &state = history.back();
        const auto &p = state.pos;
        auto moves = legal_moves(p);
        bool check = in_check(p, p.turn);
        std::vector<engine::Key> keys;
        for (auto &s : history)
            keys.push_back(zobrist(s.pos));
        bool rep = engine::repeated(keys, p.halfmove), fifty = p.halfmove >= 100;
        bool finished = moves.empty() || rep || fifty;
        draw(state, color, check);
        cout << "Ход: " << p.fullmove << "  Легальных ходов: " << moves.size() << '\n';
        if (history.size() > 1)
            cout << "Последний ход: " << state.san << '\n';
        cout << "moves  history  eval  go  auto  time  depth  top  undo  new  help  quit\n";
        cout << "Автоанализ: " << (cfg.automatic ? "ON" : "OFF") << "  " << cfg.ms
             << " мс  Глубина до " << cfg.depth << "  Варианты: " << cfg.top << '\n';
        if (moves.empty()) {
            if (check)
                cout << "Мат! Победили " << (p.turn == White ? "чёрные" : "белые") << '\n';
            else
                cout << "Пат! Ничья.\n";
        } else if (rep)
            cout << "Ничья: троекратное повторение.\n";
        else if (fifty)
            cout << "Ничья: правило 50 ходов.\n";
        else {
            if (check)
                cout << "Шах!\n";
            if (cfg.automatic)
                analyze(ai, history, cfg);
        }

        while (true) {
            cout << (finished ? "> " : p.turn == White ? "Белые > " : "Чёрные > ");
            string input;
            if (!(std::cin >> input) || input == "quit")
                return 0;
            if (input == "auto") {
                cfg.automatic = !cfg.automatic;
                cout << "Автоанализ: " << (cfg.automatic ? "ON" : "OFF") << '\n';
                if (cfg.automatic && !finished)
                    analyze(ai, history, cfg);
                continue;
            }
            if (input == "new") {
                history.resize(1);
                ai.clear();
                break;
            }
            if (input == "undo") {
                if (history.size() == 1)
                    continue;
                history.pop_back();
                break;
            }
            if (input == "help") {
                cout << "SAN или UCI: e4, Nf3, exd5, O-O, e8=Q, e2e4\n"
                     << "moves — ходы, history — партия, undo — отмена, new — новая игра\n"
                     << "eval — статика, go — поиск, auto — вкл/выкл анализ, clear — сброс кеша\n"
                     << "time 3000 — мс, depth 10 — предел в полуходах, top 5 — число вариантов\n"
                     << "Настройки применяются к следующему поиску. quit — выход.\n";
                continue;
            }
            if (input == "clear") {
                ai.clear();
                cout << "Кеш очищен.\n";
                continue;
            }
            if (input == "time" || input == "depth" || input == "top") {
                string token;
                if (!(std::cin >> token))
                    return 0;
                int max = input == "time" ? 600000 : input == "depth" ? 60 : 256;
                int n = number(token, max);
                if (!n) {
                    cout << "Введите число от 1 до " << max << '\n';
                    continue;
                }
                (input == "time" ? cfg.ms : input == "depth" ? cfg.depth : cfg.top) = n;
                cout << input << " = " << n << '\n';
                continue;
            }
            if (input == "history") {
                for (std::size_t i = 1; i < history.size(); ++i) {
                    if (i % 2)
                        cout << (i + 1) / 2 << ". ";
                    cout << history[i].san << ' ';
                }
                if (finished)
                    cout << ((moves.empty() && check) ? (p.turn == White ? "0-1" : "1-0")
                                                      : "1/2-1/2");
                cout << '\n';
                continue;
            }
            if (input == "moves") {
                for (auto m : moves)
                    cout << san(p, m, moves) << ' ';
                cout << '\n';
                continue;
            }
            if (finished) {
                cout << "Партия завершена. Используй new или undo.\n";
                continue;
            }
            if (input == "eval") {
                cout << "Статическая оценка: " << engine::format(engine::evaluate(p)) << '\n';
                continue;
            }
            if (input == "go") {
                analyze(ai, history, cfg);
                continue;
            }
            std::replace(input.begin(), input.end(), '0', 'O');
            bool found = false;
            for (auto m : moves) {
                auto name = san(p, m, moves), shortName = name;
                if (name.back() == '+' || name.back() == '#')
                    shortName.pop_back();
                if (input == name || input == shortName || input == m.uci()) {
                    history.push_back({p.after(m), m, name});
                    found = true;
                    break;
                }
            }
            if (found)
                break;
            cout << "Недопустимый ход. Введи moves.\n";
        }
    }
}
