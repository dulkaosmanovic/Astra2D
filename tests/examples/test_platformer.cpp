// The platformer example's game logic, which does not need OpenGL: text and Tiled levels (and the
// shipped levels themselves), and the movement rules with coyote time and jump buffering.

#include "../../examples/platformer/controller.hpp"
#include "../../examples/platformer/dressing.hpp"
#include "../../examples/platformer/level.hpp"

#include <astra2d/scene/tiled_map.hpp>

#include <astra2d/physics/world.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <ranges>
#include <stdexcept>
#include <string>

using platformer::JumpController;
using platformer::Level;
using platformer::MoveTuning;
using platformer::ThingKind;
namespace art = platformer::art;
namespace tile = platformer::tile;

namespace {

constexpr float kDt = 1.0F / 60.0F;

const char* const kSmallLevel = R"(; a comment
name: Test Hills
hint: jump!
message: go on
map:
...o.....
.P...-e.F
#####^###
)";

void expectError(const std::string& text, const std::string& message)
{
    try {
        (void)platformer::parseTextLevel(text);
        FAIL() << "expected an error containing '" << message << "'";
    } catch (const std::runtime_error& error) {
        EXPECT_NE(std::string(error.what()).find(message), std::string::npos) << error.what();
    }
}

} // namespace

// ---------------------------------------------------------------------------------------------
// Text levels

TEST(PlatformerLevelTests, ParsesATextLevel)
{
    const Level level = platformer::parseTextLevel(kSmallLevel);
    EXPECT_EQ(level.name, "Test Hills");
    EXPECT_EQ(level.hint, "jump!");
    EXPECT_EQ(level.message, "go on");
    EXPECT_EQ(level.width, 9);
    EXPECT_EQ(level.height, 3);
    EXPECT_EQ(level.size(), glm::vec2(9.0F * 16.0F, 3.0F * 16.0F));
    // Row 0 is the bottom line of the map.
    EXPECT_EQ(level.ground.at(0, 0), tile::kGrass);     // the border counts as ground
    EXPECT_EQ(level.ground.at(6, 0), tile::kGrassLeft); // spikes on its left
    EXPECT_EQ(level.ground.at(5, 0), tile::kSpikes);
    EXPECT_EQ(level.ground.at(4, 0), tile::kGrassRight); // spikes on its right
    EXPECT_EQ(level.ground.at(5, 1), tile::kPlank);
    EXPECT_EQ(level.ground.at(0, 2), tile::kNone);
    EXPECT_EQ(level.ground.at(-1, 0), tile::kNone);

    EXPECT_EQ(level.solid.at(0, 0), astra2d::TileCollision::Solid);
    EXPECT_EQ(level.solid.at(5, 0), astra2d::TileCollision::Empty); // spikes do not collide
    EXPECT_EQ(level.platforms.at(5, 1), astra2d::TileCollision::OneWay);
    ASSERT_EQ(level.hazards.size(), 1U);
    EXPECT_EQ(level.hazards[0].x, 5);
    EXPECT_EQ(level.hazards[0].y, 0);

    EXPECT_EQ(level.playerStart(), glm::vec2(1.5F * 16.0F, 1.5F * 16.0F));
    EXPECT_EQ(level.count(ThingKind::Coin), 1);
    EXPECT_EQ(level.count(ThingKind::Crawler), 1);
    EXPECT_EQ(level.count(ThingKind::Goal), 1);
}

TEST(PlatformerLevelTests, FindsTheGroundOfAColumn)
{
    const Level level = platformer::parseTextLevel(kSmallLevel);
    EXPECT_EQ(level.groundAt(0), level.cellCenter(0, 1)); // on the ground
    EXPECT_EQ(level.groundAt(5), level.cellCenter(5, 2)); // on the plank, above the spikes
    EXPECT_EQ(level.groundAt(9), std::nullopt);           // outside the level
}

