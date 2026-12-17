#pragma once

#include <array>
#include <cstdint>
#include <vector>

// Core board + rules for Gomoku (Pente-style captures, 19x19).
// Designed for make/undo: play() mutates the board and records an Undo token;
// undo() restores it exactly. No per-node copying — this is what lets the
// search go deep. Cells use EMPTY=0 so a default-constructed board is empty.
namespace gk {

enum { EMPTY = 0, BLACK = 1, WHITE = 2 };
constexpr int N = 19;
constexpr int AREA = N * N;
constexpr int WIN_SCORE = 100000000; // value of a five-or-more; the heuristic stays below this

inline int other(int p) { return p == BLACK ? WHITE : BLACK; }

// The 4 line axes (both signs give the 8 rays used for captures).
constexpr int AX[4][2] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}};

// Alignment weight of a run of `len` same-colour stones with `open` empty ends (0-2).
int runValue(int len, int open);

struct Undo {
    int pos = -1;         // where the stone was placed
    int player = 0;       // who played it
    int captured[16];     // positions of stones removed by this move (always in pairs)
    int nCaptured = 0;    // number of stones captured (2 x pairs)
    bool ok = false;      // false => the move was illegal / nothing changed
};

class Goban {
public:
    std::array<int8_t, AREA> cells{};        // EMPTY by default
    std::array<int, 3> captures{{0, 0, 0}};  // captures[p] = pairs captured BY player p

    static bool inb(int x, int y) { return x >= 0 && x < N && y >= 0 && y < N; }
    int at(int x, int y) const { return inb(x, y) ? cells[y * N + x] : -1; } // -1 = off board

    // Raw placement with no rule checks — for setting up positions/tests only.
    void set(int x, int y, int c) { cells[y * N + x] = (int8_t)c; }

    // Play a move. Returns false and changes nothing if the move is illegal
    // (off board, occupied, or an uncaptured double-three). Fills `u` for undo.
    bool play(int x, int y, int player, Undo& u);
    void undo(const Undo& u);

    // Would this move be legal (occupancy + double-three rule)?
    bool isLegal(int x, int y, int player);

    // Would a stone by `player` on this empty cell capture at least one pair?
    bool wouldCapture(int x, int y, int player) const;

    // Number of free-three alignments created by a stone already placed at (x,y).
    int countFreeThrees(int x, int y, int player);

    // Win checks, to be called right after a move by `player` at (x,y).
    bool isCaptureWin(int player) const { return captures[player] >= 5; }
    bool isFiveWin(int x, int y, int player) const;

    // Is there a run of >=5 for `player` through (x,y)?
    bool hasFive(int x, int y, int player) const;
    // Is there any run of >=5 for `player` anywhere on the board?
    bool hasFiveAnywhere(int player) const;

private:
    bool makesOpenFour(int x, int y, int player, int dx, int dy, int k) const;
    bool freeThreeOnAxis(int x, int y, int player, int dx, int dy);
    void gatherFive(int x, int y, int player, std::vector<int>& out) const;
    bool fiveIsBreakable(int x, int y, int player) const;
    bool stoneInCapturablePair(int pos, int victim, int opp) const;
};

} // namespace gk
