#include "app.hpp"

#include "theme.hpp"

#include <langinfo.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace sudoku {

namespace {

using theme::color;

constexpr int kTickMs = 500;
constexpr int kEsc = 27;
constexpr int kCtrlR = 18;
constexpr int kCtrlU = 21;

std::string format_time(int seconds) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "%02d:%02d", seconds / 60, seconds % 60);
    return buf;
}

std::string_view trim(std::string_view s) {
    const auto ws = " \t\r\n";
    const auto begin = s.find_first_not_of(ws);
    if (begin == std::string_view::npos) return {};
    return s.substr(begin, s.find_last_not_of(ws) - begin + 1);
}

bool is_backspace(int key) { return key == KEY_BACKSPACE || key == 127 || key == 8; }
bool is_enter(int key) { return key == '\n' || key == '\r' || key == KEY_ENTER; }

const char* const kHelp[] = {
    "sudoku - vim keys",
    "",
    "NORMAL",
    "  h j k l / arrows   move (takes a count: 3j)",
    "  0 ^ $              first / first / last column",
    "  gg G  {n}G         top row / bottom row / row n",
    "  w b                next / previous empty cell",
    "  f{d} F{d}  ; ,     next / previous cell holding digit d, repeat",
    "  r{d}               set cell to d",
    "  x                  clear cell",
    "  u  Ctrl-r          undo / redo",
    "  i                  insert mode: digits place values",
    "  p                  pencil mode: digits toggle notes",
    "  :                  command line",
    "",
    "INSERT / PENCIL",
    "  1-9                place value / toggle note",
    "  x 0 Backspace      clear cell",
    "  hjkl arrows        move",
    "  Tab                switch insert <-> pencil",
    "  Esc                back to normal",
    "",
    "COMMANDS",
    "  :e <puzzle|file>   load a puzzle (81 chars, 0 or . = empty)",
    "  :check             count mistakes, jump to the first",
    "  :fill              fill all pencil marks",
    "  :reset             clear everything you entered",
    "  :set nohlsame      no same-digit background (hlsame: back on)",
    "  :help              this screen",
    "  :q                 quit",
    "",
    "press any key",
};

}  // namespace

std::string App::load(std::string_view source) {
    std::string text(trim(source));
    std::error_code ec;
    if (text.size() < 4096 && std::filesystem::is_regular_file(text, ec)) {
        std::ifstream in(text);
        std::ostringstream ss;
        ss << in.rdbuf();
        text = ss.str();
    }

    const ParseResult parsed = parse_puzzle(text);
    if (!parsed.digits) return parsed.error;

    const SolveResult solved = solve(*parsed.digits);
    if (solved.status == SolveStatus::NoSolution)
        return "puzzle has no solution (check the givens)";

    board_ = Board(*parsed.digits);
    solution_ = solved.solution;
    unique_ = solved.status == SolveStatus::Unique;
    loaded_ = true;
    focus_digit_ = 0;
    solved_ = false;
    undo_.clear();
    redo_.clear();
    start_ = std::chrono::steady_clock::now();

    const int givens = 81 - board_.count(0);
    if (unique_)
        set_message("Loaded puzzle with " + std::to_string(givens) + " givens");
    else
        set_message("Loaded, but this puzzle has more than one solution", true);
    return {};
}

void App::run() {
    theme::init();
    bkgd(static_cast<chtype>(color(theme::Text)) | ' ');
    utf8_ = std::strcmp(nl_langinfo(CODESET), "UTF-8") == 0;
    timeout(kTickMs);
    if (!loaded_) {
        mode_ = Mode::Command;
        cmdline_ = "e ";
    }
    while (running_) {
        draw();
        const int key = getch();
        if (key == ERR || key == KEY_RESIZE) continue;
        if (show_help_) {
            show_help_ = false;
            continue;
        }
        handle_key(key);
    }
}

// ---------------------------------------------------------------- drawing

