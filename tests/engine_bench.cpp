#include "Engine.hpp"
#include <cstdio>

using namespace gk;

static int pass = 0, fail = 0;
static void check(const char* n, bool c) { printf("  [%s] %s\n", c ? "PASS" : "FAIL", n); c ? ++pass : ++fail; }

// Play a scripted sequence (alternating B/W) to build a realistic position.
static void seq(Goban& g, std::initializer_list<std::pair<int,int>> moves, int first = BLACK) {
    int p = first;
    for (auto m : moves) { Undo u; g.play(m.first, m.second, p, u); p = other(p); }
}

int main() {
    printf("========== HEURISTIC (capture rule) ==========\n");
    {
        Engine e;
        // A BLACK pair flanked by WHITE with the far side empty can be captured next move.
        Goban vuln; vuln.set(8, 9, WHITE); vuln.set(9, 9, BLACK); vuln.set(10, 9, BLACK);
        // The same pair, but safe (both sides open, not flanked).
        Goban safe; safe.set(9, 9, BLACK); safe.set(10, 9, BLACK);
        check("a capturable own pair scores worse than a safe pair",
              e.evaluate(vuln, BLACK) < e.evaluate(safe, BLACK));
        // Opponent one capture from the 10-stone win, with our pair capturable -> near-losing.
        Goban danger; danger.set(8, 9, WHITE); danger.set(9, 9, BLACK); danger.set(10, 9, BLACK);
        danger.captures[WHITE] = 4;
        check("our pair capturable while opponent is one capture from winning is near-losing",
              e.evaluate(danger, BLACK) < -1000000);
    }

    printf("========== TACTICS ==========\n");
    {   // win-in-1: BLACK has an open four, must complete the five
        Goban g;
        g.set(5,9,BLACK); g.set(6,9,BLACK); g.set(7,9,BLACK); g.set(8,9,BLACK);
        Engine e;
        SearchResult r = e.search(g, BLACK);
        Undo u; g.play(r.x, r.y, BLACK, u);
        printf("  chose (%d,%d) score=%d depth=%d\n", r.x, r.y, r.score, r.depthReached);
        check("finds the winning move (makes five)", g.hasFive(r.x, r.y, BLACK));
    }
    {   // must-block: WHITE threatens to win at (9,9); BLACK to move must block there
        Goban g;
        g.set(5,9,WHITE); g.set(6,9,WHITE); g.set(7,9,WHITE); g.set(8,9,WHITE);
        g.set(4,9,BLACK); // left end already blocked -> only (9,9) stops the win
        Engine e;
        SearchResult r = e.search(g, BLACK);
        printf("  chose (%d,%d) score=%d depth=%d\n", r.x, r.y, r.score, r.depthReached);
        check("blocks the winning threat at (9,9)", r.x == 9 && r.y == 9);
    }
    {   // narrow-search safety: WHITE four open at (9,9); a decoy black cluster far away
        // makes many high-proximity candidates. With topK=6 the block only survives if
        // threat-aware ordering keeps it. BLACK must still play (9,9).
        Goban g;
        g.set(5,9,WHITE); g.set(6,9,WHITE); g.set(7,9,WHITE); g.set(8,9,WHITE); g.set(4,9,BLACK);
        g.set(2,2,BLACK); g.set(3,2,BLACK); g.set(2,3,BLACK); g.set(3,3,BLACK); g.set(4,4,BLACK);
        Engine e; e.topK = 6; e.candidateRadius = 1;
        SearchResult r = e.search(g, BLACK);
        printf("  (topK=6) chose (%d,%d) score=%d depth=%d\n", r.x, r.y, r.score, r.depthReached);
        check("narrow search still blocks the four at (9,9)", r.x == 9 && r.y == 9);
    }
    {   // capture-to-win preference: BLACK at 4 pairs, a capture wins immediately
        Goban g;
        g.captures[BLACK] = 4;
        g.set(8,9,BLACK); g.set(9,9,WHITE); g.set(10,9,WHITE); // B plays (11,9) -> 5th pair, win
        Engine e;
        SearchResult r = e.search(g, BLACK);
        Undo u; g.play(r.x, r.y, BLACK, u);
        printf("  chose (%d,%d) score=%d depth=%d  black_pairs=%d\n", r.x, r.y, r.score, r.depthReached, g.captures[BLACK]);
        check("takes the game-winning capture", g.isCaptureWin(BLACK));
    }

    {   // BLACK has a five that WHITE can break at (5,11). WHITE also has an open four, but
        // completing it would lose: the five has to be broken first.
        Goban g;
        for (int x = 5; x <= 9; ++x) g.set(x, 9, BLACK);
        g.set(5, 10, BLACK); g.set(5, 8, WHITE);
        for (int x = 10; x <= 13; ++x) g.set(x, 3, WHITE);
        for (int depth : {2, 6, 10}) {
            Engine e; e.maxDepth = depth;
            SearchResult r = e.search(g, WHITE);
            printf("  (max depth %d) chose (%d,%d) score=%d\n", depth, r.x, r.y, r.score);
            check("breaks the opponent's five before making its own", r.x == 5 && r.y == 11);
        }
    }

    printf("\n========== DEPTH-10 TIMING (fixed depth, no time cap) ==========\n");
    auto bench = [](const char* label, Goban& g, int toMove) {
        Engine e; e.maxDepth = 10; // Hard's fixed depth
        SearchResult r = e.search(g, toMove);
        printf("  %-18s depth=%2d  nodes=%-9ld  %.1f ms  -> move (%d,%d) score=%d\n",
               label, r.depthReached, r.nodes, r.ms, r.x, r.y, r.score);
        return r.depthReached;
    };

    { Goban g; seq(g, {{9,9}});                 int d = bench("opening (1 stone)", g, WHITE); check("opening reaches >= 10 plies", d >= 10); }
    { Goban g; seq(g, {{9,9},{9,10},{10,10},{8,9},{10,8},{11,7}}); int d = bench("early (6 stones)", g, BLACK); check("early reaches >= 8 plies", d >= 8); }
    { Goban g; seq(g, {{9,9},{9,10},{10,10},{8,9},{10,8},{11,7},{8,11},{7,10},{11,9},{10,11},{7,8},{12,8},{9,7},{6,11}});
      int d = bench("midgame (14 stones)", g, BLACK); check("midgame reaches >= 6 plies", d >= 6); }

    printf("\n============ %d passed, %d failed ============\n", pass, fail);
    return fail ? 1 : 0;
}
