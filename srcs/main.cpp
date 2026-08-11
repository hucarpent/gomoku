#include "Gui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>

using namespace gk;

// Headless AI-vs-AI game, no window (./Gomoku test) — exercises engine + rules.
static int selfTest() {
    Game game;
    game.setModes(P_AI, P_AI);
    printf("Headless AI-vs-AI self-test (fixed depth per difficulty):\n");
    for (int i = 0; i < 60 && !game.over(); ++i) {
        game.aiPlay();
        const MoveRec& m = game.history.back();
        printf("  %2d. %s (%2d,%2d)  %.0f ms  depth %d  captured %d\n",
               i + 1, m.player == BLACK ? "B" : "W", m.x, m.y, m.ms, m.depth, m.captured);
    }
    printf("AI average move time: %.0f ms over %d moves\n", game.aiAvgMs(), game.aiMoves);
    if (game.over())
        printf("Result: %s (%s)\n",
               game.state == G_BLACK_WON ? "BLACK wins" : "WHITE wins", game.winReason.c_str());
    return 0;
}

enum AppState { MENU, PLAYING };

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "test") return selfTest();

    Gui gui;
    Game game;
    AppState app = MENU;
    bool debug = false;
    PType selBlack = P_HUMAN, selWhite = P_AI;
    Difficulty selBlackDiff = D_HARD, selWhiteDiff = D_HARD;
    int selHintCap = -1;       // hint handicap: -1 unlimited, 0 none, 3 three (human players)
    double selClockMs = 0.0;   // clock handicap: 0 off, 300000 (5m), 600000 (10m)

    sf::Clock turnClock;       // per-move think time (passed to humanPlay; reset each move)
    sf::Clock frameClock;      // real time between frames, to drain the game clock
    size_t seenMoves = 0;

    auto startGame = [&](PType b, PType w) {
        for (int c : {BLACK, WHITE}) {
            bool human = (c == BLACK ? b : w) == P_HUMAN;
            game.suggestCap[c] = human ? selHintCap : -1; // suggestions are a human-only aid (AIs don't use hints)
            game.clockMs[c]    = selClockMs;              // symmetric clock: BOTH sides are timed, like a real game
        }
        game.reset();                                     // arms hintsLeft / timeLeftMs from the caps above
        game.setModes(b, w);
        game.aiDiff[BLACK] = selBlackDiff;
        game.aiDiff[WHITE] = selWhiteDiff;
        app = PLAYING;
        turnClock.restart();  // start the first move's think clock fresh (not from menu time)
        seenMoves = 0;
    };

    // Move-list scrollbar drag state + a helper mapping a cursor Y to a scroll row.
    bool draggingScroll = false;
    float dragGrabDY = 0.f;
    float wheelAccum = 0.f; // accumulates wheel delta so a trackpad's tiny deltas scroll smoothly
    auto applyScroll = [&](float mouseY) {
        const SideHit& sh = gui.sideHit();
        int maxFirst = std::max(0, sh.totalRows - sh.rows);
        float span = sh.scrollTrack.size.y - sh.scrollThumb.size.y;
        if (maxFirst <= 0 || span <= 0.f) return;
        float rel = std::clamp((mouseY - dragGrabDY - sh.scrollTrack.position.y) / span, 0.f, 1.f);
        gui.setMoveScroll((int)std::lround(rel * (float)maxFirst));
    };

    while (gui.isOpen()) {
      try {
        Layout L = gui.layout();
        MenuLayout menu = gui.menuLayout();
        std::vector<Button> endBtns = gui.endButtons(L);

        double frameMs = frameClock.restart().asMilliseconds();
        if (app == PLAYING) game.gradePending(); // grade the last human move now its stone has been shown
        if (app == PLAYING) game.tickAi(); // non-blocking AI move: searches on a worker, applies when ready
        if (app == PLAYING) game.tickClock(std::min(frameMs, 200.0)); // drain the mover's clock (clamp lag spikes)

        while (const std::optional<sf::Event> ev = gui.window.pollEvent()) {
            if (ev->is<sf::Event::Closed>()) { gui.window.close(); continue; }

            if (const auto* kp = ev->getIf<sf::Event::KeyPressed>()) {
                using K = sf::Keyboard::Key;
                if (app == MENU) {
                    if (kp->code == K::Enter) startGame(selBlack, selWhite);
                    else if (kp->code == K::Escape) gui.window.close();
                } else if (kp->code == K::Escape || kp->code == K::M) app = MENU;
                else if (kp->code == K::S) game.useSuggestion();
                else if (kp->code == K::D) debug = !debug;
                else if (kp->code == K::R) startGame(game.type[BLACK], game.type[WHITE]);
                else if (kp->code == K::Left) game.goBack();   // review history
                else if (kp->code == K::Right) game.goNext();
                else if (kp->code == K::Home) game.goFirst();
                else if (kp->code == K::End) game.goLive();
                else if (game.over() && (kp->code == K::Enter || kp->code == K::Space))
                    startGame(game.type[BLACK], game.type[WHITE]);
            } else if (const auto* mw = ev->getIf<sf::Event::MouseWheelScrolled>()) {
                // Wheel over the BOARD steps through move history (like Left/Right) so you can scrub the
                // game -- watching the ghost continuation resolve into stones -- without leaving the board;
                // wheel anywhere else scrolls the move record. Accumulate the raw delta so a trackpad's
                // stream of small deltas moves smoothly and a mouse notch is one step/row. Up = earlier,
                // matching the record's scroll direction.
                if (app == PLAYING) {
                    wheelAccum += mw->delta;
                    int n = (int)wheelAccum;
                    if (n != 0) {
                        wheelAccum -= (float)n;
                        float wx = (float)mw->position.x, wy = (float)mw->position.y;
                        bool overBoard = wx >= L.bx && wx <= L.bx + L.bw && wy >= L.by && wy <= L.by + L.bh;
                        // Wheel over the board steps through history (works in Details too, so you can scrub a
                        // move's reasoning); wheel elsewhere scrolls the record. Each selected move draws its
                        // own predicted line, so the line follows you as you scrub.
                        if (overBoard) {
                            for (int i = 0; i < n; ++i) game.goBack();   // wheel up -> earlier move
                            for (int i = 0; i > n; --i) game.goNext();   // wheel down -> later move
                        } else gui.scrollMoves(-n);                      // over the record: scroll the list
                    }
                }
            } else if (const auto* mm = ev->getIf<sf::Event::MouseMoved>()) {
                if (draggingScroll) applyScroll((float)mm->position.y);
            } else if (ev->getIf<sf::Event::MouseButtonReleased>()) {
                draggingScroll = false;
            } else if (const auto* mb = ev->getIf<sf::Event::MouseButtonPressed>()) {
                if (mb->button != sf::Mouse::Button::Left) continue;
                sf::Vector2f click((float)mb->position.x, (float)mb->position.y);
                if (app == MENU) {
                    if (menu.black.human.contains(click)) selBlack = P_HUMAN;
                    else if (menu.black.ai.contains(click)) selBlack = P_AI;
                    else if (menu.white.human.contains(click)) selWhite = P_HUMAN;
                    else if (menu.white.ai.contains(click)) selWhite = P_AI;
                    else if (selBlack == P_AI && menu.blackDiff.easy.contains(click)) selBlackDiff = D_EASY;
                    else if (selBlack == P_AI && menu.blackDiff.med.contains(click)) selBlackDiff = D_MEDIUM;
                    else if (selBlack == P_AI && menu.blackDiff.hard.contains(click)) selBlackDiff = D_HARD;
                    else if (selWhite == P_AI && menu.whiteDiff.easy.contains(click)) selWhiteDiff = D_EASY;
                    else if (selWhite == P_AI && menu.whiteDiff.med.contains(click)) selWhiteDiff = D_MEDIUM;
                    else if (selWhite == P_AI && menu.whiteDiff.hard.contains(click)) selWhiteDiff = D_HARD;
                    else if ((selBlack == P_HUMAN || selWhite == P_HUMAN) && menu.hints.easy.contains(click)) selHintCap = 0;  // human aid: inert in AI-vs-AI
                    else if ((selBlack == P_HUMAN || selWhite == P_HUMAN) && menu.hints.med.contains(click)) selHintCap = 3;
                    else if ((selBlack == P_HUMAN || selWhite == P_HUMAN) && menu.hints.hard.contains(click)) selHintCap = -1;
                    else if (menu.clock.easy.contains(click)) selClockMs = 0.0;
                    else if (menu.clock.med.contains(click)) selClockMs = 300000.0;
                    else if (menu.clock.hard.contains(click)) selClockMs = 600000.0;
                    else if (menu.start.rect.contains(click)) startGame(selBlack, selWhite);
                    else if (menu.quit.rect.contains(click)) gui.window.close();
                    continue;
                }
                // In-game: sidebar first (nav buttons / actions / move list), then board.
                const SideHit& sh = gui.sideHit();
                if (sh.navFirst.contains(click)) { game.goFirst(); continue; }
                if (sh.navBack.contains(click)) { game.goBack(); continue; }
                if (sh.navNext.contains(click)) { game.goNext(); continue; }
                if (sh.navLive.contains(click)) { game.goLive(); continue; }
                if (sh.btnNew.contains(click)) { startGame(game.type[BLACK], game.type[WHITE]); continue; }
                if (sh.btnMenu.contains(click)) { app = MENU; continue; }
                if (sh.btnSuggest.contains(click)) { game.useSuggestion(); continue; }
                if (sh.btnAnalysis.contains(click)) { // an open panel always closes; opens only on an AI move
                    if (debug) debug = false; else if (game.viewingReasoning()) debug = true; continue;
                }
                if (sh.scrollThumb.contains(click)) { // grab the scrollbar thumb
                    draggingScroll = true; dragGrabDY = click.y - sh.scrollThumb.position.y; continue;
                }
                if (sh.scrollTrack.contains(click)) { // click the track: jump the thumb to the cursor
                    draggingScroll = true; dragGrabDY = sh.scrollThumb.size.y / 2.f; applyScroll(click.y); continue;
                }
                if (sh.moves.contains(click)) { // click a half-move to jump to that position
                    int row = sh.firstRow + (int)((click.y - sh.moves.position.y - 2.f) / sh.rowH);
                    float lx = click.x - sh.moves.position.x;
                    int col = (lx >= sh.noW + (sh.moves.size.x - sh.noW) / 2.f) ? 1 : 0;
                    int half = row * 2 + col;
                    if (half >= 0 && half < (int)game.history.size()) game.goTo(half + 1);
                    else if (half == (int)game.history.size() && !game.over()) game.goLive(); // the pending slot
                    continue;
                }
                if (game.over() && game.isLive()) {
                    if (endBtns[0].rect.contains(click)) startGame(game.type[BLACK], game.type[WHITE]);
                    else if (endBtns[1].rect.contains(click)) app = MENU;
                } else if (game.isHumanTurn()) {
                    if (!game.isLive()) continue; // reviewing: the board is a read-only replay -- use the record / >| to return to the current turn
                    int cx = (int)std::lround((click.x - L.ox) / L.cell);
                    int cy = (int)std::lround((click.y - L.oy) / L.cell);
                    if (cx >= 0 && cx < N && cy >= 0 && cy < N) {
                        float px = L.ox + cx * L.cell, py = L.oy + cy * L.cell;
                        float dx = click.x - px, dy = click.y - py;
                        if (dx * dx + dy * dy < (L.cell * 0.5f) * (L.cell * 0.5f))
                            game.humanPlay(cx, cy, turnClock.getElapsedTime().asMilliseconds());
                    }
                }
            }
        }

        if (app == PLAYING) {
            if (game.history.size() != seenMoves) {
                turnClock.restart(); // a move landed: reset the per-move think-time clock
                seenMoves = game.history.size();
            }
            if (game.over()) turnClock.restart();
            // Reasoning explains the SELECTED move; the current turn has none, so the overlay
            // closes when we're live (also un-sticks it after a board click returns to live).
            if (game.isLive()) debug = false;
        }

        gui.beginFrame();
        if (app == MENU) gui.drawMenu(menu, selBlack, selWhite, selBlackDiff, selWhiteDiff, selHintCap, selClockMs);
        else gui.drawGame(game, L, debug, endBtns);
        gui.endFrame();
      } catch (...) {
        // Never let a transient failure (e.g. an allocation) crash the app; skip the frame.
      }
    }
    return 0;
}
