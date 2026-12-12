#pragma once

#include "board.hpp"

#include <chrono>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sudoku {

enum class Mode { Normal, Insert, Pencil, Command };

class App {
public:
    // Loads a puzzle from a puzzle string or a path to a file containing one.
    // Returns an empty string on success, otherwise an error message.
    std::string load(std::string_view source);

    // Runs the UI loop. Curses must already be initialised.
    void run();

private:
    struct Layout {
        int cell_w, cell_h;  // cells 3 rows tall have room for pencil marks
        bool notes() const { return cell_h >= 3; }
        int width() const { return 9 * cell_w + 10; }
        int height() const { return 9 * cell_h + 10; }
    };

    void draw();
    void draw_grid(int y0, int x0, const Layout& layout);
    void draw_line_char(int y, int x, const char* utf8, unsigned long acs, bool heavy);
    void draw_cell(int row, int col, int y, int x, const Layout& layout);
    void draw_info(int y, int x, int width);
    void draw_bottom_line(int height, int width);
    void draw_help(int height, int width);
    int selected_digit() const;  // digit whose cells and pencil marks are highlighted

    void set_option(std::string_view arg);

    // Key hints under the grid: (keys, what they do), for the current mode.
    using Hint = std::pair<const char*, const char*>;
    static std::vector<Hint> hints_for(Mode mode, int pending);
    // Most hint lines any mode needs at this width, so the board never moves.
    static int max_hint_lines(int width);
    static std::vector<std::vector<Hint>> wrap_hints(const std::vector<Hint>& hints, int width);
    void draw_hints(int y, int x, int width, const std::vector<std::vector<Hint>>& lines);

    void handle_key(int key);
    void handle_normal(int key);
    void handle_pending(int pending, int key);
    void handle_entry(int key);
    void handle_command(int key);
    void execute(std::string_view line);

    void move_cursor(int drow, int dcol);
    void jump_to_empty(int dir);
    void find_digit(int digit, int dir);
    void place(int digit);
    void erase_cell();
    void toggle_note(int digit);
    void check_mistakes();
    void undo();
    void redo();

    template <class F>
    void mutate(F&& change);
    void after_change();

    int take_count();  // 0 if no count was typed
    void set_message(std::string text, bool error = false);
    int elapsed_seconds() const;

    Board board_;
    Digits solution_{};
    bool loaded_ = false;
    bool unique_ = false;
    bool solved_ = false;
    bool show_help_ = false;
    bool running_ = true;
    bool utf8_ = false;  // heavy/light box drawing needs a UTF-8 terminal
    bool highlight_same_ = true;   // tint cells holding the cursor's digit

    int row_ = 4;
    int col_ = 4;
    Mode mode_ = Mode::Normal;
    std::string count_;
    int pending_ = 0;  // operator waiting for its argument: r, f, F or g
    int last_find_digit_ = 0;
    int last_find_dir_ = 1;
    // Digit to highlight instead of the cursor's, set when f/F finds no
    // copy of it; cleared when the cursor moves or the board changes.
    int focus_digit_ = 0;
    int focus_row_ = 0;
    int focus_col_ = 0;
    // Highlighted digit while in insert or pencil mode: frozen to what was
    // highlighted on entering, so moving the cursor doesn't change it.
    int entry_digit_ = 0;
    std::string cmdline_;
    std::string message_;
    bool message_error_ = false;

    std::vector<Grid> undo_;
    std::vector<Grid> redo_;
    std::chrono::steady_clock::time_point start_;
    int final_seconds_ = 0;
};

}  // namespace sudoku
