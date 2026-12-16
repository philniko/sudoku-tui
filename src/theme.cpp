#include "theme.hpp"

#include <cstdlib>
#include <cstring>

namespace sudoku::theme {

namespace {

struct Rgb {
    int r, g, b;
};

// The color of `top` drawn at the given opacity over `bottom`.
constexpr Rgb blend(Rgb top, Rgb bottom, double opacity) {
    auto mix = [&](int t, int b) { return static_cast<int>(b + (t - b) * opacity + 0.5); };
    return {mix(top.r, bottom.r), mix(top.g, bottom.g), mix(top.b, bottom.b)};
}

// https://rosepinetheme.com/palette — Moon variant.
constexpr Rgb kBaseRgb{0x23, 0x21, 0x36};
constexpr Rgb kMutedRgb{0x6e, 0x6a, 0x86};
constexpr Rgb kSubtleRgb{0x90, 0x8c, 0xaa};
constexpr Rgb kLoveRgb{0xeb, 0x6f, 0x92};
constexpr Rgb kGoldRgb{0xf6, 0xc1, 0x77};

// How opaque the cell highlights are over the base background: the cursor
// (gold), cells holding the cursor's digit (muted) and the pill behind a
// matching pencil mark (love) all share it.
constexpr double kHighlightOpacity = 0.2;

constexpr Rgb kFgRgb[FgCount] = {
    {0xe0, 0xde, 0xf4},  // Text
    {0x6e, 0x6a, 0x86},  // Muted
    kSubtleRgb,          // Subtle
    kLoveRgb,            // Love
    kGoldRgb,            // Gold
    {0xea, 0x9a, 0x97},  // Rose
    {0x3e, 0x8f, 0xb0},  // Pine
    {0x9c, 0xcf, 0xd8},  // Foam
    {0xc4, 0xa7, 0xe7},  // Iris
    {0x56, 0x52, 0x6e},  // HighlightHigh
    kSubtleRgb,          // Note: blended into the background, see kNoteOpacity
};

constexpr Rgb kBgRgb[BgCount] = {
    kBaseRgb,                                       // Base
    blend(kGoldRgb, kBaseRgb, kHighlightOpacity),   // Cursor
    blend(kMutedRgb, kBaseRgb, kHighlightOpacity),  // Same: cells holding the cursor's digit
    blend(kLoveRgb, kBaseRgb, 0.40),                // Error: conflicting cells
    blend(kLoveRgb, kBaseRgb, 0.65),                // ErrorCursor: a conflicting cell under the cursor
    blend(kLoveRgb, kBaseRgb, kHighlightOpacity),   // NoteMatch: pill behind a matching pencil mark
};

// How opaque pencil marks are over their cell's background.
constexpr double kNoteOpacity = 0.6;

// Fallbacks for terminals with only 8 or 16 colors.
constexpr short kFgBasic[FgCount] = {-1,           COLOR_BLACK + 8, COLOR_WHITE,   COLOR_RED,
                                     COLOR_YELLOW, COLOR_MAGENTA,   COLOR_BLUE,    COLOR_CYAN,
                                     COLOR_MAGENTA, COLOR_BLACK + 8, COLOR_BLACK + 8};

bool g_enabled = false;
bool g_rich = false;  // true when backgrounds can be painted in palette colors

Rgb xterm_rgb(int i) {
    if (i >= 232) {
        const int v = 8 + 10 * (i - 232);
        return {v, v, v};
    }
    static constexpr int levels[6] = {0, 95, 135, 175, 215, 255};
    i -= 16;
    return {levels[i / 36], levels[i / 6 % 6], levels[i % 6]};
}

int nearest_xterm(Rgb c) {
    int best = 16;
    long best_dist = -1;
    for (int i = 16; i < 256; ++i) {
        const Rgb x = xterm_rgb(i);
        const long dr = x.r - c.r, dg = x.g - c.g, db = x.b - c.b;
        const long dist = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
        if (best_dist < 0 || dist < best_dist) {
            best = i;
            best_dist = dist;
        }
    }
    return best;
}

int pair_id(int fg, int bg) { return 1 + fg * BgCount + bg; }

// ncurses 6.1 added int color numbers, which direct-color (0xRRGGBB) needs.
// Older ones, such as the 6.0 in the macOS SDK, take shorts only.
#if defined(NCURSES_VERSION_PATCH) && NCURSES_VERSION_PATCH >= 20170401
constexpr bool kExtendedColors = true;
void set_pair(int pair, int fg, int bg) { init_extended_pair(pair, fg, bg); }
#else
constexpr bool kExtendedColors = false;
void set_pair(int pair, int fg, int bg) {
    init_pair(static_cast<short>(pair), static_cast<short>(fg), static_cast<short>(bg));
}
#endif

// The color to draw foreground fg with over background bg.
Rgb fg_rgb(int fg, int bg) {
    if (fg != Note) return kFgRgb[fg];
    // Faded notes would barely show on the gold cursor background.
    if (bg == Cursor) return kFgRgb[Text];
    return blend(kFgRgb[Note], kBgRgb[bg], kNoteOpacity);
}

}  // namespace

void init() {
    if (!has_colors()) return;
    start_color();
    use_default_colors();
    g_enabled = true;

    const char* force = std::getenv("SUDOKU_COLORS");
    const bool force256 = force && std::strcmp(force, "256") == 0;

    enum { Direct, Redefine, Nearest, Basic } mode;
    if (COLORS >= 0x1000000 && kExtendedColors && !force256)
        mode = Direct;  // color numbers are 0xRRGGBB
    else if (COLORS >= 256 && can_change_color() && !force256)
        mode = Redefine;  // palette slots 16.. are set to the exact colors
    else if (COLORS >= 256)
        mode = Nearest;
    else
        mode = Basic;
    g_rich = mode != Basic;

    // Maps an exact color to a color number the terminal understands.
    // Curses restores the terminal's palette on exit after Redefine.
    int next_slot = 16;
    auto resolve = [&](Rgb c) {
        switch (mode) {
            case Direct: return (c.r << 16) | (c.g << 8) | c.b;
            case Redefine:
                init_color(static_cast<short>(next_slot), static_cast<short>(c.r * 1000 / 255),
                           static_cast<short>(c.g * 1000 / 255), static_cast<short>(c.b * 1000 / 255));
                return next_slot++;
            default: return nearest_xterm(c);
        }
    };

    int bg[BgCount];
    for (int b = 0; b < BgCount; ++b) bg[b] = mode == Basic ? -1 : resolve(kBgRgb[b]);
    if (mode == Nearest) bg[Error] = 89;         // #87005f, kept apart from Same
    if (mode == Nearest) bg[ErrorCursor] = 125;  // #af005f
    if (mode == Nearest) bg[NoteMatch] = 125;  // #af005f
    if (mode == Basic) bg[Error] = bg[ErrorCursor] = bg[NoteMatch] = COLOR_RED;

    int base_fg[FgCount];
    for (int f = 0; f < FgCount; ++f)
        base_fg[f] = mode == Basic ? (kFgBasic[f] >= COLORS ? -1 : kFgBasic[f]) : resolve(kFgRgb[f]);

    for (int f = 0; f < FgCount; ++f) {
        for (int b = 0; b < BgCount; ++b) {
            // Some colors are adjusted for the background they sit on.
            const Rgb want = fg_rgb(f, b);
            const Rgb plain = kFgRgb[f];
            const bool adjusted = want.r != plain.r || want.g != plain.g || want.b != plain.b;
            const int fg = adjusted && mode != Basic ? resolve(want) : base_fg[f];
            set_pair(pair_id(f, b), fg, bg[b]);
        }
    }
}

attr_t color(Fg fg, Bg bg) {
    // Without palette backgrounds, mark the cursor and same-digit cells with
    // reverse video and underline instead.
    const attr_t plain = bg == Cursor ? A_REVERSE : bg == Same ? A_UNDERLINE : 0;
    if (g_enabled && !g_rich && (bg == Error || bg == ErrorCursor || bg == NoteMatch))
        return COLOR_PAIR(pair_id(fg, bg)) | (bg == ErrorCursor ? A_BOLD | A_UNDERLINE : 0);
    const attr_t faint = fg == Muted || fg == Subtle || fg == Note ? A_DIM : 0;
    if (!g_enabled) return plain | faint;
    if (!g_rich) return COLOR_PAIR(pair_id(fg, Base)) | plain | (fg == Note ? A_DIM : 0);
    return COLOR_PAIR(pair_id(fg, bg));
}

}  // namespace sudoku::theme
