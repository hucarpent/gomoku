NAME			:= Gomoku

CXX				:= c++
CXXFLAGS		:= -Wall -Wextra -std=c++20 -O3 -pthread

SRCS_DIR		:= srcs
OBJS_DIR		:= objs
DEPS_DIR		:= .deps

SRCS			:= main.cpp Gui.cpp Game.cpp Goban.cpp Engine.cpp
OBJS			:= $(addprefix $(OBJS_DIR)/, $(SRCS:.cpp=.o))
HEADERS			:= includes/Goban.hpp includes/Engine.hpp includes/Game.hpp includes/Gui.hpp

# Fedora ships SFML 2, while this project uses the SFML 3 API.  Keep a
# verified, project-local SFML release so no root package installation is
# required.  The official Linux binary is currently published for x86_64.
SFML_VERSION	:= 3.1.0
SFML_NAME		:= SFML-$(SFML_VERSION)
SFML_DIR		:= $(DEPS_DIR)/$(SFML_NAME)
SFML_ARCHIVE	:= $(DEPS_DIR)/$(SFML_NAME)-linux-gcc-64-bit.tar.gz
SFML_URL		:= https://github.com/SFML/SFML/releases/download/$(SFML_VERSION)/$(SFML_NAME)-linux-gcc-64-bit.tar.gz
SFML_SHA256		:= d2ac8bb63aee77b833d84fcdbc489dbdf17f57f2c8fe2216e6b02996875377e3
SFML_READY		:= $(SFML_DIR)/.ready

CPPFLAGS		:= -I includes -I $(SFML_DIR)/include \
				   -DGK_BUNDLED_FONT=\"$(SFML_DIR)/examples/text/resources/NotoSerif-Regular.ttf\"
LDFLAGS			:= -L $(SFML_DIR)/lib -Wl,-rpath,'$$ORIGIN/$(SFML_DIR)/lib'
LDLIBS			:= -lsfml-graphics -lsfml-window -lsfml-system

# Some Fedora workstations transparently wrap c++ with ccache.  Keeping its
# cache in the project avoids failures when the user's home cache is read-only.
export CCACHE_DIR := $(abspath $(DEPS_DIR)/ccache)

all: $(NAME)

$(NAME): $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $@ $(LDFLAGS) $(LDLIBS)

$(OBJS_DIR)/%.o: $(SRCS_DIR)/%.cpp $(HEADERS) $(SFML_READY) | $(OBJS_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(SFML_READY): $(SFML_ARCHIVE)
	@echo "Extracting $(SFML_NAME)..."
	@tar -xzf $< -C $(DEPS_DIR)
	@touch $@

$(SFML_ARCHIVE): | check-fedora-tools $(DEPS_DIR)
	@echo "Downloading $(SFML_NAME)..."
	@curl --fail --location --retry 3 --output $@.tmp $(SFML_URL)
	@printf '%s  %s\n' '$(SFML_SHA256)' '$@.tmp' | sha256sum --check -
	@mv $@.tmp $@

check-fedora-tools:
	@command -v c++ >/dev/null || { echo "Error: install a C++ compiler with: sudo dnf install gcc-c++"; exit 1; }
	@command -v curl >/dev/null || { echo "Error: install curl with: sudo dnf install curl"; exit 1; }
	@command -v tar >/dev/null || { echo "Error: install tar with: sudo dnf install tar"; exit 1; }
	@command -v sha256sum >/dev/null || { echo "Error: install coreutils with: sudo dnf install coreutils"; exit 1; }
	@test "$$(uname -s)" = Linux || { echo "Error: this automatic toolchain targets Fedora Linux."; exit 1; }
	@test "$$(uname -m)" = x86_64 || { echo "Error: the official SFML binary used here requires x86_64."; exit 1; }

$(OBJS_DIR) $(DEPS_DIR):
	mkdir -p $@

clean:
	rm -rf $(OBJS_DIR)

fclean: clean
	rm -f $(NAME)

# Explicitly remove downloaded third-party dependencies too.
distclean: fclean
	rm -rf $(DEPS_DIR)

re: fclean
	$(MAKE) all

# Rule-correctness test suite (no SFML needed).
test: | $(OBJS_DIR)
	$(CXX) -I includes $(CXXFLAGS) srcs/Goban.cpp srcs/Engine.cpp srcs/Game.cpp tests/goban_tests.cpp -o $(OBJS_DIR)/goban_tests
	$(OBJS_DIR)/goban_tests

# Search tactics + depth/speed benchmark (no SFML needed).
bench: | $(OBJS_DIR)
	$(CXX) -I includes $(CXXFLAGS) srcs/Goban.cpp srcs/Engine.cpp tests/engine_bench.cpp -o $(OBJS_DIR)/engine_bench
	$(OBJS_DIR)/engine_bench

.PHONY: all clean fclean distclean re test bench check-fedora-tools
