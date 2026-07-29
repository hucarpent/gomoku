#include "Gui.hpp"

#include <cmath>
#include <cstdio>
#include <optional>
#include <string>

using namespace gk;

// Headless AI-vs-AI game, no window (./Gomoku test) — exercises engine + rules.
static int selfTest() {
    Game game;
    game.setModes(P_AI, P_AI);
    printf("Headless AI-vs-AI self-test (0.5s/move):\n");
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

    sf::Clock turnClock;
    size_t seenMoves = 0;
    double lastTurnMs = 0.0;

    auto startGame = [&](PType b, PType w) { game.reset(); game.setModes(b, w); app = PLAYING; };

    while (gui.isOpen()) {
      try {
        Layout L = gui.layout();
        MenuLayout menu = gui.menuLayout();
        std::vector<Button> endBtns = gui.endButtons(L);

        if (app == PLAYING && game.isAiTurn()) game.aiPlay();

        while (const std::optional<sf::Event> ev = gui.window.pollEvent()) {
            if (ev->is<sf::Event::Closed>()) { gui.window.close(); continue; }

            if (const auto* kp = ev->getIf<sf::Event::KeyPressed>()) {
                using K = sf::Keyboard::Key;
                if (app == MENU) {
                    if (kp->code == K::Enter) startGame(selBlack, selWhite);
                    else if (kp->code == K::Escape) gui.window.close();
                } else if (kp->code == K::Escape || kp->code == K::M) app = MENU;
                else if (kp->code == K::S) game.suggest();
                else if (kp->code == K::D) debug = !debug;
                else if (kp->code == K::R) startGame(game.type[BLACK], game.type[WHITE]);
                else if (game.over() && (kp->code == K::Enter || kp->code == K::Space))
                    startGame(game.type[BLACK], game.type[WHITE]);
            } else if (const auto* mb = ev->getIf<sf::Event::MouseButtonPressed>()) {
                if (mb->button != sf::Mouse::Button::Left) continue;
                sf::Vector2f click((float)mb->position.x, (float)mb->position.y);
                if (app == MENU) {
                    if (menu.black.human.contains(click)) selBlack = P_HUMAN;
                    else if (menu.black.ai.contains(click)) selBlack = P_AI;
                    else if (menu.white.human.contains(click)) selWhite = P_HUMAN;
                    else if (menu.white.ai.contains(click)) selWhite = P_AI;
                    else if (menu.start.rect.contains(click)) startGame(selBlack, selWhite);
                    else if (menu.quit.rect.contains(click)) gui.window.close();
                } else if (game.over()) {
                    if (endBtns[0].rect.contains(click)) startGame(game.type[BLACK], game.type[WHITE]);
                    else if (endBtns[1].rect.contains(click)) app = MENU;
                } else if (game.isHumanTurn()) {
                    int cx = (int)std::lround((click.x - L.ox) / L.cell);
                    int cy = (int)std::lround((click.y - L.oy) / L.cell);
                    if (cx >= 0 && cx < N && cy >= 0 && cy < N) {
                        float px = L.ox + cx * L.cell, py = L.oy + cy * L.cell;
                        float dx = click.x - px, dy = click.y - py;
                        if (dx * dx + dy * dy < (L.cell * 0.5f) * (L.cell * 0.5f)) game.humanPlay(cx, cy);
                    }
                }
            }
        }

        if (app == PLAYING) {
            if (game.history.size() != seenMoves) {
                lastTurnMs = turnClock.restart().asMilliseconds();
                seenMoves = game.history.size();
            }
            if (game.over()) turnClock.restart();
        }

        gui.beginFrame();
        if (app == MENU) gui.drawMenu(menu, selBlack, selWhite);
        else gui.drawGame(game, L, debug, lastTurnMs, turnClock.getElapsedTime().asSeconds(), endBtns);
        gui.endFrame();
      } catch (...) {
        // Never let a transient failure (e.g. an allocation) crash the app; skip the frame.
      }
    }
    return 0;
}