void App::draw() {
    erase();
    int height, width;
    getmaxyx(stdscr, height, width);

    if (show_help_) {
        draw_help(height, width);
        refresh();
        return;
    }

    // Full-size cells; a compact grid without pencil marks if they don't fit.
    static constexpr Layout kLayouts[] = {{7, 3}, {3, 1}};
    const Layout* layout = nullptr;
    for (const Layout& l : kLayouts) {
        if (width >= l.width() && height >= l.height() + 2) {
            layout = &l;
            break;
        }
    }

    if (!layout) {
        attrset(color(theme::Love));
        mvaddnstr(0, 0, "terminal too small", width);
    } else {
        // Key hints go under the info line, after a blank line when there is
        // room for one, and are left out if they don't fit above the bottom line.
        // Space is reserved for the tallest hint set of any mode, so switching
        // modes never shifts the board.
        const auto hints = wrap_hints(hints_for(mode_, pending_), layout->width());
        const int reserved = max_hint_lines(layout->width());
        const int block = layout->height() + 1;
        const int room = height - 1 - block - reserved;
        const bool show_hints = room >= 0;
        const int gap = room >= 1 ? 1 : 0;
        const int total = show_hints ? block + gap + reserved : block;

        const int y0 = std::max(0, (height - 1 - total) / 2);
        const int x0 = (width - layout->width()) / 2;
        draw_grid(y0, x0, *layout);
        draw_info(y0 + layout->height(), x0, layout->width());
        if (show_hints) draw_hints(y0 + block + gap, x0, layout->width(), hints);
    }
    draw_bottom_line(height, width);

    if (mode_ == Mode::Command) {
        curs_set(1);
        move(height - 1, std::min<int>(width - 1, 1 + static_cast<int>(cmdline_.size())));
    } else {
        curs_set(0);
    }
    refresh();
}

void App::draw_line_char(int y, int x, const char* utf8, unsigned long acs, bool heavy) {
    attrset(color(heavy ? theme::Subtle : theme::HighlightHigh) | (heavy && !utf8_ ? A_BOLD : 0));
    if (utf8_)
        mvaddstr(y, x, utf8);
    else
        mvaddch(y, x, static_cast<chtype>(acs));
}

void App::draw_grid(int y0, int x0, const Layout& layout) {
    const int step_y = layout.cell_h + 1;
    const int step_x = layout.cell_w + 1;

    // Lines between every cell; the ones bounding a 3x3 box are heavy.
    for (int k = 0; k <= 9; ++k) {
        const bool heavy = k % 3 == 0;
        for (int i = 0; i < 9; ++i) {
            for (int d = 1; d <= layout.cell_w; ++d)
                draw_line_char(y0 + k * step_y, x0 + i * step_x + d, heavy ? "━" : "─", ACS_HLINE, heavy);
            for (int d = 1; d <= layout.cell_h; ++d)
                draw_line_char(y0 + i * step_y + d, x0 + k * step_x, heavy ? "┃" : "│", ACS_VLINE, heavy);
        }
    }

    // Junctions. The vertical arms take the weight of column line j, the
    // horizontal arms the weight of row line i.
    for (int i = 0; i <= 9; ++i) {
        for (int j = 0; j <= 9; ++j) {
            const bool hv = j % 3 == 0;  // vertical line is heavy
            const bool hh = i % 3 == 0;  // horizontal line is heavy
            const char* glyph;
            unsigned long acs;
            if (i == 0 && j == 0) glyph = "┏", acs = ACS_ULCORNER;
            else if (i == 0 && j == 9) glyph = "┓", acs = ACS_URCORNER;
            else if (i == 9 && j == 0) glyph = "┗", acs = ACS_LLCORNER;
            else if (i == 9 && j == 9) glyph = "┛", acs = ACS_LRCORNER;
            else if (i == 0) glyph = hv ? "┳" : "┯", acs = ACS_TTEE;
            else if (i == 9) glyph = hv ? "┻" : "┷", acs = ACS_BTEE;
            else if (j == 0) glyph = hh ? "┣" : "┠", acs = ACS_LTEE;
            else if (j == 9) glyph = hh ? "┫" : "┨", acs = ACS_RTEE;
            else glyph = hv ? (hh ? "╋" : "╂") : (hh ? "┿" : "┼"), acs = ACS_PLUS;
            draw_line_char(y0 + i * step_y, x0 + j * step_x, glyph, acs, hv || hh);
        }
    }

    for (int r = 0; r < 9; ++r)
        for (int c = 0; c < 9; ++c)
            draw_cell(r, c, y0 + 1 + r * step_y, x0 + 1 + c * step_x, layout);
    attrset(color(theme::Text));
}

