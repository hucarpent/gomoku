#include "Game.hpp"
#include <cstdio>

using namespace gk;

static int g_pass = 0, g_fail = 0;
static void check(const char* name, bool cond) {
    printf("  [%s] %s\n", cond ? "PASS" : "FAIL", name);
    if (cond) ++g_pass; else ++g_fail;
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

    printf("\n========== T10: an open four is not a free-three ==========\n");
    {
        // (9,9) makes an open four on the row and ONE free-three on the column: legal.
        Goban g;
        g.set(6, 9, BLACK); g.set(7, 9, BLACK); g.set(8, 9, BLACK);
        g.set(9, 10, BLACK); g.set(9, 11, BLACK);
        check("open four + one free-three is legal", g.isLegal(9, 9, BLACK));
        // A split three (X X _ X) still counts as a free-three.
        Goban s;
        s.set(6, 9, BLACK); s.set(7, 9, BLACK);
        s.set(9, 10, BLACK); s.set(9, 11, BLACK);
        check("split three + free-three is a double-three -> illegal", !s.isLegal(9, 9, BLACK));
    }

    printf("\n========== T11: a capture that leaves five standing doesn't break the line ==========\n");
    {
        // Six in a row, cols 4..9. White can only capture the end stone (4,9), and five remain.
        Goban g;
        for (int x : {4, 5, 7, 8, 9}) g.set(x, 9, BLACK);
        g.set(4, 10, BLACK); g.set(4, 8, WHITE);
        Undo u;
        g.play(6, 9, BLACK, u);
        check("six with only its end capturable wins at once", g.isFiveWin(6, 9, BLACK));
    }

    printf("\n========== T12: what the reply to a breakable five decides ==========\n");
    {
        // Black makes a five that White can break at (5,11). Far away, (4,2)-(5,2) is capturable at (6,2).
        auto pending = [](Game& g, int whitePairs) {
            g.setModes(P_HUMAN, P_HUMAN);
            for (int x = 6; x <= 9; ++x) g.board.set(x, 9, BLACK);
            g.board.set(5, 10, BLACK); g.board.set(5, 8, WHITE);
            g.board.set(4, 2, BLACK); g.board.set(5, 2, BLACK); g.board.set(3, 2, WHITE);
            g.board.captures[WHITE] = whitePairs;
            g.humanPlay(5, 9);
        };
        Game a; pending(a, 0);
        check("the game goes on while the five can be broken", !a.over());
        a.humanPlay(5, 11);
        check("breaking the five keeps the game going", !a.over());
        Game b; pending(b, 0);
        b.humanPlay(6, 2);
        check("a capture elsewhere doesn't save the game", b.state == G_BLACK_WON);
        Game c; pending(c, 4);
        c.humanPlay(6, 2);
        check("a FIFTH pair captured elsewhere wins the game", c.state == G_WHITE_WON);
    }

    printf("\n================= %d passed, %d failed =================\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
