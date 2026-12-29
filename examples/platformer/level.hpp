#pragma once

// A level of the platformer as plain data: which tile is drawn where, what collides, and where the
// player, coins, enemies, checkpoints and the goal start. Loaded from a text map (.txt) or a Tiled
// map (.tmj); no OpenGL, so it is unit-tested (tests/examples/test_platformer.cpp).

#include <astra2d/physics/tilemap.hpp>
#include <astra2d/renderer/tile_layer.hpp>
#include <astra2d/scene/tiled_map.hpp>

#include <glm/vec2.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace platformer {

/// Side of a tile in world units (one texel of the 16x16 art is one unit).
inline constexpr float kTileSize = 16.0F;

/// What a cell is made of: the tile numbers of the Tiled maps' tileset (levels/tiles.tsj). How it
/// looks is decided by dress() (dressing.hpp).
namespace tile {
inline constexpr int kNone = astra2d::TileLayer::kEmpty;
inline constexpr int kGrass = 0;
inline constexpr int kDirt = 1;
inline constexpr int kGrassLeft = 2;
inline constexpr int kGrassRight = 3;
inline constexpr int kStoneTop = 4;
inline constexpr int kStone = 5;
inline constexpr int kPlank = 6;
inline constexpr int kSpikes = 7;
inline constexpr int kCrate = 12;
inline constexpr int kBrick = 13;
inline constexpr int kGrassSingle = 14;
inline constexpr int kLava = 15;
inline constexpr int kCloud = 20;
inline constexpr int kIceTop = 22;
inline constexpr int kIce = 23;
inline constexpr int kBasaltTop = 24;
inline constexpr int kBasalt = 25;
inline constexpr int kMossTop = 27;
inline constexpr int kMoss = 28;
inline constexpr int kLadder = 38; ///< Climbed; the top one can be stood on.
inline constexpr int kPillar = 39; ///< Part of a stone pillar, 3 tiles wide.
} // namespace tile

/// Something that starts somewhere in the level.
enum class ThingKind {
    Player,     ///< Where the player starts.
    Coin,       ///< A coin to collect.
    Crawler,    ///< Walks along its floor; can be stomped.
    Flyer,      ///< A bat that flies back and forth; can be stomped.
    Spiker,     ///< Walks like a crawler, but hurts from above too.
    Barrier,    ///< A force field, 2 tiles high, that switches on and off; hurts while on.
    Heart,      ///< Gives back a heart.
    Platform,   ///< A hover drone to stand on: goes 4 tiles to the right and back.
    Lift,       ///< A hover drone that goes 4 tiles up and back.
    Checkpoint, ///< A terminal: where the player comes back after a fall.
    Goal,       ///< Ends the level: a computer that says Level::message, or the escape pod.
};

/// A ThingKind at a world position (the centre of its tile).
struct Thing {
    ThingKind kind = ThingKind::Coin; ///< What it is.
    glm::vec2 position{0.0F};         ///< World position.
};

/// A tile that hurts: spikes or lava.
struct Hazard {
    int x = 0;                 ///< Column.
    int y = 0;                 ///< Row, from the bottom.
    int frame = tile::kSpikes; ///< tile::kSpikes or tile::kLava (they hurt in different areas).
};

/// A box of plasma, in world coordinates.
struct PlasmaPool {
    glm::vec2 center{0.0F};      ///< Its middle.
    glm::vec2 halfExtents{0.0F}; ///< Half its size.
};

/// One level. Rows count from the bottom, like astra2d::TileGrid, with the level's bottom-left
/// corner at the world origin.
struct Level {
    std::string name; ///< Shown when the level starts.
    std::string hint; ///< A tip shown below the name.
    /// What the computer at the goal says; empty: the goal is the escape pod off the planet.
    std::string message;
    int width = 0;  ///< Columns.
    int height = 0; ///< Rows.
    astra2d::TileLayer
        ground;              ///< What each cell is made of (tile::kNone: air), row 0 at the bottom.
    astra2d::TileGrid solid; ///< Tiles that collide from every side.
    astra2d::TileGrid platforms; ///< One-way planks, clouds and tops of ladders (their own
                                 ///< collider, so the player can drop through them).
    std::vector<Hazard> hazards; ///< Spikes and lava.
    std::vector<Thing> things;   ///< Player start, coins, enemies, platforms, goals and more.

    /// World position of the centre of a cell.
    [[nodiscard]] glm::vec2 cellCenter(int x, int y) const;
    /// Size in world units.
    [[nodiscard]] glm::vec2 size() const;
    /// Where the player starts.
    [[nodiscard]] glm::vec2 playerStart() const;
    /// The centre of the lowest free cell of column @p x that stands on a solid or one-way tile;
    /// nothing if the column has none.
    [[nodiscard]] std::optional<glm::vec2> groundAt(int x) const;
    /// Number of things of @p kind.
    [[nodiscard]] int count(ThingKind kind) const;
};

/// The level's plasma as few boxes, from the bottom of each pool to the surface that is drawn.
[[nodiscard]] std::vector<PlasmaPool> plasmaPools(const Level& level);

/// Parses a text map (format in examples/assets/levels/level1.txt).
/// @throws std::runtime_error with the line number if it is malformed, or if it has no player
///         start, more than one, or no goal.
[[nodiscard]] Level parseTextLevel(std::string_view text);

/// Makes a level from a Tiled map: tile layers "ground" (required; tiles with the property
/// `collision` "solid" / "oneway" collide, tiles with `hazard` hurt) and "decor" (optional), an
/// object layer "objects" whose objects have the class player, coin, crawler, flyer, spiker,
/// barrier, heart, platform, lift, checkpoint or goal, and the map properties `name`, `hint` and
/// (optional) `message`.
/// @throws std::runtime_error as parseTextLevel(), or if a layer is missing or the tiles are not
///         16x16.
[[nodiscard]] Level levelFromTiled(const astra2d::TiledMap& map);

/// Loads a .txt text map or a .tmj / .json Tiled map.
/// @throws std::runtime_error if the file cannot be read or is not a valid level.
[[nodiscard]] Level loadLevel(const std::filesystem::path& file);

} // namespace platformer