void App::draw_cell(int row, int col, int y, int x, const Layout& layout) {
    using namespace theme;
    const Cell& cell = board_.at(row, col);
    const int selected = selected_digit();
    const bool cursor = row == row_ && col == col_;
    const bool same = highlight_same_ && selected && cell.value == selected;
    const bool error = !cell.given && board_.conflicts(row, col);
    // A wrong cell stays red under the cursor, in a brighter red.
    const Bg bg = error ? (cursor ? ErrorCursor : Error) : cursor ? Cursor : same ? Same : Base;

    attrset(color(Text, bg));
    for (int dy = 0; dy < layout.cell_h; ++dy)
        for (int dx = 0; dx < layout.cell_w; ++dx) mvaddch(y + dy, x + dx, ' ');

    if (cell.value) {
        // Digits are white on the tinted cursor and same-digit backgrounds.
        Fg fg = cell.given || bg == Cursor || bg == Same ? Text : Foam;
        attr_t extra = cell.given || bg == Cursor || bg == Same ? A_BOLD : 0;
        if (error) {
            fg = Text;
            extra = A_BOLD;
        } else if (cell.value == selected && bg == Base) {
            fg = Gold;  // :set nohlsame: mark matching digits by color only
            extra = A_BOLD;
        }
        attrset(color(fg, bg) | extra);
        mvaddch(y + layout.cell_h / 2, x + layout.cell_w / 2, '0' + cell.value);
    } else if (layout.notes()) {
        const int left = x + (layout.cell_w - 5) / 2;
        for (int d = 1; d <= 9; ++d) {
            if (!(cell.notes & (1u << d))) continue;
            const int ny = y + (d - 1) / 3;
            const int nx = left + ((d - 1) % 3) * 2;
            if (d == selected) {
                // A pill " d " over the spaces either side; neighbouring
                // marks are two columns away, so none are covered.
                attrset(color(Text, NoteMatch));
                const char pill[] = {' ', static_cast<char>('0' + d), ' ', '\0'};
                mvaddstr(ny, std::max(x, nx - 1), nx - 1 < x ? pill + 1 : pill);
            } else {
                attrset(color(Note, bg));
                mvaddch(ny, nx, '0' + d);
            }
        }
    } else if (cell.notes) {
        attrset(color(Muted, bg));
        mvaddch(y, x + layout.cell_w / 2, ',');
    }
}

void App::draw_info(int y, int x, int width) {
    using namespace theme;
    // Digits still to place; finished ones fade out.
    for (int d = 1; d <= 9; ++d) {
        const bool done = loaded_ && board_.count(d) >= 9;
        attrset(done ? color(Muted) : color(Text) | A_BOLD);
        mvaddch(y, x + 1 + (d - 1) * 2, '0' + d);
    }

    std::string right;
    if (!loaded_) {
        right = "no puzzle";
    } else {
        right = format_time(elapsed_seconds());
        // The digit row takes 19 columns; only say SOLVED where it fits.
        if (solved_ && width - 1 - 19 >= static_cast<int>(right.size()) + 8) right = "SOLVED " + right;
    }
    attrset(solved_ ? color(Gold) | A_BOLD : color(Subtle));
    mvaddstr(y, x + width - 1 - static_cast<int>(right.size()), right.c_str());
    attrset(color(Text));
}

void App::draw_bottom_line(int height, int width) {
    using namespace theme;
    const int y = height - 1;
    if (mode_ == Mode::Command) {
        std::string line = ":" + cmdline_;
        if (static_cast<int>(line.size()) >= width)  // show the tail of long pastes
            line = line.substr(line.size() - static_cast<size_t>(width - 1));
        attrset(color(Text));
        mvaddnstr(y, 0, line.c_str(), width);
        return;
    }

    if (!message_.empty()) {
        attrset(message_error_ ? color(Love) | A_BOLD : color(Text));
        mvaddnstr(y, 0, message_.c_str(), width);
    } else if (mode_ == Mode::Insert) {
        attrset(color(Foam) | A_BOLD);
        mvaddnstr(y, 0, "-- INSERT --", width);
    } else if (mode_ == Mode::Pencil) {
        attrset(color(Iris) | A_BOLD);
        mvaddnstr(y, 0, "-- PENCIL --", width);
    }

    // Like vim's showcmd: the count and operator typed so far.
    std::string pending = count_;
    if (pending_) pending.push_back(static_cast<char>(pending_));
    attrset(color(Subtle));
    if (!pending.empty() && width > 12) mvaddstr(y, width - 12, pending.c_str());
    attrset(color(Text));
}

