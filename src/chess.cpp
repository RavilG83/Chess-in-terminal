#include "chess.hpp"

namespace chess {

std::string Move::uci() const {
    std::string text;

    for (int sq : {from, to}) {
        text += char('a' + sq % 8);
        text += char('1' + sq / 8);
    }

    if (promotion != Empty) {
        text += "pnbrqk"[promotion];
    }

    return text;
}

Position Position::start() {
    Position p;

    p.rights = WK | WQ | BK | BQ;

    for (Color c : {White, Black}) {
        int base = c == White ? 0 : 56;

        auto& b = p.pieces[c];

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

    for (auto mask : pieces[c]) {
        result |= mask;
    }

    return result;
}

Piece Position::at(Color c, Square s) const {
    for (Piece piece : {Pawn, Knight, Bishop, Rook, Queen, King}) {
        if (pieces[c][piece] & bit(s)) {
            return piece;
        }
    }

    return Empty;
}

Position Position::after(Move m) const {
    Position next = *this;

    Color enemy = other(turn);

    Piece moving = at(turn, m.from);

    int step = turn == White ? 8 : -8;
    int delta = m.to - m.from;

    // Определяем клетку взятия
    Square victim = (moving == Pawn && m.to == ep)
        ? m.to - step
        : m.to;

    Piece captured = at(enemy, victim);

    // Удаляем взятую фигуру
    if (captured != Empty) {
        next.pieces[enemy][captured] &= ~bit(victim);
    }

    auto& own = next.pieces[turn];

    // Убираем фигуру с исходной клетки
    own[moving] &= ~bit(m.from);

    // Ставим фигуру на новую клетку с учётом превращения
    own[m.promotion == Empty ? moving : m.promotion] |= bit(m.to);

    // Ход короля
    if (moving == King) {
        next.rights &= ~(turn == White ? WK | WQ : BK | BQ);

        // Рокировка
        if (delta == 2 || delta == -2) {
            int rook_from = delta == 2
                ? m.from + 3
                : m.from - 4;

            int rook_to = m.from + delta / 2;

            own[Rook] &= ~bit(rook_from);
            own[Rook] |= bit(rook_to);
        }
    }

    // Обновление прав на рокировку
    for (Square s : {m.from, m.to}) {
        if (s == 0)  next.rights &= ~WQ;
        if (s == 7)  next.rights &= ~WK;
        if (s == 56) next.rights &= ~BQ;
        if (s == 63) next.rights &= ~BK;
    }

    // Взятие на проходе
    next.ep = moving == Pawn && delta == 2 * step
        ? m.from + step
        : none;

    // Обновление счётчиков
    next.halfmove = moving == Pawn || captured != Empty
        ? 0
        : halfmove + 1;

    next.fullmove += turn == Black;

    // Передача хода
    next.turn = enemy;

    return next;
}

}
