#include "Game.hpp"

#include <algorithm>
#include <chrono>

namespace gk {

// Score the engine gave a specific root move, or found=false if it wasn't scored
// (e.g. a move so poor it wasn't a search candidate, or a beta cutoff skipped it).
static int rootScoreOf(const std::vector<std::pair<int, int>>& roots, int px, int py, bool& found) {
    int pos = py * N + px;
    for (const auto& pr : roots)
        if (pr.first == pos) { found = true; return pr.second; }
    found = false;
    return 0;
}

// Win% drop (points of winning chance given up vs the best move) -> grade, for a
// move that is NOT the engine's top choice (that one is graded R_BEST directly), so the
// mildest grade here is Excellent -- a move a hair off best. Win% given up; easy to retune.
static MoveRating classifyDrop(double drop) {
    if (drop < 2.0) return R_EXCELLENT;
    if (drop < 5.0) return R_GOOD;
    if (drop < 10.0) return R_INACCURACY;
    if (drop < 20.0) return R_MISTAKE;
    return R_BLUNDER;
}

void Game::gradeLastMove(int bestScore, int playedScore, bool playedFound) {
    if (history.empty()) return;
    MoveRec& m = history.back();
    const int WIN = WIN_SCORE - 1000;
    if (!playedFound) {
        // Couldn't score the played move (e.g. far from every stone): a forced win
        // there makes it a missed win, otherwise leave it Neutral and out of averages.
        m.rating = bestScore >= WIN ? R_MISSED_WIN : R_UNRATED;
        m.loss = 0;
        m.accuracy = -1.0;
        return;
    }
    double drop = winPct(bestScore) - winPct(playedScore);
    if (drop < 0.0) drop = 0.0; // a shallow read can score the played move above "best"
    m.loss = bestScore - playedScore;
    if (m.loss < 0) m.loss = 0;
    m.accuracy = moveAccuracy(drop);
    // Reserve Best for actually playing the engine's own top move (or a tie for it):
    // an "off" move that merely doesn't lose is Good, not Best. A declined forced win
    // is flagged as such regardless of its (already large) drop.
    if (bestScore >= WIN && playedScore < WIN) m.rating = R_MISSED_WIN;
    else if (playedScore >= bestScore) m.rating = R_BEST;
    else m.rating = classifyDrop(drop);
}

void Game::reset() {
    board = Goban();
    toMove = BLACK;
    state = G_PLAYING;
    winReason.clear();
    lastX = lastY = suggestX = suggestY = -1;
    lastAiMs = 0.0;
    lastAiDepth = 0;
    lastAiNodes = 0;
    aiTotalMs = 0.0;
    aiMoves = 0;
    history.clear();
    predicted.clear();
    searches.clear();
    ownSearches.clear();
    lastSearch = SearchResult{}; // no stale reasoning from a previous game
    snapshots.assign(1, Goban()); // snapshots[0] = the empty starting position
    viewPly = 0;
    live_ = true;
    pendingActive = false;
    gradePending_ = false;
    suggestedThisTurn_ = false;
    for (int c : {BLACK, WHITE}) { hintsLeft[c] = suggestCap[c]; timeLeftMs[c] = clockMs[c]; } // arm the handicaps
}

// Drain the side-to-move's clock by this frame's elapsed time; running out loses on time
// (the opponent wins). No-op when that side has no clock, or the game isn't in progress.
void Game::tickClock(double dtMs) {
    if (state != G_PLAYING) return;
    int p = toMove;
    if (clockMs[p] <= 0.0) return; // this side has no clock set
    timeLeftMs[p] -= dtMs;
    if (timeLeftMs[p] <= 0.0) {
        timeLeftMs[p] = 0.0;
        state = (p == BLACK) ? G_WHITE_WON : G_BLACK_WON;
        winReason = "out of time";
    }
}

void Game::setModes(PType black, PType white) {
    type[BLACK] = black;
    type[WHITE] = white;
}

// Record a move that has ALREADY been played on the board, then resolve win state.
void Game::commit(int x, int y, int player, const Undo& u, double ms, int depth, long nodes) {
    lastX = x;
    lastY = y;
    suggestX = suggestY = -1;
    suggestedThisTurn_ = false; // a new turn begins: the next mover gets a fresh hint
    if (type[player] == P_AI) {
        lastAiMs = ms; lastAiDepth = depth; lastAiNodes = nodes;
        aiTotalMs += ms; ++aiMoves;
    }
    history.push_back({x, y, player, u.nCaptured, ms, depth, nodes});
    for (int c : {BLACK, WHITE}) { history.back().clkLeft[c] = timeLeftMs[c]; history.back().hintLeft[c] = hintsLeft[c]; } // snapshot for replay
    snapshots.push_back(board);    // board already reflects this move (played before commit)
    searches.push_back(SearchResult{});    // parallel to history: the full-depth grading/analysis search
    ownSearches.push_back(SearchResult{}); // parallel to history: an AI's own move-selection search (empty for humans)
    if (live_) viewPly = (int)history.size(); // follow the tail only while live; a review in progress stays
                                              // put, so a background AI-vs-AI move never yanks you off the
                                              // move you're inspecting (live_ is left as-is)
    int opp = other(player);

    // Checked before the pending five below: a fifth captured pair wins even if it
    // leaves the opponent's five standing (subject, "Endgame Capture").
    if (board.isCaptureWin(player)) {
        state = player == BLACK ? G_BLACK_WON : G_WHITE_WON;
        winReason = "ten stones captured";
        return;
    }

    // The opponent had a breakable five pending; this move was their chance to break it.
    if (pendingActive && pendingPlayer == opp) {
        if (board.hasFiveAnywhere(opp)) { // not broken -> the five stands, opponent wins
            state = opp == BLACK ? G_BLACK_WON : G_WHITE_WON;
            winReason = "five (not broken by capture)";
            pendingActive = false;
            return;
        }
        pendingActive = false; // the five was broken; play continues
    }

    if (board.hasFive(x, y, player)) {
        if (board.isFiveWin(x, y, player)) { // unbreakable -> immediate win
            state = player == BLACK ? G_BLACK_WON : G_WHITE_WON;
            winReason = "five in a row";
            return;
        }
        pendingActive = true; // breakable: opponent gets exactly one chance to break it
        pendingPlayer = player;
    }
    toMove = opp;
    if (!anyLegalMove(toMove)) { // no move possible (e.g. only double-threes left) -> draw
        state = G_DRAW;
        winReason = "no legal moves left";
    }
}

bool Game::anyLegalMove(int player) {
    for (int p = 0; p < AREA; ++p)
        if (board.cells[p] == EMPTY && board.isLegal(p % N, p / N, player)) return true;
    return false;
}

bool Game::humanPlay(int x, int y, double ms) {
    if (!isHumanTurn()) return false;
    bool followedHint = (suggestX == x && suggestY == y); // played exactly what Suggest recommended
    bool hadSuggest = (suggestX >= 0); // a full-depth Suggest of THIS position is in lastSearch (capture before commit clears it)
    Undo u;
    if (!board.play(x, y, toMove, u)) return false; // occupied or double-three
    commit(x, y, toMove, u, ms, 0, 0); // ms = this move's think time (0 depth/nodes: no search)
    history.back().assisted = hadSuggest; // record that a suggestion was on screen for this move
    predicted.clear(); // a human move makes the previous prediction stale
    // Defer grading to gradePending(): the stone is on the board and gets drawn this
    // frame, so it appears instantly; the search-length grade runs on the next frame.
    gradePending_ = true;
    pendingHint_ = followedHint;
    pendingSuggest_ = hadSuggest;
    return true;
}

// Grade the last move against a full-depth search. Deferred (out of humanPlay / a weak
// AI move) so the stone is drawn first; called once per frame, it does its search-length
// work only when one is pending. Weak AIs choose shallowly but are graded at full depth.
void Game::gradePending() {
    if (!gradePending_) return;
    gradePending_ = false;
    if (history.empty()) return;
    if (pendingHint_) {
        // Took the engine's recommendation: grade against the deep suggestion search
        // still in lastSearch (its best move IS this move), so it lands on Best.
        if (!searches.empty()) searches.back() = lastSearch; // full-depth suggestion search = this move's analysis
        gradeLastMove(lastSearch.score, lastSearch.score, true);
        return;
    }
    const MoveRec& m = history.back();
    int mover = m.player, mx = m.x, my = m.y;
    if (pendingSuggest_) {
        // A full-depth Suggest of this exact position is still the engine's most recent
        // search, so its (untruncated) root scores already value the move played -- grade
        // from them instead of repeating an identical search, and the grade then matches the
        // ranking Suggest showed. Only a move Suggest never ranked falls through to a search.
        bool sfound;
        int sp = rootScoreOf(engine.lastRootScores(), mx, my, sfound);
        if (sfound) {
            if (!searches.empty()) searches.back() = lastSearch; // full-depth suggestion search = this move's analysis
            gradeLastMove(lastSearch.score, sp, true);
            return;
        }
    }
    // Otherwise a FULL-depth search of the position the player faced -- the same budget
    // the AI and the suggestion use, so every move is judged identically. The played
    // move is forced into the root so it is always scored (never falls through to Neutral).
    Goban pre = snapshots[history.size() - 1];
    SearchResult rr;
    // Grade at a FIXED depth 10 -- reproducible and hardware-independent, and independent of the live
    // move's difficulty depth (a weak AI's shallow move is still judged at full depth).
    int savedDepth = engine.maxDepth;
    engine.maxDepth = 10; // grade at a fixed depth 10 -- reproducible
    try { rr = engine.search(pre, mover, my * N + mx); }
    catch (...) { engine.maxDepth = savedDepth; return; }
    engine.maxDepth = savedDepth;
    bool found;
    int played = rootScoreOf(engine.lastRootScores(), mx, my, found);
    // The full-depth grading search is the move's analysis, shown for EVERY graded move (humans and weak
    // AIs alike). For a weak AI it replaces its own shallow move-selection search here; the panel notes
    // the AI's actual (shallower) depth separately, so its real effort isn't misrepresented as full depth.
    if (!searches.empty()) searches.back() = rr;
    gradeLastMove(rr.score, played, found);
}

int Game::rand_(int n) {
    if (n <= 1) return 0;
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; // xorshift32
    return (int)(rng_ % (unsigned)n);
}

// Score-weighted random pick among candidates (best first): weight = exp((score-best)/temp).
// Better moves are far likelier; a move rated much worse is almost never taken -- so the
// weak levels get variety without throwing the game away on a dice roll.
int Game::weightedPick(const std::vector<std::pair<int, int>>& cands, double temp) {
    if (cands.empty()) return 0;
    double best = cands[0].second, sum = 0.0;
    std::vector<double> wgt(cands.size());
    for (size_t i = 0; i < cands.size(); ++i) { wgt[i] = std::exp((cands[i].second - best) / temp); sum += wgt[i]; }
    double pick = (rand_(1000000) / 1000000.0) * sum;
    for (size_t i = 0; i < cands.size(); ++i) { pick -= wgt[i]; if (pick <= 0.0) return (int)i; }
    return 0;
}

// Difficulty = search depth: weaker levels look fewer plies ahead, so they genuinely miss
// deeper threats (and play faster). Hard uses the full time-limited search.
static int depthCap(const Engine&, Difficulty d) {
    // Fixed search depths: Easy 2 / Medium 6 / Hard 10. The depth is the ONLY limit -- no time abort. Most
    // moves land well under 0.5s; the hardest can reach ~0.6s, and that time is shown, not enforced.
    return d == D_EASY ? 2 : d == D_MEDIUM ? 6 : 10;
}

// Synchronous search + apply, on the calling thread. Used by the headless self-test; the
// GUI uses tickAi() so the window never freezes during the search.
void Game::aiPlay() {
    if (!isAiTurn()) return;
    int player = toMove;
    int savedDepth = engine.maxDepth;
    engine.maxDepth = depthCap(engine, aiDiff[player]);
    SearchResult r;
    try { r = engine.search(board, player); }
    catch (...) { r = SearchResult{}; } // e.g. out of memory -> fall back to a simple legal move
    engine.maxDepth = savedDepth;
    aiApply(r);
}

// Non-blocking AI move: run the search on a worker thread (its OWN engine + a copy of the
// board, so nothing is shared with the main thread), and apply the result on a later frame.
// One search in flight at a time; a result the game has already outrun is discarded.
void Game::tickAi() {
    if (aiSearching_) {
        if (aiFuture_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        aiSearching_ = false; // cleared first: get() rethrows if the search failed
        SearchResult r;
        try { r = aiFuture_.get(); }
        catch (...) { r = SearchResult{}; } // e.g. out of memory -> aiApply plays a simple legal move
        if ((isLive() || isAiVsAi()) && isAiTurn() && (int)history.size() == aiKickPly_) aiApply(r); // else: reset/new move -> drop it
        return;
    }
    // Reviewing history pauses the AI in a human game (don't move behind the player's back); but an
    // AI-vs-AI game is a spectacle -- it keeps playing while you scroll back through it.
    if ((!isLive() && !isAiVsAi()) || !isAiTurn()) return;
    int player = toMove, cap = depthCap(engine, aiDiff[player]);
    Goban snapshot = board;
    aiKickPly_ = (int)history.size();
    try {
        aiFuture_ = std::async(std::launch::async, [snapshot, player, cap]() mutable {
            Engine e; e.maxDepth = cap;
            return e.search(snapshot, player); // searches the copy; leaves the main engine/board untouched
        });
    } catch (...) { // no thread available -> search on this one instead of retrying every frame
        aiPlay();
        return;
    }
    aiSearching_ = true;
}

// Apply a finished AI search: pick the move (Hard = best; weaker = score-weighted among the
// shallow candidates), play it, store its reasoning, and grade it.
void Game::aiApply(const SearchResult& r) {
    int player = toMove;
    Difficulty diff = aiDiff[player];
    lastSearch = r;

    // Difficulty is depth alone now: every level plays the best move IT found -- weaker levels search
    // shallower, so their own best is genuinely weaker. No random sub-best pick; one uniform rule.
    // (weightedPick is kept, unused, so restoring per-level randomness is a one-line change here.)
    int px = r.x, py = r.y;
    bool playedBest = true;

    Undo u;
    if (px >= 0 && board.play(px, py, player, u)) {
        commit(px, py, player, u, r.ms, r.depthReached, r.nodes);
        searches.back() = r;    // the analysis; for a HARD AI this IS full depth. A weak AI's gradePending
        ownSearches.back() = r; // overwrites searches with the full-depth grade search, but keeps this own (shallow) one
        // The predicted line is the engine's own best continuation from its (possibly
        // shallow) search, so it only matches when the AI actually played its best move.
        if (playedBest) predicted.assign(r.pv.size() > 1 ? r.pv.begin() + 1 : r.pv.end(), r.pv.end());
        else predicted.clear();
        if (diff == D_HARD) {
            // Played the search's own best move -> Best. Score it from the result's own root
            // scores (self-contained, so this also works for a search run off the main thread).
            bool found;
            int played = rootScoreOf(r.rootScores, px, py, found);
            gradeLastMove(r.score, played, found);
        } else {
            // Move chosen from a SHALLOW search: grade it against a full-depth reference
            // (deferred, like human moves) so a missed threat reads as a real mistake.
            gradePending_ = true;
            pendingHint_ = false;
            pendingSuggest_ = false; // this search was shallow; the reference must be its own full search
        }
        return;
    }
    predicted.clear();
    // Safety net: the chosen move was somehow unplayable. Try the SEARCHED moves in rank order first, so
    // whatever lands is still one of the top 8 (the reasoning view stays honest); only if every ranked
    // move is illegal do we fall back to any legal cell at all.
    for (const auto& rs : r.rootScores) {
        Undo u2;
        if (board.cells[rs.first] == EMPTY && board.play(rs.first % N, rs.first / N, player, u2)) {
            commit(rs.first % N, rs.first / N, player, u2, r.ms, r.depthReached, r.nodes);
            searches.back() = r;
            ownSearches.back() = r;
            return;
        }
    }
    for (int p = 0; p < AREA; ++p) { // last resort: nothing the search ranked is legal
        if (board.cells[p] != EMPTY) continue;
        Undo u2;
        if (board.play(p % N, p / N, player, u2)) {
            commit(p % N, p / N, player, u2, r.ms, r.depthReached, r.nodes);
            return;
        }
    }
    state = G_DRAW; // the AI has no legal move at all
    winReason = "no legal moves left";
}

void Game::suggest() {
    if (!isHumanTurn()) return; // an opt-in hint for the human to move; no-op on the AI's turn
    if (!isLive()) return;      // and only for the current turn -- not while reviewing a past move
    try {
        SearchResult r = engine.search(board, toMove);
        lastSearch = r;
        suggestX = r.x;
        suggestY = r.y;
        lastAiMs = r.ms;
        lastAiDepth = r.depthReached;
        lastAiNodes = r.nodes;
        predicted = r.pv; // suggestion is not played yet: item 0 is the suggested move
    } catch (...) {
        suggestX = suggestY = -1;
        predicted.clear();
    }
}

} // namespace gk
