#include "Game.hpp"

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

using namespace gk;

static constexpr int GRID = 19;

// ---- neutral palette (white / gray / black) ------------------------------
namespace col {
const sf::Color bg(242, 242, 242);       // window
const sf::Color panel(234, 234, 234);    // info area
const sf::Color separator(212, 212, 212);
const sf::Color boardBg(250, 250, 250);
const sf::Color gridLine(160, 160, 160);
const sf::Color star(125, 125, 125);
const sf::Color ink(45, 45, 45);         // primary text
const sf::Color label(140, 140, 140);    // small labels
const sf::Color dim(120, 120, 120);
const sf::Color blackStone(38, 38, 38);
const sf::Color whiteStone(252, 252, 252);
const sf::Color stoneEdge(150, 150, 150);
const sf::Color btn(224, 224, 224), btnHover(206, 206, 206), btnText(55, 55, 55);
const sf::Color primary(64, 64, 64), primaryText(245, 245, 245);
const sf::Color marker(96, 96, 96);
} // namespace col

// ---- headless self-test: AI vs AI, no window (./Gomoku test) --------------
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
    printf("last search: %zu root moves weighed, PV:", game.lastSearch.rootScores.size());
    for (auto& m : game.lastSearch.pv) printf(" (%d,%d)", m.first, m.second);
    printf("\n");
    if (game.over())
        printf("Result: %s (%s)\n",
               game.state == G_BLACK_WON ? "BLACK wins" : "WHITE wins", game.winReason.c_str());
    return 0;
}

// ---- responsive board layout ---------------------------------------------
struct Layout {
    float ox, oy, cell, stoneR;
    float bx, by, bw, bh;
    float panelX, panelW;  // vertical info panel to the right of the board
    float ui;
};
static Layout computeLayout(float w, float h) {
    float panelW = std::clamp(w * 0.30f, 240.f, 380.f);
    if (panelW > w * 0.5f) panelW = w * 0.5f;
    float availW = w - panelW;
    float margin = std::max(10.f, std::min(availW, h) * 0.04f);
    float region = std::min(availW, h) - 2.f * margin; // square board fits the left area
    if (region < 60.f) region = 60.f;
    float cell = region / ((GRID - 1) + 1.2f);
    float pad = 0.6f * cell;
    float span = (GRID - 1) * cell;
    Layout L;
    L.cell = cell;
    L.stoneR = cell * 0.42f;
    L.bw = L.bh = span + 2.f * pad;
    L.bx = std::max(margin, (availW - L.bw) / 2.f);
    L.by = std::max(margin, (h - L.bh) / 2.f);
    L.ox = L.bx + pad;
    L.oy = L.by + pad;
    L.panelX = availW;
    L.panelW = panelW;
    L.ui = std::clamp(cell * 0.5f, 12.f, 22.f);
    return L;
}

enum AppState { MENU, PLAYING };
struct Btn { sf::FloatRect rect; std::string label; };
struct Seg { sf::FloatRect human, ai; };
struct MenuUI {
    Seg black, white;
    Btn start, quit;
    float titleY, subY, blkLabelY, whtLabelY, fs, labelSize;
};

static MenuUI computeMenu(float w, float h) {
    MenuUI m;
    float cx = w / 2.f;
    float ctrlW = std::clamp(w * 0.52f, 240.f, 430.f);
    float rowH = std::clamp(h * 0.062f, 40.f, 60.f);
    float segW = ctrlW / 2.f;
    m.titleY = h * 0.15f;
    m.subY = h * 0.24f;
    m.blkLabelY = h * 0.35f;
    m.whtLabelY = h * 0.51f;
    float blkCtrlY = m.blkLabelY + rowH * 0.75f;
    float whtCtrlY = m.whtLabelY + rowH * 0.75f;
    m.black = {sf::FloatRect({cx - segW, blkCtrlY}, {segW, rowH}), sf::FloatRect({cx, blkCtrlY}, {segW, rowH})};
    m.white = {sf::FloatRect({cx - segW, whtCtrlY}, {segW, rowH}), sf::FloatRect({cx, whtCtrlY}, {segW, rowH})};
    float startY = h * 0.66f, startH = rowH * 1.15f;
    m.start = {sf::FloatRect({cx - ctrlW / 2.f, startY}, {ctrlW, startH}), "Start Game"};
    float quitW = ctrlW * 0.5f;
    m.quit = {sf::FloatRect({cx - quitW / 2.f, startY + startH + rowH * 0.4f}, {quitW, rowH}), "Quit"};
    m.fs = std::clamp(rowH * 0.40f, 13.f, 24.f);
    m.labelSize = std::clamp(h * 0.028f, 15.f, 26.f);
    return m;
}

