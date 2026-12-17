#include "Engine.hpp"
#include <algorithm>

namespace gk {

// ---- static evaluation ---------------------------------------------------

static int captureValue(int pairs) {
    if (pairs >= 5) return WIN_SCORE;
    static const int tbl[5] = {0, 800, 2400, 7000, 40000};
    return tbl[pairs];
}

// Score the whole board from `forPlayer`'s point of view: every run of stones is
// worth runValue(length, open ends), added for us and subtracted for the opponent,
// plus the capture score.
constexpr int FORK_BONUS = 300000; // a double threat (four + open three) the opponent can't parry

int Engine::evaluate(const Goban& g, int forPlayer) const {
    int opp = other(forPlayer);
    long score = captureValue(g.captures[forPlayer]) - captureValue(g.captures[opp]);
    int fours[3] = {0, 0, 0}, openThrees[3] = {0, 0, 0}; // per-colour threat tally
    for (int a = 0; a < 4; ++a) {
        int dx = AX[a][0], dy = AX[a][1];
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                int c = g.at(x, y);
                if (c == EMPTY || g.at(x - dx, y - dy) == c) continue; // not a run start
                int ex = x, ey = y, len = 1;
                while (g.at(ex + dx, ey + dy) == c) { ex += dx; ey += dy; ++len; }
                int be = g.at(x - dx, y - dy), af = g.at(ex + dx, ey + dy);
                int open = (be == EMPTY) + (af == EMPTY);
                int v = runValue(len, open);
                score += (c == forPlayer) ? v : -v;
                // Fours and open threes, tallied to detect forks below.
                if (len == 4 && open >= 1) ++fours[c];
                else if (len == 3 && open == 2) ++openThrees[c];
                // Capture rule: a lone pair flanked by an opponent on one side with the
                // other side empty (opp,me,me,.  or  .,me,me,opp) can be captured next move.
                if (len == 2) {
                    int capturer = other(c);
                    if ((be == EMPTY && af == capturer) || (be == capturer && af == EMPTY)) {
                        int cp = g.captures[capturer];
                        int threat = (captureValue(cp + 1) - captureValue(cp)) / 2; // half the capture it enables
                        score += (capturer == forPlayer) ? threat : -threat;
                    }
                }
            }
    }
    // A fork: two major threats at once (four + open three, etc.) can't be answered in one move.
    if (fours[forPlayer] + openThrees[forPlayer] >= 2) score += FORK_BONUS;
    if (fours[opp] + openThrees[opp] >= 2) score -= FORK_BONUS;

    // ---- Dynamic part: phase-adaptive weighting ----
    // The evaluation adapts to how far both players' past moves have taken the game
    // (n = stones on the board). In the opening we reward central control (more winning
    // lines pass through the centre); this bonus fades to zero as the board fills, so
    // in the middlegame the concrete threats above dominate. The SAME position is thus
    // weighed differently depending on the game's progress.
    int n = 0;
    for (int p = 0; p < AREA; ++p) n += (g.cells[p] != EMPTY);
    int phase = 16 - n; // > 0 only during the opening
    if (phase > 0) {
        int center = N / 2;
        long control = 0;
        for (int p = 0; p < AREA; ++p) {
            int c = g.cells[p];
            if (!c) continue;
            int x = p % N, y = p / N;
            int dxc = x < center ? center - x : x - center;
            int dyc = y < center ? center - y : y - center;
            int cv = (center - dxc) + (center - dyc); // 0 at a corner, highest at the centre
            control += (c == forPlayer) ? cv : -cv;
        }
        score += (long)phase * control / 4; // gentle opening nudge, never overrides a real threat
    }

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
                int be = g.at(x - dx, y - dy), af = g.at(ex + dx, ey + dy);
                int open = (be == EMPTY) + (af == EMPTY);
                int v = runValue(len, open);
                if (c == player) t.myLines += v; else t.oppLines += v;
                if (len == 4 && open >= 1) ++fours[c];
                else if (len == 3 && open == 2) ++openThrees[c];
                if (len == 2) { // capturable pair (see evaluate())
                    int capturer = other(c);
                    if ((be == EMPTY && af == capturer) || (be == capturer && af == EMPTY)) {
                        int cp = g.captures[capturer];
                        int threat = (captureValue(cp + 1) - captureValue(cp)) / 2;
                        if (capturer == player) t.myCaptures += threat; else t.oppCaptures += threat;
                    }
                }
            }
    }
    if (fours[player] + openThrees[player] >= 2) t.myLines += FORK_BONUS;
    if (fours[opp] + openThrees[opp] >= 2) t.oppLines += FORK_BONUS;

    // Dynamic part: phase-adaptive central control (see evaluate()).
    int n = 0;
    for (int p = 0; p < AREA; ++p) n += (g.cells[p] != EMPTY);
    int phase = 16 - n;
    if (phase > 0) {
        int center = N / 2;
        long control = 0;
        for (int p = 0; p < AREA; ++p) {
            int c = g.cells[p];
            if (!c) continue;
            int x = p % N, y = p / N;
            int dxc = x < center ? center - x : x - center;
            int dyc = y < center ? center - y : y - center;
            int cv = (center - dxc) + (center - dyc);
            control += (c == player) ? cv : -cv;
        }
        long dyn = (long)phase * control / 4;
        if (dyn >= 0) t.myLines += (int)dyn; else t.oppLines += (int)(-dyn);
    }

    t.total = (t.myLines + t.myCaptures) - (t.oppLines + t.oppCaptures);
    return t;
}

