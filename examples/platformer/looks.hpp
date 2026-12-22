#pragma once

// How each planet looks: its tiles, its parallax layers and sky, the dust drifting in front and
// its music. Plain data, drawn by game.cpp. The pictures are Ansimuz's Super Grotto Escape,
// Warped Caves and Warped City packs, cut by scripts/build_runner_assets.py.

#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include <array>
#include <string_view>

namespace platformer {

struct Layer {
    std::string_view texture; ///< Under the assets directory; empty: no layer.
    glm::vec2 parallax{1.0F}; ///< How fast it scrolls compared to the world.
    float y = 0.0F;           ///< World height of the strip's centre.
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
    std::string_view tiles;        ///< The planet's tile sheet.
    std::string_view music;        ///< Played while on the planet; empty: what was playing.
    Weather weather;               ///< Drifting in front of everything (dust, sparks).
    glm::vec4 skyTop;              ///< Colour at the top of the screen, behind the layers.
    glm::vec4 skyBottom;           ///< Colour at the bottom.
    std::array<Layer, 3> layers{}; ///< Back to front.
};

inline constexpr std::string_view kMusic = "runner/sounds/music.wav";

inline constexpr std::array<Look, 4> kLooks = {{
    // Neon: a dead city at night, rain falling past the neon signs.
    {.tiles = "runner/textures/tiles_neon.png",
     .music = kMusic,
     .weather = {.count = 50,
                 .color = {0.55F, 0.75F, 1.0F, 0.45F},
                 .velocity = {-12.0F, -140.0F},
                 .size = 1.0F},
     .skyTop = {0.0F, 0.0F, 0.24F, 1.0F},
     .skyBottom = {0.01F, 0.11F, 0.44F, 1.0F},
     .layers = {{{.texture = "runner/textures/neon_sky.png",
                  .parallax = {0.1F, 0.2F},
                  .y = 60.0F,
                  .fill = {0.01F, 0.11F, 0.44F, 1.0F}},
                 {.texture = "runner/textures/neon_far.png",
                  .parallax = {0.3F, 0.4F},
                  .y = 40.0F,
                  .tint = {0.7F, 0.7F, 0.8F, 1.0F},
                  .fill = {0.0F, 0.0F, 0.24F, 1.0F}},
                 {.texture = "runner/textures/neon_near.png",
                  .parallax = {0.55F, 0.6F},
                  .y = 50.0F,
                  .tint = {0.5F, 0.5F, 0.65F, 1.0F}, // darker than the playfield in front
                  .fill = {0.12F, 0.04F, 0.2F, 1.0F}}}}},
    // The Crystal Moon: blue ruins in a cave of crystals, crystal dust falling.
    {.tiles = "runner/textures/tiles_moon.png",
     .music = "runner/sounds/music_moon.wav",
     .weather = {.count = 60,
                 .color = {0.80F, 0.95F, 1.0F, 0.8F},
                 .velocity = {-3.0F, -10.0F},
                 .sway = 4.0F,
                 .flicker = true},
     .skyTop = {0.08F, 0.07F, 0.14F, 1.0F},
     .skyBottom = {0.08F, 0.07F, 0.14F, 1.0F},
     .layers =
         {{{.texture = "runner/textures/moon_far.png", .parallax = {0.2F, 0.2F}, .fillsView = true},
           {.texture = "runner/textures/moon_near.png",
            .parallax = {0.5F, 0.55F},
            .y = 110.0F,
            .fill = {0.08F, 0.07F, 0.14F, 1.0F}}}}},
    // Nimbus: violet caves under a pink haze, spores drifting.
    {.tiles = "runner/textures/tiles_nimbus.png",
     .music = kMusic,
     .weather = {.count = 30,
                 .color = {0.70F, 1.0F, 0.95F, 0.6F},
                 .velocity = {6.0F, 4.0F},
                 .sway = 5.0F,
                 .size = 1.5F,
                 .flicker = true},
     .skyTop = {0.91F, 0.39F, 0.97F, 1.0F},
     .skyBottom = {0.45F, 0.13F, 0.53F, 1.0F},
     .layers = {{{.texture = "runner/textures/nimbus_far.png",
                  .parallax = {0.2F, 0.2F},
                  .fillsView = true},
                 {.texture = "runner/textures/nimbus_near.png",
                  .parallax = {0.45F, 0.45F},
                  .fillsView = true}}}},
    // Pyros: the same caves on fire, sparks rising.
    {.tiles = "runner/textures/tiles_pyros.png",
     .music = "runner/sounds/music_pyros.wav",
     .weather = {.count = 70,
                 .color = {1.0F, 0.75F, 0.30F, 0.9F},
                 .velocity = {3.0F, 22.0F},
                 .sway = 8.0F,
                 .size = 1.5F,
                 .flicker = true},
     .skyTop = {0.97F, 0.56F, 0.39F, 1.0F},
     .skyBottom = {0.53F, 0.24F, 0.13F, 1.0F},
     .layers = {{{.texture = "runner/textures/pyros_far.png",
                  .parallax = {0.2F, 0.2F},
                  .fillsView = true},
                 {.texture = "runner/textures/pyros_near.png",
                  .parallax = {0.45F, 0.45F},
                  .fillsView = true}}}},
}};

/// The ending: the pod has left the planets, stars and a blue nebula all around.
inline constexpr Look kEndingLook{
    .tiles = {},
    .music = {},
    .weather = {},
    .skyTop = {0.0F, 0.02F, 0.09F, 1.0F},
    .skyBottom = {0.0F, 0.02F, 0.09F, 1.0F},
    .layers = {{{.texture = "runner/textures/space_back.png", .fillsView = true},
                {.texture = "runner/textures/space_stars.png", .fillsView = true}}}};

} // namespace platformer
