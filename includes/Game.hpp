#pragma once

#include "Goban.hpp"
#include "Engine.hpp"
#include <string>
#include <vector>

// Game controller: owns the board + AI, tracks turns/captures/win state, and
// exposes the operations the UI needs (human move, AI move, move suggestion).
// Rendering-agnostic so the same logic backs the GUI and the headless self-test.
namespace gk {

enum PType { P_HUMAN, P_AI };
enum GState { G_PLAYING, G_BLACK_WON, G_WHITE_WON, G_DRAW };

struct MoveRec { int x, y, player, captured; double ms; int depth; };

class Game {
public:
    Goban board;
    Engine engine;
    int toMove = BLACK;
    PType type[3] = {P_HUMAN, P_HUMAN, P_HUMAN}; // indexed by colour
    GState state = G_PLAYING;
    std::string winReason;

    int lastX = -1, lastY = -1;       // last move played (for highlight)
    int suggestX = -1, suggestY = -1; // last computed suggestion
    double lastAiMs = 0.0;            // AI think-time for the timer display
    int lastAiDepth = 0;
    long lastAiNodes = 0;
    double aiTotalMs = 0.0;           // running total of AI move times
    int aiMoves = 0;                  // number of AI moves played
    SearchResult lastSearch;          // most recent AI/suggest search (for the debug view)
    // The AI's expected line FROM THE CURRENT POSITION (item 0 = the next move to play),
    // so the debug view's "predicted line" never redraws a move that is already on the board.
    std::vector<std::pair<int, int>> predicted;
    std::vector<MoveRec> history;

    double aiAvgMs() const { return aiMoves ? aiTotalMs / aiMoves : 0.0; }

    Game() { engine.timeLimitMs = 495.0; engine.maxDepth = 20; } // 495ms: stay safely under 500

    void reset();
    void setModes(PType black, PType white);

    bool humanPlay(int x, int y); // apply a human move if legal; false otherwise
    void aiPlay();                // search + apply the AI's move for the side to move
    void suggest();               // compute a suggested move (does not apply it)

    bool isAiTurn() const { return state == G_PLAYING && type[toMove] == P_AI; }
    bool isHumanTurn() const { return state == G_PLAYING && type[toMove] == P_HUMAN; }
    bool isHotseat() const { return type[BLACK] == P_HUMAN && type[WHITE] == P_HUMAN; }
    bool over() const { return state != G_PLAYING; }

private:
    bool pendingActive = false; // a breakable five is awaiting the opponent's reply
    int pendingPlayer = 0;
    void commit(int x, int y, int player, const Undo& u, double ms, int depth, long nodes);
    bool anyLegalMove(int player); // does `player` have any legal move left?
};

} // namespace gk