// ---- move generation -----------------------------------------------------

std::vector<int> Engine::candidates(const Goban& g) const {
    std::vector<int> out;
    bool anyStone = false;
    std::array<bool, AREA> near{}; // cells within reach of a stone
    for (int p = 0; p < AREA; ++p) {
        if (g.cells[p] == EMPTY) continue;
        anyStone = true;
        int x = p % N, y = p / N;
        for (int ny = std::max(0, y - candidateRadius); ny <= std::min(N - 1, y + candidateRadius); ++ny)
            for (int nx = std::max(0, x - candidateRadius); nx <= std::min(N - 1, x + candidateRadius); ++nx)
                near[ny * N + nx] = true;
    }
    if (!anyStone) { out.push_back((N / 2) * N + (N / 2)); return out; } // first move: centre
    for (int p = 0; p < AREA; ++p)
        if (near[p] && g.cells[p] == EMPTY) out.push_back(p);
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

// Negamax alpha-beta. Returns the score from `player`'s point of view.
int Engine::alphabeta(int depth, int alpha, int beta, int player, int ply, bool mustBreak) {
    pvLen_[ply] = 0;
    ++nodes; // count the node -- a fixed depth is the only limit now, there is no time abort
    // A pending five isn't a settled position: look one move further to see if it gets broken.
    if (depth <= 0 && !mustBreak) return evaluate(*board, player);

    std::vector<int> moves = candidates(*board);
    if (ply == 0 && forcedRoot_ >= 0 && board->cells[forcedRoot_] == EMPTY &&
        std::find(moves.begin(), moves.end(), forcedRoot_) == moves.end())
        moves.push_back(forcedRoot_); // always score the actually-played move, so rating can grade it
    if (moves.empty()) return evaluate(*board, player);
    orderMoves(moves, player);
    // Bound the ROOT fan-out too, so a dense position can't balloon to seconds. Only for the live move
    // (forcedRoot_ < 0); the grading search (forcedRoot_ >= 0) keeps every root move so it can score the
    // one actually played. Safe: interior nodes already keep only 4, so the best move is always in the top 16.
    // With a five to break there is no cap: the capture that breaks it may be ranked low.
    int limit = (int)moves.size();
    if (!mustBreak && ply == 0 && forcedRoot_ < 0) limit = rootTopK;
    if (!mustBreak && ply > 0) limit = topK; // keep only the best few (never at the root)
    if (ply == 0) rootScores_.clear();

    int opp = other(player), best = -INF, searched = 0;
    for (int pos : moves) {
        if (searched == limit) break;
        int x = pos % N, y = pos / N;
        // Only a capture can break a five (the root still scores every move, for grading).
        if (mustBreak && ply > 0 && !board->wouldCapture(x, y, player)) continue;
        Undo u;
        if (!board->play(x, y, player, u)) continue; // skip illegal (double-three)
        ++searched;
        int val;
        pvLen_[ply + 1] = 0; // a move that ends the game has nothing after it in the PV
        if (board->isCaptureWin(player)) {
            val = WIN_SCORE - ply; // a win: prefer sooner
        } else if (mustBreak && board->hasFiveAnywhere(opp)) {
            val = -(WIN_SCORE - ply); // their five still stands: lost, whatever we just made
        } else if (board->isFiveWin(x, y, player)) {
            val = WIN_SCORE - ply;
        } else {
            val = -alphabeta(depth - 1, -beta, -alpha, opp, ply + 1, board->hasFive(x, y, player));
        }
        board->undo(u);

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
    if (searched == 0) return evaluate(*board, player); // every candidate was illegal
    return best;
}

SearchResult Engine::search(Goban& g, int player, int forceRoot) {
    board = &g;
    forcedRoot_ = forceRoot;
    nodes = 0;
    start = std::chrono::steady_clock::now();

    SearchResult res;
    std::vector<int> rootMoves = candidates(g);
    if (rootMoves.empty()) return res;
    orderMoves(rootMoves, player);
    res.x = rootMoves[0] % N;
    res.y = rootMoves[0] / N; // fallback move

    bool mustBreak = g.hasFiveAnywhere(other(player)); // the opponent's last move made a breakable five
    std::vector<std::pair<int, int>> rootDone;
    for (int d = 1; d <= maxDepth; ++d) { // iterative deepening to the fixed depth (no time abort)
        int s = alphabeta(d, -INF, INF, player, 0, mustBreak);
        if (pvLen_[0] > 0) {
            res.x = pvMove_[0][0] % N;
            res.y = pvMove_[0][0] / N;
            res.score = s;
            res.depthReached = d;
            pvLine_.clear();
            for (int i = 0; i < pvLen_[0]; ++i) pvLine_.push_back({pvMove_[0][i] % N, pvMove_[0][i] / N});
            rootDone = rootScores_;
        }
        if (s >= WIN_SCORE - 1000 || s <= -(WIN_SCORE - 1000)) break; // decided -> no deeper search needed
    }

    std::sort(rootDone.begin(), rootDone.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    rootScoresFull_ = rootDone;                 // keep every move's score for move rating
    if (rootDone.size() > 8) rootDone.resize(8); // the debug view only shows a handful
    res.rootScores = rootDone;
    res.pv = pvLine_;
    res.nodes = nodes;
    res.ms = std::chrono::duration<double, std::milli>(
                 std::chrono::steady_clock::now() - start).count();
    return res;
}

} // namespace gk
