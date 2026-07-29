NAME		= Gomoku

CXX			= c++
CXXFLAGS	= -Wall -Wextra -std=c++20 -O3
INCLUDES	= -I includes -I/opt/homebrew/include
LDFLAGS		= -L/opt/homebrew/lib -lsfml-graphics -lsfml-window -lsfml-system \
			  -Wl,-rpath,/opt/homebrew/lib

SRCS_DIR	= srcs
OBJS_DIR	= objs

SRCS		= main.cpp Gui.cpp Game.cpp Goban.cpp Engine.cpp
OBJS		= $(addprefix $(OBJS_DIR)/, $(SRCS:.cpp=.o))

DEPS		= includes/Goban.hpp includes/Engine.hpp includes/Game.hpp includes/Gui.hpp

all: $(NAME)

$(NAME): $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $(NAME) $(LDFLAGS)

$(OBJS_DIR)/%.o: $(SRCS_DIR)/%.cpp $(DEPS) | $(OBJS_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(OBJS_DIR):
	mkdir -p $(OBJS_DIR)

clean:
	rm -rf $(OBJS_DIR)

fclean: clean
	rm -f $(NAME)

re: fclean all

# Rule-correctness test suite (no SFML needed).
test: | $(OBJS_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) srcs/Goban.cpp tests/goban_tests.cpp -o $(OBJS_DIR)/goban_tests
	$(OBJS_DIR)/goban_tests

# Search tactics + depth/speed benchmark (no SFML needed).
bench: | $(OBJS_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) srcs/Goban.cpp srcs/Engine.cpp tests/engine_bench.cpp -o $(OBJS_DIR)/engine_bench
	$(OBJS_DIR)/engine_bench

.PHONY: all clean fclean re test bench