TEST(PlatformerDressingTests, RockHasOneOutlineFromItsSurfaceToItsUnderside)
{
    const Level level = platformer::parseTextLevel(
        "map:\nP..........F\n.##########.\n.##########.\n.##########.\n.##########.\n"
        ".##########.\n............\n");
    const auto ground = platformer::dress(level, {}).ground;
    EXPECT_EQ(ground.at(0, 5), tile::kNone);
    EXPECT_EQ(ground.at(1, 5), art::kTopEnds); // the sides start at the surface
    EXPECT_EQ(ground.at(10, 5), art::kTopEnds + 1);
    EXPECT_EQ(ground.at(1, 4), art::kTopEnds + 2);
    EXPECT_EQ(ground.at(10, 4), art::kTopEnds + 3);
    EXPECT_EQ(ground.at(4, 5), art::kTop + 4); // by column, 8 of them
    EXPECT_EQ(ground.at(9, 5), art::kTop + 1);
    EXPECT_EQ(ground.at(5, 4), art::kLow + 5);
    EXPECT_EQ(ground.at(1, 3), art::kLeft); // its picture starts below the surface
    EXPECT_EQ(ground.at(2, 3), art::kLeft + 1);
    EXPECT_EQ(ground.at(10, 3), art::kRight);
    EXPECT_EQ(ground.at(9, 3), art::kRight + 1);
    EXPECT_EQ(ground.at(1, 2), art::kLeft + 2);
    EXPECT_EQ(ground.at(5, 3), art::kBody + (art::kColumns * 3) + 5);
    EXPECT_EQ(ground.at(1, 1), art::kCorners);
    EXPECT_EQ(ground.at(10, 1), art::kCorners + 1);
    EXPECT_EQ(ground.at(4, 1), art::kUnder + 4);
}

TEST(PlatformerDressingTests, TheLevelsEdgesAreRock)
{
    const Level level = platformer::parseTextLevel("map:\n#P..F#\n######\n######\n######\n");
    const auto ground = platformer::dress(level, {}).ground;
    EXPECT_EQ(ground.at(0, 3), art::kRight); // a wall up to the level's top has no surface
    EXPECT_EQ(ground.at(1, 2), art::kTop + 1);
    EXPECT_EQ(ground.at(0, 0), art::kBody + (art::kColumns * 3)); // and no side at the level's
}

TEST(PlatformerDressingTests, TheGroundsSurfaceGoesOnUnderWhatStandsOnIt)
{
    // A wall 11 wide: the surface goes 2 tiles under it from each side.
    const Level wall = platformer::parseTextLevel(
        "map:\nP...........F..\n..###########..\n..###########..\n..###########..\n"
        "..###########..\n###############\n###############\n###############\n");
    const auto ground = platformer::dress(wall, {}).ground;
    EXPECT_EQ(ground.at(1, 2), art::kTop + 1);
    EXPECT_EQ(ground.at(2, 2), art::kJoint);
    EXPECT_EQ(ground.at(3, 2), art::kJoint + 1);
    EXPECT_EQ(ground.at(12, 2), art::kJoint + 2);
    EXPECT_EQ(ground.at(11, 2), art::kJoint + 3);
    EXPECT_EQ(ground.at(2, 1), art::kJoint + 4);
    EXPECT_GE(ground.at(7, 2), art::kBody);
    EXPECT_LT(ground.at(7, 2), art::kLeft);
    // A small block: it goes on all the way, and the block's one row of side is a plain one.
    const Level block = platformer::parseTextLevel(
        "map:\nP.....F.\n..####..\n..####..\n..####..\n########\n########\n########\n");
    const auto under = platformer::dress(block, {.slabFloors = true}).ground;
    EXPECT_EQ(under.at(3, 2), art::kTop + 3);
    EXPECT_EQ(under.at(3, 1), art::kLow + 3);
    EXPECT_EQ(under.at(2, 3), art::kLeft + 4);
    // Without slabs, block and ground are one rock: the surface ends under it.
    const auto rock = platformer::dress(block, {}).ground;
    EXPECT_EQ(rock.at(2, 2), art::kJoint);
    EXPECT_EQ(rock.at(3, 2), art::kJoint + 1);
}

