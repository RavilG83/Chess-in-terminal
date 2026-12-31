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
constexpr int INF = 32000, MATE = 30000;
constexpr int value[] = {100, 320, 330, 500, 900, 0, 0};
struct Line {
    int score;
    std::vector<Move> pv;
};
struct Timeout {};

struct Score {
    int mg, eg;
};
// Piece-square tables for White. Black squares are reflected with sq ^ 56.
inline constexpr auto pst = [] {
    std::array<std::array<Score, 64>, 6> table{};
    for (int s = 0; s < 64; ++s) {
        int x = s % 8, y = s / 8, f = std::min(x, 7 - x), r = std::min(y, 7 - y), center = f + r;
        table[Pawn][s] = {3 * f + (f == 3 && y >= 3 ? 24 : 0) + (x == 2 && y >= 3 ? 10 : 0) -
                              (f < 2 && y > 1 ? 6 * (y - 1) : 0),
                          6 * y};
        table[Knight][s] = {7 * center - 27, 7 * center - 25};
        table[Bishop][s] = {3 * center - 10, 4 * center - 12};
        table[Rook][s] = {y == 6 ? 22 : 0, 3 * y};
        table[Queen][s] = {2 * center - 4 * y, 4 * center};
        table[King][s] = {-12 * y - 9 * f + ((x == 2 || x == 6) && y == 0 ? 25 : 0),
                          12 * center - 36};
    }
    return table;
}();
inline Bitboard file_mask(int x) { return x < 0 || x > 7 ? 0 : 0x0101010101010101ULL << x; }
// Interpolate opening and endgame scores in centipawns, positive for White.
inline int evaluate(const Position &p) {
    constexpr int weight[] = {0, 1, 1, 2, 4, 0};
    constexpr int mobility[] = {0, 3, 3, 2, 1, 0};
    constexpr int danger[] = {4, 5, 5, 7, 10, 0};
    constexpr int passed[] = {0, 0, 8, 16, 30, 55, 95, 0};
    auto all = p.occupied(White) | p.occupied(Black);
    int mg = 0, eg = 0, phase = 0;
    for (Color c : {White, Black}) {
        Color enemy = other(c);
        auto own = p.occupied(c), pawns = p.pieces[c][Pawn], foes = p.pieces[enemy][Pawn];
        int king = std::countr_zero(p.pieces[c][King]),
            target = std::countr_zero(p.pieces[enemy][King]);
        auto ring = chess::attacks(King, target, enemy, all);
        int sign = c == White ? 1 : -1, a = 0, b = 0, pressure = 0, attackers = 0;
        if (std::popcount(p.pieces[c][Bishop]) >= 2) {
            a += 28;
            b += 40;
        }
        for (int x = 0; x < 8; ++x) {
            int n = std::popcount(pawns & file_mask(x));
            if (n > 1) {
                a -= 13 * (n - 1);
                b -= 20 * (n - 1);
            }
            if (std::abs(x - king % 8) <= 1 && (king % 8 < 3 || king % 8 > 4)) {
                int y = king / 8 + (c == White ? 1 : -1);
                if (y >= 0 && y < 8 && (pawns & bit(8 * y + x)))
                    a += 15;
                if (!(pawns & file_mask(x)))
                    a -= 18;
            }
        }
        for (Piece t : {Pawn, Knight, Bishop, Rook, Queen, King}) {
            auto mask = p.pieces[c][t];
            while (mask) {
                int s = std::countr_zero(mask);
                mask &= mask - 1;
                int rel = c == White ? s : s ^ 56, x = s % 8, y = rel / 8;
                phase += weight[t];
                auto attacks = chess::attacks(t, s, c, all);
                int active = mobility[t] * std::popcount(attacks & ~own);
                if (t == Pawn)
                    a += 6 * std::popcount(attacks & 0x0000001818000000ULL);
                a += value[t] + pst[t][rel].mg + active;
                b += value[t] + pst[t][rel].eg + active;
                if (t != King && (attacks & ring)) {
                    pressure += danger[t] * std::popcount(attacks & ring);
                    ++attackers;
                }
                if (t == Rook && !(pawns & file_mask(x)))
                    a += (foes & file_mask(x)) ? 12 : 24;
                if (t != Pawn)
                    continue;
                auto adjacent = file_mask(x - 1) | file_mask(x + 1);
                if (!(adjacent & pawns)) {
                    a -= 12;
                    b -= 16;
                }
                Bitboard ahead =
                    c == White ? (~0ULL << (8 * (s / 8)) << 8) : (bit(8 * (s / 8)) - 1);
                if (!(foes & ahead & (adjacent | file_mask(x)))) {
                    a += passed[y] / 2;
                    b += passed[y];
                }
            }
        }
        a += pressure * std::min(attackers, 4) / 2;
        mg += sign * a;
        eg += sign * b;
    }
    phase = std::min(phase, 24);
    return (mg * phase + eg * (24 - phase)) / 24;
}
using Key = std::uint64_t;
constexpr int MAX_PLY = 80;
inline int tt_store(int s, int ply) {
    return s > MATE - 128 ? s + ply : s < -MATE + 128 ? s - ply : s;
}
inline int tt_read(int s, int ply) { return tt_store(s, -ply); }
inline std::string format(int score) {
    if (std::abs(score) > MATE - 128)
        return (score > 0 ? "+M" : "-M") + std::to_string((MATE - std::abs(score) + 1) / 2);
    std::ostringstream o;
    o << std::showpos << std::fixed << std::setprecision(2) << score / 100.;
    return o.str();
}
inline bool repeated(const std::vector<Key> &path, int halfmove, int required = 3) {
    if (path.empty())
        return false;
    int end = int(path.size()) - 1;
    for (int i = end; i >= 0 && i >= end - halfmove; i -= 2)
        if (path[i] == path.back() && --required == 0)
            return true;
    return false;
}
// След истории для безопасного применения границ при повторениях.
// Последовательности после последнего хода пешкой/взятия различаются.
inline Key context(Key prev, Key h, int reversible) {
    return reversible ? std::rotl(prev, 11) ^ (h + 0x9e3779b97f4a7c15ULL + reversible) : h;
}
enum Bound : std::uint8_t { Unused, Exact, Lower, Upper };
struct Entry {
    Key key = 0, ctx = 0;
    Move move{};
    std::int16_t score = 0;
    std::uint8_t depth = 0;
    Bound bound = Unused;
};
struct Result {
    std::vector<Line> lines;
    int depth = 0;
    std::uint64_t nodes = 0, hits = 0, cuts = 0;
    long long us = 0;
};

