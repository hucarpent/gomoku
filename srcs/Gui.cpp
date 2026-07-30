#include "Gui.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>

namespace gk {

namespace {

std::filesystem::path executableDirectory() {
    std::error_code error;
    const auto executable = std::filesystem::read_symlink("/proc/self/exe", error);
    if (!error) return executable.parent_path();

    const auto current = std::filesystem::current_path(error);
    return error ? std::filesystem::path{"."} : current;
}

} // namespace

// Neutral palette (white / gray / black), tuned to sit together as one system.
namespace col {
const sf::Color bg(24, 25, 27);          // window (near-black)
const sf::Color panel(33, 35, 38);       // info panel
const sf::Color separator(58, 61, 66);
const sf::Color boardBg(46, 48, 53);     // dark slate board
const sf::Color gridLine(98, 102, 108);
const sf::Color star(120, 124, 131);
const sf::Color ink(228, 230, 234);      // primary text (light)
const sf::Color label(150, 154, 161);    // small labels
const sf::Color dim(140, 144, 151);
const sf::Color blackStone(22, 23, 26);  // near-black (drawn with a rim so it reads on dark)
const sf::Color whiteStone(236, 238, 241);
const sf::Color stoneEdge(110, 114, 121); // stone rim, visible on the dark board
const sf::Color btn(52, 55, 60), btnHover(70, 74, 80), btnText(220, 223, 228);
const sf::Color primary(122, 126, 134), primaryText(20, 22, 25); // selected/primary: light fill, dark text
const sf::Color marker(150, 156, 166);
} // namespace col

static const char* side(int c) { return c == BLACK ? "Black" : "White"; }
static const char* kind(const Game& g, int c) { return g.type[c] == P_AI ? "AI" : "You"; }

static std::string fmtNodes(long n) {
    char b[32];
    if (n >= 1000000) std::snprintf(b, sizeof b, "%.1fM", n / 1e6);
    else if (n >= 1000) std::snprintf(b, sizeof b, "%ldk", n / 1000);
    else std::snprintf(b, sizeof b, "%ld", n);
    return b;
}

// ---- window / frame -------------------------------------------------------

Gui::Gui() : window(sf::VideoMode({1180u, 820u}), "Gomoku") {
    window.setFramerateLimit(60);

    const std::array fontPaths{
        executableDirectory() / GK_BUNDLED_FONT,
        std::filesystem::path{"/usr/share/fonts/google-noto-vf/NotoSans[wght].ttf"},
        std::filesystem::path{"/usr/share/fonts/liberation-sans-fonts/LiberationSans-Regular.ttf"},
        std::filesystem::path{"/usr/share/fonts/adwaita-sans-fonts/AdwaitaSans-Regular.ttf"},
        std::filesystem::path{"/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf"},
        std::filesystem::path{"/usr/share/fonts/dejavu/DejaVuSans.ttf"},
        std::filesystem::path{"/System/Library/Fonts/Supplemental/Arial.ttf"},
        std::filesystem::path{"/System/Library/Fonts/Helvetica.ttc"},
        std::filesystem::path{"/Library/Fonts/Arial.ttf"},
    };

    std::error_code error;
    for (const auto& path : fontPaths) {
        error.clear();
        if (!std::filesystem::is_regular_file(path, error)) continue;
        if (font_.openFromFile(path)) {
            haveFont_ = true;
            break;
        }
    }

    if (!haveFont_) std::fprintf(stderr, "Warning: no usable font found; text rendering is disabled.\n");
}

sf::Vector2f Gui::size() const { return {(float)window.getSize().x, (float)window.getSize().y}; }
sf::Vector2f Gui::mouse() const {
    sf::Vector2i m = sf::Mouse::getPosition(window);
    return {(float)m.x, (float)m.y};
}

void Gui::beginFrame() {
    sf::Vector2f s = size();
    window.setView(sf::View(sf::FloatRect({0.f, 0.f}, {s.x, s.y})));
    window.clear(col::bg);
}

// ---- primitives -----------------------------------------------------------

void Gui::text(const std::string& s, float x, float y, unsigned size, sf::Color c) {
    if (!haveFont_) return;
    sf::Text t(font_, s, size);
    t.setFillColor(c);
    t.setPosition({std::round(x), std::round(y)});
    window.draw(t);
}
void Gui::centerText(const std::string& s, float cx, float cy, unsigned size, sf::Color c) {
    if (!haveFont_) return;
    sf::Text t(font_, s, size);
    auto b = t.getLocalBounds();
    t.setOrigin({b.position.x + b.size.x / 2.f, b.position.y + b.size.y / 2.f});
    t.setPosition({std::round(cx), std::round(cy)});
    t.setFillColor(c);
    window.draw(t);
}
void Gui::disc(float x, float y, float r, sf::Color fill, float outline, sf::Color outlineColor) {
    sf::CircleShape c(r);
    c.setOrigin({r, r});
    c.setPosition({x, y});
    c.setFillColor(fill);
    if (outline > 0.f) { c.setOutlineThickness(outline); c.setOutlineColor(outlineColor); }
    window.draw(c);
}
void Gui::rect(sf::FloatRect r, sf::Color fill) {
    sf::RectangleShape box(r.size);
    box.setPosition(r.position);
    box.setFillColor(fill);
    window.draw(box);
}
void Gui::button(const Button& b, bool hover, bool primary) {
    rect(b.rect, primary ? (hover ? sf::Color(146, 150, 158) : col::primary) : (hover ? col::btnHover : col::btn));
    centerText(b.label, b.rect.position.x + b.rect.size.x / 2.f, b.rect.position.y + b.rect.size.y / 2.f,
               (unsigned)std::clamp(b.rect.size.y * 0.40f, 14.f, 26.f), primary ? col::primaryText : col::btnText);
}
void Gui::switchControl(const Switch& s, PType selected, unsigned fs) {
    sf::Vector2f mo = mouse();
    auto seg = [&](const sf::FloatRect& r, const char* label, bool on) {
        rect(r, on ? col::primary : (r.contains(mo) ? col::btnHover : col::btn));
        centerText(label, r.position.x + r.size.x / 2.f, r.position.y + r.size.y / 2.f, fs,
                   on ? col::primaryText : col::dim);
    };
    seg(s.human, "Human", selected == P_HUMAN);
    seg(s.ai, "AI", selected == P_AI);
}

// ---- layout ---------------------------------------------------------------

Layout Gui::layout() const {
    float w = size().x, h = size().y;
    float panelW = std::clamp(w * 0.30f, 240.f, 380.f);
    if (panelW > w * 0.5f) panelW = w * 0.5f;
    float availW = w - panelW;
    float margin = std::max(10.f, std::min(availW, h) * 0.04f);
    float region = std::min(availW, h) - 2.f * margin; // square board fits the left area
    if (region < 60.f) region = 60.f;
    float cell = region / ((N - 1) + 1.2f);
    float pad = 0.6f * cell;
    float span = (N - 1) * cell;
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
    return L;
}

MenuLayout Gui::menuLayout() const {
    float w = size().x, h = size().y;
    MenuLayout m;
    float cx = w / 2.f;
    float ctrlW = std::clamp(w * 0.52f, 240.f, 430.f);
    float rowH = std::clamp(h * 0.062f, 40.f, 60.f);
    float segW = ctrlW / 2.f;
    m.titleY = h * 0.15f;
    m.subtitleY = h * 0.24f;
    m.blackY = h * 0.35f;
    m.whiteY = h * 0.51f;
    float blkCtrlY = m.blackY + rowH * 0.75f;
    float whtCtrlY = m.whiteY + rowH * 0.75f;
    m.black = {sf::FloatRect({cx - segW, blkCtrlY}, {segW, rowH}), sf::FloatRect({cx, blkCtrlY}, {segW, rowH})};
    m.white = {sf::FloatRect({cx - segW, whtCtrlY}, {segW, rowH}), sf::FloatRect({cx, whtCtrlY}, {segW, rowH})};
    float startY = h * 0.66f, startH = rowH * 1.15f;
    m.start = {sf::FloatRect({cx - ctrlW / 2.f, startY}, {ctrlW, startH}), "Start Game"};
    float quitW = ctrlW * 0.5f;
    m.quit = {sf::FloatRect({cx - quitW / 2.f, startY + startH + rowH * 0.4f}, {quitW, rowH}), "Quit"};
    m.segFont = std::clamp(rowH * 0.40f, 13.f, 24.f);
    m.labelFont = std::clamp(h * 0.028f, 15.f, 26.f);
    return m;
}

std::vector<Button> Gui::endButtons(const Layout& L) const {
    std::vector<Button> v;
    float bw = std::clamp(L.bw * 0.30f, 130.f, 220.f);
    float bh = std::clamp(L.bw * 0.09f, 42.f, 58.f);
    float gap = bw * 0.12f;
    float bcx = L.bx + L.bw / 2.f;
    float cy = L.by + L.bh * 0.58f;
    float x0 = bcx - bw - gap / 2.f;
    v.push_back({sf::FloatRect({x0, cy}, {bw, bh}), "Play Again"});
    v.push_back({sf::FloatRect({x0 + bw + gap, cy}, {bw, bh}), "Main Menu"});
    return v;
}

// ---- screens --------------------------------------------------------------

void Gui::drawMenu(const MenuLayout& m, PType black, PType white) {
    float w = size().x, h = size().y;
    sf::Vector2f mo = mouse();
    centerText("GOMOKU", w / 2.f, m.titleY, (unsigned)std::clamp(h * 0.075f, 32.f, 84.f), col::ink);
    centerText("Set up the players, then start", w / 2.f, m.subtitleY,
               (unsigned)std::clamp(h * 0.023f, 13.f, 22.f), col::dim);
    centerText("Black", w / 2.f, m.blackY, (unsigned)m.labelFont, col::ink);
    disc(m.black.human.position.x - m.black.human.size.y * 0.55f,
         m.black.human.position.y + m.black.human.size.y / 2.f, m.black.human.size.y * 0.28f,
         col::blackStone, 1.f, col::stoneEdge);
    switchControl(m.black, black, (unsigned)m.segFont);
    centerText("White", w / 2.f, m.whiteY, (unsigned)m.labelFont, col::ink);
    disc(m.white.human.position.x - m.white.human.size.y * 0.55f,
         m.white.human.position.y + m.white.human.size.y / 2.f, m.white.human.size.y * 0.28f,
         col::whiteStone, 1.f, col::stoneEdge);
    switchControl(m.white, white, (unsigned)m.segFont);
    button(m.start, m.start.rect.contains(mo), true);
    button(m.quit, m.quit.rect.contains(mo), false);
}

void Gui::drawGame(Game& g, const Layout& L, bool debug, double lastTurnMs, double turnSeconds,
                   const std::vector<Button>& endBtns) {
    std::vector<std::pair<int, int>> pv;
    drawBoard(g, L, debug, pv);
    drawPanel(g, L, debug, lastTurnMs, turnSeconds, pv);
    if (g.over()) drawBanner(g, L, endBtns);
}

void Gui::drawBoard(Game& g, const Layout& L, bool debug, std::vector<std::pair<int, int>>& pv) {
    auto pix = [&](int x, int y) { return sf::Vector2f{L.ox + x * L.cell, L.oy + y * L.cell}; };
    rect({{L.bx, L.by}, {L.bw, L.bh}}, col::boardBg);
    float lw = std::max(1.f, L.cell * 0.035f);
    for (int i = 0; i < N; ++i) {
        rect({{L.ox, L.oy + i * L.cell - lw / 2}, {(N - 1) * L.cell, lw}}, col::gridLine);
        rect({{L.ox + i * L.cell - lw / 2, L.oy}, {lw, (N - 1) * L.cell}}, col::gridLine);
    }
    for (int sy : {3, 9, 15})
        for (int sx : {3, 9, 15}) { auto p = pix(sx, sy); disc(p.x, p.y, L.cell * 0.10f, col::star); }
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            int c = g.board.at(x, y);
            if (c == EMPTY) continue;
            auto p = pix(x, y);
            if (c == BLACK) disc(p.x, p.y, L.stoneR, col::blackStone, 1.f, col::stoneEdge);
            else disc(p.x, p.y, L.stoneR, col::whiteStone, 1.f, col::stoneEdge);
        }
    if (g.lastX >= 0) {
        auto p = pix(g.lastX, g.lastY);
        sf::Color dot = g.board.at(g.lastX, g.lastY) == BLACK ? sf::Color(225, 225, 225) : sf::Color(70, 70, 70);
        disc(p.x, p.y, L.stoneR * 0.30f, dot);
    }
    if (g.suggestX >= 0) {
        auto p = pix(g.suggestX, g.suggestY);
        disc(p.x, p.y, L.stoneR * 1.15f, sf::Color::Transparent, std::max(2.f, L.cell * 0.08f), col::marker);
    }
    if (debug) { // predicted line as faint numbered ghost stones
        // Build the displayable predicted line once: moves whose cell is still empty on the
        // board, in order, and each distinct cell only once (a line can revisit a cell after
        // a capture, which would stack two ghost stones and hide the earlier number). Store
        // it back into `pv` so the side panel lists exactly the same moves and numbers.
        std::vector<std::pair<int, int>> shown;
        for (auto& m : g.predicted) {
            if (g.board.at(m.first, m.second) != EMPTY) continue;
            bool already = false;
            for (auto& s : shown) if (s == m) { already = true; break; }
            if (!already) shown.push_back(m);
        }
        pv = shown;
        for (size_t i = 0; i < pv.size(); ++i) {
            auto p = pix(pv[i].first, pv[i].second);
            int who = (i % 2 == 0) ? g.toMove : other(g.toMove);
            disc(p.x, p.y, L.stoneR * 0.82f,
                 who == BLACK ? sf::Color(96, 99, 106, 225) : sf::Color(240, 242, 245, 205),
                 1.6f, sf::Color(170, 174, 182, 220)); // rim on both so the dark (black) ghost still reads
            centerText(std::to_string((int)i + 1), p.x, p.y, (unsigned)std::max(9.f, L.stoneR * 0.9f),
                       who == BLACK ? sf::Color(236, 237, 241) : sf::Color(38, 39, 43));
        }
    }
}

