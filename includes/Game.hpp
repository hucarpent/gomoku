#pragma once

#include "Goban.hpp"
#include "Engine.hpp"
#include <cmath>
#include <future>
#include <string>
#include <vector>

// Game controller: owns the board + AI, tracks turns/captures/win state, and
// exposes the operations the UI needs (human move, AI move, move suggestion).
// Rendering-agnostic so the same logic backs the GUI and the headless self-test.
namespace gk {

enum PType { P_HUMAN, P_AI };
enum GState { G_PLAYING, G_BLACK_WON, G_WHITE_WON, G_DRAW };
// AI strength: Hard always plays the search's best move; weaker levels sometimes
// take a lower-ranked candidate (which the move grader then flags).
enum Difficulty { D_EASY, D_MEDIUM, D_HARD };

// Chess.com-style move grade: how the played move compares to the engine's best
// at that position. Ordered by severity so the UI can flag "R_INACCURACY and worse".
enum MoveRating { R_UNRATED = 0, R_BEST, R_EXCELLENT, R_GOOD, R_INACCURACY, R_MISTAKE, R_BLUNDER, R_MISSED_WIN };

struct MoveRec {
    int x, y, player, captured; double ms; int depth; long nodes;
    int loss = 0;                     // eval points lost vs the best move (0 = optimal)
    MoveRating rating = R_UNRATED;
    double accuracy = -1.0;           // per-move accuracy 0..100; <0 = ungraded (kept out of averages)
    bool assisted = false;            // a human move played with a suggestion revealed (help was on screen)
    double clkLeft[3] = {0, 0, 0};    // remaining clock (ms) per colour AFTER this move -- so reviewing replays it
    int hintLeft[3] = {-1, -1, -1};   // remaining suggestions per colour AFTER this move -- likewise
};

// Win-probability model (chess.com / Lichess style), shared by move grading and
// the accuracy metric. winPct squashes an engine score (the mover's view) to a
// 0..100 win chance; K sets how many eval points read as "clearly winning" and is
// the main tuning knob. Grades and accuracy then key off the DROP in win% a move
// causes, which is bounded (a blunder can't lose more than 100 points) and
// context-aware (giving up ground when already lost barely moves the needle).
inline double winPct(int score) {
    constexpr double K = 30000.0;
    return 50.0 + 50.0 * std::tanh((double)score / K);
}
// Per-move accuracy 0..100 from the win% a move surrendered (Lichess's curve).
inline double moveAccuracy(double winDrop) {
    double a = 103.1668 * std::exp(-0.04354 * winDrop) - 3.1669;
    return a < 0.0 ? 0.0 : (a > 100.0 ? 100.0 : a);
}

class Game {
public:
    Goban board;
    Engine engine;
    int toMove = BLACK;
    PType type[3] = {P_HUMAN, P_HUMAN, P_HUMAN};       // indexed by colour
    Difficulty aiDiff[3] = {D_HARD, D_HARD, D_HARD};   // per colour; used only when type==P_AI

    // Optional per-colour handicaps (set from the menu, applied at reset):
    int suggestCap[3] = {-1, -1, -1};  // hints a colour may reveal per game (-1 = unlimited, 0 = none, 3 = three)
    double clockMs[3] = {0, 0, 0};     // whole-game time bank (ms) draining on this colour's turn; 0 = no clock
    int hintsLeft[3] = {-1, -1, -1};   // running: hints remaining this game (mirrors suggestCap at reset)
    double timeLeftMs[3] = {0, 0, 0};  // running: time remaining this game (mirrors clockMs at reset)
    GState state = G_PLAYING;
    std::string winReason;

    int lastX = -1, lastY = -1;       // last move played (for highlight)
    int suggestX = -1, suggestY = -1; // last computed suggestion
    double lastAiMs = 0.0;            // AI think-time for the timer display
    int lastAiDepth = 0;
    long lastAiNodes = 0;
    double aiTotalMs = 0.0;           // running total of AI move times
    int aiMoves = 0;                  // number of AI moves played
    SearchResult lastSearch;            // most recent search of any kind (AI move, suggest, grading)
    std::vector<SearchResult> searches;    // per move: the FULL-DEPTH grading/analysis search (every graded move)
    std::vector<SearchResult> ownSearches; // per move: an AI's OWN move-selection search (its reasoning); empty for human moves
    // The AI's expected line FROM THE CURRENT POSITION (item 0 = the next move to play),
    // so the debug view's "predicted line" never redraws a move that is already on the board.
    std::vector<std::pair<int, int>> predicted;
    std::vector<MoveRec> history;

    // Replay: snapshots[k] is the board after k moves (snapshots[0] = empty start),
    // so any past position can be shown without re-simulating. viewPly selects which
    // ply is on screen; viewPly == history.size() means we are at the live position.
    std::vector<Goban> snapshots = std::vector<Goban>(1);
    int viewPly = 0;

    double aiAvgMs() const { return aiMoves ? aiTotalMs / aiMoves : 0.0; }

