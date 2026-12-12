#include "board.hpp"

#include <bit>

namespace sudoku {

namespace {

constexpr std::uint16_t kAllDigits = 0x3FE;  // bits 1..9

constexpr std::uint16_t bit(int digit) { return static_cast<std::uint16_t>(1u << digit); }

// Calls f(row, col) once for each of the 20 peers of (row, col).
template <class F>
void for_each_peer(int row, int col, F f) {
    for (int i = 0; i < 9; ++i) {
        if (i != col) f(row, i);
        if (i != row) f(i, col);
    }
    const int br = row / 3 * 3;
    const int bc = col / 3 * 3;
    for (int r = br; r < br + 3; ++r)
        for (int c = bc; c < bc + 3; ++c)
            if (r != row && c != col) f(r, c);
}

// Bitmask backtracking solver that stops once it has seen two solutions.
struct Solver {
    Digits grid{};
    std::array<std::uint16_t, 9> rows{}, cols{}, boxes{};
    int found = 0;
    Digits first{};

    static int box(int i) { return (i / 27) * 3 + (i % 9) / 3; }

    bool place_givens(const Digits& puzzle) {
        grid = puzzle;
        for (int i = 0; i < 81; ++i) {
            if (int d = grid[i]) {
                const auto b = bit(d);
                if ((rows[i / 9] | cols[i % 9] | boxes[box(i)]) & b) return false;
                rows[i / 9] |= b;
                cols[i % 9] |= b;
                boxes[box(i)] |= b;
            }
        }
        return true;
    }

    void search() {
        int best = -1;
        std::uint16_t best_mask = 0;
        int best_count = 10;
        for (int i = 0; i < 81; ++i) {
            if (grid[i]) continue;
            const std::uint16_t mask =
                static_cast<std::uint16_t>(~(rows[i / 9] | cols[i % 9] | boxes[box(i)]) & kAllDigits);
            const int n = std::popcount(mask);
            if (n == 0) return;
            if (n < best_count) {
                best = i;
                best_mask = mask;
                best_count = n;
                if (n == 1) break;
            }
        }
        if (best < 0) {
            if (found++ == 0) first = grid;
            return;
        }
        for (int d = 1; d <= 9 && found < 2; ++d) {
            const auto b = bit(d);
            if (!(best_mask & b)) continue;
            grid[best] = static_cast<std::uint8_t>(d);
            rows[best / 9] |= b;
            cols[best % 9] |= b;
            boxes[box(best)] |= b;
            search();
            rows[best / 9] &= ~b;
            cols[best % 9] &= ~b;
            boxes[box(best)] &= ~b;
            grid[best] = 0;
        }
    }
};

}  // namespace

ParseResult parse_puzzle(std::string_view text) {
    Digits digits{};
    int n = 0;
    for (char ch : text) {
        if (ch >= '1' && ch <= '9') {
            if (n < 81) digits[n] = static_cast<std::uint8_t>(ch - '0');
            ++n;
        } else if (ch == '0' || ch == '.') {
            if (n < 81) digits[n] = 0;
            ++n;
        } else if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '|' || ch == '-' ||
                   ch == '+') {
            continue;
        } else {
            return {std::nullopt, std::string("unexpected character '") + ch + "' in puzzle"};
        }
    }
    if (n != 81) return {std::nullopt, "expected 81 cells, got " + std::to_string(n)};
    return {digits, {}};
}

SolveResult solve(const Digits& puzzle) {
    Solver s;
    if (!s.place_givens(puzzle)) return {};
    s.search();
    SolveResult result;
    result.solution = s.first;
    result.status = s.found == 0   ? SolveStatus::NoSolution
                    : s.found == 1 ? SolveStatus::Unique
                                   : SolveStatus::Multiple;
    return result;
}

Board::Board(const Digits& givens) {
    for (int i = 0; i < 81; ++i) {
        cells_[i].value = givens[i];
        cells_[i].given = givens[i] != 0;
    }
}

bool Board::set_value(int row, int col, int digit) {
    Cell& cell = cells_[index(row, col)];
    if (cell.given) return false;
    cell.value = static_cast<std::uint8_t>(digit);
    cell.notes = 0;
    for_each_peer(row, col, [&](int r, int c) { cells_[index(r, c)].notes &= ~bit(digit); });
    return true;
}

bool Board::clear_cell(int row, int col) {
    Cell& cell = cells_[index(row, col)];
    if (cell.given) return false;
    cell.value = 0;
    cell.notes = 0;
    return true;
}

bool Board::toggle_note(int row, int col, int digit) {
    Cell& cell = cells_[index(row, col)];
    if (cell.value) return false;
    cell.notes ^= bit(digit);
    return true;
}

void Board::fill_candidates() {
    for (int r = 0; r < 9; ++r) {
        for (int c = 0; c < 9; ++c) {
            Cell& cell = cells_[index(r, c)];
            if (cell.value) continue;
            std::uint16_t mask = kAllDigits;
            for_each_peer(r, c, [&](int pr, int pc) { mask &= ~bit(at(pr, pc).value); });
            cell.notes = mask & kAllDigits;
        }
    }
}

void Board::reset() {
    for (Cell& cell : cells_) {
        if (!cell.given) cell = Cell{};
    }
}

bool Board::conflicts(int row, int col) const {
    const int v = at(row, col).value;
    if (!v) return false;
    bool clash = false;
    for_each_peer(row, col, [&](int r, int c) { clash = clash || at(r, c).value == v; });
    return clash;
}

bool Board::complete() const {
    for (int r = 0; r < 9; ++r)
        for (int c = 0; c < 9; ++c)
            if (!at(r, c).value || conflicts(r, c)) return false;
    return true;
}

int Board::count(int digit) const {
    int n = 0;
    for (const Cell& cell : cells_) n += cell.value == digit;
    return n;
}

}  // namespace sudoku