TEST(PlatformerDressingTests, APlasmaPitsWallsArePlainBelowTheSurface)
{
    const Level level =
        platformer::parseTextLevel("map:\nP......F\n###LL###\n###LL###\n###LL###\n########\n");
    const auto ground = platformer::dress(level, {}).ground;
    EXPECT_EQ(ground.at(2, 3), art::kTopEnds + 1);
    EXPECT_EQ(ground.at(2, 1), art::kBody + (art::kColumns * 3) + 2);
    EXPECT_EQ(ground.at(3, 0), art::kBody + (art::kColumns * 4) + 3); // its bottom has no surface
}

TEST(PlatformerDressingTests, PlasmaIsDarkerTheDeeperAndShowsAroundPillars)
{
    const Level level = platformer::parseTextLevel(
        "map:\nP.......F\n#..TTT..#\n#LLTTTLL#\n#LLTTTLL#\n#LLTTTLL#\n#LLTTTLL#\n#LLTTTLL#\n");
    const platformer::Dressing dressing = platformer::dress(level, {});
    const auto depth = [](int d) { return art::kDepths + (art::kFlowFrames * d); };
    EXPECT_EQ(dressing.plasma.at(1, 4), art::kPlasma);
    EXPECT_EQ(dressing.plasma.at(1, 3), depth(0));
    EXPECT_EQ(dressing.plasma.at(2, 2), depth(1));
    EXPECT_EQ(dressing.plasma.at(1, 1), depth(2));
    EXPECT_EQ(dressing.plasma.at(1, 0), depth(2)); // no deeper shade
    EXPECT_EQ(dressing.plasma.at(3, 5), tile::kNone);
    EXPECT_EQ(dressing.plasma.at(3, 4), art::kPlasma); // behind the pillar
    EXPECT_EQ(dressing.plasma.at(5, 3), depth(0));
    EXPECT_EQ(dressing.ground.at(3, 5), art::kPillar); // its capital
    EXPECT_EQ(dressing.ground.at(5, 5), art::kPillar + 2);
    EXPECT_EQ(dressing.ground.at(4, 4), art::kPillar + 3 + 1);
    EXPECT_EQ(level.solid.at(4, 4), astra2d::TileCollision::Solid);
    EXPECT_EQ(level.hazards.size(), 20U);
}

TEST(PlatformerLevelTests, PlasmaPoolsAreWholeBoxesUpToTheirSurface)
{
    const Level level = platformer::parseTextLevel(
        "map:\nP.......F\n#..TTT..#\n#LLTTTLL#\n#LLTTTLL#\n#LLTTTLL#\n#########\n");
    const auto pools = platformer::plasmaPools(level);
    ASSERT_EQ(pools.size(), 2U); // one on each side of the pillar
    for (const platformer::PlasmaPool& pool : pools) {
        EXPECT_EQ(pool.halfExtents, glm::vec2(16.0F, 23.0F)); // 2 x 3 tiles less the 2 above it
        EXPECT_FLOAT_EQ(pool.center.y, 16.0F + 23.0F);
    }
    EXPECT_FLOAT_EQ(pools[0].center.x, 32.0F);
    EXPECT_FLOAT_EQ(pools[1].center.x, 112.0F);
}

