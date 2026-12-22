# Example game: Astra Run {#platformer_guide}

[TOC]

`examples/platformer` is the showcase of Astra2D: a complete platformer written only against the
public API in `include/astra2d/`. A stranded space explorer escapes four planets, one level
each, and reaches the escape pod at the end of every level. The levels come from a text map and
from Tiled maps. The player meets enemies, moving platforms,
hazards and checkpoints. Rendering, input, the ECS, physics, level loading and audio all come from
the engine.

This page is about **how the engine is used to build it**: which module does what, and the calls
the game makes. The game's own rules (movement tuning, enemies, levels) are in the commented source.

<div class="astra-figures">
<div class="astra-figure"><img src="platformer_level1.png" alt="Planet Neon: a jump to the orbs"/><span>Planet Neon: a Scene with sprites, parallax layers and an autotiled tile map</span></div>
<div class="astra-figure"><img src="platformer_debug.png" alt="The same jump with the physics debug view"/><span>The same moment with the physics debug view (F3)</span></div>
<div class="astra-figure"><img src="platformer_level2.png" alt="The Crystal Moon, a Tiled map"/><span>The Crystal Moon, loaded from a Tiled map</span></div>
<div class="astra-figure"><img src="platformer_level3.png" alt="Nimbus: one-way hover pads"/><span>Nimbus: one-way tiles and a moving one-way body</span></div>
<div class="astra-figure"><img src="platformer_level4.png" alt="Pyros: hazards as triggers"/><span>Pyros: lava and spikes are physics triggers</span></div>
<div class="astra-figure"><img src="platformer_ending.png" alt="The ending"/><span>The ending: tiles and sprites drawn in screen space</span></div>
</div>

```bash
./build/examples/platformer        # A/D run, Space jump, S+Space drop, P pause, F3 physics view
./build/examples/platformer 2      # start at level 2, e.g. while editing it
```

<div class="astra-summary"><b>In short</b>
<ul>
<li>2,344 lines of game code on top of the engine, 18 % of the engine's size (@ref evaluation "E5"); it names 54 engine types and functions from all eight modules and calls 81 engine member functions.</li>
<li>The game is an <code>Application</code>, its objects are entities in a <code>Scene</code>, its logic is Scene systems, and it reacts to physics through signals.</li>
<li>The parts without OpenGL (level loading, movement rules) are unit-tested.</li>
</ul></div>

## Code structure

| File | Lines | What |
|---|---|---|
| `main.cpp`, `game.hpp` | 79 | Entry point: reads the level number, runs the game |
| `game.cpp` | 1,876 | The `Application`: entities, systems, physics events, camera, drawing, HUD, sound |
| `level.hpp/.cpp` | 568 | Levels as data: text maps and Tiled maps into tile grids and spawn points |
| `controller.hpp/.cpp` | 136 | Movement rules: acceleration, jump, coyote time, jump buffering |
| `looks.hpp` | 151 | Each planet's sky and parallax layers, as plain data |

`level` and `controller` do not use OpenGL, so `tests/examples/test_platformer.cpp` tests them
directly.

## The application and input (core)

The game derives from @ref astra2d::Application and fills in its hooks. The engine runs the loop
with a fixed timestep: physics and gameplay advance in `onFixedUpdate()` at 60 steps per second,
and `onRender()` draws as often as the screen allows, with sprites interpolated between steps.

```cpp
class Game : public astra2d::Application {
public:
    Game() : Application({.window = {.title = "Astra Run", .width = 1280, .height = 720}}) {}

protected:
    void onFixedUpdate(float dt) override { m_scene.fixedUpdate(dt); } // physics, gameplay
    void onUpdate(float dt) override { m_scene.update(dt); }           // menus, animation
    void onRender() override { /* sky, layers, tiles, m_scene.render(m_renderer, alpha), HUD */ }
};
```

**Input** goes through an @ref astra2d::ActionMap, so the game asks about actions, not keys. One
action can have several keyboard keys and gamepad buttons, and an axis can be a stick or two keys:

