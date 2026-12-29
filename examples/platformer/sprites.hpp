#pragma once

// The frames of the sprite sheets made by scripts/build_runner_assets.py, and how each zone's
// enemies look. Plain data for game.cpp.

#include <astra2d/renderer/animation.hpp>

#include <glm/vec2.hpp>

#include <array>
#include <cstddef>
#include <numeric>
#include <vector>

namespace platformer {

// Frames of astronaut.png (see scripts/build_runner_assets.py): everything but the tiles. The
// escape pod is the goal, its exhaust drawn a little below it.
inline constexpr int kAstronautIdle = 0; // to 5
inline constexpr int kIdleFrames = 6;
inline constexpr float kIdleFrameTime = 0.15F;
inline constexpr int kLifeFull = 14; // an energy cell, centred in its frame
inline constexpr int kLifeEmpty = 15;
inline constexpr int kPod = 16;
inline constexpr float kExhaustOffset = 6.0F; // its frame's art starts 6 rows above the pod's base
inline constexpr int kCheckpointOff = 20;
inline constexpr int kCheckpointOn = 21;
inline constexpr int kEnergyPack = 22; // and 23: it blinks
inline constexpr int kHurt = 24;       // to 26
inline constexpr int kSparkle = 27;    // to 33
inline constexpr int kDust = 34;       // to 37
inline constexpr int kDrone = 38;
inline constexpr int kBigPlanet = 39;
inline constexpr int kForceField = 40; // to 44
inline constexpr int kSmallPlanet = 45;
inline constexpr int kExplosion = 46;     // to 49: a defeated enemy
inline constexpr int kComputer = 50;      // the goal of every level but the last
inline constexpr int kEnemyFrames = 56;   // + 24 * zone: crawler, flyer, spiker (8 frames each)
inline constexpr int kShoot = 128;        // to 131: raising the blaster
inline constexpr int kRunShoot = 132;     // to 137
inline constexpr int kClimb = 138;        // to 141
inline constexpr int kShot = 142;         // to 145
inline constexpr int kShotHit = 146;      // to 149
inline constexpr int kBigExplosion = 150; // to 158

// The frames @p first, @p first + 1, ... @p first + @p count - 1.
inline std::vector<int> frameRun(int first, int count)
{
    std::vector<int> frames(static_cast<std::size_t>(count));
    std::iota(frames.begin(), frames.end(), first);
    return frames;
}

// An enemy's look: how many frames its animation has (as many as the pack draws, see
// build_runner_assets.py), how long each is shown, and the half extents of its body.
struct EnemyKind {
    int frames = 0; // 0: the zone has none
    float frameTime = 0.1F;
    glm::vec2 halfExtents{0.0F};
    float lift = 0.0F; // its art stands this much lower in its frame (it is too tall), so it is
                       // drawn this much higher
};
struct ZoneEnemies {
    EnemyKind crawler, flyer, spiker;
};
inline constexpr std::array<ZoneEnemies, 3> kEnemies = {{
    {.crawler = {.frames = 8, .frameTime = 0.1F, .halfExtents = {7.0F, 13.0F}}, // skeleton
     .flyer = {.frames = 5, .frameTime = 0.1F, .halfExtents = {9.0F, 10.0F}},   // bat
     .spiker = {}},
    {.crawler = {.frames = 5, .frameTime = 0.12F, .halfExtents = {9.0F, 10.0F}}, // slime
     .flyer = {.frames = 4, .frameTime = 0.1F, .halfExtents = {9.0F, 10.0F}},    // fly-eye
     .spiker = {.frames = 3,
                .frameTime = 0.2F,
                .halfExtents = {15.0F, 19.0F},
                .lift = 5.0F}}, // crystal snail: 45 high, 5 more than a frame holds
    {.crawler = {.frames = 6, .frameTime = 0.1F, .halfExtents = {12.0F, 9.0F}}, // crab
     .flyer = {},
     .spiker = {}},
}};

// Each zone's enemies, from its block of frames (kEnemyFrames).
struct EnemyAnimations {
    astra2d::SpriteAnimation crawl, fly, spike;
};
inline EnemyAnimations enemyAnimationsOf(int zone)
{
    const int b = kEnemyFrames + (24 * zone);
    const ZoneEnemies& e = kEnemies[static_cast<std::size_t>(zone)];
    return {
        .crawl = {.frames = frameRun(b, e.crawler.frames), .frameDuration = e.crawler.frameTime},
        .fly = {.frames = frameRun(b + 8, e.flyer.frames), .frameDuration = e.flyer.frameTime},
        .spike = {.frames = frameRun(b + 16, e.spiker.frames),
                  .frameDuration = e.spiker.frameTime}};
}
inline constexpr int kCoinIcon = 56; // the zone's energy orb, 56-59

} // namespace platformer