TEST(PlatformerDressingTests, LedgesHaveEndsAndBridgesARope)
{
    const Level level = platformer::parseTextLevel("map:\nP....F\n......\n.----.\n######\n");
    const platformer::Dressing bridge = platformer::dress(level, {.ropeBridges = true});
    EXPECT_EQ(bridge.ground.at(1, 1), art::kLedge);
    EXPECT_EQ(bridge.ground.at(4, 1), art::kLedge + 3);
    EXPECT_EQ(bridge.rope.at(1, 2), art::kRope);
    EXPECT_EQ(bridge.rope.at(2, 2), art::kRope + 1);
    EXPECT_EQ(bridge.rope.at(4, 2), art::kRope + 2);
    EXPECT_EQ(platformer::dress(level, {}).rope.at(1, 2), tile::kNone);
}

TEST(PlatformerDressingTests, FourCratesAreABigOne)
{
    const Level level = platformer::parseTextLevel("map:\nP....F\n.XX...\n.XX.X.\n######\n");
    const auto ground = platformer::dress(level, {}).ground;
    EXPECT_EQ(ground.at(1, 2), art::kCrate + 1);
    EXPECT_EQ(ground.at(2, 1), art::kCrate + 4);
    EXPECT_EQ(ground.at(4, 1), art::kCrate);
}

TEST(PlatformerLevelTests, OnlyTheTopOfALadderCanBeStoodOn)
{
    const Level level = platformer::parseTextLevel("map:\nP..F\n.h..\n.h..\n####\n");
    EXPECT_EQ(level.platforms.at(1, 2), astra2d::TileCollision::OneWay);
    EXPECT_EQ(level.platforms.at(1, 1), astra2d::TileCollision::Empty);
    EXPECT_EQ(level.solid.at(1, 1), astra2d::TileCollision::Empty);
}

TEST(PlatformerLevelTests, IceBasaltAndMossGetATopAndCollide)
{
    const Level level = platformer::parseTextLevel("map:\nP....F\nIIRRNN\nIIRRNN\n");
    EXPECT_EQ(level.ground.at(0, 1), tile::kIceTop);
    EXPECT_EQ(level.ground.at(0, 0), tile::kIce);
    EXPECT_EQ(level.ground.at(3, 1), tile::kBasaltTop);
    EXPECT_EQ(level.ground.at(3, 0), tile::kBasalt);
    EXPECT_EQ(level.ground.at(4, 1), tile::kMossTop);
    EXPECT_EQ(level.ground.at(4, 0), tile::kMoss);
    EXPECT_EQ(level.solid.at(2, 0), astra2d::TileCollision::Solid);
    EXPECT_EQ(level.solid.at(5, 1), astra2d::TileCollision::Solid);
}

TEST(PlatformerLevelTests, ReadsEnemiesPlatformsAndClouds)
{
    const Level level = platformer::parseTextLevel("map:\n.v.H..\nPkZMVF\n~~#...\n");
    for (const ThingKind kind : {ThingKind::Flyer, ThingKind::Spiker, ThingKind::Barrier,
                                 ThingKind::Heart, ThingKind::Platform, ThingKind::Lift}) {
        EXPECT_EQ(level.count(kind), 1);
    }
    EXPECT_EQ(level.ground.at(0, 0), tile::kCloud);
    EXPECT_EQ(level.platforms.at(1, 0), astra2d::TileCollision::OneWay); // clouds are one-way
    EXPECT_EQ(level.solid.at(1, 0), astra2d::TileCollision::Empty);
}

TEST(PlatformerLevelTests, GroundGetsGrassOnTopAndDirtBelow)
{
    const Level level = platformer::parseTextLevel("map:\n.P.F.\n.###.\n.###.\n");
    EXPECT_EQ(level.ground.at(1, 1), tile::kGrassLeft);
    EXPECT_EQ(level.ground.at(2, 1), tile::kGrass);
    EXPECT_EQ(level.ground.at(3, 1), tile::kGrassRight);
    EXPECT_EQ(level.ground.at(2, 0), tile::kDirt);
    const Level pillar = platformer::parseTextLevel("map:\nP.F\n.#.\n");
    EXPECT_EQ(pillar.ground.at(1, 0), tile::kGrassSingle);
}

