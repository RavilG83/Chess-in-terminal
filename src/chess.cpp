#include "chess.hpp"

namespace chess {
std::string Move::uci() const {
    std::string text;
    for (int sq : {from, to}) {
        text += char('a' + sq % 8);
        text += char('1' + sq / 8);
    }
    if (promotion != Empty)
        text += "pnbrqk"[promotion];
    return text;
}

Position Position::start() {
    Position p;
    p.rights = WK | WQ | BK | BQ;
    for (Color c : {White, Black}) {
        int base = c == White ? 0 : 56;
        auto &b = p.pieces[c];
        b[Pawn] = 0xffULL << (c == White ? 8 : 48);
        b[Knight] = bit(base + 1) | bit(base + 6);
        b[Bishop] = bit(base + 2) | bit(base + 5);
        b[Rook] = bit(base) | bit(base + 7);
        b[Queen] = bit(base + 3);
        b[King] = bit(base + 4);
    }
    return p;
}

Bitboard Position::occupied(Color c) const {
    Bitboard result = 0;
    for (auto mask : pieces[c])
        result |= mask;
    return result;
}

Piece Position::at(Color c, Square s) const {
    for (Piece piece : {Pawn, Knight, Bishop, Rook, Queen, King})
        if (pieces[c][piece] & bit(s))
            return piece;
    return Empty;
}

Position Position::after(Move m) const {
    Position next = *this;
    Color enemy = other(turn);
    Piece moving = at(turn, m.from);
    int step = turn == White ? 8 : -8;
    int delta = m.to - m.from;

    Square victim = (moving == Pawn && m.to == ep) ? m.to - step : m.to;
    Piece captured = at(enemy, victim);
    if (captured != Empty)
        next.pieces[enemy][captured] &= ~bit(victim);

    auto &own = next.pieces[turn];
    own[moving] &= ~bit(m.from);
    own[m.promotion == Empty ? moving : m.promotion] |= bit(m.to);

    if (moving == King) {
        next.rights &= ~(turn == White ? WK | WQ : BK | BQ);
        if (delta == 2 || delta == -2) {
            int rook_from = delta == 2 ? m.from + 3 : m.from - 4;
            int rook_to = m.from + delta / 2;
            own[Rook] &= ~bit(rook_from);
            own[Rook] |= bit(rook_to);
        }
    }
    // Право исчезает и при уходе ладьи, и при её взятии.
    for (Square s : {m.from, m.to}) {
        if (s == 0)
            next.rights &= ~WQ;
        if (s == 7)
            next.rights &= ~WK;
        if (s == 56)
            next.rights &= ~BQ;
        if (s == 63)
            next.rights &= ~BK;
    }
    next.ep = moving == Pawn && delta == 2 * step ? m.from + step : none;
    next.halfmove = moving == Pawn || captured != Empty ? 0 : halfmove + 1;
    next.fullmove += turn == Black;
    next.turn = enemy;
    return next;
}
} // namespace chess

namespace chess {
namespace {
constexpr auto keys = [] {
    std::array<std::uint64_t, 12 * 64 + 16 + 8 + 1> a{};
    std::uint64_t state = 0x4652414D45ULL;
    for (auto &k : a) {
        auto x = (state += 0x9e3779b97f4a7c15ULL);
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
        k = x ^ (x >> 31);
    }
    return a;
}();
} // namespace
std::uint64_t zobrist(const Position &p) {
    auto h = keys[768 + p.rights];
    if (p.turn == Black)
        h ^= keys.back();
    for (int c = 0; c < 2; ++c)
        for (int t = 0; t < 6; ++t) {
            auto b = p.pieces[c][t];
            while (b) {
                h ^= keys[(6 * c + t) * 64 + std::countr_zero(b)];
                b &= b - 1;
            }
        }
    // Для повторения позиций учитываем только легальное взятие на проходе.
    if (p.ep != none) {
        auto from = attacks(Pawn, p.ep, other(p.turn), 0) & p.pieces[p.turn][Pawn];
        while (from) {
            if (!in_check(p.after({std::countr_zero(from), p.ep}), p.turn)) {
                h ^= keys[784 + p.ep % 8];
                break;
            }
            from &= from - 1;
        }
    }
    return h;
}
} // namespace chess