void App::set_option(std::string_view arg) {
    // Like vim: name, noname, name! and name? set, clear, toggle and show an
    // on/off option.
    const auto eq = arg.find('=');
    std::string name(arg.substr(0, eq));
    const bool query = eq == std::string_view::npos && !name.empty() && name.back() == '?';
    const bool toggle = eq == std::string_view::npos && !name.empty() && name.back() == '!';
    if (query || toggle) name.pop_back();

    bool off = false;
    if (name.rfind("no", 0) == 0 && !query && !toggle) {
        off = true;
        name.erase(0, 2);
    }
    bool* flag = name == "hlsame" ? &highlight_same_ : nullptr;
    if (!flag) {
        set_message("unknown option: " + std::string(arg), true);
        return;
    }
    if (eq != std::string_view::npos) {
        set_message(name + " is on/off: use :set " + name + " or :set no" + name, true);
        return;
    }
    if (toggle)
        *flag = !*flag;
    else if (!query)
        *flag = !off;
    set_message(std::string(*flag ? "  " : "no") + name);
}

std::vector<App::Hint> App::hints_for(Mode mode, int pending) {
    if (mode == Mode::Normal && pending == 'r') return {{"1-9", "set cell"}, {"0 x", "clear"}, {"Esc", "cancel"}};
    if (mode == Mode::Normal && (pending == 'f' || pending == 'F'))
        return {{"1-9", pending == 'f' ? "next cell with digit" : "previous cell with digit"}, {"Esc", "cancel"}};
    if (mode == Mode::Normal && pending == 'g') return {{"g", "top row"}, {"Esc", "cancel"}};

    switch (mode) {
        case Mode::Insert:
            return {{"1-9", "place"}, {"x", "clear"}, {"hjkl", "move"}, {"Tab", "pencil"}, {"Esc", "normal"}};
        case Mode::Pencil:
            return {{"1-9", "toggle note"}, {"x", "clear"}, {"hjkl", "move"}, {"Tab", "insert"}, {"Esc", "normal"}};
        case Mode::Command:
            return {{":e", "load puzzle"}, {":check", "mistakes"}, {":fill", "all notes"},
                    {":reset", "clear board"}, {":q", "quit"}, {"Esc", "cancel"}};
        case Mode::Normal:
            break;
    }
    return {{"hjkl", "move"}, {"w b", "empty cell"}, {"f F", "find digit"}, {"r", "set"}, {"x", "clear"},
            {"u ^r", "undo/redo"}, {"i", "insert"}, {"p", "pencil"}, {":", "command"}, {"?", "help"}};
}

namespace {
constexpr int kHintGap = 3;
int hint_width(const std::pair<const char*, const char*>& h) {
    return static_cast<int>(std::strlen(h.first) + 1 + std::strlen(h.second));
}
}  // namespace

std::vector<std::vector<App::Hint>> App::wrap_hints(const std::vector<Hint>& hints, int width) {
    std::vector<std::vector<Hint>> lines;
    int used = 0;
    for (const Hint& h : hints) {
        const int w = hint_width(h);
        if (lines.empty() || used + kHintGap + w > width - 2) {
            lines.push_back({h});
            used = w;
        } else {
            lines.back().push_back(h);
            used += kHintGap + w;
        }
    }
    return lines;
}

int App::max_hint_lines(int width) {
    int lines = 0;
    for (Mode m : {Mode::Normal, Mode::Insert, Mode::Pencil, Mode::Command})
        lines = std::max(lines, static_cast<int>(wrap_hints(hints_for(m, 0), width).size()));
    for (int pending : {'r', 'f', 'F', 'g'})
        lines = std::max(lines, static_cast<int>(wrap_hints(hints_for(Mode::Normal, pending), width).size()));
    return lines;
}