```cpp
m_actions.bindAxis("move_x", Key::A, Key::D)
    .bindAxis("move_x", Key::Left, Key::Right)
    .bindAxis("move_x", GamepadAxis::LeftX);
m_actions.bind("jump", Key::Space).bind("jump", GamepadButton::A);

// in the "player control" system, which runs in the fixed step:
const float moveX = m_actions.axis("move_x", input());
if (m_actions.isPressed("jump", input())) { /* ... */ } // since the previous step
```

Inside a fixed step `isPressed()` means "since the previous step", so a jump is never lost or
doubled at any frame rate. The Space that confirms a menu is handled in `onUpdate()`, and
`clearFixedStepPresses()` keeps it from also making the astronaut jump (see @ref core_guide).

## Entities and systems (scene, ecs)

Every game object is an entity in a @ref astra2d::Scene. It combines the engine's components
(`Transform`, `SpriteRenderer`, `Animator`, `RigidBody`, `Collider`, `TilemapCollider`,
`Interpolated`) with the game's own, which are plain structs: `Player`, `Enemy`, `Walker`,
`Coin`, `Spring`, `Checkpoint` and others. An enemy type is a combination of components. A crawler
is `Enemy` + `Walker` (the alien); a flyer (a floating rock) is `Enemy` + `Flyer` on a kinematic body.

```cpp
const Entity crawler = m_scene.createEntity("crawler", position);
registry.emplace<astra2d::SpriteRenderer>(crawler, astra2d::SpriteRenderer{.size = {16, 16}, .layer = 2});
registry.emplace<astra2d::Animator>(crawler, astra2d::Animator{.sheet = &m_sheet}).player.play(m_crawlAnimation);
registry.emplace<astra2d::RigidBody>(crawler, astra2d::RigidBody{.fixedRotation = true});
registry.emplace<astra2d::Collider>(crawler, astra2d::Collider{.halfExtents = {6, 4.5F}, .category = kEnemyGroup});
registry.emplace<Enemy>(crawler);
registry.emplace<Walker>(crawler, Walker{.speed = 32.0F});
```

The gameplay is a list of **systems** that the Scene runs in a fixed order, each a function over a
view of the components it needs:

```cpp
m_scene.addSystem(SystemPhase::FixedUpdate, "walkers", [this](Scene& scene, float) {
    scene.registry().view<Walker, astra2d::RigidBody, Transform>().each(
        [&](Walker& walker, astra2d::RigidBody& body, const Transform& t) { /* turn at walls */ });
});
```

| Phase | Systems |
|---|---|
| FixedUpdate | the engine's `physics`, then the game's `movers`, `player control`, `walkers`, `flyers`, `dangers` |
| Update | `player look` (which animation) |
| LateUpdate | the engine's `animation`, which advances every `Animator`, and `lifetime` |

Inside a view, an entity is removed with `scene.destroyLater()`, which is safe while iterating.
Effects need no system of their own. Dust and sparkles are Animators with `destroyWhenFinished`,
and a stomped enemy gets a `Lifetime` that removes it after a moment.

## Physics (physics, scene)

A @ref astra2d::PhysicsSystem connects the Scene to the physics world: an entity with a `Collider`
(and a `RigidBody` if it moves) becomes a body, and the system writes the simulated positions back to
`Transform`. The game uses all three body types:

- **dynamic**: the player and walking enemies. The controller sets the player's velocity directly
  (`fixedRotation`, no friction), and the solver keeps it out of walls and floors;
- **kinematic**: floating rocks and moving platforms, which move only by the velocity the game gives them
  and push dynamic bodies;
- **static**: the level, as two `TilemapCollider`s: one for solid tiles and one for one-way tiles.

**Collision groups** decide what touches what. Each collider has a `category` bit and a `mask`.
The player drops through planks by leaving the platform group out of its mask for a moment, and
walks through enemies while it blinks after a hit:

```cpp
constexpr std::uint16_t kPlayerMask = astra2d::collisionGroups(
    kWorldGroup, kPlatformGroup, kEnemyGroup, kPickupGroup, kHazardGroup);
collider.mask = player.dropTime > 0.0F ? astra2d::withoutGroups(kPlayerMask, kPlatformGroup)
                                       : kPlayerMask;
```

