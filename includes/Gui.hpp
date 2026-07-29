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
    float ox, oy, cell, stoneR; // board origin, intersection spacing, stone radius
    float bx, by, bw, bh;       // board rectangle
    float panelX, panelW;       // vertical info panel to the right of the board
};

struct Button { sf::FloatRect rect; std::string label; };
struct Switch { sf::FloatRect human, ai; }; // two-segment Human/AI toggle

struct MenuLayout {
    Switch black, white;
    Button start, quit;
    float titleY, subtitleY, blackY, whiteY, segFont, labelFont;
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

    void drawMenu(const MenuLayout&, PType black, PType white);
    void drawGame(Game&, const Layout&, bool debug, double lastTurnMs, double turnSeconds,
                  const std::vector<Button>& endBtns);

private:
    sf::Font font_;
    bool haveFont_ = false;

    // primitives / widgets
    void text(const std::string&, float x, float y, unsigned size, sf::Color);
    void centerText(const std::string&, float cx, float cy, unsigned size, sf::Color);
    void disc(float x, float y, float r, sf::Color fill, float outline = 0.f,
              sf::Color outlineColor = sf::Color::Transparent);
    void rect(sf::FloatRect, sf::Color);
    void button(const Button&, bool hover, bool primary);
    void switchControl(const Switch&, PType selected, unsigned fs);

    // game-screen sections
    void drawBoard(Game&, const Layout&, bool debug, std::vector<std::pair<int, int>>& pv);
    void drawPanel(Game&, const Layout&, bool debug, double lastTurnMs, double turnSeconds,
                   const std::vector<std::pair<int, int>>& pv);
    void drawBanner(Game&, const Layout&, const std::vector<Button>& endBtns);
};

} // namespace gk
