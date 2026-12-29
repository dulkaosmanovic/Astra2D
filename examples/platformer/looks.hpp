#pragma once

// How each zone of the planet looks: its tiles, its parallax layers and sky, the dust drifting in
// front and its music. Plain data, drawn by game.cpp. The pictures are Ansimuz's Super Grotto
// Escape and Space Background packs, cut by scripts/build_runner_assets.py.

#include "dressing.hpp"

#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include <array>
#include <string_view>

namespace platformer {

struct Layer {
    std::string_view texture; ///< Under the assets directory; empty: no layer.
    glm::vec2 parallax{1.0F}; ///< How fast it scrolls compared to the world.
    float y = 0.0F;           ///< Height of the strip's centre, in the layer's own space.
    glm::vec4 tint{1.0F};     ///< Multiplies the texture.
    glm::vec4 fill{0.0F};     ///< Fills the view below the strip (alpha 0: nothing).
    bool fillsView = false;   ///< Tiles the whole view instead of a strip.
};

struct Weather {
    int count = 0;            ///< How many are in view at once.
    glm::vec4 color{1.0F};    ///< Colour and opacity.
    glm::vec2 velocity{0.0F}; ///< World units per second.
    float sway = 0.0F;        ///< Side-to-side speed, world units per second.
    float size = 1.0F;        ///< Side of the square, world units.
    bool flicker = false;     ///< Fades in and out.
};

struct Look {
    std::string_view tiles;        ///< The zone's tile sheet.
    std::string_view music;        ///< Played while in the zone; empty: what was playing.
    Weather weather;               ///< Drifting in front of everything (dust, sparks).
    glm::vec4 skyTop;              ///< Colour at the top of the screen, behind the layers.
    glm::vec4 skyBottom;           ///< Colour at the bottom.
    std::array<Layer, 5> layers{}; ///< Back to front.
    DressStyle style{};            ///< How its tiles are put together.
};

inline constexpr std::array<Look, 3> kLooks = {{
    // The Surface: blue brick ruins under the planet's nebula sky, dust drifting.
    {.tiles = "runner/textures/tiles_surface.png",
     .music = "runner/sounds/music_surface.wav",
     .weather = {.count = 40,
                 .color = {0.75F, 0.85F, 1.0F, 0.5F},
                 .velocity = {-8.0F, -4.0F},
                 .sway = 3.0F,
                 .flicker = true},
     .skyTop = {0.02F, 0.02F, 0.13F, 1.0F},
     .skyBottom = {0.02F, 0.02F, 0.13F, 1.0F},
     .layers = {{{.texture = "runner/textures/surface_sky.png",
                  .parallax = {0.05F, 0.05F},
                  .tint = {0.7F, 0.7F, 0.8F, 1.0F}, // dimmer, so the playfield stands out
                  .fillsView = true},
                 // Two planets, high in the sky.
                 {.texture = "runner/textures/surface_planets.png",
                  .parallax = {0.08F, 0.08F},
                  .y = 105.0F,
                  .tint = {0.8F, 0.8F, 0.9F, 1.0F}},
                 // The ruins, and in front of them the same ruins mirrored, lower and darker.
                 {.texture = "runner/textures/surface_far.png",
                  .parallax = {0.35F, 0.4F},
                  .y = 120.0F,
                  .tint = {0.75F, 0.75F, 0.85F, 1.0F},
                  .fill = {0.06F, 0.05F, 0.12F, 1.0F}},
                 {.texture = "runner/textures/surface_near.png",
                  .parallax = {0.55F, 0.6F},
                  .y = 85.0F,
                  .tint = {0.55F, 0.55F, 0.65F, 1.0F},
                  .fill = {0.045F, 0.037F, 0.09F, 1.0F}}}},
     .style = {.ropeBridges = true}},
    // The Crystal Caves: crystal clusters and pillars in the dark below the ruins, crystal
    // dust falling.
    {.tiles = "runner/textures/tiles_caves.png",
     .music = "runner/sounds/music_caves.wav",
     .weather = {.count = 100,
                 .color = {0.80F, 0.95F, 1.0F, 0.8F},
                 .velocity = {-3.0F, -10.0F},
                 .sway = 4.0F,
                 .flicker = true},
     .skyTop = {0.08F, 0.07F, 0.14F, 1.0F},
     .skyBottom = {0.08F, 0.07F, 0.14F, 1.0F},
     .layers =
         {{// The pack's back wall of crystal clusters.
           {.texture = "runner/textures/caves_far.png",
            .parallax = {0.2F, 0.2F},
            .fillsView = true},
           // Crystal pillars at two depths. They stand on the level's bottom and move up and
           // down with the ground (parallax 1), only sideways slower: so jumping never shows
           // them sliding against it.
           {.texture = "runner/textures/caves_mid.png", .parallax = {0.3F, 1.0F}, .y = 74.0F},
           {.texture = "runner/textures/caves_near.png", .parallax = {0.5F, 1.0F}, .y = 74.0F}}}},
    // The Core: the halls of an ancient machine deep inside the planet, sparks of its energy
    // rising.
    {.tiles = "runner/textures/tiles_core.png",
     .music = "runner/sounds/music_core.wav",
     .weather = {.count = 50,
                 .color = {0.55F, 0.9F, 1.0F, 0.8F},
                 .velocity = {3.0F, 14.0F},
                 .sway = 5.0F,
                 .flicker = true},
     .skyTop = {0.08F, 0.07F, 0.14F, 1.0F},
     .skyBottom = {0.08F, 0.07F, 0.14F, 1.0F},
     .layers = {{// Columns from floor to ceiling and the lamps between them, dark: far behind.
                 {.texture = "runner/textures/core_far.png",
                  .parallax = {0.2F, 0.2F},
                  .tint = {0.42F, 0.44F, 0.55F, 1.0F},
                  .fillsView = true},
                 // Pillars and machines that stand on the ground's level, like the caves' pillars.
                 {.texture = "runner/textures/core_near.png",
                  .parallax = {0.5F, 1.0F},
                  .y = 112.0F, // half its height above the ground's top, at 64
                  .tint = {0.35F, 0.35F, 0.45F, 1.0F}, // darker than the playfield in front
                  .fill = {0.03F, 0.027F, 0.055F, 1.0F}}}},
     .style = {.slabFloors = true}},
}};

/// The ending: the pod flies away from the planet, stars streaming past a blue nebula.
inline constexpr Look kEndingLook{
    .tiles = {},
    .music = {},
    .weather = {},
    .skyTop = {0.0F, 0.02F, 0.09F, 1.0F},
    .skyBottom = {0.0F, 0.02F, 0.09F, 1.0F},
    .layers = {
        {{.texture = "runner/textures/space_back.png", .parallax = {0.3F, 0.3F}, .fillsView = true},
         {.texture = "runner/textures/space_stars.png", .fillsView = true}}}};

} // namespace platformer