TEST(PlatformerLevelTests, ShortRowsArePadded)
{
    const Level level = platformer::parseTextLevel("map:\nP\n.F\n#######\n");
    EXPECT_EQ(level.width, 7);
    EXPECT_EQ(level.ground.at(6, 1), tile::kNone);
    EXPECT_EQ(level.solid.at(0, 1), astra2d::TileCollision::Empty);
}

TEST(PlatformerLevelTests, MalformedTextLevelsThrow)
{
    expectError("name: x\n", "no 'map:'");
    expectError("map:\n\n", "no rows");
    expectError("colour: red\nmap:\nPF\n", "line 1: unknown key 'colour'");
    expectError("this is not a key\n", "line 1");
    expectError("; c\nmap:\nP?F\n", "line 3, column 2: unknown tile '?'");
    // There is no decoration any more (it was confused with things to touch or avoid).
    expectError("map:\nPbF\n###\n", "line 2, column 2: unknown tile 'b'");
    expectError("map:\n...F\n####\n", "exactly one player start, not 0");
    expectError("map:\nP.PF\n####\n", "exactly one player start, not 2");
    expectError("map:\nP...\n####\n", "no goal");
}

TEST(PlatformerLevelTests, ToleratesWindowsLineEnds)
{
    const Level level = platformer::parseTextLevel("name: crlf\r\nmap:\r\nPF\r\n##\r\n");
    EXPECT_EQ(level.name, "crlf");
    EXPECT_EQ(level.width, 2);
}

// ---------------------------------------------------------------------------------------------
// Tiled levels

TEST(PlatformerLevelTests, MakesALevelFromATiledMap)
{
    const nlohmann::json map = nlohmann::json::parse(R"({
      "type": "map", "orientation": "orthogonal", "infinite": false,
      "width": 3, "height": 2, "tilewidth": 16, "tileheight": 16,
      "properties": [{"name": "name", "type": "string", "value": "Tiled Test"},
                     {"name": "message", "type": "string", "value": "onwards"}],
      "tilesets": [{"firstgid": 1, "name": "tiles", "tilewidth": 16, "tileheight": 16,
                    "tilecount": 16, "columns": 8,
                    "tiles": [{"id": 0, "properties": [{"name": "collision", "type": "string", "value": "solid"}]},
                              {"id": 6, "properties": [{"name": "collision", "type": "string", "value": "oneway"}]},
                              {"id": 7, "properties": [{"name": "hazard", "type": "bool", "value": true}]}]}],
      "layers": [
        {"type": "tilelayer", "name": "ground", "width": 3, "height": 2, "data": [0, 7, 0, 1, 8, 1]},
        {"type": "objectgroup", "name": "objects", "objects": [
          {"id": 1, "type": "player", "point": true, "x": 8, "y": 8},
          {"id": 2, "type": "goal", "point": true, "x": 40, "y": 8},
          {"id": 3, "type": "coin", "x": 16, "y": 0, "width": 16, "height": 16}]}
      ]})");
    const Level level = platformer::levelFromTiled(astra2d::parseTiledMap(map));
    EXPECT_EQ(level.name, "Tiled Test");
    EXPECT_EQ(level.message, "onwards");
    EXPECT_EQ(level.width, 3);
    EXPECT_EQ(level.height, 2);
    EXPECT_EQ(level.ground.at(0, 0), 0); // Tiled's bottom row is row 0
    EXPECT_EQ(level.ground.at(1, 1), tile::kPlank);
    EXPECT_EQ(level.solid.at(0, 0), astra2d::TileCollision::Solid);
    EXPECT_EQ(level.solid.at(1, 0), astra2d::TileCollision::Empty);
    EXPECT_EQ(level.platforms.at(1, 1), astra2d::TileCollision::OneWay);
    ASSERT_EQ(level.hazards.size(), 1U);
    EXPECT_EQ(level.hazards[0].x, 1);
    EXPECT_EQ(level.hazards[0].y, 0);
    EXPECT_EQ(level.playerStart(), glm::vec2(8.0F, 24.0F));
    EXPECT_EQ(level.count(ThingKind::Coin), 1);
}

