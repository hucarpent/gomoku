#pragma once

#include "Goban.hpp"
#include <chrono>
#include <utility>
#include <vector>

// Minimal alpha-beta search, kept deliberately small so it is easy to explain:
//   - negamax alpha-beta pruning
//   - candidate moves only near existing stones
//   - moves ordered by a threat heuristic, capped to the best few per node
//   - iterative deepening under a 0.5s time budget
// No transposition table / PVS / killer moves — just the essentials that reach
// the required depth in time.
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
    int maxDepth = 20;         // ceiling; iterative deepening usually stops earlier on time
    double timeLimitMs = 495.0; // stay safely under the 500ms limit
    int candidateRadius = 1;   // consider empty cells within this many cells of a stone
    int topK = 4;              // at interior nodes, search only the best K ordered moves

    SearchResult search(Goban& g, int player);
    std::vector<int> candidates(const Goban& g) const;
    int evaluate(const Goban& g, int forPlayer) const;

    // ---- debug inspection ----
    std::vector<std::pair<int, int>> principalVariation(Goban&, int, int) const { return pvLine_; }
    EvalTerms evaluateTerms(const Goban& g, int player) const;

private:
    Goban* board = nullptr;
    std::chrono::steady_clock::time_point start;
    long nodes = 0;
    bool timedOut = false;

    // Triangular table that records the principal variation, for the debug view only
    // (it does not speed up the search).
    int pvMove_[64][64] = {};
    int pvLen_[64] = {};
    std::vector<std::pair<int, int>> pvLine_;
    std::vector<std::pair<int, int>> rootScores_;

    bool outOfTime();
    int alphabeta(int depth, int alpha, int beta, int player, int ply);
    int quickScore(int x, int y, int player) const;      // threat-aware ordering score
    void orderMoves(std::vector<int>& moves, int player) const;
};

} // namespace gk
