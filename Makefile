CXX      ?= g++
CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Wpedantic
# macOS has no libncursesw: its libncurses already handles wide characters.
NCURSES_FALLBACK := $(if $(filter Darwin,$(shell uname -s)),-lncurses,-lncursesw)
LDLIBS   := $(shell pkg-config --libs ncursesw 2>/dev/null || echo $(NCURSES_FALLBACK))

SRC := $(wildcard src/*.cpp)
OBJ := $(SRC:src/%.cpp=build/%.o)

sudoku: $(OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDLIBS)

build/%.o: src/%.cpp $(wildcard src/*.hpp) | build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

build:
	mkdir -p build

clean:
	rm -rf build sudoku

.PHONY: clean