class Engine {
    static constexpr int N = 1 << 21;
    static_assert(sizeof(Entry) == 32);
    std::vector<Entry> tt;
    std::vector<Key> path;
    int hist[2][64][64]{};
    Move killer[MAX_PLY][2]{};
    Move pv[MAX_PLY + 1][MAX_PLY]{};
    int len[MAX_PLY + 1]{};
    Clock::time_point deadline;
    Result result;

    void tick() {
        if ((result.nodes++ & 127) == 0 && Clock::now() >= deadline)
            throw Timeout{};
    }
    void order(const Position &p, MoveList &moves, Move hash, int ply, bool captures) {
        int score[256];
        int n = 0;
        for (auto m : moves) {
            Piece a = p.at(p.turn, m.from), v = p.at(other(p.turn), m.to);
            if (a == Pawn && m.to == p.ep)
                v = Pawn;
            bool tactical = v != Empty || m.promotion != Empty;
            if (captures && !tactical)
                continue;
            int k = m == hash             ? 1000000
                    : tactical            ? 100000 + 10 * value[v] - value[a] + value[m.promotion]
                    : m == killer[ply][0] ? 50000
                    : m == killer[ply][1] ? 40000
                                          : hist[p.turn][m.from][m.to];
            int i = n++;
            while (i > 0 && score[i - 1] < k) {
                score[i] = score[i - 1];
                moves[i] = moves[i - 1];
                --i;
            }
            score[i] = k;
            moves[i] = m;
        }
        moves.n = n;
    }
    // Negamax scores are relative to the side to move. Only completed nodes enter the TT.
    int search(const Position &p, int depth, int alpha, int beta, int ply, bool evaded, Key prev) {
        tick();
        len[ply] = 0;
        bool check = in_check(p, p.turn);
        Key key = zobrist(p);
        path.push_back(key);
        struct Pop {
            std::vector<Key> &v;
            ~Pop() { v.pop_back(); }
        } pop{path};
        if (p.halfmove >= 100 || repeated(path, p.halfmove)) {
            if (check && legal_moves(p).empty())
                return -MATE + ply;
            return 0;
        }
        Key ctx = context(prev, key, p.halfmove);
        Entry &e = tt[key & (N - 1)];
        bool hit = e.bound != Unused && e.key == key;
        if (hit)
            ++result.hits;
        Move hash = hit ? e.move : Move{};
        // Отсечения оставляем вне PV, чтобы показывать полную основную линию.
        if (hit && depth > 0 && e.depth >= depth && e.ctx == ctx && beta == alpha + 1) {
            auto v = tt_read(e.score, ply);
            if (e.bound == Exact || (e.bound == Lower && v >= beta) ||
                (e.bound == Upper && v <= alpha)) {
                ++result.cuts;
                return v;
            }
        }
        auto moves = legal_moves(p);
        if (moves.empty())
            return check ? -MATE + ply : 0;
        if (ply == MAX_PLY)
            return 0;
        int original = alpha, best = -INF;
        if (depth <= 0 && evaded) {
            for (auto m : moves) {
                auto q = p.after(m);
                if (in_check(q, q.turn) && legal_moves(q).empty()) {
                    pv[ply][0] = m;
                    len[ply] = 1;
                    return MATE - ply - 1;
                }
            }
        }
        if (depth <= 0 && !check) {
            best = p.turn == White ? evaluate(p) : -evaluate(p);
            if (best >= beta || depth <= -4)
                return best;
            alpha = std::max(alpha, best);
        }
        order(p, moves, hash, ply, depth <= 0 && !check);
        Move chosen{};
        bool first = true;
        for (auto m : moves) {
            auto q = p.after(m);
            // PVS: следующие ходы сначала проверяем с минимальным окном.
            int v;
            if (first || depth <= 0)
                v = -search(q, depth - 1, -beta, -alpha, ply + 1, check, ctx);
            else {
                v = -search(q, depth - 1, -alpha - 1, -alpha, ply + 1, check, ctx);
                if (v > alpha && v < beta)
                    v = -search(q, depth - 1, -beta, -alpha, ply + 1, check, ctx);
            }
            first = false;
            if (v > best) {
                best = v;
                chosen = m;
                pv[ply][0] = m;
                len[ply] = 1 + len[ply + 1];
                std::copy_n(pv[ply + 1], len[ply + 1], pv[ply] + 1);
            }
            alpha = std::max(alpha, v);
            if (alpha >= beta) {
                if (depth > 0 && q.halfmove > 0) {
                    if (m != killer[ply][0]) {
                        killer[ply][1] = killer[ply][0];
                        killer[ply][0] = m;
                    }
                    int &h = hist[p.turn][m.from][m.to];
                    h += depth * depth * (16384 - h) / 16384;
                }
                break;
            }
        }
        if (depth > 0 && (!hit || depth >= e.depth || e.ctx != ctx)) {
            Bound b = best <= original ? Upper : best >= beta ? Lower : Exact;
            e = {key,
                 ctx,
                 chosen,
                 static_cast<std::int16_t>(tt_store(best, ply)),
                 static_cast<std::uint8_t>(depth),
                 b};
        }
        return best;
    }

