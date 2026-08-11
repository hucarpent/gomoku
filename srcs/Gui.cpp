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
const sf::Color boardBg(200, 161, 95);   // warm wood, like a Go board
const sf::Color boardEdge(150, 116, 62);  // slightly darker rim around the board
const sf::Color gridLine(74, 54, 28);     // dark lines on the wood
const sf::Color star(74, 54, 28);
const sf::Color boardInk(84, 60, 30);     // coordinate labels on the wood
const sf::Color ink(228, 230, 234);      // primary text (light)
const sf::Color label(150, 154, 161);    // small labels
const sf::Color dim(140, 144, 151);
const sf::Color blackStone(22, 23, 26);  // near-black (drawn with a rim so it reads on dark)
const sf::Color whiteStone(236, 238, 241);
const sf::Color stoneEdge(110, 114, 121); // stone rim, visible on the dark board
const sf::Color btnHover(70, 74, 80);          // hovered secondary control
const sf::Color panel2(38, 40, 45);            // inset surfaces (metric tiles, chips, move rows)
const sf::Color accent(158, 163, 171);         // neutral light-grey highlight: "active" / "on" (amber looked off in the dark UI)
const sf::Color accentHover(190, 194, 201);    // brighter grey for hovered primary controls
const sf::Color accentSoft(158, 163, 171, 42); // translucent highlight for row/strip fills
const sf::Color accentInk(22, 24, 28);         // dark text/icon on a light highlight fill
// Move-rating hues (chess.com-style): the one place semantic colour earns its
// keep, since the grade IS a good/bad signal.
// Severity ramp, evenly stepped: green -> yellow -> orange -> red. The three "good" grades
// are all greens, kept apart by going vivid -> soft -> muted so a third one doesn't muddy them.
// (Missed win sits OFF the ramp -- purple -- as it's a category, not a severity.)
const sf::Color rBest(104, 176, 82);      // vivid green
const sf::Color rExcellent(150, 184, 106); // soft green: a hair off best
const sf::Color rGood(164, 166, 118);     // muted olive-green
const sf::Color rInacc(214, 183, 74);     // yellow
const sf::Color rMistake(210, 138, 70);   // orange
const sf::Color rBlunder(202, 86, 84);    // red
const sf::Color rMissed(176, 120, 196);   // purple: a win was there to take
const sf::Color hint(92, 152, 216);       // blue: the SUGGESTION colour (a help aid, distinct from the grade hues)
} // namespace col

static sf::Color ratingColor(int r) {
    switch (r) {
        case R_BEST: return col::rBest;
        case R_EXCELLENT: return col::rExcellent;
        case R_GOOD: return col::rGood;
        case R_INACCURACY: return col::rInacc;
        case R_MISTAKE: return col::rMistake;
        case R_BLUNDER: return col::rBlunder;
        case R_MISSED_WIN: return col::rMissed;
        default: return col::dim;
    }
}
static const char* ratingLabel(int r) {
    switch (r) {
        case R_BEST: return "Best";
        case R_EXCELLENT: return "Excellent";
        case R_GOOD: return "Good";
        case R_INACCURACY: return "Inaccuracy";
        case R_MISTAKE: return "Mistake";
        case R_BLUNDER: return "Blunder";
        case R_MISSED_WIN: return "Missed win";
        default: return "Neutral"; // R_UNRATED
    }
}