    // ---- replay navigation (view only; never mutates the game) ----
    // Two distinct "at the end" states: LIVE is the current turn with NO move selected
    // (nothing highlighted, no reasoning); stepping back from it SELECTS the last move.
    // Both display the latest board, so they share viewPly == history.size() and are told
    // apart only by live_.
    bool isLive() const { return live_; }
    bool moveSelected() const { return !live_ && viewPly > 0; } // a specific played move is on screen
    const Goban& viewBoard() const { return snapshots[viewPly]; }
    // The strip's per-player values. While a human is actually PLAYING (a live human game) the strip is a
    // live dashboard -- captures, clock and budget stay CURRENT even as you review, since a real player
    // needs their ticking clock. Otherwise -- spectating AI-vs-AI, or post-game -- reviewing a move REPLAYS
    // its values to match the board (reviewingFrozen()); a spectator has no live HUD to preserve.
    bool reviewingFrozen() const { return moveSelected() && (over() || isAiVsAi()); }
    int capturesAt(int color) const { return reviewingFrozen() ? viewBoard().captures[color] : board.captures[color]; }
    double clockAt(int color) const { return reviewingFrozen() ? history[viewPly - 1].clkLeft[color] : timeLeftMs[color]; }
    int hintsAt(int color) const { return reviewingFrozen() ? history[viewPly - 1].hintLeft[color] : hintsLeft[color]; }
    void goFirst() { if (!history.empty()) { viewPly = 1; live_ = false; } } // the first MOVE, not the empty board
    void goBack() { if (live_) { if (!history.empty()) live_ = false; } else if (viewPly > 1) --viewPly; } // stop at move 1
    void goNext() { if (!live_) { if (viewPly < (int)history.size()) ++viewPly; else if (!over()) live_ = true; } }
    void goLive() { viewPly = (int)history.size(); live_ = !over(); } // a finished game has no live turn -> its last move
    void goTo(int ply) { viewPly = ply < 0 ? 0 : ply > (int)history.size() ? (int)history.size() : ply; live_ = false; }

    Game() { engine.maxDepth = 10; } // fixed-depth search; difficulty sets the depth (2/6/10)

    void reset();
    void setModes(PType black, PType white);

    bool humanPlay(int x, int y, double ms = 0.0); // apply a human move if legal; ms = think time
    void aiPlay();                // search + apply the AI's move synchronously (headless self-test)
    void tickAi();                // non-blocking: run the AI search on a worker, apply when ready (GUI)
    void suggest();               // compute a suggested move (does not apply it)
    void useSuggestion() {        // button/S: reveal the hint once this turn (one-shot, no hide/toggle)
        if (!canSuggest()) return;
        suggest();
        if (suggestX >= 0) { suggestedThisTurn_ = true; if (hintsLeft[toMove] > 0) --hintsLeft[toMove]; }
    }
    void tickClock(double dtMs);  // drain the side-to-move's clock; running out loses the game on time
    // The Suggestion button is live only on the human's live turn, when they haven't already spent
    // their one hint this turn, and while the per-game cap isn't exhausted.
    bool canSuggest() const { return isHumanTurn() && isLive() && !suggestedThisTurn_ && hintsLeft[toMove] != 0; }
    int hintsRemaining() const { return hintsLeft[toMove]; } // hints the mover has left (-1 = unlimited)
    void gradePending();          // grade the last human move (deferred so its stone shows first)
    bool gradingPending() const { return gradePending_; }

    bool isAiTurn() const { return state == G_PLAYING && type[toMove] == P_AI; }
    bool isHumanTurn() const { return state == G_PLAYING && type[toMove] == P_HUMAN; }
    bool isHotseat() const { return type[BLACK] == P_HUMAN && type[WHITE] == P_HUMAN; }
    bool isAiVsAi() const { return type[BLACK] == P_AI && type[WHITE] == P_AI; }
    bool over() const { return state != G_PLAYING; }
    // The live-turn HUD (band highlight + "to move"/"computing"): shown while a human plays (always, even
    // reviewing) or while spectating AI-vs-AI AT the live edge -- never once reviewing a spectated game.
    bool liveTurnShown() const { return !over() && (!isAiVsAi() || isLive()); }

    // Analysis -- move grades AND the reasoning view -- is a POST-GAME thing in a human game: showing
    // it live would be an unfair peek at the engine (a grade tells you a move was bad; the reasoning
    // shows its whole plan), defeating the capped Suggestions. In AI-vs-AI there's no human, so it's
    // shown live (spectating).
    bool analysisShown() const { return over() || isAiVsAi(); }
    // Does the move currently on screen carry a search we can inspect in the Reasoning panel? A move
    // must be selected, analysis must be allowed (post-game or AI-vs-AI), and that move must carry a
    // search: AI moves store their own; human moves store the full-depth grading search.
    bool viewingReasoning() const {
        return analysisShown() && moveSelected() && viewPly <= (int)searches.size() && searches[viewPly - 1].depthReached > 0;
    }

private:
    bool live_ = true;          // at the current turn with no move selected (vs a specific ply selected for review)
    bool pendingActive = false; // a breakable five is awaiting the opponent's reply
    int pendingPlayer = 0;
    bool gradePending_ = false; // a human move is placed but not yet graded (graded next frame)
    bool suggestedThisTurn_ = false; // the side to move has already used its one hint this turn
    bool pendingHint_ = false;  // that pending move was the accepted suggestion
    bool pendingSuggest_ = false; // a Suggest of the pre-move position is in lastSearch: grade from it, don't re-search
    unsigned rng_ = 0x2545F491u; // xorshift state for weak-difficulty move choice (Hard never uses it)
    int rand_(int n);            // uniform int in [0, n)
    int weightedPick(const std::vector<std::pair<int, int>>& cands, double temp); // score-weighted choice
    void commit(int x, int y, int player, const Undo& u, double ms, int depth, long nodes);
    bool anyLegalMove(int player); // does `player` have any legal move left?
    // Grade history.back() from a search of the position it was played in: bestScore
    // is the top move's value, playedScore the value the search gave the move played.
    void gradeLastMove(int bestScore, int playedScore, bool playedFound);
    void aiApply(const SearchResult& r); // apply a finished AI search (shared by aiPlay and tickAi)

    std::future<SearchResult> aiFuture_; // in-flight background AI search (GUI path); empty when none
    bool aiSearching_ = false;           // a background AI search is running
    int aiKickPly_ = 0;                  // history size when it started, to drop a result the game outran
};

} // namespace gk
