#include "Engine.hpp"
#include <algorithm>

namespace gk {

// ---- Zobrist tables (deterministic, seeded once) -------------------------
static uint64_t Z[AREA][2];   // [pos][colorIndex]  colorIndex = player-1
static uint64_t Zcap[2][11];  // [colorIndex][capture pairs, clamped 0..10]
static uint64_t Zside;
static bool zInit = false;

static uint64_t splitmix(uint64_t& s) {
    s += 0x9E3779B97F4A7C15ull;
    uint64_t z = s;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}
static void initZobrist() {
    if (zInit) return;
    uint64_t s = 0xC0FFEE123456789ull;
    for (int p = 0; p < AREA; ++p) { Z[p][0] = splitmix(s); Z[p][1] = splitmix(s); }
    for (int c = 0; c < 2; ++c) for (int k = 0; k < 11; ++k) Zcap[c][k] = splitmix(s);
    Zside = splitmix(s);
    zInit = true;
}
static inline int ci(int player) { return player - 1; }
// A single move can capture several pairs, so a capture count can transiently
// exceed 5 during search; clamp the Zobrist index so it never goes out of bounds.
static inline int capIdx(int c) { return c < 0 ? 0 : (c > 10 ? 10 : c); }

// ---- static evaluation ---------------------------------------------------

static int patternValue(int len, int open) {
    if (len >= 5) return WIN_SCORE;
    switch (len) {
        case 4: return open == 2 ? 5000000 : open == 1 ? 100000 : 0;
        case 3: return open == 2 ? 50000   : open == 1 ? 1000   : 0;
        case 2: return open == 2 ? 500     : open == 1 ? 100    : 0;
        case 1: return open == 2 ? 10      : 0;
    }
    return 0;
}
static int captureValue(int pairs) {
    if (pairs >= 5) return WIN_SCORE;
    static const int tbl[5] = {0, 800, 2400, 7000, 40000};
    return tbl[pairs];
}

int Engine::evaluate(const Goban& g, int forPlayer) const {
    long score = 0;
    int opp = other(forPlayer);
    score += captureValue(g.captures[forPlayer]) - captureValue(g.captures[opp]);
    for (int a = 0; a < 4; ++a) {
        int dx = AX[a][0], dy = AX[a][1];
        for (int y = 0; y < N; ++y) {
            for (int x = 0; x < N; ++x) {
                int c = g.at(x, y);
                if (c == EMPTY) continue;
                if (g.at(x - dx, y - dy) == c) continue;
                int ex = x, ey = y, len = 1;
                while (g.at(ex + dx, ey + dy) == c) { ex += dx; ey += dy; ++len; }
                int open = (g.at(x - dx, y - dy) == EMPTY) + (g.at(ex + dx, ey + dy) == EMPTY);
                int v = patternValue(len, open);
                score += (c == forPlayer) ? v : -v;
            }
        }
    }
    if (score > WIN_SCORE - 1) score = WIN_SCORE - 1;
    if (score < -(WIN_SCORE - 1)) score = -(WIN_SCORE - 1);
    return (int)score;
}

// ---- move generation & ordering ------------------------------------------

void Engine::bump(int pos, int delta) {
    int x = pos % N, y = pos / N;
    for (int dy = -candidateRadius; dy <= candidateRadius; ++dy)
        for (int dx = -candidateRadius; dx <= candidateRadius; ++dx) {
            if (!dx && !dy) continue;
            if (Goban::inb(x + dx, y + dy)) nbr[(y + dy) * N + (x + dx)] += (int8_t)delta;
        }
}

std::vector<int> Engine::candidates(const Goban& g) const {
    std::vector<int> out;
    bool anyStone = false;
    for (int p = 0; p < AREA && !anyStone; ++p) anyStone = g.cells[p] != EMPTY;
    if (!anyStone) { out.push_back((N / 2) * N + (N / 2)); return out; }
    out.reserve(48);
    for (int p = 0; p < AREA; ++p)
        if (g.cells[p] == EMPTY && nbr[p] > 0) out.push_back(p);
    return out;
}

// Threat value of placing color `c` at (x,y) along one axis: rewards making/
// extending runs and (when used with the opponent's colour) blocking them.
static int lineThreat(const Goban& g, int x, int y, int c, int dx, int dy) {
    int f = 0, fx = x + dx, fy = y + dy;
    while (g.at(fx, fy) == c) { ++f; fx += dx; fy += dy; }
    int b = 0, bx = x - dx, by = y - dy;
    while (g.at(bx, by) == c) { ++b; bx -= dx; by -= dy; }
    int total = f + b + 1;
    int open = (g.at(fx, fy) == EMPTY) + (g.at(bx, by) == EMPTY);
    if (total >= 5) return 200000;
    if (total == 4) return open == 2 ? 150000 : open == 1 ? 30000 : 0;
    if (total == 3) return open == 2 ? 8000  : open == 1 ? 800   : 0;
    if (total == 2) return open == 2 ? 300   : open == 1 ? 60    : 0;
    return open * 10;
}

int Engine::quickScore(int x, int y, int player) const {
    const Goban& g = *board;
    int opp = other(player), s = 0;
    for (int a = 0; a < 4; ++a) {
        int dx = AX[a][0], dy = AX[a][1];
        s += lineThreat(g, x, y, player, dx, dy) * 2; // making our own threats
        s += lineThreat(g, x, y, opp, dx, dy);        // blocking theirs
    }
    for (int a = 0; a < 4; ++a)
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            int dx = AX[a][0] * sgn, dy = AX[a][1] * sgn;
            if (g.at(x + dx, y + dy) == opp && g.at(x + 2 * dx, y + 2 * dy) == opp &&
                g.at(x + 3 * dx, y + 3 * dy) == player)
                s += 12000; // this move captures a pair
        }
    return s;
}