static const char* side(int c) { return c == BLACK ? "Black" : "White"; }
// "Human" (not "You"): precise in hotseat where two people share the PC, and it
// matches the menu's player switches.
static const char* kind(const Game& g, int c) { return g.type[c] == P_AI ? "AI" : "Human"; }
static const char* diffName(Difficulty d) { return d == D_EASY ? "Easy" : d == D_MEDIUM ? "Medium" : "Hard"; }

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
    sf::Text t(font_, sf::String::fromUtf8(s.begin(), s.end()), size); // UTF-8 (ASCII passes through)
    t.setFillColor(c);
    t.setPosition({std::round(x), std::round(y)});
    window.draw(t);
}
void Gui::centerText(const std::string& s, float cx, float cy, unsigned size, sf::Color c) {
    if (!haveFont_) return;
    sf::Text t(font_, sf::String::fromUtf8(s.begin(), s.end()), size); // UTF-8 (ASCII passes through)
    auto b = t.getLocalBounds();
    // Place by a ROUNDED top-left, not a fractional origin: a sub-pixel origin lands
    // glyphs off the pixel grid and blurs them, and how much depends on the string
    // width -- which is why some button labels looked softer than others.
    t.setPosition({std::round(cx - b.position.x - b.size.x / 2.f), std::round(cy - b.position.y - b.size.y / 2.f)});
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
void Gui::box(sf::FloatRect r, sf::Color fill, sf::Color border, float thick) {
    // Snap to whole pixels so the 1px outline is even on all sides (a fractional
    // rect anti-aliases the border and makes it look thicker/uneven on some edges).
    sf::RectangleShape s({std::round(r.size.x), std::round(r.size.y)});
    s.setPosition({std::round(r.position.x), std::round(r.position.y)});
    s.setFillColor(fill);
    s.setOutlineThickness(-thick); // inward, so the border stays within the given rect
    s.setOutlineColor(border);
    window.draw(s);
}
// A small lightbulb icon from primitives, sized by the glass radius r and centred on (cx, cy): a round
// glass, a short neck tapering into a trapezoidal metal screw base. The two-tone glass/cap is what makes
// it read as a bulb rather than a blob. Shared by the strips and the move list (suggestion = a bulb).
void Gui::bulb(float cx, float cy, float r, sf::Color glass, sf::Color cap) {
    disc(cx, cy - r * 0.35f, r, glass); // round glass
    auto quad = [&](sf::Vector2f p0, sf::Vector2f p1, sf::Vector2f p2, sf::Vector2f p3, sf::Color c) {
        sf::ConvexShape s; s.setPointCount(4);
        s.setPoint(0, p0); s.setPoint(1, p1); s.setPoint(2, p2); s.setPoint(3, p3);
        s.setFillColor(c); window.draw(s);
    };
    quad({cx - r * 0.70f, cy + r * 0.10f}, {cx + r * 0.70f, cy + r * 0.10f},
         {cx + r * 0.42f, cy + r * 0.62f}, {cx - r * 0.42f, cy + r * 0.62f}, glass); // neck, tapering to the base
    quad({cx - r * 0.42f, cy + r * 0.62f}, {cx + r * 0.42f, cy + r * 0.62f},
         {cx + r * 0.34f, cy + r * 1.15f}, {cx - r * 0.34f, cy + r * 1.15f}, cap);   // trapezoidal screw base
}
void Gui::button(const Button& b, bool hover, bool primary) {
    // Same box style as the in-game action buttons, so menu/end-game buttons match.
    if (primary) box(b.rect, hover ? col::accentHover : col::accent, col::accent, 1.f);
    else box(b.rect, hover ? col::btnHover : col::panel2, col::separator, 1.f);
    centerText(b.label, b.rect.position.x + b.rect.size.x / 2.f, b.rect.position.y + b.rect.size.y / 2.f,
               (unsigned)std::clamp(b.rect.size.y * 0.40f, 14.f, 26.f), primary ? col::accentInk : col::ink);
}
// Box-styled segmented toggle (matches the in-game controls): selected = filled
// highlight, others = panel2 + border.
void Gui::switchControl(const Switch& s, PType selected, unsigned fs) {
    sf::Vector2f mo = mouse();
    auto seg = [&](const sf::FloatRect& r, const char* label, bool on) {
        if (on) box(r, col::accent, col::accent, 1.f);
        else box(r, r.contains(mo) ? col::btnHover : col::panel2, col::separator, 1.f);
        centerText(label, r.position.x + r.size.x / 2.f, r.position.y + r.size.y / 2.f, fs,
                   on ? col::accentInk : col::ink);
    };
    seg(s.human, "Human", selected == P_HUMAN);
    seg(s.ai, "AI", selected == P_AI);
}

// Three-segment difficulty toggle; greyed out (and its selection un-highlighted)
// when the player isn't an AI, since difficulty only applies to AIs.
void Gui::triControl(const DiffSwitch& s, const char* l0, const char* l1, const char* l2,
                     int selected, bool enabled, unsigned fs) {
    sf::Vector2f mo = mouse();
    auto seg = [&](const sf::FloatRect& r, const char* label, bool on) {
        if (on && enabled) box(r, col::accent, col::accent, 1.f);
        else box(r, (enabled && r.contains(mo)) ? col::btnHover : col::panel2, col::separator, 1.f);
        centerText(label, r.position.x + r.size.x / 2.f, r.position.y + r.size.y / 2.f, fs,
                   !enabled ? col::dim : (on ? col::accentInk : col::ink));
    };
    seg(s.easy, l0, selected == 0);
    seg(s.med, l1, selected == 1);
    seg(s.hard, l2, selected == 2);
}

// ---- layout ---------------------------------------------------------------

Layout Gui::layout() const {
    float w = size().x, h = size().y;
    Layout L;
    // Sidebar on the right (metrics, move record, analysis, actions).
    L.panelW = std::min(std::clamp(w * 0.30f, 300.f, 360.f), w * 0.5f);
    L.panelX = w - L.panelW;

    // The board column (a left eval bar + the square board) is flanked by a player
    // strip above and below, all centred in the space left of the sidebar.
    float leftW = w - L.panelW;
    float pad = std::clamp(std::min(leftW, h) * 0.03f, 8.f, 20.f);
    float stripH = std::clamp(h * 0.075f, 42.f, 66.f);
    float gap = std::max(6.f, pad * 0.5f);
    float evalW = std::clamp(leftW * 0.02f, 10.f, 16.f), evalGap = gap;

    float availW = leftW - 2.f * pad - evalW - evalGap;      // width for the board itself
    float availH = h - 2.f * pad - 2.f * (stripH + gap);     // height for the board itself
    float boardSide = std::max(120.f, std::min(availW, availH));
    float cell = boardSide / ((N - 1) + 2.0f);
    float inPad = 1.0f * cell, span = (N - 1) * cell; // 1-cell wood margin: room for coordinate labels
    L.cell = cell;
    L.stoneR = cell * 0.42f;
    L.bw = L.bh = span + 2.f * inPad;

    float blockW = evalW + evalGap + L.bw;
    float blockX = pad + std::max(0.f, (leftW - 2.f * pad - blockW) / 2.f);
    float colH = 2.f * (stripH + gap) + L.bh;
    float colY = std::max(pad, (h - colH) / 2.f);

    L.evalBar = {{blockX, colY + stripH + gap}, {evalW, L.bh}};
    L.bx = blockX + evalW + evalGap;
    L.by = colY + stripH + gap;
    L.ox = L.bx + inPad;
    L.oy = L.by + inPad;
    L.topStrip = {{L.bx, colY}, {L.bw, stripH}};
    L.botStrip = {{L.bx, L.by + L.bh + gap}, {L.bw, stripH}};
    return L;
}

MenuLayout Gui::menuLayout() const {
    float w = size().x, h = size().y;
    MenuLayout m;
    m.titleY = h * 0.11f;

    // Two player-setup cards, side by side and centred.
    float cardW = std::clamp(w * 0.26f, 220.f, 320.f);
    float cardH = std::clamp(h * 0.30f, 180.f, 250.f);
    float gap = std::clamp(w * 0.035f, 16.f, 48.f);
    float cx0 = (w - (2.f * cardW + gap)) / 2.f;
    float cardY = h * 0.16f;
    m.blackCard = {{cx0, cardY}, {cardW, cardH}};
    m.whiteCard = {{cx0 + cardW + gap, cardY}, {cardW, cardH}};

    float segH = std::clamp(cardH * 0.15f, 32.f, 46.f);
    auto fill = [&](const sf::FloatRect& c, Switch& sw, DiffSwitch& ds) {
        float pad = 14.f, ix = c.position.x + pad, iw = c.size.x - 2.f * pad;
        float ty = c.position.y + c.size.y * 0.42f; // Human/AI row
        sw.human = {{ix, ty}, {iw / 2.f, segH}};
        sw.ai = {{ix + iw / 2.f, ty}, {iw / 2.f, segH}};
        float dy = ty + segH + 16.f, dw = iw / 3.f; // difficulty (AI) / hint-cap (Human) row
        ds.easy = {{ix, dy}, {dw, segH}};
        ds.med = {{ix + dw, dy}, {dw, segH}};
        ds.hard = {{ix + 2.f * dw, dy}, {dw, segH}};
    };
    fill(m.blackCard, m.black, m.blackDiff);
    fill(m.whiteCard, m.white, m.whiteDiff);

    // Handicap toggles (human players), below the cards: hint cap + game clock, side by side
    // (a small HINTS / CLOCK label is drawn above each in drawMenu).
    float hY = cardY + cardH + h * 0.055f;
    float togW = cardW, togGap = gap, hx0 = (w - (2.f * togW + togGap)) / 2.f;
    auto tri = [&](DiffSwitch& t, float x) {
        float dw = togW / 3.f;
        t.easy = {{x, hY}, {dw, segH}};
        t.med = {{x + dw, hY}, {dw, segH}};
        t.hard = {{x + 2.f * dw, hY}, {dw, segH}};
    };
    tri(m.hints, hx0);
    tri(m.clock, hx0 + togW + togGap);

    float btnW = std::clamp(w * 0.30f, 240.f, 380.f), btnH = std::clamp(h * 0.06f, 42.f, 56.f);
    float by = hY + segH + h * 0.04f;
    m.start = {sf::FloatRect({(w - btnW) / 2.f, by}, {btnW, btnH}), "Start Game"};
    float qW = btnW * 0.5f;
    m.quit = {sf::FloatRect({(w - qW) / 2.f, by + btnH + h * 0.02f}, {qW, btnH * 0.86f}), "Quit"};
    m.segFont = std::clamp(segH * 0.34f, 12.f, 18.f);
    m.labelFont = std::clamp(h * 0.026f, 14.f, 24.f);
    return m;
}

// The end-game result card, centred on the board. Shared by endButtons() (button
// placement) and drawBanner() (card + text) so their geometry always matches.
static sf::FloatRect bannerCardRect(const Layout& L) {
    float w = std::clamp(L.bw * 0.62f, 300.f, 560.f);
    float h = std::clamp(L.bh * 0.34f, 150.f, 260.f);
    return {{L.bx + (L.bw - w) / 2.f, L.by + (L.bh - h) / 2.f}, {w, h}};
}

std::vector<Button> Gui::endButtons(const Layout& L) const {
    sf::FloatRect c = bannerCardRect(L);
    float pad = std::clamp(c.size.x * 0.06f, 14.f, 22.f), gap = 12.f;
    float bw = (c.size.x - 2.f * pad - gap) / 2.f;
    float bh = std::clamp(c.size.y * 0.24f, 40.f, 52.f);
    float by = c.position.y + c.size.y - bh - pad; // along the card's lower edge
    float x0 = c.position.x + pad;
    std::vector<Button> v;
    v.push_back({sf::FloatRect({x0, by}, {bw, bh}), "Play Again"});
    v.push_back({sf::FloatRect({x0 + bw + gap, by}, {bw, bh}), "Main Menu"});
    return v;
}

// ---- screens --------------------------------------------------------------

void Gui::drawMenu(const MenuLayout& m, PType black, PType white, Difficulty blackDiff, Difficulty whiteDiff,
                   int hintCap, double clockMs) {
    float w = size().x, h = size().y;
    sf::Vector2f mo = mouse();
    centerText("GOMOKU", w / 2.f, m.titleY, (unsigned)std::clamp(h * 0.07f, 30.f, 76.f), col::ink);

    auto card = [&](const sf::FloatRect& c, int color, PType type, const Switch& sw,
                    const DiffSwitch& ds, Difficulty diff) {
        rect(c, col::panel);
        box(c, sf::Color::Transparent, col::separator, 1.f);
        float hy = c.position.y + c.size.y * 0.15f, mid = c.position.x + c.size.x / 2.f;
        disc(mid - m.labelFont * 1.7f, hy, m.labelFont * 0.5f,
             color == BLACK ? col::blackStone : col::whiteStone, 1.f, col::stoneEdge);
        centerText(side(color), mid + m.labelFont * 0.25f, hy, (unsigned)m.labelFont, col::ink);
        switchControl(sw, type, (unsigned)m.segFont);
        triControl(ds, "Easy", "Medium", "Hard", (int)diff, type == P_AI, (unsigned)m.segFont);
    };
    card(m.blackCard, BLACK, black, m.black, m.blackDiff, blackDiff);
    card(m.whiteCard, WHITE, white, m.white, m.whiteDiff, whiteDiff);

    // Handicap toggles (apply to human players), with small labels above each.
    unsigned hlf = (unsigned)std::clamp(h * 0.016f, 10.f, 14.f);
    float hlY = m.hints.easy.position.y - h * 0.028f;
    auto togMid = [](const DiffSwitch& t) { return (t.easy.position.x + t.hard.position.x + t.hard.size.x) / 2.f; };
    bool sugApplies = (black == P_HUMAN || white == P_HUMAN); // suggestions are a human aid: greyed in AI-vs-AI
    centerText("SUGGESTIONS", togMid(m.hints), hlY, hlf, sugApplies ? col::label : col::dim);
    centerText("CLOCK", togMid(m.clock), hlY, hlf, col::label);
    int hIdx = hintCap < 0 ? 2 : (hintCap == 0 ? 0 : 1);          // Off / 3 / unlimited
    int cIdx = clockMs <= 0.0 ? 0 : (clockMs < 400000.0 ? 1 : 2); // Off / 5 min / 10 min
    triControl(m.hints, "Off", "3", "\xE2\x88\x9E", hIdx, sugApplies, (unsigned)m.segFont); // ∞ = unlimited
    triControl(m.clock, "Off", "5 min", "10 min", cIdx, true, (unsigned)m.segFont);

    button(m.start, m.start.rect.contains(mo), true);
    button(m.quit, m.quit.rect.contains(mo), false);

    // Rules reference, shown once here rather than cluttering the in-game panel.
    unsigned rf = (unsigned)std::clamp(h * 0.020f, 12.f, 17.f);
    float ry = m.quit.rect.position.y + m.quit.rect.size.y + h * 0.05f;
    centerText("RULES", w / 2.f, ry, (unsigned)std::clamp(h * 0.017f, 11.f, 15.f), col::label);
    ry += rf * 1.9f;
    const char* rules[] = {
        "Get five in a row to win - unless that five can still be broken by a capture.",
        "Flank two enemy stones to capture the pair; capturing five pairs (ten stones) also wins.",
        "You may not play a move that makes two open threes at once (double-three).",
    };
    for (const char* r : rules) { centerText(r, w / 2.f, ry, rf, col::dim); ry += rf * 1.6f; }
}

// Go-style coordinate: columns A..T skipping I, rows 1..19 (row = y + 1).
static std::string coord(int x, int y) {
    static const char* CL = "ABCDEFGHJKLMNOPQRST";
    if (x < 0 || x >= N || y < 0 || y >= N) return "-";
    return std::string(1, CL[x]) + std::to_string(y + 1);
}

void Gui::drawGame(Game& g, const Layout& L, bool debug, const std::vector<Button>& endBtns) {
    bool live = g.isLive(), running = g.liveTurnShown();
    // The turn highlight marks the LIVE turn: a human game keeps it lit even while you review (a real
    // player is still on the clock), but spectating AI-vs-AI it lights only at the live edge -- scrolled
    // back, that game reviews like a finished one, so no live-turn HUD.
    drawStrip(g, L.topStrip, WHITE, running && g.toMove == WHITE);
    drawStrip(g, L.botStrip, BLACK, running && g.toMove == BLACK);
    drawEval(g, L);
    drawBoard(g, L, debug);
    drawPanel(g, L, debug);
    if (live && g.over()) drawBanner(g, L, endBtns); // no result overlay while reviewing history
}

// A player strip (chess.com style): stone, Human/AI + colour, captured pairs, and a
// handicap clock (only when set). The side to move is highlighted with the accent.
void Gui::drawStrip(Game& g, const sf::FloatRect& r, int color, bool active) {
    // fill, then (if active) a soft tint, then a crisp 1px frame on top -- same
    // 1px border as every card, so the active strip isn't heavier than the rest.
    rect(r, col::panel);
    if (active) rect(r, col::accentSoft);
    box(r, sf::Color::Transparent, active ? col::accent : col::separator, 1.f);
    float h = r.size.y, sr = h * 0.28f;
    float cx = r.position.x + h * 0.44f, cy = r.position.y + h * 0.5f;
    disc(cx, cy, sr, color == BLACK ? col::blackStone : col::whiteStone, 1.f, col::stoneEdge);

    float tx = cx + sr + h * 0.20f;
    unsigned nameFS = (unsigned)std::clamp(h * 0.30f, 13.f, 22.f);
    unsigned subFS = (unsigned)std::clamp(h * 0.20f, 10.f, 15.f);
    std::string who = kind(g, color);
    if (g.type[color] == P_AI) who += std::string("  ") + diffName(g.aiDiff[color]);
    text(who, tx, cy - nameFS * 0.98f, nameFS, col::ink);
    const char* st = "";
    if (g.liveTurnShown() && g.toMove == color) st = g.type[color] == P_AI ? " - computing" : " - to move";
    char role[48]; std::snprintf(role, sizeof role, "%s%s", side(color), st);
    text(role, tx, cy + subFS * 0.1f, subFS, active ? col::ink : col::dim);

    // Icon+count metrics, shared by the captures (left, by the name) and the suggestion budget (right).
    unsigned rcFS = (unsigned)std::clamp(h * 0.34f, 12.f, 18.f);
    float rcR = std::clamp(h * 0.09f, 4.f, 6.f);   // icon radius: identical for the capture stone and suggestion bulb
    float rcGap = 4.f;                             // gap between an icon and its count: identical for both

    // Captured pairs on the LEFT, beside the name -- an achievement kept with the player's identity:
    // a captured stone + count (white for Black, black for White); five pairs wins.
    int caps = g.capturesAt(color);
    if (caps > 0) {
        float textW = 0.f;
        if (haveFont_) {
            sf::Text a(font_, who, nameFS), b2(font_, std::string(role), subFS);
            textW = std::max(a.getLocalBounds().size.x, b2.getLocalBounds().size.x);
        }
        float lx = tx + textW + h * 0.34f;                                        // just past the wider text line
        sf::Color cstone = color == BLACK ? col::whiteStone : col::blackStone;
        disc(lx + rcR + 1.f, cy, rcR, cstone, 1.f, col::stoneEdge);               // stone (rim +1 = clean left edge)
        char ct[8]; std::snprintf(ct, sizeof ct, "%d", caps);
        text(ct, lx + 2.f * rcR + 2.f + rcGap, cy - rcFS * 0.62f, rcFS, col::ink); // count, after the stone
    }

    // A clock pill on the right ONLY when this side has a handicap clock: it shows the
    // REMAINING time (a chess clock), draining on this side's turn and turning red when low.
    // Per-move times live in the move record, not here; an untimed side shows no pill.
    float capRight = r.position.x + r.size.x - h * 0.30f; // right edge for the suggestion budget
    if (g.clockMs[color] > 0.0) { // remaining time whenever a clock is set -- like captures, it stays (frozen) after the game
        float pillW = std::clamp(h * 1.5f, 58.f, 96.f), pillH = h * 0.5f;
        sf::FloatRect pill({r.position.x + r.size.x - pillW - h * 0.22f, cy - pillH / 2.f}, {pillW, pillH});
        rect(pill, col::panel2);
        if (active) rect(pill, col::accentSoft); // tint to match the highlighted strip
        box(pill, sf::Color::Transparent, active ? col::accent : col::separator, 1.f);
        int s = (int)std::ceil(g.clockAt(color) / 1000.0);
        char clk[16]; std::snprintf(clk, sizeof clk, "%d:%02d", s / 60, s % 60);
        sf::Color clkCol = g.clockAt(color) <= 30000.0 ? col::rBlunder : (active ? col::ink : col::dim);
        centerText(clk, pill.position.x + pill.size.x / 2.f, cy, (unsigned)std::clamp(pillH * 0.5f, 12.f, 18.f), clkCol);
        capRight = pill.position.x - h * 0.28f;
    }

    // Remaining SUGGESTIONS, on the RIGHT next to the clock: a blue bulb + count, PER PLAYER so a hotseat
    // game shows each budget on its own strip. Human-only -- an AI never uses suggestions, so an AI game
    // shows none here. Like captures/clock, it stays after the game (frozen at what was left).
    if (g.type[color] == P_HUMAN && g.suggestCap[color] > 0) {
        int left = std::max(0, g.hintsAt(color));
        char nt[8]; std::snprintf(nt, sizeof nt, "%d", left);
        std::string ns(nt);
        float ntw = 0.f;
        if (haveFont_) { sf::Text t(font_, ns, rcFS); ntw = t.getLocalBounds().size.x; }
        text(ns, capRight - ntw, cy - rcFS * 0.62f, rcFS, left ? col::ink : col::dim); // count, right-aligned at capRight
        float bx = capRight - ntw - rcGap - rcR;        // glass radius + gap before the count
        bulb(bx, cy, rcR, left ? col::hint : col::dim, left ? col::stoneEdge : col::dim); // budget bulb; greys when spent
    }

}

// Evaluation bar down the left edge of the board: the engine's own score for the
// viewed position, squashed to a fill split (black grows from the top).
void Gui::drawEval(Game& g, const Layout& L) {
    const sf::FloatRect& e = L.evalBar;
    int s = g.engine.evaluate(g.viewBoard(), BLACK); // > 0 => Black ahead
    // Fill by win PROBABILITY (the same curve the grader uses), so the bar reads like a
    // score and shifts gradually instead of the steeper raw-eval squash slamming to an end.
    float blackFrac = std::clamp((float)(winPct(s) / 100.0), 0.03f, 0.97f);
    rect(e, col::whiteStone);                                                               // white base (bottom)
    rect({{e.position.x, e.position.y}, {e.size.x, e.size.y * blackFrac}}, col::blackStone); // black grows from the top
    rect({{e.position.x, e.position.y + e.size.y * 0.5f - 0.5f}, {e.size.x, 1.f}}, sf::Color(96, 100, 107)); // midline
    box(e, sf::Color::Transparent, sf::Color(74, 78, 85), 1.f); // darker frame; still bounds the black half on the dark bg: reads on both halves
}

void Gui::drawBoard(Game& g, const Layout& L, bool debug) {
    const Goban& vb = g.viewBoard();
    bool live = g.isLive();
    auto pix = [&](int x, int y) { return sf::Vector2f{L.ox + x * L.cell, L.oy + y * L.cell}; };
    box({{L.bx, L.by}, {L.bw, L.bh}}, col::boardBg, col::boardEdge, 1.5f);
    float lw = std::max(1.f, L.cell * 0.035f);
    for (int i = 0; i < N; ++i) {
        rect({{L.ox, L.oy + i * L.cell - lw / 2}, {(N - 1) * L.cell, lw}}, col::gridLine);
        rect({{L.ox + i * L.cell - lw / 2, L.oy}, {lw, (N - 1) * L.cell}}, col::gridLine);
    }
    for (int sy : {3, 9, 15})
        for (int sx : {3, 9, 15}) { auto p = pix(sx, sy); disc(p.x, p.y, L.cell * 0.10f, col::star); }
    // Go-style coordinate labels around the grid
    static const char* CL = "ABCDEFGHJKLMNOPQRST";
    unsigned cfs = (unsigned)std::clamp(L.cell * 0.34f, 8.f, 13.f);
    for (int i = 0; i < N; ++i) { // in the wood margin, clear of the edge stones and the rim
        centerText(std::string(1, CL[i]), L.ox + i * L.cell, L.oy + (N - 1) * L.cell + L.cell * 0.72f, cfs, col::boardInk);
        centerText(std::to_string(i + 1), L.ox - L.cell * 0.72f, L.oy + i * L.cell, cfs, col::boardInk);
    }
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            int c = vb.at(x, y);
            if (c == EMPTY) continue;
            auto p = pix(x, y);
            disc(p.x, p.y, L.stoneR, c == BLACK ? col::blackStone : col::whiteStone, 1.f, col::stoneEdge);
        }
    if (live && g.isHumanTurn()) { // hover preview: a faint ghost of the mover's stone under the cursor
        sf::Vector2f mo = mouse();
        int hx = (int)std::lround((mo.x - L.ox) / L.cell), hy = (int)std::lround((mo.y - L.oy) / L.cell);
        if (hx >= 0 && hx < N && hy >= 0 && hy < N && vb.at(hx, hy) == EMPTY) {
            auto p = pix(hx, hy);
            float dxp = mo.x - p.x, dyp = mo.y - p.y;
            if (dxp * dxp + dyp * dyp < (L.cell * 0.5f) * (L.cell * 0.5f)) { // same disc as the click hit-test
                sf::Color hv = g.toMove == BLACK ? sf::Color(22, 23, 26, 90) : sf::Color(236, 238, 241, 110);
                disc(p.x, p.y, L.stoneR, hv, 1.f, sf::Color(120, 120, 120, 110));
            }
        }
    }
    if (g.viewPly > 0) { // marker on the move that produced the viewed position
        const MoveRec& m = g.history[g.viewPly - 1];
        auto p = pix(m.x, m.y);
        disc(p.x, p.y, L.stoneR * 0.30f, m.player == BLACK ? sf::Color(225, 225, 225) : sf::Color(70, 70, 70));
    }
    if (live && g.suggestX >= 0) { // hint: a ghost of the mover's stone, ringed green (the engine's best move)
        auto p = pix(g.suggestX, g.suggestY);
        sf::Color ghost = g.toMove == BLACK ? sf::Color(22, 23, 26, 140) : sf::Color(236, 238, 241, 165);
        disc(p.x, p.y, L.stoneR, ghost, std::max(2.5f, L.cell * 0.09f), col::hint); // blue = suggestion, reads on wood
    }
    // One numbered ghost stone -- the shared visual language for a SEQUENCE of moves shown ahead of the
    // board, used identically by the two callers below (a number is just play-order in both).
    auto ghostMove = [&](int x, int y, int who, int num) {
        auto p = pix(x, y);
        disc(p.x, p.y, L.stoneR * 0.82f,
             who == BLACK ? sf::Color(96, 99, 106, 225) : sf::Color(240, 242, 245, 205),
             1.6f, sf::Color(170, 174, 182, 220));
        centerText(std::to_string(num), p.x, p.y, (unsigned)std::max(9.f, L.stoneR * 0.9f),
                   who == BLACK ? sf::Color(236, 237, 241) : sf::Color(38, 39, 43));
    };

    // The selected AI move's expected continuation, as numbered ghost stones. For a move that played the
    // engine's OWN best it is the tail of that move's search PV (pv[0] is the stone on the board). For a
    // weaker AI's OFF-PICK the move's own PV starts from a different stone, so instead we take the line of
    // the RESULTING position -- the next move's full-depth analysis -- which is the real continuation from
    // the stone that was actually played. A human move has no engine line of its own to draw.
    const MoveRec* pm = g.viewingReasoning() ? &g.history[g.viewPly - 1] : nullptr;
    int mover = pm ? pm->player : 0;
    std::vector<std::pair<int, int>> line; // the continuation, opponent's reply first
    if (debug && pm && g.type[pm->player] == P_AI) {
        const SearchResult& os = g.ownSearches[g.viewPly - 1];
        bool ownBest = os.depthReached > 0 && !os.pv.empty()
                       && os.pv[0].first == pm->x && os.pv[0].second == pm->y;
        if (ownBest)
            line.assign(os.pv.begin() + 1, os.pv.end());                    // PV tail after the played best move
        else if (g.viewPly < (int)g.searches.size() && g.searches[g.viewPly].depthReached > 0)
            line = g.searches[g.viewPly].pv;                                // off-pick: line from the resulting position
    }
    if (!line.empty()) {
        std::vector<std::pair<int, int>> shown;
        for (const auto& m : line) {
            if (vb.at(m.first, m.second) != EMPTY) continue;                // don't ghost an occupied cell
            bool already = false;
            for (auto& q : shown) if (q == m) { already = true; break; }
            if (!already) shown.push_back(m);
        }
        for (size_t k = 0; k < shown.size(); ++k) {
            int who = (k % 2 == 0) ? other(mover) : mover;                  // the reply is the opponent's, then alternates
            ghostMove(shown[k].first, shown[k].second, who, (int)k + 1);
        }
    }
    // While a HUMAN game is in progress, reviewing an earlier position ghosts the moves that ACTUALLY
    // follow it, up to the live board -- so any ghost means "you're behind the current play". That's the
    // player's cue, the reason their strips stay live. Skipped once the game is over, when spectating
    // AI-vs-AI (that reviews like a finished game), and while the predicted line is up.
    else if (!g.over() && !g.isAiVsAi() && g.viewPly < (int)g.history.size()) {
        int num = 1;
        for (int i = g.viewPly; i < (int)g.history.size(); ++i) {
            const MoveRec& fm = g.history[i];
            if (vb.at(fm.x, fm.y) != EMPTY) continue; // a later capture reused this point; don't ghost over a stone
            ghostMove(fm.x, fm.y, fm.player, num++);
        }
    }
}

