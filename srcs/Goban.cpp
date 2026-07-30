#include "Goban.hpp"

namespace gk {

// ---- alignment scoring (maintained incrementally) ------------------------

int runValue(int len, int open) {
    if (len >= 5) return WIN_SCORE;
    switch (len) {
        case 4: return open == 2 ? 5000000 : open == 1 ? 100000 : 0;
        case 3: return open == 2 ? 50000   : open == 1 ? 1000   : 0;
        case 2: return open == 2 ? 500     : open == 1 ? 100    : 0;
        case 1: return open == 2 ? 10      : 0;
    }
    return 0;
}

// Signed run value of one whole line: (x,y) is the line's edge cell (its anchor),
// (dx,dy) the axis. Walks the line summing runValue per maximal run (+Black, -White).
long Goban::lineScore(int x, int y, int dx, int dy) const {
    long sum = 0;
    int cx = x, cy = y;
    while (inb(cx, cy)) {
        int c = cells[cy * N + cx];
        if (c == EMPTY) { cx += dx; cy += dy; continue; }
        int ex = cx, ey = cy, len = 1;
        while (at(ex + dx, ey + dy) == c) { ex += dx; ey += dy; ++len; }
        int open = (at(cx - dx, cy - dy) == EMPTY) + (at(ex + dx, ey + dy) == EMPTY);
        long v = runValue(len, open);
        sum += (c == BLACK) ? v : -v;
        cx = ex + dx; cy = ey + dy;
    }
    return sum;
}

// Sum of lineScore over the distinct lines passing through the given changed cells.
// A cell change only affects the (up to 4) lines through it, so a move's score delta
// is (linesSum after) − (linesSum before) over just these lines.
long Goban::linesSum(const int* changed, int n) const {
    int axisOf[4 * (1 + 16)], anchorOf[4 * (1 + 16)], nk = 0;
    for (int i = 0; i < n; ++i) {
        int x = changed[i] % N, y = changed[i] / N;
        for (int a = 0; a < 4; ++a) {
            int dx = AX[a][0], dy = AX[a][1];
            int sx = x, sy = y;
            while (inb(sx - dx, sy - dy)) { sx -= dx; sy -= dy; } // walk to the line's edge
            int anchor = sy * N + sx;
            bool seen = false;
            for (int j = 0; j < nk; ++j)
                if (axisOf[j] == a && anchorOf[j] == anchor) { seen = true; break; }
            if (!seen) { axisOf[nk] = a; anchorOf[nk] = anchor; ++nk; }
        }
    }
    long sum = 0;
    for (int j = 0; j < nk; ++j)
        sum += lineScore(anchorOf[j] % N, anchorOf[j] / N, AX[axisOf[j]][0], AX[axisOf[j]][1]);
    return sum;
}

void Goban::set(int x, int y, int c) {
    int pos = y * N + x;
    long before = linesSum(&pos, 1);
    cells[pos] = (int8_t)c;
    alignScore += linesSum(&pos, 1) - before;
}

// ---- make / undo ---------------------------------------------------------

bool Goban::play(int x, int y, int player, Undo& u) {
    u = Undo{};
    u.player = player;
    if (!inb(x, y)) return false;
    int pos = y * N + x;
    if (cells[pos] != EMPTY) return false;
    int opp = other(player);

    // Detect captures first (read-only). A placed stone flanking an opponent PAIR
    // (me opp opp me) removes it. Only the flanking player captures, so "moving into
    // a capture" (completing your own pair between two enemies) is safe by construction.
    int changed[1 + 16], nChanged = 0, capList[16], nCap = 0;
    changed[nChanged++] = pos;
    for (int a = 0; a < 4; ++a)
        for (int s = -1; s <= 1; s += 2) {
            int dx = AX[a][0] * s, dy = AX[a][1] * s;
            if (at(x + dx, y + dy) == opp && at(x + 2 * dx, y + 2 * dy) == opp &&
                at(x + 3 * dx, y + 3 * dy) == player) {
                int p1 = (y + dy) * N + (x + dx), p2 = (y + 2 * dy) * N + (x + 2 * dx);
                capList[nCap++] = p1; capList[nCap++] = p2;
                changed[nChanged++] = p1; changed[nChanged++] = p2;
            }
        }

    long before = linesSum(changed, nChanged); // affected lines' score, board still original

    cells[pos] = (int8_t)player;
    u.pos = pos;
    for (int i = 0; i < nCap; i += 2) {
        cells[capList[i]] = EMPTY;
        cells[capList[i + 1]] = EMPTY;
        u.captured[u.nCaptured++] = capList[i];
        u.captured[u.nCaptured++] = capList[i + 1];
        captures[player]++;
    }

    // Double-three is forbidden — UNLESS the move captures (subject appendix).
    if (u.nCaptured == 0 && countFreeThrees(x, y, player) >= 2) {
        cells[pos] = EMPTY; // revert; alignScore was not touched
        u = Undo{};
        return false;
    }

    u.scoreDelta = linesSum(changed, nChanged) - before;
    alignScore += u.scoreDelta;
    u.ok = true;
    return true;
}

void Goban::undo(const Undo& u) {
    if (!u.ok) return;
    cells[u.pos] = EMPTY;
    int opp = other(u.player);
    for (int i = 0; i < u.nCaptured; ++i) cells[u.captured[i]] = (int8_t)opp;
    captures[u.player] -= u.nCaptured / 2;
    alignScore -= u.scoreDelta;
}

bool Goban::isLegal(int x, int y, int player) {
    Undo u;
    if (!play(x, y, player, u)) return false;
    undo(u);
    return true;
}

// ---- free-three / double-three -------------------------------------------

// True if there is a run of exactly 4 `player` stones through (x,y) along the
// axis, with BOTH flanking cells empty (an "open four" — an unstoppable four).
bool Goban::makesOpenFour(int x, int y, int player, int dx, int dy) const {
    int sx = x, sy = y;
    while (at(sx - dx, sy - dy) == player) { sx -= dx; sy -= dy; }
    int ex = x, ey = y;
    while (at(ex + dx, ey + dy) == player) { ex += dx; ey += dy; }
    int steps = (dx != 0) ? (ex - sx) / dx : (ey - sy) / dy; // stones-1 along axis
    if (steps + 1 != 4) return false;
    return at(sx - dx, sy - dy) == EMPTY && at(ex + dx, ey + dy) == EMPTY;
}

// A stone at (x,y) creates a free-three on an axis if some single extra stone in
// that line would turn it into an open four. That is exactly the definition of a
// free-three: a three that can become an unstoppable four.
bool Goban::freeThreeOnAxis(int x, int y, int player, int dx, int dy) {
    for (int k = -4; k <= 4; ++k) {
        if (k == 0) continue;
        int cx = x + k * dx, cy = y + k * dy;
        if (!inb(cx, cy) || cells[cy * N + cx] != EMPTY) continue;
        cells[cy * N + cx] = (int8_t)player; // hypothetical 4th stone
        bool open = makesOpenFour(x, y, player, dx, dy);
        cells[cy * N + cx] = EMPTY;
        if (open) return true;
    }
    return false;
}

int Goban::countFreeThrees(int x, int y, int player) {
    int count = 0;
    for (int a = 0; a < 4; ++a)
        if (freeThreeOnAxis(x, y, player, AX[a][0], AX[a][1])) ++count;
    return count;
}

// ---- win detection -------------------------------------------------------

bool Goban::hasFive(int x, int y, int player) const {
    for (int a = 0; a < 4; ++a) {
        int dx = AX[a][0], dy = AX[a][1];
        int run = 1;
        int cx = x - dx, cy = y - dy;
        while (at(cx, cy) == player) { ++run; cx -= dx; cy -= dy; }
        cx = x + dx; cy = y + dy;
        while (at(cx, cy) == player) { ++run; cx += dx; cy += dy; }
        if (run >= 5) return true;
    }
    return false;
}

bool Goban::hasFiveAnywhere(int player) const {
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            if (cells[y * N + x] != player) continue;
            for (int a = 0; a < 4; ++a) {
                int dx = AX[a][0], dy = AX[a][1];
                if (at(x - dx, y - dy) == player) continue; // not a run start
                int ex = x, ey = y, len = 1;
                while (at(ex + dx, ey + dy) == player) { ex += dx; ey += dy; ++len; }
                if (len >= 5) return true;
            }
        }
    return false;
}

