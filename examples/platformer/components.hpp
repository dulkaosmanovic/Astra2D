#pragma once

// Components of this game: plain data. The engine's Transform, SpriteRenderer, Animator,
// RigidBody, Collider and Interpolated do the rest.

#include "controller.hpp"

#include <astra2d/ecs/entity.hpp>

#include <glm/vec2.hpp>

#include <array>

namespace platformer {

using astra2d::Entity;

inline constexpr float kCrawlerSpeed = 32.0F;
inline constexpr float kShotRange = 170.0F; // world units a shot flies before it fades

struct Player {
    JumpController jump;
    bool grounded = false;
    bool wasGrounded = true; // in the step before, to notice landings
    bool facingLeft = false;
    bool launched = false;     // thrown up (stomp, hit): releasing jump does not cut it short
    float invulnerable = 0.0F; // seconds left
    float dropTime = 0.0F;     // seconds left of falling through planks
    bool climbing = false;     // on a ladder
    float shotPause = 0.0F;    // seconds until the next shot
    float shootPose = 0.0F;    // seconds the blaster stays raised
    float carryX = 0.0F;       // horizontal speed of the moving platform stood on
    float lastVelocityY = 0.0F;
    // Where the bottom of its box was (centre x, bottom y) before each of the last two physics
    // steps, newest first, to tell a stomp from a hit (see landsOn()).
    std::array<glm::vec2, 2> feetBefore{};
};

// Hurts the player on touch; from above it is stomped, unless it is spiky. Every enemy can be shot.
struct Enemy {
    bool stompable = true;
    int health = 1; // shots it takes
};

// A shot of the player's blaster.
struct Shot {
    float direction = 1.0F;
    float left = kShotRange; // world units still to fly
};

// Walks along its floor and turns at walls and ledges (crawlers, spikers).
struct Walker {
    float speed = kCrawlerSpeed;
    float direction = -1.0F; // -1 left, 1 right
};

// Flies back and forth around where it started, bobbing up and down (bats).
struct Flyer {
    glm::vec2 home{0.0F};
    float direction = -1.0F;
    float time = 0.0F;
};

// A kinematic platform that goes from origin to origin + travel and back.
struct Mover {
    glm::vec2 origin{0.0F};
    glm::vec2 travel{0.0F};
    float time = 0.0F;
};

struct Coin {};
struct HeartPickup {};
// A force field that is on for kBarrierOnTime of every kBarrierPeriod seconds and hurts while on.
struct Barrier {
    float time = 0.0F; // seconds into its period
    bool on = false;
};
// The parked escape pod: its lower half is the goal's trigger; the exhaust is its child in the
// scene hierarchy, so it moves with it when it lifts off.
struct Goal {
    glm::vec2 base{0.0F};
    Entity exhaust;
};
struct HazardTile {};
// A computer at the end of a level but the last: it says the level's message.
struct Computer {};

struct Checkpoint {
    bool active = false;
};

} // namespace platformer