void Gui::drawPanel(Game& g, const Layout& L, bool debug) {
    float PH = size().y;
    float px = std::round(L.panelX); // snap to a whole pixel so the divider is a crisp 1px, not a fuzzy ~2px
    rect({{px, 0.f}, {L.panelW, PH}}, col::panel);
    rect({{px, 0.f}, {1.f, PH}}, col::separator);

    float pad = std::clamp(L.panelW * 0.06f, 12.f, 20.f);
    float x0 = L.panelX + pad, innerW = L.panelW - 2.f * pad;
    float b = std::clamp(L.panelW * 0.045f, 12.f, 17.f);
    unsigned labelFS = (unsigned)(b * 0.78f), smallFS = (unsigned)(b * 0.85f);
    float y = pad;
    char buf[160];
    sf::Vector2f mo = mouse();

    // ---- header ---- (no "AI vs Human" subtitle: the player cards below show each type)
    text("GOMOKU", x0, y, (unsigned)(b * 1.5f), col::ink);
    y += b * 2.1f;

    // ---- per-player REPORT (accuracy / pace / result): a POST-GAME thing, so it appears only once
    // the game is over (or live in AI-vs-AI). While a human game is on, the record gets this space and
    // the live per-player info -- turn, captures, clock, suggestion budget -- lives on the strips. ----
    if (g.analysisShown()) {
    text("PLAYERS", x0, y, labelFS, col::label);
    y += labelFS * 1.7f;
    float colGap = 10.f, colW = (innerW - colGap) / 2.f, rowH2 = b * 1.35f;
    float cardH = b * 2.2f + 2.f * rowH2 + b * 0.5f; // accuracy + time (search internals live in Analysis)
    auto playerCard = [&](float cxp, int color) {
        bool won = g.over() && ((g.state == G_BLACK_WON && color == BLACK) || (g.state == G_WHITE_WON && color == WHITE));
        box({{cxp, y}, {colW, cardH}}, col::panel2, col::separator); // both cards plain; the result is stated in words below
        float ix = cxp + 10.f;
        disc(ix + b * 0.5f, y + 9.f + b * 0.5f, b * 0.5f, color == BLACK ? col::blackStone : col::whiteStone, 1.f, col::stoneEdge);
        text(side(color), ix + b + 5.f, y + 8.f, (unsigned)(b * 0.95f), col::ink);
        std::string tp = kind(g, color);
        if (g.type[color] == P_AI) tp += std::string(" - ") + diffName(g.aiDiff[color]);
        text(tp, ix + b + 5.f, y + 9.f + b * 1.05f, (unsigned)(b * 0.68f), col::dim);
        if (g.over()) { // the game RESULT lives here (persistent), independent of the board being reviewed
            bool draw = g.state == G_DRAW;
            const char* res = draw ? "Draw" : (won ? "Won" : "Lost");
            float rw = 0.f;
            if (haveFont_) { sf::Text t(font_, std::string(res), (unsigned)(b * 0.82f)); rw = t.getLocalBounds().size.x; }
            text(res, cxp + colW - 10.f - rw, y + 8.f, (unsigned)(b * 0.82f), won ? col::rBest : (draw ? col::label : col::rBlunder));
        }
        // per-colour stats, derived from the move history
        int moves = 0; double sumMs = 0; int gradedN = 0; double sumAcc = 0;
        for (auto& mv : g.history) if (mv.player == color) {
            ++moves; sumMs += mv.ms;
            if (mv.accuracy >= 0.0) { ++gradedN; sumAcc += mv.accuracy; } // graded moves only (chess.com skips book)
        }
        float ry = y + b * 2.5f;
        auto stat = [&](const char* k, const std::string& v, sf::Color vc) {
            text(k, ix, ry, (unsigned)(b * 0.78f), col::dim);
            text(v, cxp + colW * 0.5f, ry, (unsigned)(b * 0.82f), vc);
            ry += rowH2;
        };
        char nbuf[24];
        if (g.analysisShown() && gradedN) { std::snprintf(nbuf, sizeof nbuf, "%.1f%%", sumAcc / gradedN); stat("accuracy", nbuf, col::ink); }
        else stat("accuracy", "-", col::dim); // accuracy is a grade average -> post-game only (hidden mid-human-game)
        if (moves) { // pace = average time per move (AI: search time; human: think time)
            double a = sumMs / moves;
            if (a >= 1000.0) std::snprintf(nbuf, sizeof nbuf, "%.1f s", a / 1000.0);
            else std::snprintf(nbuf, sizeof nbuf, "%.0f ms", a);
            stat("pace", nbuf, col::ink);
        } else stat("pace", "-", col::dim);
    };
    playerCard(x0, BLACK);
    playerCard(x0 + colW + colGap, WHITE);
    y += cardH + b * 1.2f;
    } // end post-game player report

    // ---- action buttons anchored at the bottom (the region above them is the move
    // record, or the DETAILS analysis panel when it's toggled on) ----
    bool live = g.isLive();
    float btnH = b * 2.f, bgap = 8.f;
    float actTop = PH - pad - (2.f * btnH + bgap);
    {
        // Two rows grouped by kind: in-game TOOLS on top (nearer the record / reasoning they
        // act on), SESSION controls at the very bottom.
        float bw2 = (innerW - bgap) / 2.f, r1 = actTop, r2 = actTop + btnH + bgap;
        auto act = [&](float bx, float ry, const char* lab, bool on, bool off) -> sf::FloatRect {
            sf::FloatRect r({bx, ry}, {bw2, btnH});
            box(r, (!off && r.contains(mo)) ? col::btnHover : col::panel2, (on && !off) ? col::accent : col::separator);
            centerText(lab, bx + bw2 / 2.f, ry + btnH / 2.f, (unsigned)(b * 0.82f), off ? col::dim : col::ink);
            return r;
        };
        // top row: in-game tools. Suggestion is one-shot per turn (greys once used until you move);
        // the per-player remaining count lives on each player's board strip (a bulb + number).
        { // Suggestion: same neutral styling as the other tool buttons (Reasoning), plus the blue bulb --
          // the suggestion symbol -- sized to the label, so it's tied to the strip/history by the icon.
            bool off = !g.canSuggest();
            sf::FloatRect rs({x0, r1}, {bw2, btnH});
            box(rs, (!off && rs.contains(mo)) ? col::btnHover : col::panel2, col::separator);
            unsigned fs = (unsigned)(b * 0.82f);
            float lw = 0.f;
            if (haveFont_) { sf::Text t(font_, std::string("Suggestion"), fs); lw = t.getLocalBounds().size.x; }
            float rg = b * 0.34f, gap = b * 0.34f, gw = 2.f * rg + gap + lw; // bulb glass sized ~ the text height
            float gx = x0 + (bw2 - gw) / 2.f, mid = r1 + btnH / 2.f;
            bulb(gx + rg, mid, rg, off ? col::dim : col::hint, off ? col::dim : col::stoneEdge);
            text("Suggestion", gx + 2.f * rg + gap, mid - fs * 0.62f, fs, off ? col::dim : col::ink);
            sideHit_.btnSuggest = rs;
        }
        sideHit_.btnAnalysis = act(x0 + bw2 + bgap, r1, "Details", debug, !debug && !g.viewingReasoning()); // greyed only when it can't open; an open panel stays lit so it can always close
        // bottom row: session controls; New game is the primary action (accent fill)
        sf::FloatRect ng({x0, r2}, {bw2, btnH});
        box(ng, ng.contains(mo) ? col::accentHover : col::accent, col::accent);
        centerText("New game", ng.position.x + bw2 / 2.f, r2 + btnH / 2.f, (unsigned)(b * 0.82f), col::accentInk);
        sideHit_.btnNew = ng;
        sideHit_.btnMenu = act(x0 + bw2 + bgap, r2, "Menu", false, false);
    }
    float regionBot = actTop - b * 0.8f;

    // ---- section header row: the label (MOVES / DETAILS) plus the move navigation, shared by both
    // views so they read the same and you can step through moves from either. ----
    text(debug ? "DETAILS" : "MOVES", x0, y + 2, labelFS, col::label);
    float nb = b * 1.7f, ng = 6.f, nx = x0 + innerW - 4.f * nb - 3.f * ng;
    auto navBtn = [&](float bx, const char* gl, bool enabled) -> sf::FloatRect {
        sf::FloatRect r({bx, y - 3}, {nb, b * 1.6f});
        bool hov = enabled && r.contains(mo);
        box(r, col::panel2, hov ? col::accent : col::separator);
        centerText(gl, bx + nb / 2.f, y - 3 + b * 0.8f, (unsigned)(b * 0.8f), enabled ? col::ink : col::dim);
        return r;
    };
    bool canBack = live ? !g.history.empty() : (g.viewPly > 1); // earliest reviewable position is the first move
    bool canFwd = !live && (g.viewPly < (int)g.history.size() || !g.over()); // nothing forward past the last move once finished
    sideHit_.navFirst = navBtn(nx, "|<", canBack);
    sideHit_.navBack = navBtn(nx + (nb + ng), "<", canBack);
    sideHit_.navNext = navBtn(nx + 2 * (nb + ng), ">", canFwd);   // >| lands on the last MOVE, not the end screen
    sideHit_.navLive = navBtn(nx + 3 * (nb + ng), ">|", canFwd);
    // (No spelled-out grade here anymore: each row's glyph -- ! · ?! ? ?? × -- already says it, and the
    // full word lives in the Detail VERDICT. The full name for a glyph is a click away, not a legend.)
    y += b * 2.f;

    // ===== DETAILS view: the framed data behind the selected move -- the move's facts, the ranked
    // TOP MOVES, and the GRADING verdict. (Its predicted line is drawn on the board.) =====
    if (debug) {
        sideHit_.moves = sideHit_.scrollTrack = sideHit_.scrollThumb = {};
        box({{x0, y}, {innerW, regionBot - y}}, col::panel2, col::separator);
        float ax = x0 + 12.f, iw = innerW - 24.f, ay = y + 10.f;
        unsigned kfs = (unsigned)(b * 0.74f);
        float rowH4 = b * 1.4f;
        auto secLabel = [&](const std::string& t) { text(t, ax, ay, (unsigned)(b * 0.72f), col::label); ay += b * 1.3f; };
        auto pairRow = [&](const char* k1, const std::string& v1, const char* k2, const std::string& v2) {
            text(k1, ax, ay, kfs, col::dim);
            text(v1, ax + iw * 0.26f, ay, (unsigned)(b * 0.82f), col::ink);
            if (k2) {
                text(k2, ax + iw * 0.52f, ay, kfs, col::dim);
                text(v2, ax + iw * 0.74f, ay, (unsigned)(b * 0.82f), col::ink);
            }
            ay += rowH4;
        };

        // Reasoning for the SELECTED move (the one that produced the viewed position), not
        // just the latest -- so navigating history shows each move's own reasoning. At the
        // live position nothing is selected (the current turn), so there is no move to explain.
        SearchResult emptySearch;
        bool haveMove = g.moveSelected();
        const SearchResult& s = (haveMove && g.viewPly <= (int)g.searches.size())
                                    ? g.searches[g.viewPly - 1] : emptySearch;
        const SearchResult& own = (haveMove && g.viewPly <= (int)g.ownSearches.size()) ? g.ownSearches[g.viewPly - 1] : emptySearch;
        if (!haveMove) { // Detail closes when you return to the live turn, so this is only a safety net
            secLabel("DETAILS");
            text("no move selected", ax, ay, smallFS, col::dim);
            return;
        }

        // One search's stats + ranked candidates, the played move banded. Called once for most moves, and
        // twice for a weak AI (its own shallow search, then the full-depth grading search).
        auto searchBlock = [&](const std::string& label, const SearchResult& sr, int rowCap, float bottom) {
            secLabel(label);
            pairRow("depth", std::to_string(sr.depthReached), "nodes", fmtNodes(sr.nodes));
            // (no "score"/"time" rows: the score is the top candidate's, shown below; the time is in the facts line)
            ay += b * 0.25f;
            float barX = ax + iw * 0.30f, barW2 = iw * 0.42f, barH = b * 0.5f;
            for (int i = 0; i < (int)sr.rootScores.size() && i < rowCap && ay < bottom - rowH4; ++i) {
                int pos = sr.rootScores[i].first, sc = sr.rootScores[i].second;
                bool top = (i == 0); // the played move is always the top one now -- no separate banding needed
                float frac = std::clamp((float)(winPct(sc) / 100.0), 0.f, 1.f);
                text(coord(pos % N, pos / N), ax, ay, smallFS, top ? col::ink : col::dim);
                sf::FloatRect tr({barX, ay + (rowH4 - barH) / 2.f - 1.f}, {barW2, barH});
                box(tr, col::panel, col::separator);
                rect({tr.position, {barW2 * frac, barH}}, top ? col::accent : sf::Color(96, 100, 107));
                char wpb[16]; // one decimal so near-equal candidates don't collapse to the same integer
                if (sc >= WIN_SCORE - 1000) std::snprintf(wpb, sizeof wpb, "WIN");
                else if (sc <= -(WIN_SCORE - 1000)) std::snprintf(wpb, sizeof wpb, "LOSS");
                else std::snprintf(wpb, sizeof wpb, "%.1f%%", winPct(sc)); // same win% the bar shows
                text(wpb, barX + barW2 + 8.f, ay, kfs, top ? col::ink : col::dim);
                ay += rowH4;
            }
            ay += b * 0.5f;
        };

        // Which move is being inspected -- named at the top, so the grade/analysis below has a subject,
        // with this move's own facts underneath: time taken, pairs captured, whether a suggestion was used.
        {
            const MoveRec& im = g.history[g.viewPly - 1];
            // The move under inspection as labelled rows -- consistent with the rest of the panel (no icon
            // title to hand-align): who played it, which ply, and where.
            pairRow("player", side(im.player), "move", std::to_string(g.viewPly));
            pairRow("coord", coord(im.x, im.y), nullptr, "");
            // this move's facts, each with an explicit label -- the whole point of Detail
            char fb[24];
            if (im.ms >= 1000.0) std::snprintf(fb, sizeof fb, "%.1f s", im.ms / 1000.0);
            else std::snprintf(fb, sizeof fb, "%.0f ms", im.ms);
            if (im.captured > 0) { char cb[16]; std::snprintf(cb, sizeof cb, "%d", im.captured / 2); pairRow("time", fb, "captured", cb); }
            else pairRow("time", fb, nullptr, "");
            if (im.assisted) pairRow("suggestion", "used", nullptr, "");
            ay += b * 0.4f;
        }

        const MoveRec& vm = g.history[g.viewPly - 1];
        bool downgrade = vm.rating != R_UNRATED && vm.rating != R_BEST && !s.rootScores.empty(); // a graded loss
        // Reserve the bottom for GRADING so the reasoning candidates can't crowd the verdict off-panel:
        // its label + depth/nodes + (grade | unrated) + (2 breakdown rows when a downgrade).
        float gradeRows = 1.f + (vm.rating == R_UNRATED ? 1.f : 1.f + (downgrade ? 1.f : 0.f));
        float gradeReserve = b * 1.45f + gradeRows * rowH4;

        // ===== TOP MOVES (first) -- the AI's OWN search, ranked with win chances: the position's best moves
        // (it plays #1). Position analysis, like an engine's multi-line output -- not a justification of a
        // choice. Shown only for AI moves; a human move has no engine search of its own. =====
        if (own.depthReached > 0)
            searchBlock("TOP MOVES", own, 8, regionBot - gradeReserve);

        // ===== GRADING (last) -- the full-depth check that rated the move: its own search metrics, the
        // verdict, and the numbers the verdict is built from so the grade is auditable. No candidate list
        // here (that is reasoning); grading is a conclusion. =====
        secLabel("GRADING");
        pairRow("depth", std::to_string(s.depthReached), "nodes", fmtNodes(s.nodes)); // the grade search (full depth)
        if (vm.rating == R_UNRATED) {
            text("unrated", ax, ay, smallFS, col::dim); // graded but couldn't be scored (e.g. far from every stone)
            ay += rowH4;
        } else {
            // Reference + the gap to it read first -- the best move and the win% the played move gave up vs
            // it -- and the grade, the verdict derived from that gap, is the last line (kept at the left so
            // it sits consistently whether or not a downgrade row precedes it).
            if (downgrade) {
                int bestScore = s.rootScores[0].second, playedScore = bestScore - vm.loss;
                double dropd = winPct(bestScore) - winPct(playedScore);
                if (dropd < 0.0) dropd = 0.0;
                // One decimal keeps the shown drop consistent with the grade band (a 9.6 Good vs a 10.4
                // Inaccuracy no longer both read "10%"); a downgrade always gave up something, so an
                // immeasurably small drop shows "<0.1%", never a misleading "0%".
                char db[16];
                if (dropd < 0.05) std::snprintf(db, sizeof db, "<0.1%%");
                else std::snprintf(db, sizeof db, "%.1f%%", dropd);
                pairRow("best", coord(s.rootScores[0].first % N, s.rootScores[0].first / N), "win drop", std::string(db));
            }
            text("grade", ax, ay, kfs, col::dim);
            text(ratingLabel(vm.rating), ax + iw * 0.26f, ay, (unsigned)(b * 0.82f), ratingColor(vm.rating));
            ay += rowH4;
        }
        return;
    }

    // ---- move list (fills the space down to the action buttons) ----
    float listTop = y;
    float listBot = regionBot;
    float rowH = std::clamp(b * 1.7f, 20.f, 30.f);
    if (listBot < listTop + rowH) listBot = listTop + rowH;
    sf::FloatRect listArea({x0, listTop}, {innerW, listBot - listTop});
    box(listArea, col::panel2, col::separator);
    // The record includes a trailing PENDING slot for the current turn (the move about to
    // be played), unless the game is over -- so the live position is a visible, clickable
    // row, not just the absence of a selection.
    int slots = (int)g.history.size() + (g.over() ? 0 : 1);
    int totalRows = (slots + 1) / 2;
    int visRows = std::max(1, (int)((listArea.size.y - 4.f) / rowH));
    int maxFirst = std::max(0, totalRows - visRows);
    int curRow = g.viewPly > 0 ? (g.viewPly - 1) / 2 : 0;
    // Follow behaviour: on history NAVIGATION, reveal the viewed move. When a new move is
    // committed, only pin to the bottom if the user was already there -- so scrolling up
    // to review isn't yanked back down by ongoing live play. (A shrinking count = reset.)
    if (totalRows < prevHist_) { prevHist_ = totalRows; followTail_ = true; }
    if (totalRows > prevHist_) {              // a new move landed
        if (followTail_) moveScroll_ = maxFirst;
        prevHist_ = totalRows;
    } else if (g.viewPly != prevViewPly_) {   // navigating history
        if (curRow < moveScroll_) moveScroll_ = curRow;
        else if (curRow >= moveScroll_ + visRows) moveScroll_ = curRow - visRows + 1;
    }
    prevViewPly_ = g.viewPly;
    moveScroll_ = std::clamp(moveScroll_, 0, maxFirst);
    followTail_ = (moveScroll_ >= maxFirst); // are we pinned to the newest move?
    int firstRow = moveScroll_;
    bool hasBar = totalRows > visRows;
    float barW = hasBar ? 9.f : 0.f;
    float lx = x0 + 1.f, lw = innerW - 2.f; // stay inside the list's 1px border (don't paint over it)
    float noW = std::clamp((lw - barW) * 0.14f, 26.f, 42.f), mcw = (lw - barW - noW) / 2.f;
    float ry = listTop + 2.f;
    // A left gutter for the assisted-move bulb -- reserved (so coordinates stay aligned) only when the
    // game has assisted moves. The bulb sits BEFORE the coordinate: you take the hint, then play the move.
    bool anyAssisted = false;
    for (const MoveRec& mv : g.history) if (mv.assisted) { anyAssisted = true; break; }
    float coordOff = anyAssisted ? 16.f : 9.f;
    for (int r = firstRow; r < firstRow + visRows && r < totalRows; ++r) {
        rect({{lx, ry}, {noW, rowH}}, col::panel); // number gutter
        std::snprintf(buf, sizeof buf, "%d", r + 1);
        text(buf, lx + 7, ry + (rowH - smallFS) / 2.f - 2.f, smallFS, col::dim);
        for (int c = 0; c < 2; ++c) {
            int hm = r * 2 + c, nMoves = (int)g.history.size();
            if (hm > nMoves || (hm == nMoves && g.over())) break;
            float cxp = lx + noW + c * mcw;
            if (hm == nMoves) { // the pending slot: the current turn. Colour is the column (as for every
                                // played move), so no stone here -- it lands in the side-to-move's column.
                if (g.isLive()) { rect({{cxp, ry}, {mcw, rowH}}, col::accentSoft); rect({{cxp, ry}, {2.f, rowH}}, col::accent); }
                text(g.isAiTurn() ? "computing" : "to play", cxp + coordOff, ry + (rowH - smallFS) / 2.f - 2.f, smallFS, g.isLive() ? col::accent : col::dim);
                continue;
            }
            const MoveRec& m = g.history[hm];
            bool sel = (!g.isLive() && g.viewPly - 1 == hm); // no played move highlighted while live (the current turn)
            // grade as the row's background tint (green = best ... red = blunder): intuitive, scannable, no
            // legend. Post-game (or AI-vs-AI) only. Selection reads via the left accent bar, so they coexist.
            if (g.analysisShown() && m.rating != R_UNRATED) {
                sf::Color gc = ratingColor(m.rating); gc.a = sel ? 110 : 55; // a touch stronger on the selected row
                rect({{cxp, ry}, {mcw, rowH}}, gc);
            } else if (sel) {
                rect({{cxp, ry}, {mcw, rowH}}, col::accentSoft);
            }
            if (sel) rect({{cxp, ry}, {2.f, rowH}}, col::accent); // left bar = the selected move
            std::string sc = coord(m.x, m.y);
            float scw = 0.f;
            if (haveFont_) { sf::Text pr(font_, sc, smallFS); scw = pr.getLocalBounds().size.x; }
            if (m.assisted) // hint precedes the move: a bulb in the left gutter, BEFORE the coordinate
                bulb(cxp + 8.f, ry + rowH / 2.f, 4.5f, col::hint, col::stoneEdge);
            text(sc, cxp + coordOff, ry + (rowH - smallFS) / 2.f - 2.f, smallFS, col::ink);
            float cursorX = cxp + coordOff + scw + 9.f; // captures flow after the coordinate
            if (m.captured) { // capture stones, one per pair taken, in the captured stones' colour
                sf::Color capCol = m.player == BLACK ? col::whiteStone : col::blackStone;
                int pairs = m.captured / 2;
                for (int k = 0; k < pairs; ++k)
                    disc(cursorX + 3.f + k * 8.f, ry + rowH / 2.f, 2.8f, capCol, 1.f, col::stoneEdge); // rim so black reads
                cursorX += pairs * 8.f + 8.f;
            }
            // time (dim): a separate performance metric, isolated in a right-aligned column -- far
            // from the grade so a duration and a verdict never read as related.
            char tb[16];
            if (m.ms >= 1000.0) std::snprintf(tb, sizeof tb, "%.1fs", m.ms / 1000.0);
            else std::snprintf(tb, sizeof tb, "%.0fms", m.ms);
            unsigned tfs = (unsigned)std::max(9.f, smallFS * 0.85f);
            float tW = 0.f;
            if (haveFont_) { sf::Text tt(font_, std::string(tb), tfs); tW = tt.getLocalBounds().size.x; }
            text(tb, cxp + mcw - 10.f - tW, ry + (rowH - tfs) / 2.f - 1.f, tfs, col::dim);
        }
        ry += rowH;
    }
    // scrollbar (only when the list overflows)
    if (hasBar) {
        float tx = lx + lw - barW + 1.f;
        sf::FloatRect track({tx, listTop + 2.f}, {barW - 2.f, listArea.size.y - 4.f});
        rect(track, col::bg);
        float thumbH = std::max(20.f, track.size.y * (float)visRows / (float)totalRows);
        float thumbY = track.position.y + (maxFirst > 0 ? (float)firstRow / (float)maxFirst : 0.f) * (track.size.y - thumbH);
        sf::FloatRect thumb({tx, thumbY}, {barW - 2.f, thumbH});
        box(thumb, sf::Color(96, 100, 107), col::separator);
        sideHit_.scrollTrack = track; sideHit_.scrollThumb = thumb;
    } else {
        sideHit_.scrollTrack = {}; sideHit_.scrollThumb = {};
    }
    sideHit_.moves = listArea; sideHit_.rowH = rowH; sideHit_.noW = noW;
    sideHit_.firstRow = firstRow; sideHit_.rows = visRows; sideHit_.totalRows = totalRows;
}

void Gui::drawBanner(Game& g, const Layout& L, const std::vector<Button>& endBtns) {
    bool draw = g.state == G_DRAW;
    int shown = g.state == G_BLACK_WON ? BLACK : g.state == G_WHITE_WON ? WHITE : g.toMove;
    rect({{L.bx, L.by}, {L.bw, L.bh}}, sf::Color(12, 13, 16, 150)); // dim the whole board behind the result
    sf::FloatRect c = bannerCardRect(L);                            // a centred card, styled like the panels
    rect(c, col::panel);
    box(c, sf::Color::Transparent, col::separator, 1.f);
    float cx = c.position.x + c.size.x / 2.f;
    centerText(draw ? "Draw" : std::string(side(shown)) + " wins", cx, c.position.y + c.size.y * 0.30f,
               (unsigned)std::clamp(c.size.x * 0.11f, 24.f, 46.f), col::ink);
    centerText(g.winReason, cx, c.position.y + c.size.y * 0.52f,
               (unsigned)std::clamp(c.size.x * 0.048f, 13.f, 19.f), col::dim);
    sf::Vector2f mo = mouse();
    for (auto& btn : endBtns) button(btn, btn.rect.contains(mo), &btn == &endBtns[0]);
}

} // namespace gk
