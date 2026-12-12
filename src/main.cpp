#include "app.hpp"

#define NCURSES_NOMACROS
#include <ncurses.h>
#include <unistd.h>

#include <clocale>
#include <cstdio>
#include <iostream>
#include <iterator>
#include <string>

namespace {

void usage() {
    std::cout << "usage: sudoku [PUZZLE | FILE]\n"
                 "       echo PUZZLE | sudoku\n"
                 "\n"
                 "PUZZLE is 81 cells read left to right, top to bottom: digits 1-9 are\n"
                 "givens, 0 or . are empty. Spaces and | - + are ignored, so a pasted\n"
                 "grid works too. With no puzzle, the app opens with a :e prompt to paste\n"
                 "one into. Press ? inside the app for keys.\n";
}

}  // namespace

int main(int argc, char** argv) {
    std::string source;
    if (argc > 1) {
        const std::string first = argv[1];
        if (first == "-h" || first == "--help") {
            usage();
            return 0;
        }
        for (int i = 1; i < argc; ++i) {
            if (i > 1) source += ' ';
            source += argv[i];
        }
    } else if (!isatty(STDIN_FILENO)) {
        source.assign(std::istreambuf_iterator<char>(std::cin), {});
    }

    sudoku::App app;
    if (!source.empty()) {
        if (const std::string err = app.load(source); !err.empty()) {
            std::cerr << "sudoku: " << err << '\n';
            return 1;
        }
    }

    std::setlocale(LC_ALL, "");

    // When the puzzle came through a pipe, stdin is not the keyboard: talk to
    // the terminal directly instead.
    FILE* tty = nullptr;
    SCREEN* screen = nullptr;
    if (isatty(STDIN_FILENO)) {
        initscr();
    } else {
        tty = std::fopen("/dev/tty", "r+");
        if (!tty || !(screen = newterm(nullptr, tty, tty))) {
            std::cerr << "sudoku: cannot open the terminal\n";
            return 1;
        }
        set_term(screen);
    }
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    set_escdelay(25);
    curs_set(0);

    app.run();

    endwin();
    if (screen) delscreen(screen);
    if (tty) std::fclose(tty);
    return 0;
}
