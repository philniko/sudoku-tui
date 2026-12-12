#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace sudoku {

struct Cell {
    std::uint8_t value = 0;   // 0 = empty
    bool given = false;
    std::uint16_t notes = 0;  // bit d set => pencil mark for digit d (1..9)

    bool operator==(const Cell&) const = default;
};

using Grid = std::array<Cell, 81>;
using Digits = std::array<std::uint8_t, 81>;

constexpr int index(int row, int col) { return row * 9 + col; }

struct ParseResult {
    std::optional<Digits> digits;
    std::string error;
};

// Parses an 81-cell puzzle. Digits 1-9 are givens, '0' and '.' are empty
// cells; whitespace and grid-drawing characters (| - +) are ignored, so both
// one-line strings and pasted grids work.
ParseResult parse_puzzle(std::string_view text);

enum class SolveStatus { NoSolution, Unique, Multiple };

struct SolveResult {
    SolveStatus status = SolveStatus::NoSolution;
    Digits solution{};  // first solution found, if any
};

SolveResult solve(const Digits& puzzle);

class Board {
public:
    Board() = default;
    explicit Board(const Digits& givens);

    const Cell& at(int row, int col) const { return cells_[index(row, col)]; }
    const Grid& grid() const { return cells_; }
    void restore(const Grid& grid) { cells_ = grid; }

    // Places a digit and removes it from the pencil marks of every peer.
    bool set_value(int row, int col, int digit);
    bool clear_cell(int row, int col);
    bool toggle_note(int row, int col, int digit);
    void fill_candidates();
    void reset();

    bool conflicts(int row, int col) const;
    bool complete() const;
    int count(int digit) const;

private:
    Grid cells_{};
};

}  // namespace sudoku
