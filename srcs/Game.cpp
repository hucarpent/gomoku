#include "Game.hpp"

namespace gk {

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
    pendingActive = false;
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
    if (type[player] == P_AI) {
        lastAiMs = ms; lastAiDepth = depth; lastAiNodes = nodes;
        aiTotalMs += ms; ++aiMoves;
    }
    history.push_back({x, y, player, u.nCaptured, ms, depth});
    int opp = other(player);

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

    if (board.isCaptureWin(player)) {
        state = player == BLACK ? G_BLACK_WON : G_WHITE_WON;
        winReason = "ten stones captured";
        return;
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

bool Game::humanPlay(int x, int y) {
    if (!isHumanTurn()) return false;
    Undo u;
    if (!board.play(x, y, toMove, u)) return false; // occupied or double-three
    commit(x, y, toMove, u, 0.0, 0, 0);
    predicted.clear(); // a human move makes the previous prediction stale
    return true;
}

void Game::aiPlay() {
    if (!isAiTurn()) return;
    int player = toMove;
    SearchResult r;
    try { r = engine.search(board, player); }
    catch (...) { r = SearchResult{}; } // e.g. out of memory -> fall back to a simple legal move
    lastSearch = r;
    Undo u;
    if (r.x >= 0 && board.play(r.x, r.y, player, u)) {
        commit(r.x, r.y, player, u, r.ms, r.depthReached, r.nodes);
        // The AI just played r.pv[0]; the rest is the expected line from here.
        predicted.assign(r.pv.size() > 1 ? r.pv.begin() + 1 : r.pv.end(), r.pv.end());
        return;
    }
    predicted.clear();
    // Safety net: if the search returned no usable move, take any legal one.
    for (int p = 0; p < AREA; ++p) {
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
    if (state != G_PLAYING) return;
    if (!isHotseat()) return; // move suggestion is a hotseat (human vs human) aid only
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
