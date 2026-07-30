#include "Engine.hpp"
#include <algorithm>

namespace gk {

// ---- static evaluation ---------------------------------------------------

static int captureValue(int pairs) {
    if (pairs >= 5) return WIN_SCORE;
    static const int tbl[5] = {0, 800, 2400, 7000, 40000};
    return tbl[pairs];
}

// Extra static-heuristic terms, folded into evaluate's existing single scan.
//  - CAP_THREAT: a pair that can be captured next move — an opportunity when it is
//    the opponent's pair, a vulnerability when it is ours. (grid: "Potential captures")
//  - FORK_BONUS: a double threat (e.g. a four AND an open three at once) the opponent
//    cannot answer in one move. (grid: "Figures")
constexpr int CAP_THREAT = 600;
constexpr int FORK_BONUS = 300000;

// Score the whole board from `forPlayer`'s point of view: every run of stones is
// worth runValue(length, open ends), added for us and subtracted for the opponent,
// plus the capture score.
int Engine::evaluate(const Goban& g, int forPlayer) const {
    int opp = other(forPlayer);
    long score = captureValue(g.captures[forPlayer]) - captureValue(g.captures[opp]);
    int fours[3] = {0, 0, 0}, openThrees[3] = {0, 0, 0}; // per-colour threat tally (figures)
    for (int a = 0; a < 4; ++a) {
        int dx = AX[a][0], dy = AX[a][1];
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                int c = g.at(x, y);
                if (c == EMPTY || g.at(x - dx, y - dy) == c) continue; // not a run start
                int ex = x, ey = y, len = 1;
                while (g.at(ex + dx, ey + dy) == c) { ex += dx; ey += dy; ++len; }
                int beforeCell = g.at(x - dx, y - dy), afterCell = g.at(ex + dx, ey + dy);
                int open = (beforeCell == EMPTY) + (afterCell == EMPTY);
                int v = runValue(len, open);
                score += (c == forPlayer) ? v : -v;

                // Figures: remember live fours and open threes, to detect forks below.
                if (len == 4 && open >= 1) ++fours[c];
                else if (len == 3 && open == 2) ++openThrees[c];

                // Potential captures: an isolated pair flanked by (enemy, empty) can be
                // captured next move — opportunity if it's the opponent's, danger if ours.
                if (len == 2) {
                    int e = other(c);
                    bool capturable = (beforeCell == e && afterCell == EMPTY) ||
                                      (beforeCell == EMPTY && afterCell == e);
                    if (capturable) score += (c == forPlayer) ? -CAP_THREAT : CAP_THREAT;
                }
            }
    }
    // Two or more major threats at once = a fork the opponent can't parry in one move.
    if (fours[forPlayer] + openThrees[forPlayer] >= 2) score += FORK_BONUS;
    if (fours[opp] + openThrees[opp] >= 2) score -= FORK_BONUS;

    if (score > WIN_SCORE - 1) score = WIN_SCORE - 1;
    if (score < -(WIN_SCORE - 1)) score = -(WIN_SCORE - 1);
    return (int)score;
}

EvalTerms Engine::evaluateTerms(const Goban& g, int player) const {
    EvalTerms t;
    int opp = other(player);
    t.myCaptures = captureValue(g.captures[player]);
    t.oppCaptures = captureValue(g.captures[opp]);
    int fours[3] = {0, 0, 0}, openThrees[3] = {0, 0, 0};
    for (int a = 0; a < 4; ++a) {
        int dx = AX[a][0], dy = AX[a][1];
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                int c = g.at(x, y);
                if (c == EMPTY || g.at(x - dx, y - dy) == c) continue;
                int ex = x, ey = y, len = 1;
                while (g.at(ex + dx, ey + dy) == c) { ex += dx; ey += dy; ++len; }
                int beforeCell = g.at(x - dx, y - dy), afterCell = g.at(ex + dx, ey + dy);
                int open = (beforeCell == EMPTY) + (afterCell == EMPTY);
                int v = runValue(len, open);
                if (c == player) t.myLines += v; else t.oppLines += v;

                if (len == 4 && open >= 1) ++fours[c];
                else if (len == 3 && open == 2) ++openThrees[c];
                if (len == 2) {
                    int e = other(c);
                    bool capturable = (beforeCell == e && afterCell == EMPTY) ||
                                      (beforeCell == EMPTY && afterCell == e);
                    if (capturable) { if (c == player) t.oppCaptures += CAP_THREAT; else t.myCaptures += CAP_THREAT; }
                }
            }
    }
    if (fours[player] + openThrees[player] >= 2) t.myLines += FORK_BONUS;
    if (fours[opp] + openThrees[opp] >= 2) t.oppLines += FORK_BONUS;
    t.total = (t.myLines + t.myCaptures) - (t.oppLines + t.oppCaptures);
    return t;
}

// ---- move generation -----------------------------------------------------