void App::draw_hints(int y, int x, int width, const std::vector<std::vector<Hint>>& lines) {
    for (const auto& line : lines) {
        int len = -kHintGap;
        for (const Hint& h : line) len += kHintGap + hint_width(h);
        int cx = x + std::max(0, (width - len) / 2);
        for (const Hint& h : line) {
            attrset(color(theme::Iris) | A_BOLD);
            mvaddstr(y, cx, h.first);
            cx += static_cast<int>(std::strlen(h.first)) + 1;
            attrset(color(theme::Muted));
            mvaddstr(y, cx, h.second);
            cx += static_cast<int>(std::strlen(h.second)) + kHintGap;
        }
        ++y;
    }
    attrset(color(theme::Text));
}

void App::draw_help(int height, int width) {
    using namespace theme;
    const int lines = static_cast<int>(std::size(kHelp));
    const int y0 = std::max(0, (height - lines) / 2);
    const int x0 = std::max(0, (width - 66) / 2);
    for (int i = 0; i < lines && y0 + i < height; ++i) {
        const bool heading = kHelp[i][0] != ' ' && kHelp[i][0] != '\0';
        attrset(i == 0 ? color(Rose) | A_BOLD : heading ? color(Iris) | A_BOLD : color(Text));
        mvaddnstr(y0 + i, x0, kHelp[i], width - x0);
    }
    attrset(color(Text));
}

// ---------------------------------------------------------------- input

void App::handle_key(int key) {
    message_.clear();
    const int focus_before = focus_digit_;
    switch (mode_) {
        case Mode::Normal: handle_normal(key); break;
        case Mode::Insert:
        case Mode::Pencil: handle_entry(key); break;
        case Mode::Command: handle_command(key); break;
    }
    // A digit picked by a failed find lasts until the cursor moves.
    if (focus_digit_ && focus_digit_ == focus_before && (row_ != focus_row_ || col_ != focus_col_))
        focus_digit_ = 0;
}

int App::selected_digit() const {
    if (!loaded_) return 0;
    if (mode_ == Mode::Insert || mode_ == Mode::Pencil) return entry_digit_;
    if (focus_digit_) return focus_digit_;
    return board_.at(row_, col_).value;
}

void App::handle_normal(int key) {
    if (pending_) {
        const int pending = pending_;
        pending_ = 0;
        if (key == kEsc)
            count_.clear();
        else
            handle_pending(pending, key);
        return;
    }

    if ((key >= '1' && key <= '9') || (key == '0' && !count_.empty())) {
        if (count_.size() < 3) count_.push_back(static_cast<char>(key));
        return;
    }
    if (key == 'r' || key == 'f' || key == 'F' || key == 'g') {
        pending_ = key;  // keep count_ for the second key
        return;
    }

    const int raw = take_count();
    const int n = std::max(1, raw);
    switch (key) {
        case 'h': case KEY_LEFT: move_cursor(0, -n); break;
        case 'j': case KEY_DOWN: move_cursor(n, 0); break;
        case 'k': case KEY_UP: move_cursor(-n, 0); break;
        case 'l': case KEY_RIGHT: move_cursor(0, n); break;
        case '0': case '^': case KEY_HOME: col_ = 0; break;
        case '$': case KEY_END: col_ = 8; break;
        case 'G': row_ = raw ? std::clamp(raw, 1, 9) - 1 : 8; break;
        case 'w': for (int i = 0; i < n; ++i) jump_to_empty(1); break;
        case 'b': for (int i = 0; i < n; ++i) jump_to_empty(-1); break;
        case ';':
        case ',':
            if (last_find_digit_)
                for (int i = 0; i < n; ++i)
                    find_digit(last_find_digit_, key == ';' ? last_find_dir_ : -last_find_dir_);
            break;
        case 'x': case KEY_DC: erase_cell(); break;
        case 'u': for (int i = 0; i < n; ++i) undo(); break;
        case kCtrlR: for (int i = 0; i < n; ++i) redo(); break;
        case 'i':
        case 'p':
            entry_digit_ = selected_digit();
            mode_ = key == 'i' ? Mode::Insert : Mode::Pencil;
            break;
        case ':':
            mode_ = Mode::Command;
            cmdline_.clear();
            break;
        case '?': show_help_ = true; break;
        default: break;
    }
}