TEST(PlatformerLevelTests, TiledLevelErrors)
{
    nlohmann::json map = nlohmann::json::parse(R"({
      "type": "map", "width": 2, "height": 1, "tilewidth": 16, "tileheight": 16,
      "layers": [{"type": "objectgroup", "name": "objects", "objects": []}]})");
    EXPECT_THROW((void)platformer::levelFromTiled(astra2d::parseTiledMap(map)),
                 std::runtime_error); // no ground layer
    map["layers"].push_back(
        {{"type", "tilelayer"}, {"name", "ground"}, {"width", 2}, {"height", 1}, {"data", {0, 0}}});
    map["layers"][0]["objects"].push_back({{"id", 7}, {"type", "dragon"}, {"x", 0}, {"y", 0}});
    try {
        (void)platformer::levelFromTiled(astra2d::parseTiledMap(map));
        FAIL();
    } catch (const std::runtime_error& error) {
        EXPECT_NE(std::string(error.what()).find("unknown class 'dragon'"), std::string::npos);
    }
    map["tilewidth"] = 32;
    EXPECT_THROW((void)platformer::levelFromTiled(astra2d::parseTiledMap(map)), std::runtime_error);
}

// The levels that ship with the game load and are complete: a start, a goal, coins, enemies, and
// every thing inside the level.
TEST(PlatformerLevelTests, ShippedLevelsAreValid)
{
    const std::filesystem::path levels = std::filesystem::path(ASTRA2D_ASSETS_DIR) / "levels";
    const std::array<const char*, 3> files = {"level1.txt", "level2.tmj", "level3.tmj"};
    for (const char* file : files) {
        SCOPED_TRACE(file);
        const Level level = platformer::loadLevel(levels / file);
        EXPECT_FALSE(level.name.empty());
        // The computer at the end of each level points the way; only the last one ends at the
        // escape pod.
        EXPECT_EQ(level.message.empty(), file == files.back());
        // The terminal prints the message's lines (split at '|'); each must fit its panel.
        for (const auto line : std::views::split(std::string_view(level.message), '|')) {
            EXPECT_LE(std::ranges::distance(line), 32);
        }
        EXPECT_FALSE(level.hint.empty());
        EXPECT_GE(level.count(ThingKind::Coin), 10);
        EXPECT_GE(level.count(ThingKind::Crawler) + level.count(ThingKind::Flyer) +
                      level.count(ThingKind::Spiker),
                  3);
        EXPECT_GE(level.count(ThingKind::Checkpoint), 1);
        for (const platformer::Thing& thing : level.things) {
            EXPECT_GT(thing.position.x, 0.0F);
            EXPECT_LT(thing.position.x, level.size().x);
            EXPECT_GT(thing.position.y, 0.0F);
            EXPECT_LT(thing.position.y, level.size().y);
        }
        // Drones side by side make a wider platform; one above another is a misplaced drone
        // (they would move out of line with each other).
        for (const platformer::Thing& a : level.things) {
            for (const platformer::Thing& b : level.things) {
                const bool drones = (a.kind == ThingKind::Platform || a.kind == ThingKind::Lift) &&
                                    (b.kind == ThingKind::Platform || b.kind == ThingKind::Lift);
                EXPECT_FALSE(drones && a.position.x == b.position.x &&
                             std::abs(a.position.y - b.position.y) == platformer::kTileSize)
                    << "drones stacked at x " << a.position.x;
            }
        }
        // The player starts standing on something solid.
        const glm::vec2 start = level.playerStart() / platformer::kTileSize;
        EXPECT_EQ(level.solid.at(static_cast<int>(start.x), static_cast<int>(start.y) - 1),
                  astra2d::TileCollision::Solid);
    }
    EXPECT_THROW((void)platformer::loadLevel(levels / "missing.txt"), std::runtime_error);
}