std::vector<int> Engine::candidates(const Goban& g) const {
    std::vector<int> out;
    bool anyStone = false;
    for (int p = 0; p < AREA && !anyStone; ++p) anyStone = g.cells[p] != EMPTY;
    if (!anyStone) { out.push_back((N / 2) * N + (N / 2)); return out; } // first move: centre
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            if (g.cells[y * N + x] != EMPTY) continue;
            bool near = false;
            for (int dy = -candidateRadius; dy <= candidateRadius && !near; ++dy)
                for (int dx = -candidateRadius; dx <= candidateRadius && !near; ++dx)
                    if ((dx || dy) && g.at(x + dx, y + dy) > 0) near = true;
            if (near) out.push_back(y * N + x);
        }
    return out;
}

// ---- move ordering (threat-aware) ----------------------------------------

// How threatening it is to place colour `c` at (x,y) along one axis: rewards
// making/extending runs, and (used with the opponent's colour) blocking them.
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
        s += lineThreat(g, x, y, player, AX[a][0], AX[a][1]) * 2; // making our own threats
        s += lineThreat(g, x, y, opp, AX[a][0], AX[a][1]);        // blocking theirs
    }
    for (int a = 0; a < 4; ++a)
        for (int sg = -1; sg <= 1; sg += 2) {
            int dx = AX[a][0] * sg, dy = AX[a][1] * sg;
            if (g.at(x + dx, y + dy) == opp && g.at(x + 2 * dx, y + 2 * dy) == opp &&
                g.at(x + 3 * dx, y + 3 * dy) == player)
                s += 12000; // this move captures a pair
        }
    return s;
}

void Engine::orderMoves(std::vector<int>& moves, int player) const {
    std::vector<std::pair<int, int>> scored;
    scored.reserve(moves.size());
    for (int pos : moves) scored.push_back({quickScore(pos % N, pos / N, player), pos});
    std::sort(scored.begin(), scored.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (size_t i = 0; i < moves.size(); ++i) moves[i] = scored[i].second;
}

// ---- search --------------------------------------------------------------

bool Engine::outOfTime() {
    if ((++nodes & 1023) != 0) return timedOut; // check the clock only every 1024 nodes
    double ms = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - start).count();
    if (ms >= timeLimitMs) timedOut = true;
    return timedOut;
}

// Negamax alpha-beta. Returns the score from `player`'s point of view.
int Engine::alphabeta(int depth, int alpha, int beta, int player, int ply) {
    pvLen_[ply] = 0;
    if (outOfTime()) return evaluate(*board, player);
    if (depth == 0) return evaluate(*board, player);

    std::vector<int> moves = candidates(*board);
    if (moves.empty()) return evaluate(*board, player);
    orderMoves(moves, player);
    if (ply > 0 && (int)moves.size() > topK) moves.resize(topK); // keep only the best few
    if (ply == 0) rootScores_.clear();

    int opp = other(player), best = -INF;
    for (int pos : moves) {
        int x = pos % N, y = pos / N;
        Undo u;
        if (!board->play(x, y, player, u)) continue; // skip illegal (double-three)
        int val = (board->isFiveWin(x, y, player) || board->isCaptureWin(player))
                      ? WIN_SCORE - ply                // a win: prefer sooner
                      : -alphabeta(depth - 1, -beta, -alpha, opp, ply + 1);
        board->undo(u);

        if (timedOut) return best > -INF ? best : val;
        if (ply == 0) rootScores_.push_back({pos, val});
        if (val > best) {
            best = val;
            pvMove_[ply][0] = pos; // record the principal variation for the debug view
            for (int i = 0; i < pvLen_[ply + 1]; ++i) pvMove_[ply][i + 1] = pvMove_[ply + 1][i];
            pvLen_[ply] = pvLen_[ply + 1] + 1;
        }
        if (best > alpha) alpha = best;
        if (alpha >= beta) break; // beta cutoff — the rest can't matter
    }
    return best;
}

SearchResult Engine::search(Goban& g, int player) {
    board = &g;
    nodes = 0;
    start = std::chrono::steady_clock::now();

    SearchResult res;
    std::vector<int> rootMoves = candidates(g);
    if (rootMoves.empty()) return res;
    orderMoves(rootMoves, player);
    res.x = rootMoves[0] % N;
    res.y = rootMoves[0] / N; // fallback move

    std::vector<std::pair<int, int>> rootDone;
    for (int d = 1; d <= maxDepth; ++d) { // iterative deepening
        timedOut = false;
        int s = alphabeta(d, -INF, INF, player, 0);
        if (timedOut) break;               // discard an unfinished depth
        if (pvLen_[0] > 0) {
            res.x = pvMove_[0][0] % N;
            res.y = pvMove_[0][0] / N;
            res.score = s;
            res.depthReached = d;
            pvLine_.clear();
            for (int i = 0; i < pvLen_[0]; ++i) pvLine_.push_back({pvMove_[0][i] % N, pvMove_[0][i] / N});
            rootDone = rootScores_;
        }
        double ms = std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - start).count();
        if (ms >= timeLimitMs) break;
        if (s >= WIN_SCORE - 1000 || s <= -(WIN_SCORE - 1000)) break; // decided
    }

    std::sort(rootDone.begin(), rootDone.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    if (rootDone.size() > 8) rootDone.resize(8);
    res.rootScores = rootDone;
    res.pv = pvLine_;
    res.nodes = nodes;
    res.ms = std::chrono::duration<double, std::milli>(
                 std::chrono::steady_clock::now() - start).count();
    return res;
}

} // namespace gk