**Events** reach the game through signals, so the systems never search for hits themselves:

```cpp
m_physics.onCollisionBegin().connect([this](const astra2d::CollisionEvent& e) {
    // an enemy: a stomp if the player was falling and its feet are no deeper in the enemy
    // than one step of the fall, otherwise a hit
});
m_physics.onTriggerEnter().connect([this](const astra2d::TriggerContact& c) {
    // gems, lives, jump pads, checkpoints, the escape pod, spikes and lava are triggers
});
```

**Queries** answer the questions a platformer asks every step. `isGrounded()` decides whether the
player can jump. `rayCast()` lets a crawler look for a wall or the end of its floor, and finds the
platform the player stands on:

```cpp
const auto below = m_physics.rayCast(feet(), {0.0F, -3.0F}, kPlatformGroup);
if (below && registry.has<Mover>(below->entity)) { /* ride along at its velocity */ }
```

Planks, clouds and hover platforms are **one-way** (`Collider::oneWay`, or `OneWay` tiles): the
player jumps up through them and lands on top. Merged tile boxes have no internal edges, so the
player never catches on the seam between two tiles (see @ref physics_guide).

## Levels (scene)

Levels are made in the [Tiled](https://www.mapeditor.org) editor and loaded with
@ref astra2d::loadTiledMap(). The tileset marks tiles with a custom property `collision` (`solid` or
`oneway`), and @ref astra2d::makeTileGrid turns a layer into a grid for a `TilemapCollider`:

```cpp
const astra2d::TiledMap map = astra2d::loadTiledMap(file);
const astra2d::TiledTileLayer* ground = map.tileLayer("ground");
level.solid = astra2d::makeTileGrid(map, *ground, 16.0F, only(astra2d::TileCollision::Solid));
level.ground = astra2d::makeTileLayer(map, *ground, 16.0F); // what is drawn
for (const astra2d::TiledObject& object : map.objectLayer("objects")->objects) {
    // object.type is "player", "coin", "crawler", "goal", ...;
    // the thing starts at map.objectCenter(object, 16.0F)
}
level.name = map.properties.string("name", "Untitled");
```

Level 1 is a text map instead (one character per tile), parsed by the game into the same `Level`
data: the same @ref astra2d::TileLayer and @ref astra2d::TileGrid types, filled with `set()`. Both formats meet in one `startLevel()` that creates the colliders and entities.

## Drawing (renderer, assets)

An @ref astra2d::AssetCache loads every texture once, and `reloadChanged()` twice a second shows
an edited texture while the game runs; sounds are kept by the `AudioEngine`, and the font is loaded
once by the game itself (`Font::fromFile`). The drawing functions are marked with
`ASTRA_PROFILE_SCOPE`, so the F1 overlay's profiler shows how long the sky, the world and the HUD
take next to the engine's own scopes. All sprites come from
@ref astra2d::SpriteSheet frames, and each frame has a 1-texel extruded border so neighbours never
bleed in. A frame is drawn every frame in this order:

1. **The sky** in screen space: a gradient of quads.
2. **Parallax layers**: up to three per planet (looks.hpp), each tiled with `drawTiled()` over
   the whole view or as a strip, and drawn with a camera from
   `m_camera.withParallax({0.5F, 0.55F})`, so far layers move slower than the world.
3. **Tiles and sprites**: the decoration, props bigger than a tile drawn as sprites standing on
   their cells; `drawTileLayer()` for the ground, from the planet's own tile sheet, which draws
   only the tiles the camera sees; the escape pod's exhaust smoke, a @ref astra2d::ParticleEmitter; then
   `m_scene.render(m_renderer, alpha)`, which draws every `SpriteRenderer` by layer at its
   interpolated position. Things made of several sprites use the **scene hierarchy**: a moving
   platform's three tiles and the pod's exhaust are children, so the game moves only
   the parent:

   ```cpp
   const Entity tile = m_scene.createEntity("platform tile", {16.0F * (i - 1), 0.0F}); // offset
   m_scene.setParent(tile, platform); // drawn where the platform is, interpolated with it
   ```
4. **The HUD** in screen space: shadowed text with the vendored pixel font (a
   @ref astra2d::TextStyle with `anchor` and `shadowOffset`), sprites for lives and gems, and
   pixel-art panels and keycaps built from plain quads. Everything is sized in whole "HUD
   pixels", a scale picked from the window size, so it stays crisp at any resolution.

Three engine parts move the camera, and none of their maths is in the game:

```cpp
m_camera.setPixelPerfect(224.0F);                    // whole pixels per texel, about 14 tiles high
m_follow.setBounds({0.0F, 0.0F}, m_level.size());    // a CameraFollow: never show outside the level
m_follow.update(player + lookAhead, dt, m_camera);   // eases after the player, at any frame rate
m_shake.apply(m_camera, m_follow.position());        // a CameraShake: trauma from stomps and hits
```

The look-ahead (28 units in the direction the astronaut faces) is the game's own choice.

## Sound (audio)

An @ref astra2d::AudioEngine plays the effects and the music loop; `pitchVariation` keeps repeated
sounds from getting tiring, and mute is one call:

```cpp
m_audio.playMusic(m_audio.sound(currentLook().music), 0.45F); // each planet's own
m_audio.play(*m_sounds.coin, {.volume = 0.45F, .pitchVariation = 0.06F});
m_audio.setMuted(!m_audio.muted());
```

## Debugging (debug)

F3 draws the physics world over the game with @ref astra2d::drawPhysicsDebug, showing bodies
coloured by type, one-way edges, triggers, contacts and velocities (see the second picture above).
F2 logs @ref astra2d::FrameStats, with FPS, frame times and the renderer's draw calls per frame.

## Assets

The pictures, sounds and music are human-made and free to use (CC0), from these packs, kept with
their licence files in `examples/assets/third_party/`. The pictures are all by one artist, so the
four planets share one pixel density and style:

| Pack | Author | Used for |
|---|---|---|
| [Super Grotto Escape](https://ansimuz.itch.io/super-grotto-escape-pack) | Ansimuz | the explorer, slime, fly-eye and lizard, the escape pod, the Crystal Moon's ruins and caves, its music |
| [Warped Caves](https://ansimuz.itch.io/warped-caves) | Ansimuz | Nimbus' caves, and Pyros' (the same caves recoloured to fire), energy orbs, hover platforms, effects, Pyros' music |
| [Warped City](https://ansimuz.itch.io/warped-city) | Ansimuz | Planet Neon's buildings, skyline and props |
| [Space Background](https://ansimuz.itch.io/space-background) | Ansimuz | the ending's starfield |
| [Digital Audio](https://kenney.nl/assets/digital-audio), [Impact Sounds](https://kenney.nl/assets/impact-sounds), [Music Jingles](https://kenney.nl/assets/music-jingles) | Kenney | sound effects and the win and game-over jingles |
| [33 Free Chiptune Loops](https://hyperpixel.itch.io/33-free-chiptune-loops) | hyperpixel | the music of Neon and Nimbus: three loops played one after another |

`scripts/build_runner_assets.py` cuts the pictures into the sprite sheets the game loads (written
to `examples/assets/runner/`) and converts the sounds to WAV. It only rearranges the artists'
pixels, with two exceptions: Pyros is Warped Caves with its hues turned to reds and oranges, and
each planet's rock is put together from 8x8 corners of the pack's rock tiles as 16x16 tiles for
every combination of neighbours.
At load time `autotile()` (level.cpp) picks, for every solid cell, the tile that shows an edge
on each side where nothing solid is next to it. The font is Press Start 2P (SIL Open Font License).

The levels' Tiled maps are made by `scripts/generate_platformer_assets.py` from ASCII art and can
be edited in Tiled. That script also draws an earlier, procedurally generated version of all the
art (in `examples/assets/textures/` and `sounds/`), which the game no longer uses.

<div class="astra-pager">
<span class="astra-pager-prev">← @ref debug_guide "Debug tools"</span>
<span class="astra-pager-next">Next: @ref evaluation "Evaluation" →</span>
</div>
