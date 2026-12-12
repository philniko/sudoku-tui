#pragma once

#define NCURSES_NOMACROS
#include <ncurses.h>

// Rosé Pine Moon colors for curses.
namespace sudoku::theme {

// Note is Subtle drawn at partial opacity: it is blended into each background.
enum Fg { Text, Muted, Subtle, Love, Gold, Rose, Pine, Foam, Iris, HighlightHigh, Note, FgCount };
enum Bg { Base, Cursor, Same, Error, ErrorCursor, NoteMatch, BgCount };

// Sets up color pairs. Call once after curses starts. Uses exact colors when
// the terminal supports them, otherwise the nearest of the 256 xterm colors.
// SUDOKU_COLORS=256 forces the approximation.
void init();

// Attribute for drawing with the given foreground on the given background.
attr_t color(Fg fg, Bg bg = Base);

}  // namespace sudoku::theme