void Goban::gatherFive(int x, int y, int player, std::vector<int>& out) const {
    for (int a = 0; a < 4; ++a) {
        int dx = AX[a][0], dy = AX[a][1];
        int sx = x, sy = y;
        while (at(sx - dx, sy - dy) == player) { sx -= dx; sy -= dy; }
        int ex = x, ey = y;
        while (at(ex + dx, ey + dy) == player) { ex += dx; ey += dy; }
        int steps = (dx != 0) ? (ex - sx) / dx : (ey - sy) / dy;
        if (steps + 1 >= 5)
            for (int cx = sx, cy = sy; cx != ex + dx || cy != ey + dy; cx += dx, cy += dy)
                out.push_back(cy * N + cx);
    }
}

// Is the stone at `pos` part of a pair the opponent can capture next move?
bool Goban::stoneInCapturablePair(int pos, int victim, int opp) const {
    int x = pos % N, y = pos / N;
    for (int a = 0; a < 4; ++a) {
        for (int s = -1; s <= 1; s += 2) {
            int dx = AX[a][0] * s, dy = AX[a][1] * s;
            if (at(x + dx, y + dy) != victim) continue; // need a same-color neighbour (a pair)
            int e1 = at(x - dx, y - dy);          // cell behind this stone
            int e2 = at(x + 2 * dx, y + 2 * dy);  // cell beyond the pair
            if ((e1 == opp && e2 == EMPTY) || (e1 == EMPTY && e2 == opp)) return true;
        }
    }
    return false;
}

// Endgame-capture: a five wins only if the opponent cannot immediately break it
// by capturing a pair, and cannot instead win outright with their 5th capture.
bool Goban::fiveIsBreakable(int x, int y, int player) const {
    int opp = other(player);
    std::vector<int> five;
    gatherFive(x, y, player, five);
    for (int pos : five)
        if (stoneInCapturablePair(pos, player, opp)) return true;

    if (captures[opp] == 4) { // opponent is one pair from a capture-win: any capture ends it
        for (int p = 0; p < AREA; ++p)
            if (cells[p] == player && stoneInCapturablePair(p, player, opp)) return true;
    }
    return false;
}

bool Goban::isFiveWin(int x, int y, int player) const {
    if (!hasFive(x, y, player)) return false;
    return !fiveIsBreakable(x, y, player);
}

} // namespace gk