void Engine::orderMoves(std::vector<int>& moves, int player, int ttMove, int ply) const {
    std::vector<std::pair<long, int>> scored;
    scored.reserve(moves.size());
    for (int pos : moves) {
        long s;
        if (pos == ttMove) s = 4000000000L;
        else if (pos == killers[ply][0]) s = 3000000000L;
        else if (pos == killers[ply][1]) s = 3000000000L - 1;
        else s = (long)quickScore(pos % N, pos / N, player) * 1000 + history[pos];
        scored.push_back({s, pos});
    }
    std::sort(scored.begin(), scored.end(), [](auto& a, auto& b) { return a.first > b.first; });
    for (size_t i = 0; i < moves.size(); ++i) moves[i] = scored[i].second;
}

// ---- search --------------------------------------------------------------

bool Engine::outOfTime() {
    if ((++nodes & 1023) != 0) return timedOut;
    double ms = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - start).count();
    if (ms >= timeLimitMs) timedOut = true;
    return timedOut;
}

uint64_t Engine::baseHash(int player) const {
    uint64_t h = 0;
    for (int p = 0; p < AREA; ++p)
        if (board->cells[p]) h ^= Z[p][ci(board->cells[p])];
    h ^= Zcap[0][capIdx(board->captures[BLACK])] ^ Zcap[1][capIdx(board->captures[WHITE])];
    if (player == WHITE) h ^= Zside;
    return h;
}

int Engine::alphabeta(int depth, int alpha, int beta, int player, int ply) {
    if (outOfTime()) return evaluate(*board, player);

    TTEntry* e = tt.empty() ? nullptr : &tt[hash & ttMask];
    int ttMove = -1;
    if (e && e->key == hash) {
        ttMove = e->move;
        if (e->depth >= depth) {
            if (e->flag == 0) return e->score;
            if (e->flag == 1 && e->score >= beta) return e->score;
            if (e->flag == 2 && e->score <= alpha) return e->score;
        }
    }
    if (depth == 0) return evaluate(*board, player);

    std::vector<int> moves = candidates(*board);
    if (moves.empty()) return evaluate(*board, player);
    orderMoves(moves, player, ttMove, ply);
    if (ply > 0 && (int)moves.size() > topK) moves.resize(topK); // cap interior branching
    if (ply == 0) rootBuf.clear();

    int opp = other(player);
    int best = -INF, bestMove = -1, alphaOrig = alpha;
    bool first = true;
    for (int pos : moves) {
        int x = pos % N, y = pos / N;
        Undo u;
        if (!board->play(x, y, player, u)) continue;
        bump(pos, +1);
        for (int i = 0; i < u.nCaptured; ++i) bump(u.captured[i], -1);

        uint64_t h0 = hash;
        hash ^= Zside ^ Z[pos][ci(player)];
        for (int i = 0; i < u.nCaptured; ++i) hash ^= Z[u.captured[i]][ci(opp)];
        if (u.nCaptured) {
            int after = board->captures[player], pairs = u.nCaptured / 2;
            hash ^= Zcap[ci(player)][capIdx(after - pairs)] ^ Zcap[ci(player)][capIdx(after)];
        }

        int val;
        if (board->isFiveWin(x, y, player) || board->isCaptureWin(player)) {
            val = WIN_SCORE - ply;
        } else if (first) {
            val = -alphabeta(depth - 1, -beta, -alpha, opp, ply + 1);
        } else {
            val = -alphabeta(depth - 1, -alpha - 1, -alpha, opp, ply + 1);
            if (val > alpha && val < beta) val = -alphabeta(depth - 1, -beta, -alpha, opp, ply + 1);
        }

        board->undo(u);
        bump(pos, -1);
        for (int i = 0; i < u.nCaptured; ++i) bump(u.captured[i], +1);
        hash = h0;

        if (timedOut) return best > -INF ? best : val;
        if (ply == 0) rootBuf.push_back({pos, val});
        if (val > best) { best = val; bestMove = pos; }
        if (best > alpha) alpha = best;
        if (alpha >= beta) {
            if (pos != ttMove) { killers[ply][1] = killers[ply][0]; killers[ply][0] = pos; }
            history[pos] += depth * depth;
            break;
        }
        first = false;
    }

    uint8_t flag = best <= alphaOrig ? 2 : best >= beta ? 1 : 0;
    if (e) *e = {hash, best, bestMove, (int16_t)depth, flag};
    return best;
}

