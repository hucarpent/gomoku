#pragma once

#include "Game.hpp"
#include <SFML/Graphics.hpp>
#include <string>
#include <vector>

// SFML front-end. The Gui owns the window and font and does all rendering;
// main() just runs the event loop and calls drawMenu()/drawGame(). Keeping the
// drawing here is what keeps main() short and readable.
namespace gk {

// Responsive geometry for the board + side panel, recomputed from window size.
struct Layout {
    float ox, oy, cell, stoneR;       // board origin, intersection spacing, stone radius
    float bx, by, bw, bh;             // board rectangle
    sf::FloatRect evalBar;            // evaluation bar, just left of the board
    sf::FloatRect topStrip, botStrip; // player strips above / below the board
    float panelX, panelW;             // vertical info panel to the right of the board
};

// Clickable regions of the sidebar, recomputed each frame while drawing so main()
// can hit-test them on the next event (immediate-mode style).
struct SideHit {
    sf::FloatRect navFirst, navBack, navNext, navLive;      // move-navigation buttons
    sf::FloatRect moves;                                    // move-list area
    float rowH = 0.f, noW = 0.f; int firstRow = 0, rows = 0, totalRows = 0; // move-list geometry
    sf::FloatRect scrollTrack, scrollThumb;                 // move-list scrollbar (empty if it all fits)
    sf::FloatRect btnNew, btnSuggest, btnAnalysis, btnMenu; // action buttons
};

struct Button { sf::FloatRect rect; std::string label; };
struct Switch { sf::FloatRect human, ai; };            // two-segment Human/AI toggle
struct DiffSwitch { sf::FloatRect easy, med, hard; };  // three-segment difficulty toggle

struct MenuLayout {
    sf::FloatRect blackCard, whiteCard; // per-player setup cards
    Switch black, white;
    DiffSwitch blackDiff, whiteDiff;
    DiffSwitch hints, clock;            // global handicap toggles (human players): hint cap + game clock
    Button start, quit;
    float titleY, segFont, labelFont;
};

class Gui {
public:
    Gui();
    sf::RenderWindow window;

    bool isOpen() const { return window.isOpen(); }
    sf::Vector2f size() const;
    sf::Vector2f mouse() const;

    Layout layout() const;                         // board/panel geometry for this frame
    MenuLayout menuLayout() const;                 // menu widget geometry for this frame
    std::vector<Button> endButtons(const Layout&) const;

    void beginFrame();                             // match view to window, clear
    void endFrame() { window.display(); }

    void drawMenu(const MenuLayout&, PType black, PType white, Difficulty blackDiff, Difficulty whiteDiff,
                  int hintCap, double clockMs);
    void drawGame(Game&, const Layout&, bool debug, const std::vector<Button>& endBtns);

    const SideHit& sideHit() const { return sideHit_; } // clickable sidebar regions from the last frame
    void scrollMoves(int rows) { moveScroll_ += rows; }  // wheel: shift the move-list window
    void setMoveScroll(int firstRow) { moveScroll_ = firstRow; } // scrollbar drag: jump to a row

private:
    sf::Font font_;
    bool haveFont_ = false;
    SideHit sideHit_;
    int moveScroll_ = 0;    // first visible move-list row (clamped while drawing)
    int prevViewPly_ = -1;  // detects viewPly changes, to reveal the move on navigation
    int prevHist_ = 0;      // move-row count last frame, to tell a new move from navigation
    bool followTail_ = true; // pin the list to the newest move until the user scrolls up

    // primitives / widgets
    void text(const std::string&, float x, float y, unsigned size, sf::Color);
    void centerText(const std::string&, float cx, float cy, unsigned size, sf::Color);
    void disc(float x, float y, float r, sf::Color fill, float outline = 0.f,
              sf::Color outlineColor = sf::Color::Transparent);
    void bulb(float cx, float cy, float r, sf::Color glass, sf::Color cap); // suggestion icon (strips + move list)
    void rect(sf::FloatRect, sf::Color);
    void box(sf::FloatRect, sf::Color fill, sf::Color border, float thick = 1.f); // filled rect + inner border
    void button(const Button&, bool hover, bool primary);
    void switchControl(const Switch&, PType selected, unsigned fs);
    void triControl(const DiffSwitch&, const char* l0, const char* l1, const char* l2,
                    int selected, bool enabled, unsigned fs); // generic 3-segment toggle

    // game-screen sections
    void drawStrip(Game&, const sf::FloatRect&, int color, bool active);
    void drawEval(Game&, const Layout&);
    void drawBoard(Game&, const Layout&, bool debug);
    void drawPanel(Game&, const Layout&, bool debug);
    void drawBanner(Game&, const Layout&, const std::vector<Button>& endBtns);
};

} // namespace gk
