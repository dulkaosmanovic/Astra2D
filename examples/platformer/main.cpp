// Astra Run: the showcase platformer of Astra2D. Guide a stranded space explorer through three
// zones of an alien planet (its ruined surface, the crystal caves below and the machine core):
// run, jump, climb and shoot, collect energy orbs, stomp each zone's creatures or shoot the ones
// that cannot be stomped, avoid plasma, force fields and chasms, ride hover drones, follow the
// ancient computers down and reach the escape pod in the core, which flies away from the planet.
//
// Controls (keyboard / gamepad):
//   A D, arrows / left stick, d-pad    run
//   Space, W, Up, Z / A                 jump (hold for higher jumps)
//   F, J, X / X                         shoot (hold to keep shooting)
//   W S, up, down / stick, d-pad        climb a ladder; jump with Space to let go
//   S, Down + jump / d-pad down + A     drop through a ledge
//   Enter / A                           start, continue
//   P / Start                           pause
//   R / Back                            restart the level
//   M                                   mute
//   F3                                  physics debug view (shapes, contacts, velocities)
//   F2                                  log FPS, frame times and render statistics
//   Escape                              quit
//
// `platformer 2` starts at level 2 and `platformer 2 60` at its column 60 (handy while editing a
// level).
//
// The code is split by what it does:
//   level.hpp/.cpp        levels as data: text maps (level1.txt), Tiled maps (level2-3.tmj)
//   dressing.hpp/.cpp     which tiles a level is drawn with
//   controller.hpp/.cpp   movement rules: acceleration, jump, coyote time, jump buffering
//   looks.hpp             how each zone looks: tiles, parallax layers, drifting dust, music
//   sprites.hpp           the frames of the sprite sheets and each zone's enemies
//   components.hpp        the game's own components
//   game.cpp              the game: entities, systems, physics events, camera, HUD, sound
// level, dressing and controller do not use OpenGL and are unit-tested in
// tests/examples/test_platformer.cpp. The art, sounds and music are human-made CC0 packs
// (examples/assets/third_party/), arranged by scripts/build_runner_assets.py; the levels are made
// by scripts/generate_levels.py.

#include "game.hpp"

#include <astra2d/core/log.hpp>

#include <charconv>
#include <cstring>
#include <exception>
#include <span>
#include <stdexcept>
#include <string>

namespace {

// Argument @p index of the command line as a whole number of at least @p minimum, or @p fallback
// if it is not given.
int number(std::span<char*> args, std::size_t index, int fallback, int minimum)
{
    if (args.size() <= index) {
        return fallback;
    }
    const char* text = args[index];
    const char* end = text + std::strlen(text);
    int value = 0;
    const auto [stop, error] = std::from_chars(text, end, value);
    // Below the minimum is rejected here: the caller subtracts 1 from the level, which would
    // overflow for INT_MIN.
    if (error != std::errc{} || stop != end || value < minimum) {
        throw std::invalid_argument(
            std::string("Usage: platformer [level number [start column]], not '") + text + "'");
    }
    return value;
}

} // namespace

int main(int argc, char** argv)
{
    try {
        const std::span args(argv, static_cast<std::size_t>(argc));
        platformer::runGame(number(args, 1, 1, 1) - 1, number(args, 2, -1, 0));
    } catch (const std::exception& error) {
        ASTRA_CRITICAL("{}", error.what());
        return 1;
    }
    return 0;
}
