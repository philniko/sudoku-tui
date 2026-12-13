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

There is no normal mode: you are always in insert or pencil mode, and every
key works in both. The bottom line shows which one you're in.

| Keys | |
|---|---|
| `1`-`9` | place a value (insert) / toggle a note (pencil) |
| `i` `p` `Tab` | insert mode / pencil mode / switch between them |
| `x` Backspace | clear cell |
| `h j k l`, arrows | move |
| `0` `^` `$` | first / first / last column |
| `gg` `G` | top row / bottom row |
| `w` `b` | next / previous empty cell |
| `f{d}` `F{d}` `;` `,` | next / previous cell holding digit d, repeat; if d isn't on the board yet, highlights its pencil marks until you move |
| `r{d}` | set cell to d (handy in pencil mode) |
| `u` `Ctrl-r` | undo / redo |
| `?` | help |

`Esc` cancels a half-typed `r`, `f` or `g`, and leaves the command line.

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
the digit under the cursor are highlighted. On an empty cell the last
highlighted digit stays, so you can see where it fits while you fill in.

## Look

The colors are [Rosé Pine Moon](https://rosepinetheme.com/palette). On
terminals that allow redefining colors (or support direct color) they are
exact; otherwise the nearest xterm-256 colors are used, which turns the purple
backgrounds gray. Set `SUDOKU_COLORS=256` to force that fallback if your
terminal claims to support redefining colors but shows them wrong.

The grid is a fixed size: 7×3 cells, 73 columns by 37 rows. It needs a
terminal at least 73×39; smaller terminals get a compact grid without pencil
marks.
