# Gomoku

**A [42 school](https://42.fr) project.** The goal is to write an AI that can beat human players at Gomoku. Written in 2026 as a pair project with jskiba.

This is a Gomoku game with captures, played on a 19x19 board and written in C++20 with an SFML interface. As the subject requires, the AI uses a Min-Max search at least 10 levels deep, averages less than half a second per move, and shows how long each move took.

![The Details view: the AI's top moves with their win chances, and the line it expects as numbered stones](docs/screenshot.png)

## Rules

Two players take turns placing a stone. On top of the classic five in a row:

- **Captures**: flanking exactly two enemy stones (`X O O X`) removes the pair. Capturing five pairs (ten stones) wins the game.
- **Breakable five**: a line of five or more only wins if the opponent can't break it by capturing a pair. If they can, they get one turn to do so. Capturing their fifth pair on that turn also wins them the game.
- **No double-three**: a move that creates two free-threes at once is forbidden, unless it also captures.

Moving into a capture is safe: placing a stone between two enemy stones to complete a pair doesn't lose it.

## Features

- **Any matchup**: human vs AI, two humans on the same computer, or AI vs AI.
- **Three AI levels**: Easy, Medium and Hard search 2, 6 and 10 moves ahead, counting both players' moves.
- **Suggestions**: ask the engine for a move, with an optional limit of three per game.
- **Clock**: optional 5 or 10 minutes per player. Running out of time loses the game.
- **Game review**: step back through every move. Each one is graded from Best to Blunder by a depth-10 search, and each player gets an accuracy score.
- **Details view**: for any move, see the search depth, the number of positions examined, the AI's top candidates with their win chances, and the line it expected next.

In a game with a human player, grades and details stay hidden until the game is over.

## Getting started

### Linux (x86_64)

Requires a C++20 compiler, `make`, `curl` and `tar`.

```bash
make
./Gomoku
```

The first build downloads SFML 3.1.0 into `.deps/` and verifies its checksum, so there is nothing to install system-wide. The Makefile was written for Fedora.

### macOS

The Makefile only builds the game on Linux. On macOS, install SFML 3 with Homebrew and compile directly:

```bash
brew install sfml
c++ -std=c++20 -O3 -pthread -I includes -I "$(brew --prefix sfml)/include" \
    -DGK_BUNDLED_FONT='""' srcs/*.cpp -o Gomoku \
    -L "$(brew --prefix sfml)/lib" -lsfml-graphics -lsfml-window -lsfml-system
./Gomoku
```

### Other targets

```bash
make test       # rule tests (no SFML needed)
make bench      # AI tactics tests and depth-10 timings (no SFML needed)
make clean      # remove object files
make fclean     # clean + remove the executable
make distclean  # fclean + remove the downloaded SFML
make re         # fclean + build
```

`./Gomoku test` plays an AI vs AI game in the terminal, without opening a window, and prints the time and depth of every move.

## Controls

Click an intersection to play. Everything else is available from the side panel or the keyboard:

| Key                | Action                                       |
|--------------------|----------------------------------------------|
| `S`                | Suggest a move                               |
| `←` / `→`          | Previous / next move (or scroll on the board)|
| `Home` / `End`     | First / latest move                          |
| `D`                | Show details for the selected move           |
| `R`                | New game with the same settings              |
| `M` or `Esc`       | Back to the menu                             |

## How the AI works

The engine (`srcs/Engine.cpp`) is a Min-Max search in its negamax form, with alpha-beta pruning. It uses iterative deepening: it searches 1 move ahead, then 2, and so on up to the level's depth, stopping early once it finds a forced win or loss.

**Choosing which moves to search.** A 19x19 board has far too many moves to try them all, so the engine:

1. only considers empty cells next to an existing stone;
2. sorts them by how much they build its own lines, block the opponent's, or capture;
3. keeps the best 16 for the move being played, and the best 4 at every deeper level.

This is what makes depth 10 affordable. The trade-off is that a strong move ranked too low by the sort is never examined. The exception is a breakable five: the limit is lifted so that every capture that could break it is tried.

**Scoring a position.** When the search reaches its full depth, the board is scored from:

- every line of stones, by length and number of open ends;
- pairs already captured, worth more and more as a player nears five;
- pairs that could be captured next move;
- a bonus for holding two major threats at once, since the opponent can only answer one;
- control of the centre, which fades out over the first 16 stones.

**Playing and undoing moves.** The search works on a single board, playing each move and then undoing it instead of copying the board at every step.

**Speed.** Depth is fixed and there is no time cutoff, so move times vary with the position. Over eight AI vs AI games on an Apple M2, Hard averaged about 120 ms per move, with the slowest move taking about 0.7 s.

## Project layout

```
includes/             headers
srcs/
  Goban.cpp           board and rules: captures, double-three, win detection
  Engine.cpp          AI: move selection, search, scoring
  Game.cpp            turns, clock, suggestions, grading, move history
  Gui.cpp             SFML rendering
  main.cpp            window and input loop, terminal self-test
tests/
  goban_tests.cpp     rule tests
  engine_bench.cpp    AI tactics tests and timings
```
