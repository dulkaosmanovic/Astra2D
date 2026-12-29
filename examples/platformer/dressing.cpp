#include "dressing.hpp"

#include <algorithm>

namespace platformer {

namespace {

constexpr int kSmallBlock = 8; // tiles: slab floors go on under blocks up to this wide

class Dresser {
public:
    Dresser(const Level& level, DressStyle style)
        : m_level(&level)
        , m_style(style)
    {
        const astra2d::TileLayer empty{
            .width = level.width, .height = level.height, .tileSize = kTileSize};
        m_out = {.plasma = empty, .ground = empty, .rope = empty};
    }

    Dressing run()
    {
        for (int y = 0; y < m_level->height; ++y) {
            for (int x = 0; x < m_level->width; ++x) {
                dressCell(x, y);
            }
        }
        return std::move(m_out);
    }

private:
    [[nodiscard]] int kind(int x, int y) const { return m_level->ground.at(x, y); }

    [[nodiscard]] bool rock(int x, int y) const
    {
        const bool outside = x < 0 || y < 0 || x >= m_level->width || y >= m_level->height;
        return outside || (m_level->solid.at(x, y) == astra2d::TileCollision::Solid &&
                           kind(x, y) != tile::kPillar && kind(x, y) != tile::kCrate);
    }

    // Cells of the same kind beside or above (x, y) in direction (dx, dy).
    [[nodiscard]] int run(int x, int y, int dx, int dy) const
    {
        int cells = 0;
        while (kind(x + (dx * (cells + 1)), y + (dy * (cells + 1))) == kind(x, y)) {
            ++cells;
        }
        return cells;
    }

    void dressCell(int x, int y)
    {
        switch (kind(x, y)) {
        case tile::kNone:
            return;
        case tile::kSpikes:
        case tile::kLava:
            m_out.plasma.set(x, y, plasmaTile(x, y));
            return;
        case tile::kLadder:
            m_out.ground.set(x, y, tile::kLadder);
            return;
        case tile::kPlank:
        case tile::kCloud:
            dressLedge(x, y);
            return;
        case tile::kPillar:
            dressPillar(x, y);
            return;
        case tile::kCrate:
            m_out.ground.set(x, y, crateTile(x, y));
            return;
        default:
            m_out.ground.set(x, y, rockTile(x, y));
        }
    }

    [[nodiscard]] int plasmaTile(int x, int y) const
    {
        const int below = std::min(run(x, y, 0, 1), 3);
        return below == 0 ? art::kPlasma : art::kDepths + (art::kFlowFrames * (below - 1));
    }

    void dressLedge(int x, int y)
    {
        int piece = 1 + (x % 2); // of the ledge: left end, two middles, right end
        int rope = 1;            // left end, middle, right end
        if (run(x, y, -1, 0) == 0) {
            piece = rope = 0;
        } else if (run(x, y, 1, 0) == 0) {
            piece = 3;
            rope = 2;
        }
        m_out.ground.set(x, y, art::kLedge + piece);
        if (m_style.ropeBridges && y + 1 < m_level->height) {
            m_out.rope.set(x, y + 1, art::kRope + rope);
        }
    }

    // Pillars are 3 tiles wide: capital, plain shaft, its pattern and bricks, shaft further down.
    // Standing in plasma, it shows around them (they are narrower than their capital).
    void dressPillar(int x, int y)
    {
        constexpr int kRows = 5; // the sixth is the foot
        const int column = run(x, y, -1, 0) % 3;
        const int row = run(x, y, 0, 1);
        const bool foot = row > 0 && rock(x, y - 1);
        m_out.ground.set(x, y, art::kPillar + (3 * (foot ? kRows : row % kRows)) + column);
        const int beside = column == 0 ? x - 1 : x + 3 - column;
        if (kind(beside, y) == tile::kLava) {
            m_out.plasma.set(x, y, plasmaTile(beside, y));
        }
    }

    // Two crates by two are one big crate.
    [[nodiscard]] int crateTile(int x, int y) const
    {
        const int column = run(x, y, -1, 0) % 2;
        const int row = run(x, y, 0, 1) % 2;
        const int left = x - column;
        const int top = y + row;
        const auto crate = [&](int cx, int cy) { return kind(cx, cy) == tile::kCrate; };
        const bool big = crate(left, top) && crate(left + 1, top) && crate(left, top - 1) &&
                         crate(left + 1, top - 1);
        return big ? art::kCrate + 1 + (2 * row) + column : art::kCrate;
    }

    // Cells of rock above (x, y), or -1 if it goes on to the level's top.
    [[nodiscard]] int rockAbove(int x, int y) const
    {
        int cells = 0;
        while (rock(x, y + cells + 1)) {
            ++cells;
            if (y + cells >= m_level->height) {
                return -1;
            }
        }
        return cells;
    }