void App::handle_pending(int pending, int key) {
    const int raw = take_count();
    const bool digit = key >= '1' && key <= '9';
    switch (pending) {
        case 'r':
            if (digit)
                place(key - '0');
            else if (key == '0' || key == 'x' || key == ' ')
                erase_cell();
            break;
        case 'f':
        case 'F':
            if (digit) {
                last_find_digit_ = key - '0';
                last_find_dir_ = pending == 'f' ? 1 : -1;
                for (int i = 0; i < std::max(1, raw); ++i) find_digit(last_find_digit_, last_find_dir_);
            }
            break;
        case 'g':
            if (key == 'g') row_ = raw ? std::clamp(raw, 1, 9) - 1 : 0;
            break;
    }
}

void App::handle_entry(int key) {
    if (key == kEsc) {
        mode_ = Mode::Normal;
        return;
    }
    if (key == '\t') {
        mode_ = mode_ == Mode::Insert ? Mode::Pencil : Mode::Insert;
        return;
    }
    if (key >= '1' && key <= '9') {
        if (mode_ == Mode::Insert)
            place(key - '0');
        else
            toggle_note(key - '0');
        return;
    }
    switch (key) {
        case 'h': case KEY_LEFT: move_cursor(0, -1); break;
        case 'j': case KEY_DOWN: move_cursor(1, 0); break;
        case 'k': case KEY_UP: move_cursor(-1, 0); break;
        case 'l': case KEY_RIGHT: move_cursor(0, 1); break;
        case '0': case 'x': case KEY_DC: erase_cell(); break;
        default:
            if (is_backspace(key)) erase_cell();
            break;
    }
}

void App::handle_command(int key) {
    if (key == kEsc) {
        mode_ = Mode::Normal;
        cmdline_.clear();
    } else if (is_enter(key)) {
        // A pasted multi-line grid arrives in one burst: if more input is
        // already waiting, treat this newline as part of the paste.
        timeout(0);
        const int next = getch();
        timeout(kTickMs);
        if (next != ERR) {
            ungetch(next);
            cmdline_.push_back(' ');
            return;
        }
        const std::string line = cmdline_;
        cmdline_.clear();
        mode_ = Mode::Normal;
        execute(line);
    } else if (is_backspace(key)) {
        if (cmdline_.empty())
            mode_ = Mode::Normal;
        else
            cmdline_.pop_back();
    } else if (key == kCtrlU) {
        cmdline_.clear();
    } else if (key == '\t') {
        cmdline_.push_back(' ');
    } else if (key >= 32 && key < 127) {
        cmdline_.push_back(static_cast<char>(key));
    }
}

void App::execute(std::string_view line) {
    line = trim(line);
    const auto space = line.find_first_of(" \t");
    const std::string_view cmd = line.substr(0, space);
    const std::string_view arg = space == std::string_view::npos ? "" : trim(line.substr(space));
    if (cmd.empty()) return;

    if (cmd == "q" || cmd == "q!" || cmd == "quit" || cmd == "wq" || cmd == "x") {
        running_ = false;
    } else if (cmd == "e" || cmd == "edit" || cmd == "load") {
        if (arg.empty()) {
            set_message("usage: :e <81-char puzzle or file>", true);
        } else if (const std::string err = load(arg); !err.empty()) {
            set_message(err, true);
        }
    } else if (cmd == "help" || cmd == "h") {
        show_help_ = true;
    } else if (cmd == "set" || cmd == "se") {
        if (arg.empty())
            set_message("usage: :set [no]hlsame", true);
        else
            for (std::string_view rest = arg; !rest.empty();) {
                const auto end = rest.find_first_of(" \t");
                set_option(rest.substr(0, end));
                rest = end == std::string_view::npos ? "" : trim(rest.substr(end));
            }
    } else if (!loaded_) {
        set_message("no puzzle loaded: use :e <puzzle>", true);
    } else if (cmd == "reset") {
        mutate([&] { board_.reset(); });
        set_message("board reset");
    } else if (cmd == "check") {
        check_mistakes();
    } else if (cmd == "fill" || cmd == "candidates") {
        mutate([&] { board_.fill_candidates(); });
    } else {
        set_message("not a command: " + std::string(cmd), true);
    }
}

