#pragma once

// Which tiles of the zone's sheet (tiles_<zone>.png, made by scripts/build_runner_assets.py) a
// level is drawn with. Like level.hpp without OpenGL, tested in tests/examples/test_platformer.cpp.

#include "level.hpp"

namespace platformer {

/// Frames of tiles_<zone>.png.
namespace art {
inline constexpr int kColumns = 8;   ///< Rock repeats after so many columns,
inline constexpr int kRows = 6;      ///< and its body and sides after so many rows.
inline constexpr int kTop = 64;      ///< The ground's lit surface, by column.
inline constexpr int kLow = 72;      ///< The row below it.
inline constexpr int kBody = 80;     ///< Its inside, by row and column.
inline constexpr int kLeft = 128;    ///< Its left side: per row the outer and the inner tile.
inline constexpr int kRight = 140;   ///< The same for its right side.
inline constexpr int kUnder = 152;   ///< Its underside, by column.
inline constexpr int kTopEnds = 160; ///< Left and right end of the surface; then of the row below.
inline constexpr int kCorners = 164; ///< Bottom left and right corner.
inline constexpr int kThin = 168;    ///< Rock one tile wide, by row.
inline constexpr int kThinTop = 174; ///< Its surface and the row below.
inline constexpr int kLedge = 176;   ///< Left end, two middles, right end.
inline constexpr int kRope = 180;   ///< The bridge's rope above its left end, middle and right end.
inline constexpr int kPillar = 184; ///< 3 columns x 6 rows, from the top.
inline constexpr int kCrate = 202;  ///< A small crate; then a big one, 2x2.
inline constexpr int kPlasma = 216; ///< Its surface, flowing (16).
inline constexpr int kDepths = 232; ///< Three depths below it, flowing (16 each).
/// The surface going on under a wall: 2 tiles to the right, 2 to the left; then the row below it.
inline constexpr int kJoint = 208;
inline constexpr int kFlowFrames = 16; ///< Frames of the flow, one texel each.
} // namespace art

/// The tile layers a level is drawn with, back to front.
struct Dressing {
    astra2d::TileLayer plasma; ///< First frame of each cell's flow (add 0 to kFlowFrames - 1).
    astra2d::TileLayer ground; ///< Rock, pillars, crates, ledges and ladders.
    astra2d::TileLayer rope;   ///< Above the bridges.
};

/// What differs between the zones.
struct DressStyle {
    bool ropeBridges = false; ///< Ledges are rope bridges, with their rope in the cells above.
    bool slabFloors = false;  ///< Floors are slabs that go on under small blocks standing on them;
                              ///< otherwise what stands on the ground is one rock with it.
};

/// Picks the tiles of @p level: rock gets a lit surface two rows deep, sides two tiles deep from
/// the surface down to its bottom corners, an underside and a body. Where a wall stands on the
/// ground, the surface goes on under it for two tiles and ends there. Ledges get ends. Cells
/// outside the level count as rock.
[[nodiscard]] Dressing dress(const Level& level, DressStyle style);

} // namespace platformer