SearchResult Engine::search(Goban& g, int player) {
    initZobrist();
    board = &g;
    me = player;
    nodes = 0;
    start = std::chrono::steady_clock::now();
    if (tt.empty()) { // sized once; degrade gracefully if memory is tight
        try { tt.assign(1 << 21, TTEntry{}); ttMask = (1 << 21) - 1; }
        catch (...) {
            try { tt.assign(1 << 16, TTEntry{}); ttMask = (1 << 16) - 1; }
            catch (...) { tt.clear(); ttMask = 0; } // run without a transposition table
        }
    }
    std::fill(&killers[0][0], &killers[0][0] + 64 * 2, -1);
    std::fill(history, history + AREA, 0);
    std::fill(nbr, nbr + AREA, (int8_t)0);
    for (int p = 0; p < AREA; ++p) if (g.cells[p]) bump(p, +1);
    hash = baseHash(player);

    SearchResult res;
    std::vector<int> rootMoves = candidates(g);
    if (rootMoves.empty()) return res;
    orderMoves(rootMoves, player, -1, 0);
    res.x = rootMoves[0] % N;
    res.y = rootMoves[0] / N;

    for (int d = 1; d <= maxDepth; ++d) {
        timedOut = false;
        int s = alphabeta(d, -INF, INF, player, 0);
        if (timedOut) break;
        rootScores = rootBuf; // keep the last fully-searched depth's root move values
        if (!tt.empty()) {
            TTEntry& e = tt[hash & ttMask];
            if (e.key == hash && e.move >= 0) {
                res.x = e.move % N;
                res.y = e.move / N;
                res.score = s;
                res.depthReached = d;
            }
        }
        double ms = std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - start).count();
        if (ms >= timeLimitMs) break;
        if (s >= WIN_SCORE - 1000 || s <= -(WIN_SCORE - 1000)) break; // decided
    }

    res.rootScores = rootScores;
    std::sort(res.rootScores.begin(), res.rootScores.end(),
              [](const auto& a, const auto& b) { return a.second > b.second; });
    if (res.rootScores.size() > 8) res.rootScores.resize(8);
    res.pv = principalVariation(g, player, 12);

    res.nodes = nodes;
    res.ms = std::chrono::duration<double, std::milli>(
                 std::chrono::steady_clock::now() - start).count();
    return res;
}

// Follow the transposition table's best moves from `g` to reveal the expected line.
std::vector<std::pair<int, int>> Engine::principalVariation(Goban& g, int player, int maxLen) {
    std::vector<std::pair<int, int>> pv;
    if (tt.empty()) return pv;
    initZobrist();
    board = &g;
    std::vector<Undo> stack;
    int p = player;
    for (int i = 0; i < maxLen; ++i) {
        uint64_t h = baseHash(p);
        TTEntry& e = tt[h & ttMask];
        if (e.key != h || e.move < 0) break;
        int x = e.move % N, y = e.move / N;
        Undo u;
        if (!g.play(x, y, p, u)) break;
        stack.push_back(u);
        pv.push_back({x, y});
        bool terminal = g.isFiveWin(x, y, p) || g.isCaptureWin(p);
        p = other(p);
        if (terminal) break;
    }
    for (auto it = stack.rbegin(); it != stack.rend(); ++it) g.undo(*it);
    return pv;
}

EvalTerms Engine::evaluateTerms(const Goban& g, int player) const {
    EvalTerms t;
    int opp = other(player);
    t.myCaptures = captureValue(g.captures[player]);
    t.oppCaptures = captureValue(g.captures[opp]);
    for (int a = 0; a < 4; ++a) {
        int dx = AX[a][0], dy = AX[a][1];
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                int c = g.at(x, y);
                if (c == EMPTY || g.at(x - dx, y - dy) == c) continue;
                int ex = x, ey = y, len = 1;
                while (g.at(ex + dx, ey + dy) == c) { ex += dx; ey += dy; ++len; }
                int open = (g.at(x - dx, y - dy) == EMPTY) + (g.at(ex + dx, ey + dy) == EMPTY);
                int v = patternValue(len, open);
                if (c == player) t.myLines += v; else t.oppLines += v;
            }
    }
    t.total = (t.myLines + t.myCaptures) - (t.oppLines + t.oppCaptures);
    return t;
}

} // namespace gk