// ---------------------------------------------------------------- actions

void App::move_cursor(int drow, int dcol) {
    row_ = std::clamp(row_ + drow, 0, 8);
    col_ = std::clamp(col_ + dcol, 0, 8);
}

void App::jump_to_empty(int dir) {
    const int start = index(row_, col_);
    for (int step = 1; step < 81; ++step) {
        const int i = ((start + dir * step) % 81 + 81) % 81;
        if (!board_.grid()[i].value) {
            row_ = i / 9;
            col_ = i % 9;
            return;
        }
    }
}

void App::find_digit(int digit, int dir) {
    const int start = index(row_, col_);
    for (int step = 1; step < 81; ++step) {
        const int i = ((start + dir * step) % 81 + 81) % 81;
        if (board_.grid()[i].value == digit) {
            row_ = i / 9;
            col_ = i % 9;
            return;
        }
    }
    const std::string d = std::to_string(digit);
    if (board_.count(digit) == 0) {
        // Nowhere to jump, but still show where this digit can go.
        focus_digit_ = digit;
        focus_row_ = row_;
        focus_col_ = col_;
        set_message("no " + d + " on the board", true);
    } else {
        set_message("no other " + d + " on the board", true);
    }
}

void App::place(int digit) {
    if (!loaded_) return;
    if (board_.at(row_, col_).given) {
        set_message("that cell is a given", true);
        return;
    }
    mutate([&] { board_.set_value(row_, col_, digit); });
}

void App::erase_cell() {
    if (!loaded_) return;
    mutate([&] { board_.clear_cell(row_, col_); });
}

void App::toggle_note(int digit) {
    if (!loaded_) return;
    if (board_.at(row_, col_).value) {
        set_message("cell already has a value", true);
        return;
    }
    mutate([&] { board_.toggle_note(row_, col_, digit); });
}

void App::check_mistakes() {
    int mistakes = 0;
    int first = -1;
    for (int i = 0; i < 81; ++i) {
        const Cell& cell = board_.grid()[i];
        if (cell.given || !cell.value) continue;
        const bool wrong = unique_ ? cell.value != solution_[i] : board_.conflicts(i / 9, i % 9);
        if (wrong) {
            ++mistakes;
            if (first < 0) first = i;
        }
    }
    if (mistakes == 0) {
        set_message("no mistakes so far");
        return;
    }
    row_ = first / 9;
    col_ = first % 9;
    set_message(std::to_string(mistakes) + (mistakes == 1 ? " mistake" : " mistakes"), true);
}

template <class F>
void App::mutate(F&& change) {
    const Grid before = board_.grid();
    change();
    if (board_.grid() == before) return;
    undo_.push_back(before);
    redo_.clear();
    after_change();
}

void App::after_change() {
    focus_digit_ = 0;
    const bool done = board_.complete();
    if (done && !solved_) {
        final_seconds_ = elapsed_seconds();
        set_message("Solved in " + format_time(final_seconds_) + "!");
    }
    solved_ = done;
}

void App::undo() {
    if (undo_.empty()) {
        set_message("already at oldest change");
        return;
    }
    redo_.push_back(board_.grid());
    board_.restore(undo_.back());
    undo_.pop_back();
    after_change();
}

void App::redo() {
    if (redo_.empty()) {
        set_message("already at newest change");
        return;
    }
    undo_.push_back(board_.grid());
    board_.restore(redo_.back());
    redo_.pop_back();
    after_change();
}

// ---------------------------------------------------------------- helpers

int App::take_count() {
    const int n = count_.empty() ? 0 : std::stoi(count_);
    count_.clear();
    return n;
}

void App::set_message(std::string text, bool error) {
    message_ = std::move(text);
    message_error_ = error;
}

int App::elapsed_seconds() const {
    if (!loaded_) return 0;
    if (solved_) return final_seconds_;
    return static_cast<int>(
        std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - start_).count());
}

}  // namespace sudoku