// ---------------------------------------------------------------------------------------------
// Movement

TEST(PlatformerControllerTests, JumpsWhenPressedOnTheGround)
{
    JumpController jump;
    EXPECT_FALSE(jump.update(kDt, true, false));
    EXPECT_TRUE(jump.update(kDt, true, true));
    EXPECT_FALSE(jump.update(kDt, true, false)); // one press, one jump
}

TEST(PlatformerControllerTests, CannotJumpInTheAirWithoutCoyoteTime)
{
    JumpController jump;
    EXPECT_FALSE(jump.update(kDt, false, true));
    EXPECT_FALSE(jump.update(kDt, false, true));
}

TEST(PlatformerControllerTests, CoyoteTimeAllowsALateJump)
{
    const MoveTuning tuning;
    JumpController jump;
    jump.update(kDt, true, false);
    // Walked off a ledge: still jumps within the coyote time...
    const int lateSteps = static_cast<int>(tuning.coyoteTime / kDt) - 1;
    for (int i = 0; i < lateSteps; ++i) {
        EXPECT_FALSE(jump.update(kDt, false, false));
    }
    EXPECT_TRUE(jump.update(kDt, false, true));
    // ...but only once: a second press in the air does nothing.
    EXPECT_FALSE(jump.update(kDt, false, true));

    // Too late.
    JumpController late;
    late.update(kDt, true, false);
    for (int i = 0; i < static_cast<int>(tuning.coyoteTime / kDt) + 2; ++i) {
        late.update(kDt, false, false);
    }
    EXPECT_EQ(late.coyoteLeft(), 0.0F);
    EXPECT_FALSE(late.update(kDt, false, true));
}

TEST(PlatformerControllerTests, BufferedPressJumpsOnLanding)
{
    const MoveTuning tuning;
    JumpController jump;
    EXPECT_FALSE(jump.update(kDt, false, true)); // pressed while falling
    const int stepsBeforeLanding = static_cast<int>(tuning.jumpBufferTime / kDt) - 2;
    for (int i = 0; i < stepsBeforeLanding; ++i) {
        EXPECT_FALSE(jump.update(kDt, false, false));
    }
    EXPECT_GT(jump.bufferLeft(), 0.0F);
    EXPECT_TRUE(jump.update(kDt, true, false)); // landed: the jump happens now

    // Pressed too early: forgotten by the time of landing.
    JumpController early;
    early.update(kDt, false, true);
    for (int i = 0; i < static_cast<int>(tuning.jumpBufferTime / kDt) + 2; ++i) {
        early.update(kDt, false, false);
    }
    EXPECT_FALSE(early.update(kDt, true, false));
}

TEST(PlatformerControllerTests, ResetForgetsBothGraceTimes)
{
    JumpController jump;
    jump.update(kDt, true, false);
    jump.update(kDt, false, true);
    jump.reset();
    EXPECT_EQ(jump.coyoteLeft(), 0.0F);
    EXPECT_EQ(jump.bufferLeft(), 0.0F);
    JumpController custom(0.0F, 0.0F); // no grace at all
    custom.update(kDt, true, false);
    EXPECT_FALSE(custom.update(kDt, false, true));
}

