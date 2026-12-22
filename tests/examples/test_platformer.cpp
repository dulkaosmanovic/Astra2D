// The platformer example's game logic, which does not need OpenGL: text and Tiled levels (and the
// shipped levels themselves), and the movement rules with coyote time and jump buffering.

#include "../../examples/platformer/controller.hpp"
#include "../../examples/platformer/level.hpp"

#include <astra2d/scene/tiled_map.hpp>

#include <astra2d/physics/world.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <stdexcept>
#include <string>

using platformer::JumpController;
using platformer::Level;
using platformer::MoveTuning;
using platformer::ThingKind;
namespace tile = platformer::tile;

namespace {

constexpr float kDt = 1.0F / 60.0F;

const char* const kSmallLevel = R"(; a comment
name: Test Hills
hint: jump!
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

TEST(PlatformerLevelTests, AutotileShowsTheRockEdgesWhereNothingSolidIsNext)
{
    // A floating block of two rows and a ground row; the level's edges count as solid.
    Level level = platformer::parseTextLevel("map:\n.P....F\n..###..\n..###..\n.......\n######.\n");
    platformer::autotile(level);
    constexpr int kN = 1;
    constexpr int kE = 2;
    constexpr int kS = 4;
    constexpr int kW = 8;
    const auto rock = [](int mask) { return tile::kRockSides + mask; };
    EXPECT_EQ(level.ground.at(2, 3), rock(kE + kS));      // the block's top-left corner
    EXPECT_EQ(level.ground.at(3, 3), rock(kE + kS + kW)); // its top edge
    EXPECT_EQ(level.ground.at(4, 2), rock(kN + kW));      // its bottom-right corner
    EXPECT_EQ(level.ground.at(0, 0), rock(kE + kS + kW)); // ground: the level's edge is solid
    EXPECT_EQ(level.ground.at(5, 0), rock(kS + kW));      // the ground's right end
    EXPECT_EQ(level.ground.at(6, 0), tile::kNone);        // not solid: untouched
}

TEST(PlatformerLevelTests, IceBasaltAndMossGetATopAndCollide)
{
    const Level level = platformer::parseTextLevel("map:\nP.adqF\nIIRRNN\nIIRRNN\n");
    EXPECT_EQ(level.ground.at(0, 1), tile::kIceTop);
    EXPECT_EQ(level.ground.at(0, 0), tile::kIce);
    EXPECT_EQ(level.ground.at(3, 1), tile::kBasaltTop);
    EXPECT_EQ(level.ground.at(3, 0), tile::kBasalt);
    EXPECT_EQ(level.ground.at(4, 1), tile::kMossTop);
    EXPECT_EQ(level.ground.at(4, 0), tile::kMoss);
    EXPECT_EQ(level.solid.at(2, 0), astra2d::TileCollision::Solid);
    EXPECT_EQ(level.solid.at(5, 1), astra2d::TileCollision::Solid);
    EXPECT_EQ(level.decor.at(2, 2), tile::kAlienPlant);
    EXPECT_EQ(level.decor.at(3, 2), tile::kDish);
    EXPECT_EQ(level.decor.at(4, 2), tile::kGeode);
}

TEST(PlatformerLevelTests, ReadsTheDecorationOfNimbusAndPyros)
{
    const Level level = platformer::parseTextLevel("map:\nPpwlxnmF\n########\n");
    EXPECT_EQ(level.decor.at(1, 1), tile::kPuffballs);
    EXPECT_EQ(level.decor.at(2, 1), tile::kCloudShrub);
    EXPECT_EQ(level.decor.at(3, 1), tile::kBellFlower);
    EXPECT_EQ(level.decor.at(4, 1), tile::kCharredTree);
    EXPECT_EQ(level.decor.at(5, 1), tile::kAshGrass);
    EXPECT_EQ(level.decor.at(6, 1), tile::kMagmaBoulder);
    EXPECT_EQ(level.ground.at(4, 1), tile::kNone); // decoration does not collide
}

TEST(PlatformerLevelTests, ReadsEnemiesPlatformsAndClouds)
{
    const Level level = platformer::parseTextLevel("map:\n.v.H..\nPkjMVF\n~~#c..\n");
    for (const ThingKind kind : {ThingKind::Flyer, ThingKind::Spiker, ThingKind::Spring,
                                 ThingKind::Heart, ThingKind::Platform, ThingKind::Lift}) {
        EXPECT_EQ(level.count(kind), 1);
    }
    EXPECT_EQ(level.ground.at(0, 0), tile::kCloud);
    EXPECT_EQ(level.platforms.at(1, 0), astra2d::TileCollision::OneWay); // clouds are one-way
    EXPECT_EQ(level.solid.at(1, 0), astra2d::TileCollision::Empty);
    EXPECT_EQ(level.decor.at(3, 0), tile::kCrystal);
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

TEST(PlatformerLevelTests, ShortRowsArePaddedAndDecorationIsSeparate)
{
    const Level level = platformer::parseTextLevel("map:\nP\nbF.....\n#######\n");
    EXPECT_EQ(level.width, 7);
    EXPECT_EQ(level.decor.at(0, 1), tile::kBush);
    EXPECT_EQ(level.ground.at(0, 1), tile::kNone);
    EXPECT_EQ(level.solid.at(0, 1), astra2d::TileCollision::Empty);
}

TEST(PlatformerLevelTests, MalformedTextLevelsThrow)
{
    expectError("name: x\n", "no 'map:'");
    expectError("map:\n\n", "no rows");
    expectError("colour: red\nmap:\nPF\n", "line 1: unknown key 'colour'");
    expectError("this is not a key\n", "line 1");
    expectError("; c\nmap:\nP?F\n", "line 3, column 2: unknown tile '?'");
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
      "properties": [{"name": "name", "type": "string", "value": "Tiled Test"}],
      "tilesets": [{"firstgid": 1, "name": "tiles", "tilewidth": 16, "tileheight": 16,
                    "tilecount": 16, "columns": 8,
                    "tiles": [{"id": 0, "properties": [{"name": "collision", "type": "string", "value": "solid"}]},
                              {"id": 6, "properties": [{"name": "collision", "type": "string", "value": "oneway"}]},
                              {"id": 7, "properties": [{"name": "hazard", "type": "bool", "value": true}]}]}],
      "layers": [
        {"type": "tilelayer", "name": "decor", "width": 3, "height": 2, "data": [9, 0, 0, 0, 0, 0]},
        {"type": "tilelayer", "name": "ground", "width": 3, "height": 2, "data": [0, 7, 0, 1, 8, 1]},
        {"type": "objectgroup", "name": "objects", "objects": [
          {"id": 1, "type": "player", "point": true, "x": 8, "y": 8},
          {"id": 2, "type": "goal", "point": true, "x": 40, "y": 8},
          {"id": 3, "type": "coin", "x": 16, "y": 0, "width": 16, "height": 16}]}
      ]})");
    const Level level = platformer::levelFromTiled(astra2d::parseTiledMap(map));
    EXPECT_EQ(level.name, "Tiled Test");
    EXPECT_EQ(level.width, 3);
    EXPECT_EQ(level.height, 2);
    EXPECT_EQ(level.ground.at(0, 0), 0); // Tiled's bottom row is row 0
    EXPECT_EQ(level.ground.at(1, 1), tile::kPlank);
    EXPECT_EQ(level.decor.at(0, 1), 8);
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
    for (const char* file : {"level1.txt", "level2.tmj", "level3.tmj", "level4.tmj"}) {
        SCOPED_TRACE(file);
        const Level level = platformer::loadLevel(levels / file);
        EXPECT_FALSE(level.name.empty());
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