    // Plasma with a rock bottom under it: a pit, whose walls are plain body below the surface.
    [[nodiscard]] bool pit(int x, int y) const
    {
        while (kind(x, y) == tile::kLava) {
            --y;
            if (y >= 0 && rock(x, y)) {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] int rockTile(int x, int y) const
    {
        const int below = belowSurface(x, y);
        return below >= 0 ? surfaceTile(x, y, below) : innerTile(x, y);
    }

    // 0 for rock's lit surface, 1 for the row below it, -1 for anything else. Under plasma and at
    // the level's top there is no surface.
    [[nodiscard]] int belowSurface(int x, int y) const
    {
        const int above = rockAbove(x, y);
        const bool covered = above < 0 || kind(x, y + above + 1) == tile::kLava;
        return !covered && above < 2 ? above : -1;
    }

    // Tiles through the rock from (x, y) to a surface in the same row, in direction @p dx; 0: none
    // within a small block.
    [[nodiscard]] int toSurface(int x, int y, int dx) const
    {
        for (int tiles = 1; tiles <= kSmallBlock && rock(x + (dx * tiles), y); ++tiles) {
            if (belowSurface(x + (dx * tiles), y) >= 0) {
                return tiles;
            }
        }
        return 0;
    }

    // The ground's surface going on under what stands on it, or kNone.
    [[nodiscard]] int jointTile(int x, int y) const
    {
        const int left = toSurface(x, y, -1);
        const int right = toSurface(x, y, 1);
        const int fromLeft = left > 0 ? belowSurface(x - left, y) : -1;
        const int fromRight = right > 0 ? belowSurface(x + right, y) : -1;
        if (m_style.slabFloors && fromLeft >= 0 && fromLeft == fromRight &&
            left + right - 1 <= kSmallBlock) {
            return (fromLeft == 0 ? art::kTop : art::kLow) + (x % art::kColumns);
        }
        if (left == 1 || left == 2) {
            return art::kJoint + (4 * fromLeft) + left - 1;
        }
        if (right == 1 || right == 2) {
            return art::kJoint + (4 * fromRight) + 2 + right - 1;
        }
        return tile::kNone;
    }

    // The lit surface (@p below 0) and the row below it (1).
    [[nodiscard]] int surfaceTile(int x, int y, int below) const
    {
        const bool left = !rock(x - 1, y);
        const bool right = !rock(x + 1, y);
        if (left && right) {
            return art::kThinTop + below;
        }
        if (left || right) {
            return art::kTopEnds + (2 * below) + (right ? 1 : 0);
        }
        return (below == 0 ? art::kTop : art::kLow) + (x % art::kColumns);
    }

    // The row of a side's picture, counted from below the surface (or the level's top), so what is
    // carved on a column starts whole. On its last tile above the floor nothing is started.
    [[nodiscard]] int sideRow(int x, int y) const
    {
        constexpr int kPlainRow = 2;
        const int above = rockAbove(x, y);
        const int fromTop = above < 0 ? m_level->height - 1 - y : std::max(above - 2, 0);
        const int row = fromTop % art::kRows;
        const bool startsCarving = row == 0 || row == 4;
        const bool last = jointTile(x, y - 1) != tile::kNone;
        return m_style.slabFloors && startsCarving && last ? kPlainRow : row;
    }

    // Rock below its surface: its sides, two tiles deep, its underside and its body.
    [[nodiscard]] int innerTile(int x, int y) const
    {
        const auto open = [&](int cx) { return !rock(cx, y) && !pit(cx, y); };
        const bool left = open(x - 1);
        const bool right = open(x + 1);
        const int row = sideRow(x, y);
        const int column = x % art::kColumns;
        if (left && right) {
            return art::kThin + row;
        }
        if (left || right) {
            const int side = right ? 1 : 0;
            return rock(x, y - 1) ? (right ? art::kRight : art::kLeft) + (2 * row)
                                  : art::kCorners + side;
        }
        if (!rock(x, y - 1)) {
            return art::kUnder + column;
        }
        if (const int joint = jointTile(x, y); joint != tile::kNone) {
            return joint;
        }
        if (open(x - 2)) {
            return art::kLeft + (2 * row) + 1;
        }
        if (open(x + 2)) {
            return art::kRight + (2 * row) + 1;
        }
        return art::kBody + (art::kColumns * ((m_level->height - 1 - y) % art::kRows)) + column;
    }

    const Level* m_level;
    DressStyle m_style;
    Dressing m_out;
};

} // namespace

Dressing dress(const Level& level, DressStyle style)
{
    return Dresser(level, style).run();
}

} // namespace platformer