TEST(PlatformerControllerTests, HorizontalVelocityAcceleratesAndStops)
{
    const MoveTuning t;
    float v = 0.0F;
    v = platformer::horizontalVelocity(v, 1.0F, true, t, kDt);
    EXPECT_NEAR(v, t.groundAccel * kDt, 1e-3F);
    for (int i = 0; i < 60; ++i) {
        v = platformer::horizontalVelocity(v, 1.0F, true, t, kDt);
    }
    EXPECT_EQ(v, t.runSpeed); // capped
    // Releasing stops faster on the ground than in the air.
    const float ground = platformer::horizontalVelocity(v, 0.0F, true, t, kDt);
    const float air = platformer::horizontalVelocity(v, 0.0F, false, t, kDt);
    EXPECT_LT(ground, air);
    // Turning around uses the deceleration.
    EXPECT_NEAR(platformer::horizontalVelocity(v, -1.0F, true, t, kDt), v - (t.groundDecel * kDt),
                1e-3F);
    // Stick input beyond 1 is clamped.
    EXPECT_LE(platformer::horizontalVelocity(t.runSpeed, 3.0F, true, t, kDt), t.runSpeed);
}

TEST(PlatformerControllerTests, VerticalVelocityJumpCutAndTerminalSpeed)
{
    const MoveTuning t;
    EXPECT_EQ(platformer::verticalVelocity(0.0F, true, true, t), t.jumpSpeed);
    EXPECT_EQ(platformer::verticalVelocity(t.jumpSpeed, false, true, t), t.jumpSpeed); // held
    EXPECT_EQ(platformer::verticalVelocity(t.jumpSpeed, false, false, t), t.jumpSpeed * t.jumpCut);
    EXPECT_EQ(platformer::verticalVelocity(-50.0F, false, false, t), -50.0F); // falling: no cut
    EXPECT_EQ(platformer::verticalVelocity(-1000.0F, false, true, t), -t.maxFallSpeed);
    EXPECT_EQ(platformer::approach(0.0F, 5.0F, 2.0F), 2.0F);
    EXPECT_EQ(platformer::approach(4.0F, 5.0F, 2.0F), 5.0F);
    EXPECT_EQ(platformer::approach(0.0F, -5.0F, 2.0F), -2.0F);
}

TEST(PlatformerControllerTests, FullJumpClimbsThreeTilesAndClearsAThreeTileGap)
{
    // The level design relies on it: platforms are at most 3 tiles above the ground, gaps at most
    // 3 tiles wide. Simulated as the game runs it: the physics at 60 steps per second with the
    // game's gravity and the player's box, and before every step the controller's vertical rule
    // (jump held) and gravity scale, while running right at full speed.
    const MoveTuning t;
    constexpr float kDt = 1.0F / 60.0F;
    constexpr float kTile = platformer::kTileSize;
    astra2d::PhysicsWorld world({.gravity = {0.0F, -1200.0F}, .lengthUnitsPerMeter = kTile});
    const astra2d::BodyId ground =
        world.createBody({.type = astra2d::BodyType::Static, .position = {0.0F, -8.0F}});
    world.addShape(ground, astra2d::ShapeDef::makeBox({400.0F, 8.0F}));
    const astra2d::BodyId player =
        world.createBody({.position = {0.0F, 9.0F}, .fixedRotation = true});
    astra2d::ShapeDef box = astra2d::ShapeDef::makeBox({6.0F, 9.0F});
    box.friction = 0.0F;
    world.addShape(player, box);
    world.step(kDt); // settle on the ground

    float apex = 0.0F;
    const float takeOffX = world.position(player).x;
    float landingX = takeOffX;
    for (int step = 0; step < 120; ++step) {
        const float vy = platformer::verticalVelocity(world.velocity(player).y, step == 0, true, t);
        world.setVelocity(player, {t.runSpeed, vy});
        world.setGravityScale(player, vy < 0.0F ? t.fallGravityScale : 1.0F);
        world.step(kDt);
        const float feet = world.position(player).y - 9.0F;
        apex = std::max(apex, feet);
        if (step > 0 && feet < 0.5F) { // back on the ground
            landingX = world.position(player).x;
            break;
        }
    }
    EXPECT_GT(apex, 3.0F * kTile); // onto a platform 3 tiles up
    EXPECT_LT(apex, 5.0F * kTile);
    EXPECT_GT(landingX - takeOffX, 4.0F * kTile); // over a 3-tile gap, with a tile to spare
}