  public:
    Engine() : tt(N) {}
    void clear() {
        std::fill(tt.begin(), tt.end(), Entry{});
        for (auto &c : hist)
            for (auto &r : c)
                std::fill_n(r, 64, 0);
        for (auto &r : killer)
            std::fill_n(r, 2, Move{});
    }
    // past содержит позиции до корня, без самого корня.
    template <class Report>
    Result run(const Position &p, const std::vector<Key> &past, int ms, int maxDepth, int count,
               Report report) {
        if (count < 1 || ms < 1 || maxDepth < 1 || maxDepth > 60)
            throw std::invalid_argument("invalid limits");
        auto start = Clock::now();
        deadline = start + std::chrono::milliseconds(ms);
        result = {};
        path = past;
        path.reserve(path.size() + MAX_PLY + 1);
        path.push_back(zobrist(p));
        if (p.halfmove >= 100 || repeated(path, p.halfmove))
            return result;
        Key ctx = 0;
        int end = int(path.size()) - 1;
        for (int i = std::max(0, end - p.halfmove); i <= end; ++i)
            ctx = context(ctx, path[i], p.halfmove - end + i);
        auto root = legal_moves(p);
        if (root.empty())
            return result;
        bool check = in_check(p, p.turn);
        for (auto &c : hist)
            for (auto &r : c)
                for (int &x : r)
                    x /= 2;
        for (int d = 1; d <= maxDepth; ++d) {
            auto first = root.begin();
            for (auto &line : result.lines) {
                auto i = std::find(first, root.end(), line.pv.front());
                if (i != root.end())
                    std::iter_swap(first++, i);
            }
            std::vector<Line> top;
            try {
                for (auto m : root) {
                    int alpha = int(top.size()) == count ? top.back().score : -INF;
                    auto q = p.after(m);
                    if (alpha != -INF &&
                        -search(q, d - 1, -alpha - 1, -alpha, 1, check, ctx) <= alpha)
                        continue;
                    int v = -search(q, d - 1, -INF, -alpha, 1, check, ctx);
                    if (v <= alpha)
                        continue;
                    Line line{v, {m}};
                    line.pv.insert(line.pv.end(), pv[1], pv[1] + len[1]);
                    auto i = std::find_if(top.begin(), top.end(),
                                          [&](const Line &l) { return l.score < v; });
                    top.insert(i, std::move(line));
                    if (int(top.size()) > count)
                        top.pop_back();
                }
            } catch (const Timeout &) {
                break;
            }
            if (Clock::now() >= deadline)
                break;
            if (p.turn == Black)
                for (auto &l : top)
                    l.score = -l.score;
            result.depth = d;
            result.lines = std::move(top);
            report(result);
            if (std::abs(result.lines.front().score) == MATE - 1)
                break;
        }
        result.us =
            std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
        return result;
    }
};
} // namespace chess::engine
