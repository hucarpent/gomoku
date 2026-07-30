#include "Goban.hpp"
#include <cstdio>

using namespace gk;

static int g_pass = 0, g_fail = 0;
static void check(const char* name, bool cond) {
    printf("  [%s] %s\n", cond ? "PASS" : "FAIL", name);
    if (cond) ++g_pass; else ++g_fail;
}

// Full-board reference for the board's incremental alignment score (Black's view).
static long fullAlign(const Goban& g) {
    long sum = 0;
    for (int a = 0; a < 4; ++a) {
        int dx = AX[a][0], dy = AX[a][1];
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                int c = g.at(x, y);
                if (c == EMPTY || g.at(x - dx, y - dy) == c) continue;
                int ex = x, ey = y, len = 1;
                while (g.at(ex + dx, ey + dy) == c) { ex += dx; ey += dy; ++len; }
                int open = (g.at(x - dx, y - dy) == EMPTY) + (g.at(ex + dx, ey + dy) == EMPTY);
                long v = runValue(len, open);
                sum += (c == BLACK) ? v : -v;
            }
    }
    return sum;
}

int main() {
    printf("========== T1: horizontal capture  B W W B  (the one StdGomoku6 failed) ==========\n");
    {
        Goban g;
        g.set(8, 9, BLACK);
        g.set(9, 9, WHITE);
        g.set(10, 9, WHITE);
        Undo u;
        bool ok = g.play(11, 9, BLACK, u); // flanks the W pair
        check("move accepted", ok);
        check("W(9,9) removed", g.at(9, 9) == EMPTY);
        check("W(10,9) removed", g.at(10, 9) == EMPTY);
        check("black captures == 1 pair", g.captures[BLACK] == 1);
        g.undo(u);
        check("undo restores W(9,9)", g.at(9, 9) == WHITE);
        check("undo restores W(10,9)", g.at(10, 9) == WHITE);
        check("undo restores empty (11,9)", g.at(11, 9) == EMPTY);
        check("undo restores capture count", g.captures[BLACK] == 0);
    }

    printf("\n========== T2: moving INTO a capture is legal AND safe ==========\n");
    {
        Goban g;                       // B(8) W(9) . B(11): W plays the middle
        g.set(8, 9, BLACK);
        g.set(9, 9, WHITE);
        g.set(11, 9, BLACK);
        check("move (10,9) is legal for W", g.isLegal(10, 9, WHITE));
        Undo u;
        g.play(10, 9, WHITE, u);
        check("W(9,9) survives (not captured)", g.at(9, 9) == WHITE);
        check("W(10,9) survives (not captured)", g.at(10, 9) == WHITE);
        check("no capture credited to black", g.captures[BLACK] == 0);
    }

    printf("\n========== T3: five-or-more wins at exactly 5 (StdGomoku6 needed 6) ==========\n");
    {
        Goban g;                       // open five B(7..11,9), nothing to break it
        g.set(7, 9, BLACK); g.set(8, 9, BLACK); g.set(9, 9, BLACK); g.set(10, 9, BLACK);
        Undo u;
        bool ok = g.play(11, 9, BLACK, u);
        check("5th stone accepted", ok);
        check("hasFive true", g.hasFive(11, 9, BLACK));
        check("isFiveWin true at 5 stones", g.isFiveWin(11, 9, BLACK));
    }
    {
        Goban g;                       // only four -> not a win
        g.set(7, 9, BLACK); g.set(8, 9, BLACK); g.set(9, 9, BLACK);
        Undo u;
        g.play(10, 9, BLACK, u);
        check("four in a row is NOT a win", !g.isFiveWin(10, 9, BLACK));
    }

    printf("\n========== T4: double-three is forbidden, blocked variant is legal ==========\n");
    {
        Goban g;                       // cross: (9,9) completes a horizontal AND a vertical open three
        g.set(10, 9, BLACK); g.set(11, 9, BLACK);
        g.set(9, 10, BLACK); g.set(9, 11, BLACK);
        check("center (9,9) is a double-three -> illegal", !g.isLegal(9, 9, BLACK));
    }
    {
        Goban g;                       // same, but a W blocker at (12,9) kills the horizontal three
        g.set(10, 9, BLACK); g.set(11, 9, BLACK); g.set(12, 9, WHITE);
        g.set(9, 10, BLACK); g.set(9, 11, BLACK);
        check("with blocker, center (9,9) is legal", g.isLegal(9, 9, BLACK));
    }

    printf("\n========== T5: a double-three that ALSO captures is allowed ==========\n");
    {
        // (9,9) completes a vertical free-three AND a diagonal free-three.
        // Version A: no capture -> illegal (double-three).
        Goban a;
        a.set(9, 10, BLACK); a.set(9, 11, BLACK);   // vertical three via (9,9)
        a.set(10, 10, BLACK); a.set(11, 11, BLACK); // diagonal three via (9,9)
        check("without capture, (9,9) is a double-three -> illegal", !a.isLegal(9, 9, BLACK));

        // Version B: same two threes, but (9,9) also captures a white pair on the row.
        Goban b;
        b.set(9, 10, BLACK); b.set(9, 11, BLACK);
        b.set(10, 10, BLACK); b.set(11, 11, BLACK);
        b.set(10, 9, WHITE); b.set(11, 9, WHITE); b.set(12, 9, BLACK); // B(9,9) W W B -> capture
        check("with capture, (9,9) is legal (double-three exception)", b.isLegal(9, 9, BLACK));
        Undo u;
        b.play(9, 9, BLACK, u);
        check("the white pair was captured", b.at(10, 9) == EMPTY && b.at(11, 9) == EMPTY);
    }

    printf("\n========== T6: endgame capture — a breakable five is NOT a win ==========\n");
    {
        // B makes five on row 9 (cols 5..9). The (5,9)-(5,10) pair is flanked by
        // W(5,8) with (5,11) empty, so White can play (5,11) to capture and break it.
        Goban g;
        g.set(6, 9, BLACK); g.set(7, 9, BLACK); g.set(8, 9, BLACK); g.set(9, 9, BLACK);
        g.set(5, 10, BLACK);
        g.set(5, 8, WHITE);      // top flanker; (5,11) left empty
        Undo u;
        g.play(5, 9, BLACK, u);  // completes the five
        check("engine sees a five", g.hasFive(5, 9, BLACK));
        check("five is breakable -> NOT a win yet", !g.isFiveWin(5, 9, BLACK));
        // Now block the break by filling (5,11) with black beforehand:
        Goban g2;
        g2.set(6, 9, BLACK); g2.set(7, 9, BLACK); g2.set(8, 9, BLACK); g2.set(9, 9, BLACK);
        g2.set(5, 10, BLACK);
        g2.set(5, 8, WHITE); g2.set(5, 11, BLACK); // capture slot occupied -> unbreakable here
        Undo u2;
        g2.play(5, 9, BLACK, u2);
        check("unbreakable five IS a win", g2.isFiveWin(5, 9, BLACK));
    }

    printf("\n========== T7: capturing 5 pairs (10 stones) wins ==========\n");
    {
        Goban g;
        // Five independent horizontal captures on rows 0..4: B . W W . B, B plays right.
        for (int r = 0; r < 5; ++r) {
            g.set(0, r, BLACK);
            g.set(1, r, WHITE);
            g.set(2, r, WHITE);
            Undo u;
            g.play(3, r, BLACK, u);
        }
        check("black captured 5 pairs", g.captures[BLACK] == 5);
        check("isCaptureWin true", g.isCaptureWin(BLACK));
    }

    printf("\n========== T8: basic robustness ==========\n");
    {
        Goban g;
        Undo u;
        check("occupied square rejected", (g.play(9, 9, BLACK, u), !g.play(9, 9, WHITE, u)));
        check("off-board rejected", !g.play(19, 9, BLACK, u));
        check("off-board rejected 2", !g.play(-1, 0, BLACK, u));
    }

    printf("\n========== T9: one move capturing TWO pairs at once ==========\n");
    {
        // B(9,9) flanks a white pair to the right AND a white pair below in a single move.
        Goban g;
        g.set(10, 9, WHITE); g.set(11, 9, WHITE); g.set(12, 9, BLACK);   // right pair
        g.set(9, 10, WHITE); g.set(9, 11, WHITE); g.set(9, 12, BLACK);   // down pair
        Undo u;
        g.play(9, 9, BLACK, u);
        check("both pairs captured (2 pairs)", g.captures[BLACK] == 2);
        check("all four white stones removed",
              g.at(10, 9) == EMPTY && g.at(11, 9) == EMPTY && g.at(9, 10) == EMPTY && g.at(9, 11) == EMPTY);
        g.undo(u);
        check("undo restores all four stones",
              g.at(10, 9) == WHITE && g.at(11, 9) == WHITE && g.at(9, 10) == WHITE && g.at(9, 11) == WHITE);
        check("undo restores capture count", g.captures[BLACK] == 0);
    }

    printf("\n========== T10: incremental alignment score == full scan (random play/undo) ==========\n");
    {
        Goban g;
        unsigned seed = 2463534242u; // xorshift32
        auto rnd = [&]() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; };
        std::vector<Undo> stack;
        int player = BLACK;
        bool ok = true;
        for (int i = 0; i < 6000 && ok; ++i) {
            if (stack.empty() || rnd() % 3 != 0) { // usually play, sometimes undo
                Undo u;
                if (g.play(rnd() % N, rnd() % N, player, u)) {
                    stack.push_back(u);
                    player = other(player);
                    if (g.alignmentScore() != fullAlign(g)) ok = false;
                }
            } else {
                g.undo(stack.back());
                stack.pop_back();
                player = other(player);
                if (g.alignmentScore() != fullAlign(g)) ok = false;
            }
        }
        check("incremental score == full scan through ~thousands of moves (incl. captures)", ok);
        while (!stack.empty()) { g.undo(stack.back()); stack.pop_back(); }
        check("alignment score returns to 0 after full unwind", g.alignmentScore() == 0);
    }

    printf("\n================= %d passed, %d failed =================\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
