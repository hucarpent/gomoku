#pragma once

#include "Goban.hpp"
#include <chrono>
#include <cstdint>
#include <utility>
#include <vector>

// Alpha-beta search with iterative deepening under a time budget, running on the
// Goban make/undo board. The subject requires >= 10 plies within 0.5s average, so
// everything here exists to make the tree small (candidate pruning + move ordering)
// and cheap to walk (no board copies).
namespace gk {

constexpr int WIN_SCORE = 100000000; // heuristic stays well below this
constexpr int INF = 1000000000;

struct SearchResult {
    int x = -1, y = -1;
    int score = 0;
    int depthReached = 0;
    long nodes = 0;
    double ms = 0.0;
    std::vector<std::pair<int, int>> pv;         // principal variation as (x,y) moves
    std::vector<std::pair<int, int>> rootScores; // (pos, score) for root moves, best first
};

// Heuristic broken into its parts, for the debug view.
struct EvalTerms {
    int myLines = 0, oppLines = 0, myCaptures = 0, oppCaptures = 0, total = 0;
};

class Engine {
public:
    int maxDepth = 10;
    double timeLimitMs = 500.0;
    int candidateRadius = 1;    // neighbourhood radius for move generation
    int topK = 6;               // interior-node branching cap (safe via threat-aware ordering)

    // Pick a move for `player`. `g` is mutated during search but fully restored.
    SearchResult search(Goban& g, int player);

    // Empty cells worth considering (near existing stones); center if board empty.
    std::vector<int> candidates(const Goban& g) const;

    // Static evaluation from `forPlayer`'s point of view (used at leaves).
    int evaluate(const Goban& g, int forPlayer) const;

    // ---- debug / reasoning inspection ----
    // The line the AI expects from `g` (follows the transposition-table best moves).
    std::vector<std::pair<int, int>> principalVariation(Goban& g, int player, int maxLen);
    // The heuristic split into its components, from `player`'s point of view.
    EvalTerms evaluateTerms(const Goban& g, int player) const;

private:
    struct TTEntry {
        uint64_t key = 0;
        int score = 0;
        int32_t move = -1;
        int16_t depth = -1;
        uint8_t flag = 0; // 0 EXACT, 1 LOWER, 2 UPPER
    };

    Goban* board = nullptr;
    int me = 0;
    std::chrono::steady_clock::time_point start;
    long nodes = 0;
    bool timedOut = false;

    std::vector<TTEntry> tt;
    uint64_t ttMask = 0;
    uint64_t hash = 0;
    int killers[64][2] = {};
    int history[AREA] = {};
    int8_t nbr[AREA] = {};      // stones within `candidateRadius` of each cell
    std::vector<std::pair<int, int>> rootBuf;    // (pos,score) collected at ply 0
    std::vector<std::pair<int, int>> rootScores; // (pos,score) from the last completed depth

    void bump(int pos, int delta);
    bool outOfTime();
    int alphabeta(int depth, int alpha, int beta, int player, int ply);
    int quickScore(int x, int y, int player) const;      // cheap move-ordering score
    void orderMoves(std::vector<int>& moves, int player, int ttMove, int ply) const;
    uint64_t baseHash(int player) const;
};

} // namespace gk