void Gui::drawPanel(Game& g, const Layout& L, bool debug, double lastTurnMs, double turnSeconds,
                    const std::vector<std::pair<int, int>>& pv) {
    rect({{L.panelX, 0.f}, {L.panelW, size().y}}, col::panel);
    rect({{L.panelX, 0.f}, {1.f, size().y}}, col::separator);

    float pad = std::clamp(L.panelW * 0.09f, 12.f, 26.f);
    float x0 = L.panelX + pad, innerW = L.panelW - 2.f * pad;
    float b = std::clamp(L.panelW * 0.05f, 13.f, 19.f);
    unsigned statusFS = (unsigned)(b * 1.2f), labelFS = (unsigned)(b * 0.72f);
    unsigned valueFS = (unsigned)b, smallFS = (unsigned)(b * 0.8f);
    float y = pad;
    char buf[192], val[80], sub[96];

    text("GOMOKU", x0, y, (unsigned)(b * 1.35f), col::ink);
    y += b * 2.1f;

    bool draw = g.state == G_DRAW;
    int shown = g.state == G_BLACK_WON ? BLACK : g.state == G_WHITE_WON ? WHITE : g.toMove;
    float sr = statusFS * 0.5f, txx = x0;
    if (!draw) {
        disc(x0 + sr, y + statusFS * 0.5f, sr, shown == BLACK ? col::blackStone : col::whiteStone, 1.f, col::stoneEdge);
        txx = x0 + sr * 2.f + pad * 0.4f;
    }
    if (draw) std::snprintf(buf, sizeof buf, "Draw");
    else if (g.over()) std::snprintf(buf, sizeof buf, "%s wins", side(shown));
    else std::snprintf(buf, sizeof buf, "%s to move", side(shown));
    text(buf, txx, y, statusFS, col::ink);
    y += statusFS * 1.3f;
    if (draw || g.over())
        std::snprintf(buf, sizeof buf, "%s  -  %d moves", g.winReason.c_str(), (int)g.history.size());
    else
        std::snprintf(buf, sizeof buf, "%s%s  -  turn %.1fs", kind(g, shown),
                      g.isAiTurn() ? ", thinking..." : "", turnSeconds);
    text(buf, x0, y, smallFS, col::dim);
    y += smallFS * 2.4f;

    auto statRow = [&](const char* label, const std::string& value, const std::string& subv) {
        text(label, x0, y, labelFS, col::label);
        y += labelFS * 1.4f;
        text(value, x0, y, valueFS, col::ink);
        y += valueFS * 1.15f;
        if (!subv.empty()) { text(subv, x0, y, smallFS, col::dim); y += smallFS * 1.4f; }
        y += b * 0.55f;
    };
    statRow("MOVE", std::to_string(g.history.size()), std::string(kind(g, BLACK)) + " vs " + kind(g, WHITE));
    std::snprintf(val, sizeof val, "%.0f ms", g.lastAiMs);
    std::snprintf(sub, sizeof sub, "depth %d,  %s nodes", g.lastAiDepth, fmtNodes(g.lastAiNodes).c_str());
    statRow("AI LAST MOVE", g.aiMoves ? val : "-", g.aiMoves ? sub : "");
    std::snprintf(val, sizeof val, "%.0f ms", g.aiAvgMs());
    statRow("AI AVERAGE", g.aiMoves ? val : "-", g.aiMoves ? sub : "target < 500 ms");
    std::snprintf(val, sizeof val, "Black %d     White %d", g.board.captures[BLACK], g.board.captures[WHITE]);
    statRow("CAPTURES (pairs)", val, "5 pairs = win");
    if (!g.history.empty()) {
        const MoveRec& m = g.history.back();
        std::snprintf(val, sizeof val, "%s (%d,%d)  %.0f ms%s", side(m.player), m.x, m.y, lastTurnMs,
                      m.captured ? "  capture!" : "");
        statRow("LAST MOVE", val, "");
    }
    text(g.isHotseat() ? "S suggest     D debug" : "D debug", x0, y, smallFS, col::dim);
    y += smallFS * 1.5f;
    text("R restart     M / Esc  menu", x0, y, smallFS, col::dim);
    y += smallFS * 1.6f;

    if (!debug) return;
    y += b * 0.5f;
    rect({{x0, y}, {innerW, 1.f}}, col::separator);
    y += b * 0.9f;
    text("AI REASONING", x0, y, labelFS, col::label);
    y += labelFS * 1.7f;

    EvalTerms et = g.engine.evaluateTerms(g.board, g.toMove);
    auto fmtScore = [](int sc) -> std::string {
        if (sc >= WIN_SCORE - 1000) return "WIN";
        if (sc <= -(WIN_SCORE - 1000)) return "LOSS";
        char c[24]; std::snprintf(c, sizeof c, "%d", sc); return c;
    };
    std::snprintf(buf, sizeof buf, "evaluation (%s): %d", side(g.toMove), et.total);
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

    if (!g.lastSearch.rootScores.empty()) {
        text("moves weighed (minimax score)", x0, y, smallFS, col::ink); y += smallFS * 1.5f;
        for (size_t i = 0; i < g.lastSearch.rootScores.size() && i < 5; ++i) {
            int pos = g.lastSearch.rootScores[i].first;
            std::snprintf(buf, sizeof buf, "   (%d,%d)    %s", pos % N, pos / N,
                          fmtScore(g.lastSearch.rootScores[i].second).c_str());
            text(buf, x0, y, smallFS, col::dim); y += smallFS * 1.4f;
        }
        y += smallFS * 0.4f;
    }
    std::snprintf(buf, sizeof buf, "search: depth %d, %s nodes, %.0f ms",
                  g.lastSearch.depthReached, fmtNodes(g.lastSearch.nodes).c_str(), g.lastSearch.ms);
    text(buf, x0, y, smallFS, col::dim);
}

void Gui::drawBanner(Game& g, const Layout& L, const std::vector<Button>& endBtns) {
    bool draw = g.state == G_DRAW;
    int shown = g.state == G_BLACK_WON ? BLACK : g.state == G_WHITE_WON ? WHITE : g.toMove;
    float bcx = L.bx + L.bw / 2.f;
    rect({{L.bx, L.by + L.bh * 0.30f}, {L.bw, L.bh * 0.40f}}, sf::Color(14, 15, 18, 224));
    centerText(draw ? "Draw" : std::string(side(shown)) + " wins", bcx, L.by + L.bh * 0.40f,
               (unsigned)std::clamp(L.bw * 0.085f, 26.f, 58.f), col::ink);
    centerText(g.winReason, bcx, L.by + L.bh * 0.485f, (unsigned)std::clamp(L.bw * 0.04f, 14.f, 22.f), col::dim);
    sf::Vector2f mo = mouse();
    for (auto& btn : endBtns) button(btn, btn.rect.contains(mo), &btn == &endBtns[0]);
}

} // namespace gk
