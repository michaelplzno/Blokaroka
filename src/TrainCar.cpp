#define NOMINMAX
#include "TrainCar.h"
#include "Blokaroka.h"

#include <algorithm>
#include <locale>

namespace TrainCar
{
namespace
{
// Stable wire IDs. GetColorID() alone would lose the active color scheme.
constexpr COLORREF palette[] = {
    COLOR_WHITE,      COLOR_RED,        COLOR_YELLOW,     COLOR_GREEN,
    COLOR_BLUE,       COLOR_AMETHYST_0, COLOR_AMETHYST_1, COLOR_AMETHYST_2,
    COLOR_AMETHYST_3, COLOR_TOPAZ_0,    COLOR_TOPAZ_1,    COLOR_TOPAZ_2,
    COLOR_TOPAZ_3,    COLOR_PERIDOT_0,  COLOR_PERIDOT_1,  COLOR_PERIDOT_2,
    COLOR_PERIDOT_3};

// Sorting by row first gives every build one canonical reading order.
// Sorting by address would make a car change after reloading the save.
struct Cell
{
    int x, y;
    bool operator<(Cell other) const
    {
        return y != other.y ? y < other.y : x < other.x;
    }
};

struct Grid
{
    std::map<Cell, const Blok *> cells;
    int left = 0, top = 0;
};

struct Visit
{
    const Blok *blok;
    Cell cell;
};

std::wstring TraceLinks(const Blok &selected, Grid &grid)
{
    // Positions come exclusively from the links. The player can pick any
    // blok, even while the artwork is being rescaled or animated.
    std::vector<Visit> pending{{&selected, {0, 0}}};
    std::map<const Blok *, Cell> positions;
    int right = 0, bottom = 0;
    while (!pending.empty())
    {
        const Visit visit = pending.back();
        pending.pop_back();
        const Blok *blok = visit.blok;
        const int x = visit.cell.x, y = visit.cell.y;

        // Two paths can reach the same blok (a pair of stacked 2s, for
        // example). Both must agree. Keep this bookkeeping off the live
        // bloks so an error can never leave behind traversal marks.
        const auto known = positions.emplace(blok, visit.cell);
        if (!known.second)
        {
            const Cell prior = known.first->second;
            if (prior.x != x || prior.y != y)
                return L"The links disagree about a blok's position.";
            continue;
        }

        grid.left = std::min(grid.left, x);
        grid.top = std::min(grid.top, y);
        right = std::max(right, x);
        bottom = std::max(bottom, y);
        if (right - grid.left >= MaxWidth || bottom - grid.top >= MaxHeight)
            return L"A train car fits up to " + std::to_wstring(MaxWidth) +
                   L" bloks across and " + std::to_wstring(MaxHeight) +
                   L" rows high. Split off a smaller build to export.";

        if (!grid.cells.emplace(visit.cell, blok).second)
            return L"Two bloks overlap in this build.";

        const Blok *left = blok->GetLeft(), *next = blok->GetRight();
        const Blok *above = blok->GetTop(), *below = blok->GetBottom();
        if ((left && left->GetRight() != blok) ||
            (next && next->GetLeft() != blok) ||
            (above && above->GetBottom() != blok) ||
            (below && below->GetTop() != blok))
            return L"This build has a broken blok connection.";
        if (left)
            pending.push_back({left, {x - 1, y}});
        if (next)
            pending.push_back({next, {x + 1, y}});
        if (above)
            pending.push_back({above, {x, y - 1}});
        if (below)
            pending.push_back({below, {x, y + 1}});
    }
    return {};
}

struct Piece
{
    int width = 0;
    int color = 0;
    int above = 0;
};

std::wstring ReadPiece(const Blok &start, Piece &piece)
{
    const auto color =
        std::find(std::begin(palette), std::end(palette), start.GetColor());
    if (color == std::end(palette))
        return L"Choose a Blokaroka palette before exporting.";
    piece.color = static_cast<int>(color - palette);

    // Each vertical snap belongs to the lower piece. Bit zero represents
    // its leftmost blok. This keeps overhangs and partial snaps intact.
    for (auto *blok = &start; blok; blok = blok->GetRight())
    {
        if (blok->GetColor() != *color)
            return L"A single piece has more than one color.";
        if (blok->HasTop())
            piece.above |= 1 << piece.width;
        ++piece.width;
    }
    if (piece.width != 1 && piece.width != 2 && piece.width != 4)
        return L"Train cars support 1-, 2- and 4-blok pieces.";
    return {};
}
} // namespace

COLORREF Color(int id)
{
    static_assert(std::size(palette) == ColorCount);
    return palette[id];
}

Export Capture(const Blok &selected)
{
    Grid grid;
    auto error = TraceLinks(selected, grid);
    if (!error.empty())
        return {{}, error};

    // Only a horizontal link joins bloks into a single piece. Two pieces
    // of the same color can sit flush while attached to the same base.
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "{\"version\":1,\"pieces\":[";
    bool first = true;
    for (const auto &entry : grid.cells)
    {
        const Blok *start = entry.second;
        if (start->HasLeft())
            continue;
        Piece piece;
        error = ReadPiece(*start, piece);
        if (!error.empty())
            return {{}, error};
        if (!first)
            out << ',';
        first = false;
        const Cell cell = entry.first;
        out << '[' << cell.x - grid.left << ',' << cell.y - grid.top << ','
            << piece.width << ',' << piece.color << ',' << piece.above << ']';
    }
    out << "]}";
    return {out.str(), {}};
}
} // namespace TrainCar