static std::string fmtNodes(long n) {
    char b[32];
    if (n >= 1000000) std::snprintf(b, sizeof b, "%.1fM", n / 1e6);
    else if (n >= 1000) std::snprintf(b, sizeof b, "%ldk", n / 1000);
    else std::snprintf(b, sizeof b, "%ld", n);
    return b;
}

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "test") return selfTest();

    Game game;
    AppState app = MENU;
    bool debug = false;
    PType selBlack = P_HUMAN, selWhite = P_AI;

    sf::RenderWindow window(sf::VideoMode({1180u, 820u}), "Gomoku");
    window.setFramerateLimit(60);

    sf::Font font;
    bool haveFont = false;
    for (const char* path : {"/System/Library/Fonts/Supplemental/Arial.ttf",
                             "/System/Library/Fonts/Helvetica.ttc",
                             "/System/Library/Fonts/SFNS.ttf",
                             "/Library/Fonts/Arial.ttf"})
        if (font.openFromFile(path)) { haveFont = true; break; }

    auto text = [&](const std::string& s, float x, float y, unsigned size, sf::Color c) {
        if (!haveFont) return;
        sf::Text t(font, s, size);
        t.setFillColor(c);
        t.setPosition({std::round(x), std::round(y)});
        window.draw(t);
    };
    auto centerText = [&](const std::string& s, float cx, float cy, unsigned size, sf::Color c) {
        if (!haveFont) return;
        sf::Text t(font, s, size);
        auto b = t.getLocalBounds();
        t.setOrigin({b.position.x + b.size.x / 2.f, b.position.y + b.size.y / 2.f});
        t.setPosition({std::round(cx), std::round(cy)});
        t.setFillColor(c);
        window.draw(t);
    };
    auto disc = [&](float x, float y, float r, sf::Color fill, float outline = 0.f,
                    sf::Color oc = sf::Color::Transparent) {
        sf::CircleShape c(r);
        c.setOrigin({r, r});
        c.setPosition({x, y});
        c.setFillColor(fill);
        if (outline > 0.f) { c.setOutlineThickness(outline); c.setOutlineColor(oc); }
        window.draw(c);
    };
    auto rect = [&](sf::FloatRect r, sf::Color fill) {
        sf::RectangleShape box(r.size);
        box.setPosition(r.position);
        box.setFillColor(fill);
        window.draw(box);
    };
    auto drawButton = [&](const Btn& b, bool hover, bool primary) {
        rect(b.rect, primary ? (hover ? sf::Color(48, 48, 48) : col::primary) : (hover ? col::btnHover : col::btn));
        centerText(b.label, b.rect.position.x + b.rect.size.x / 2.f, b.rect.position.y + b.rect.size.y / 2.f,
                   (unsigned)std::clamp(b.rect.size.y * 0.40f, 14.f, 26.f), primary ? col::primaryText : col::btnText);
    };
    auto drawSeg = [&](const Seg& s, PType sel, sf::Vector2f mouse, unsigned fs) {
        auto one = [&](const sf::FloatRect& r, const char* label, bool on) {
            rect(r, on ? col::primary : (r.contains(mouse) ? col::btnHover : col::btn));
            centerText(label, r.position.x + r.size.x / 2.f, r.position.y + r.size.y / 2.f, fs,
                       on ? col::primaryText : col::dim);
        };
        one(s.human, "Human", sel == P_HUMAN);
        one(s.ai, "AI", sel == P_AI);
    };

    auto endButtons = [](const Layout& L) {
        std::vector<Btn> v;
        float bw = std::clamp(L.bw * 0.30f, 130.f, 220.f);
        float bh = std::clamp(L.bw * 0.09f, 42.f, 58.f);
        float gap = bw * 0.12f;
        float bcx = L.bx + L.bw / 2.f;
        float cy = L.by + L.bh * 0.58f;
        float x0 = bcx - bw - gap / 2.f;
        v.push_back({sf::FloatRect({x0, cy}, {bw, bh}), "Play Again"});
        v.push_back({sf::FloatRect({x0 + bw + gap, cy}, {bw, bh}), "Main Menu"});
        return v;
    };
    auto startGame = [&](PType b, PType w) { game.reset(); game.setModes(b, w); app = PLAYING; };

    sf::Clock turnClock;
    size_t seenMoves = 0;
    double lastTurnMs = 0.0;

    while (window.isOpen()) {
      try {
        auto sz = window.getSize();
        window.setView(sf::View(sf::FloatRect({0.f, 0.f}, {(float)sz.x, (float)sz.y})));
        float W = (float)sz.x, Ht = (float)sz.y;
        Layout L = computeLayout(W, Ht);
        MenuUI mu = computeMenu(W, Ht);
        auto pix = [&](int x, int y) { return sf::Vector2f{L.ox + x * L.cell, L.oy + y * L.cell}; };

        std::vector<Btn> ebtns = endButtons(L);
        sf::Vector2i mp = sf::Mouse::getPosition(window);
        sf::Vector2f mpf((float)mp.x, (float)mp.y);

        if (app == PLAYING && game.isAiTurn()) game.aiPlay();

        while (const std::optional<sf::Event> ev = window.pollEvent()) {
            if (ev->is<sf::Event::Closed>()) window.close();
            else if (const auto* kp = ev->getIf<sf::Event::KeyPressed>()) {
                using K = sf::Keyboard::Key;
                if (app == MENU) {
                    if (kp->code == K::Enter) startGame(selBlack, selWhite);
                    else if (kp->code == K::Escape) window.close();
                } else {
                    if (kp->code == K::Escape || kp->code == K::M) app = MENU;
                    else if (kp->code == K::S) game.suggest();
                    else if (kp->code == K::D) debug = !debug;
                    else if (kp->code == K::R) startGame(game.type[BLACK], game.type[WHITE]);
                    else if (game.over() && (kp->code == K::Enter || kp->code == K::Space))
                        startGame(game.type[BLACK], game.type[WHITE]);
                }
            } else if (const auto* mb = ev->getIf<sf::Event::MouseButtonPressed>()) {
                if (mb->button != sf::Mouse::Button::Left) continue;
                sf::Vector2f click((float)mb->position.x, (float)mb->position.y);
                if (app == MENU) {
                    if (mu.black.human.contains(click)) selBlack = P_HUMAN;
                    else if (mu.black.ai.contains(click)) selBlack = P_AI;
                    else if (mu.white.human.contains(click)) selWhite = P_HUMAN;
                    else if (mu.white.ai.contains(click)) selWhite = P_AI;
                    else if (mu.start.rect.contains(click)) startGame(selBlack, selWhite);
                    else if (mu.quit.rect.contains(click)) window.close();
                } else if (game.over()) {
                    if (ebtns[0].rect.contains(click)) startGame(game.type[BLACK], game.type[WHITE]);
                    else if (ebtns[1].rect.contains(click)) app = MENU;
                } else if (game.isHumanTurn()) {
                    int cx = (int)std::lround((click.x - L.ox) / L.cell);
                    int cy = (int)std::lround((click.y - L.oy) / L.cell);
                    if (cx >= 0 && cx < GRID && cy >= 0 && cy < GRID) {
                        sf::Vector2f p = pix(cx, cy);
                        float dx = click.x - p.x, dy = click.y - p.y;
                        if (dx * dx + dy * dy < (L.cell * 0.5f) * (L.cell * 0.5f))
                            game.humanPlay(cx, cy);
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

        // ======================= draw =======================
        window.clear(col::bg);
        auto side = [&](int c) { return c == BLACK ? "Black" : "White"; };
        auto kind = [&](int c) { return game.type[c] == P_AI ? "AI" : "You"; };

        if (app == MENU) {
            centerText("GOMOKU", W / 2.f, mu.titleY, (unsigned)std::clamp(Ht * 0.075f, 32.f, 84.f), col::ink);
            centerText("Set up the players, then start", W / 2.f, mu.subY,
                       (unsigned)std::clamp(Ht * 0.023f, 13.f, 22.f), col::dim);
            centerText("Black", W / 2.f, mu.blkLabelY, (unsigned)mu.labelSize, col::ink);
            disc(mu.black.human.position.x - mu.black.human.size.y * 0.55f,
                 mu.black.human.position.y + mu.black.human.size.y / 2.f, mu.black.human.size.y * 0.28f, col::blackStone);
            drawSeg(mu.black, selBlack, mpf, (unsigned)mu.fs);
            centerText("White", W / 2.f, mu.whtLabelY, (unsigned)mu.labelSize, col::ink);
            disc(mu.white.human.position.x - mu.white.human.size.y * 0.55f,
                 mu.white.human.position.y + mu.white.human.size.y / 2.f, mu.white.human.size.y * 0.28f,
                 col::whiteStone, 1.f, col::stoneEdge);
            drawSeg(mu.white, selWhite, mpf, (unsigned)mu.fs);
            drawButton(mu.start, mu.start.rect.contains(mpf), true);
            drawButton(mu.quit, mu.quit.rect.contains(mpf), false);
            window.display();
            continue;
        }

        // ---- board ----
        rect({{L.bx, L.by}, {L.bw, L.bh}}, col::boardBg);
        float lw = std::max(1.f, L.cell * 0.035f);
        for (int i = 0; i < GRID; ++i) {
            rect({{L.ox, L.oy + i * L.cell - lw / 2}, {(GRID - 1) * L.cell, lw}}, col::gridLine);
            rect({{L.ox + i * L.cell - lw / 2, L.oy}, {lw, (GRID - 1) * L.cell}}, col::gridLine);
        }
        for (int sy : {3, 9, 15})
            for (int sx : {3, 9, 15}) { auto p = pix(sx, sy); disc(p.x, p.y, L.cell * 0.10f, col::star); }
        for (int y = 0; y < GRID; ++y)
            for (int x = 0; x < GRID; ++x) {
                int c = game.board.at(x, y);
                if (c == EMPTY) continue;
                auto p = pix(x, y);
                if (c == BLACK) disc(p.x, p.y, L.stoneR, col::blackStone);
                else disc(p.x, p.y, L.stoneR, col::whiteStone, 1.f, col::stoneEdge);
            }
        if (game.lastX >= 0) {
            auto p = pix(game.lastX, game.lastY);
            sf::Color dot = game.board.at(game.lastX, game.lastY) == BLACK ? sf::Color(225, 225, 225) : sf::Color(70, 70, 70);
            disc(p.x, p.y, L.stoneR * 0.30f, dot);
        }
        if (game.suggestX >= 0) {
            auto p = pix(game.suggestX, game.suggestY);
            disc(p.x, p.y, L.stoneR * 1.15f, sf::Color::Transparent, std::max(2.f, L.cell * 0.08f), col::marker);
        }

        // ---- predicted line as faint numbered ghost stones (debug only, on the board) ----
        std::vector<std::pair<int, int>> pv;
        if (debug) {
            pv = game.engine.principalVariation(game.board, game.toMove, 10);
            for (size_t i = 0; i < pv.size(); ++i) {
                auto p = pix(pv[i].first, pv[i].second);
                int who = (i % 2 == 0) ? game.toMove : other(game.toMove);
                disc(p.x, p.y, L.stoneR * 0.82f,
                     who == BLACK ? sf::Color(38, 38, 38, 120) : sf::Color(250, 250, 250, 185),
                     who == WHITE ? 1.f : 0.f, sf::Color(150, 150, 150, 160));
                centerText(std::to_string((int)i + 1), p.x, p.y, (unsigned)std::max(9.f, L.stoneR * 0.9f),
                           who == BLACK ? sf::Color(230, 230, 230) : sf::Color(45, 45, 45));
            }
        }

        // ---- side info panel (vertical, right of the board) ----
        rect({{L.panelX, 0.f}, {L.panelW, Ht}}, col::panel);
        rect({{L.panelX, 0.f}, {1.f, Ht}}, col::separator);

        float pad = std::clamp(L.panelW * 0.09f, 12.f, 26.f);
        float x0 = L.panelX + pad, innerW = L.panelW - 2.f * pad;
        float base = std::clamp(L.panelW * 0.05f, 13.f, 19.f);
        unsigned statusFS = (unsigned)(base * 1.2f), labelFS = (unsigned)(base * 0.72f);
        unsigned valueFS = (unsigned)base, smallFS = (unsigned)(base * 0.8f);
        float y = pad;
        char buf[192], val[80], sub[96];

        text("GOMOKU", x0, y, (unsigned)(base * 1.35f), col::ink);
        y += base * 2.1f;

        bool draw = game.state == G_DRAW;
        int shown = game.state == G_BLACK_WON ? BLACK : game.state == G_WHITE_WON ? WHITE : game.toMove;

        float sr = statusFS * 0.5f, txx = x0;
        if (!draw) {
            disc(x0 + sr, y + statusFS * 0.5f, sr, shown == BLACK ? col::blackStone : col::whiteStone, 1.f, col::stoneEdge);
            txx = x0 + sr * 2.f + pad * 0.4f;
        }
        if (draw) std::snprintf(buf, sizeof buf, "Draw");
        else if (game.over()) std::snprintf(buf, sizeof buf, "%s wins", side(shown));
        else std::snprintf(buf, sizeof buf, "%s to move", side(shown));
        text(buf, txx, y, statusFS, col::ink);
        y += statusFS * 1.3f;
        if (draw || game.over())
            std::snprintf(buf, sizeof buf, "%s  -  %d moves", game.winReason.c_str(), (int)game.history.size());
        else
            std::snprintf(buf, sizeof buf, "%s%s  -  turn %.1fs", kind(shown),
                          game.isAiTurn() ? ", thinking..." : "", turnClock.getElapsedTime().asSeconds());
        text(buf, x0, y, smallFS, col::dim);
        y += smallFS * 2.4f;

        auto statRow = [&](const char* label, const std::string& value, const std::string& subv) {
            text(label, x0, y, labelFS, col::label);
            y += labelFS * 1.4f;
            text(value, x0, y, valueFS, col::ink);
            y += valueFS * 1.15f;
            if (!subv.empty()) { text(subv, x0, y, smallFS, col::dim); y += smallFS * 1.4f; }
            y += base * 0.55f;
        };
        statRow("MOVE", std::to_string(game.history.size()), std::string(kind(BLACK)) + " vs " + kind(WHITE));
        std::snprintf(val, sizeof val, "%.0f ms", game.lastAiMs);
        std::snprintf(sub, sizeof sub, "depth %d,  %s nodes", game.lastAiDepth, fmtNodes(game.lastAiNodes).c_str());
        statRow("AI LAST MOVE", game.aiMoves ? val : "-", game.aiMoves ? sub : "");
        std::snprintf(val, sizeof val, "%.0f ms", game.aiAvgMs());
        std::snprintf(sub, sizeof sub, "over %d moves  (target < 500)", game.aiMoves);
        statRow("AI AVERAGE", game.aiMoves ? val : "-", game.aiMoves ? sub : "target < 500 ms");
        std::snprintf(val, sizeof val, "Black %d     White %d", game.board.captures[BLACK], game.board.captures[WHITE]);
        statRow("CAPTURES (pairs)", val, "5 pairs = win");
        if (!game.history.empty()) {
            const MoveRec& m = game.history.back();
            std::snprintf(val, sizeof val, "%s (%d,%d)  %.0f ms%s", side(m.player), m.x, m.y, lastTurnMs,
                          m.captured ? "  capture!" : "");
            statRow("LAST MOVE", val, "");
        }

        text(game.isHotseat() ? "S suggest     D debug" : "D debug", x0, y, smallFS, col::dim);
        y += smallFS * 1.5f;
        text("R restart     M / Esc  menu", x0, y, smallFS, col::dim);
        y += smallFS * 1.6f;

        // ---- debug reasoning, appended below the normal info ----
        if (debug) {
            y += base * 0.5f;
            rect({{x0, y}, {innerW, 1.f}}, col::separator);
            y += base * 0.9f;
            text("AI REASONING", x0, y, labelFS, col::label);
            y += labelFS * 1.7f;

            EvalTerms et = game.engine.evaluateTerms(game.board, game.toMove);
            auto fmtScore = [](int sc) -> std::string {
                if (sc >= WIN_SCORE - 1000) return "WIN";
                if (sc <= -(WIN_SCORE - 1000)) return "LOSS";
                char c[24]; std::snprintf(c, sizeof c, "%d", sc); return c;
            };
            std::snprintf(buf, sizeof buf, "evaluation (%s): %d", side(game.toMove), et.total);
            text(buf, x0, y, smallFS, col::ink); y += smallFS * 1.5f;
            std::snprintf(buf, sizeof buf, "   own  +%d thr,  +%d cap", et.myLines, et.myCaptures);
            text(buf, x0, y, smallFS, col::dim); y += smallFS * 1.4f;
            std::snprintf(buf, sizeof buf, "   opp  -%d thr,  -%d cap", et.oppLines, et.oppCaptures);
            text(buf, x0, y, smallFS, col::dim); y += smallFS * 1.9f;

            text("predicted line", x0, y, smallFS, col::ink); y += smallFS * 1.5f;
            if (pv.empty()) {
                text("   (play the AI, or press S)", x0, y, smallFS, col::dim); y += smallFS * 1.5f;
            } else {
                std::string ln;
                for (size_t i = 0; i < pv.size() && i < 9; ++i) {
                    char c[24]; std::snprintf(c, sizeof c, "%d.(%d,%d)  ", (int)i + 1, pv[i].first, pv[i].second);
                    ln += c;
                    if ((i + 1) % 3 == 0) { text(ln, x0, y, smallFS, col::dim); y += smallFS * 1.4f; ln.clear(); }
                }
                if (!ln.empty()) { text(ln, x0, y, smallFS, col::dim); y += smallFS * 1.4f; }
            }
            y += smallFS * 0.5f;

            if (!game.lastSearch.rootScores.empty()) {
                text("moves weighed (minimax score)", x0, y, smallFS, col::ink); y += smallFS * 1.5f;
                for (size_t i = 0; i < game.lastSearch.rootScores.size() && i < 5; ++i) {
                    int pos = game.lastSearch.rootScores[i].first;
                    std::snprintf(buf, sizeof buf, "   (%d,%d)    %s", pos % N, pos / N,
                                  fmtScore(game.lastSearch.rootScores[i].second).c_str());
                    text(buf, x0, y, smallFS, col::dim); y += smallFS * 1.4f;
                }
                y += smallFS * 0.4f;
            }
            std::snprintf(buf, sizeof buf, "search: depth %d, %s nodes, %.0f ms",
                          game.lastSearch.depthReached, fmtNodes(game.lastSearch.nodes).c_str(), game.lastSearch.ms);
            text(buf, x0, y, smallFS, col::dim);
        }

        // ---- end-of-game banner over the board ----
        if (game.over()) {
            float bcx = L.bx + L.bw / 2.f;
            sf::RectangleShape shade({L.bw, L.bh * 0.40f});
            shade.setPosition({L.bx, L.by + L.bh * 0.30f});
            shade.setFillColor(sf::Color(248, 248, 248, 226));
            window.draw(shade);
            centerText(draw ? "Draw" : std::string(side(shown)) + " wins", bcx, L.by + L.bh * 0.40f,
                       (unsigned)std::clamp(L.bw * 0.085f, 26.f, 58.f), col::ink);
            centerText(game.winReason, bcx, L.by + L.bh * 0.485f,
                       (unsigned)std::clamp(L.bw * 0.04f, 14.f, 22.f), col::dim);
            for (auto& b : ebtns) drawButton(b, b.rect.contains(mpf), &b == &ebtns[0]);
        }

        window.display();
      } catch (...) {
        // Never let a transient failure (e.g. an allocation) crash the app; skip the frame.
      }
    }
    return 0;
}
