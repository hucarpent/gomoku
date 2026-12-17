#pragma once

#include "Goban.hpp"
#include <chrono>
#include <utility>
#include <vector>

// Minimal alpha-beta search, kept deliberately small so it is easy to explain:
//   - negamax alpha-beta pruning
//   - candidate moves only near existing stones
//   - moves ordered by a threat heuristic, capped to the best few per node
//   - iterative deepening to a FIXED depth (set per difficulty: Easy 2 / Medium 6 / Hard 10)
// No transposition table / PVS / killer moves, and no time-abort — the depth is the only
// limit; the move time is measured for display, not enforced.
namespace gk {

constexpr int INF = 1000000000; // WIN_SCORE lives in Goban.hpp (shared with the board)

struct SearchResult {
    int x = -1, y = -1;
    int score = 0;
    int depthReached = 0;
    long nodes = 0;
    double ms = 0.0;
    std::vector<std::pair<int, int>> pv;         // the line the search expects (for the debug view)
    std::vector<std::pair<int, int>> rootScores; // (pos, score) of the root moves, best first
};

// Heuristic split into its parts, for the debug view.
struct EvalTerms {
    int myLines = 0, oppLines = 0, myCaptures = 0, oppCaptures = 0, total = 0;
};

class Engine {
public:
    int maxDepth = 10;         // fixed search depth (set per difficulty: Easy 2 / Medium 6 / Hard 10)
    int candidateRadius = 1;   // consider empty cells within this many cells of a stone
    int topK = 4;              // at interior nodes, search only the best K legal moves
    int rootTopK = 16;         // at the root, search only the best K (bounds fan-out in dense positions)

    SearchResult search(Goban& g, int player, int forceRoot = -1); // forceRoot: a pos the root must score (move rating)
    std::vector<int> candidates(const Goban& g) const;
    int evaluate(const Goban& g, int forPlayer) const;

    // ---- debug inspection ----
    std::vector<std::pair<int, int>> principalVariation(Goban&, int, int) const { return pvLine_; }
    EvalTerms evaluateTerms(const Goban& g, int player) const;

    // Every root move's score from the last search, best first and UNtruncated
    // (SearchResult::rootScores keeps only the top few for the debug view). The
    // move-rating system needs a poor move's score too, so it reads this instead.
    const std::vector<std::pair<int, int>>& lastRootScores() const { return rootScoresFull_; }

private:
    Goban* board = nullptr;
    std::chrono::steady_clock::time_point start; // set at search start, to measure res.ms for display
    long nodes = 0;
    int forcedRoot_ = -1; // a root move the search must always score (for move rating), or -1

    // Triangular table that records the principal variation, for the debug view only
    // (it does not speed up the search).
    int pvMove_[64][64] = {};
    int pvLen_[64] = {};
    std::vector<std::pair<int, int>> pvLine_;
    std::vector<std::pair<int, int>> rootScores_;
    std::vector<std::pair<int, int>> rootScoresFull_; // last search's root scores, untruncated

    // mustBreak: the opponent has a breakable five on the board, so `player` has this
    // one move to break it (or to win by captures), otherwise the game is lost.
    int alphabeta(int depth, int alpha, int beta, int player, int ply, bool mustBreak);
    int quickScore(int x, int y, int player) const;      // threat-aware ordering score
    void orderMoves(std::vector<int>& moves, int player) const;
};

} // namespace gk
