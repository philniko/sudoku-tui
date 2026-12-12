# sudoku

Terminal sudoku with vim keys. C++20 + ncurses.

## Build

    make

## Load a puzzle

A puzzle is 81 cells read left to right, top to bottom: `1`-`9` are givens,
`0` or `.` are empty. Spaces and `| - +` are ignored, so pasted grids work too.

    ./sudoku 530070000600195000098000060800060003400803001700020006060000280000419005000080079
    ./sudoku puzzle.txt
    echo 5300700006... | ./sudoku
    ./sudoku                      # opens a :e prompt: paste and press Enter

Inside the app, `:e <puzzle or file>` loads another one.

## Keys

A guide under the grid shows the keys for the current mode (and what the next
key does after `r`, `f` or `g`). It is hidden when the terminal is too short.

| Normal mode | |
|---|---|
| `h j k l`, arrows | move (with counts: `3j`) |
| `0` `^` `$` | first / first / last column |
| `gg` `G` `{n}G` | top row / bottom row / row n |
| `w` `b` | next / previous empty cell |
| `f{d}` `F{d}` `;` `,` | next / previous cell holding digit d, repeat; if d isn't on the board yet, highlights its pencil marks until you move |
| `r{d}` | set cell to d |
| `x` | clear cell |
| `u` `Ctrl-r` | undo / redo |
| `i` | insert mode: digits place values |
| `p` | pencil mode: digits toggle notes |
| `?` | help |

In insert and pencil mode: `1`-`9` place a value or toggle a note, `x` / `0` /
Backspace clear, `hjkl` moves, `Tab` switches between the two, `Esc` returns to
normal mode.

| Commands | |
|---|---|
| `:e <puzzle\|file>` | load a puzzle |
| `:check` | count mistakes and jump to the first |
| `:fill` | fill every cell's pencil marks |
| `:reset` | clear everything you entered |
| `:set nohlsame` | turn off the background on cells holding the cursor's digit |
| `:q` | quit |

On/off options work like vim: `:set hlsame` turns it back on, `:set hlsame!`
toggles it, and `:set hlsame?` shows it. The cursor cell is always highlighted.

Placing a digit removes it from the pencil marks of the cell's row, column and
box. Wrong digits that clash with another cell show in red; all cells holding
the digit under the cursor are highlighted. In insert and pencil mode the
highlighted digit stays the one you entered the mode with, however you move,
until you go back to normal mode.

## Look

The colors are [Rosé Pine Moon](https://rosepinetheme.com/palette). On
terminals that allow redefining colors (or support direct color) they are
exact; otherwise the nearest xterm-256 colors are used, which turns the purple
backgrounds gray. Set `SUDOKU_COLORS=256` to force that fallback if your
terminal claims to support redefining colors but shows them wrong.

The grid is a fixed size: 7×3 cells, 73 columns by 37 rows. It needs a
terminal at least 73×39; smaller terminals get a compact grid without pencil
marks.
