# Example game: Astra Run {#platformer_guide}

[TOC]

`examples/platformer` is the showcase of Astra2D: a complete platformer written only against the
public API in `include/astra2d/`. A stranded space explorer crosses three zones of an alien
planet, one level each: at the end of the first two the player hacks an ancient computer, whose
terminal prints where to go next, and the escape pod waits at the end of the last. The player
runs, jumps, climbs and shoots, and meets enemies, moving platforms, hazards and checkpoints. The
levels come from a text map and from Tiled maps. Rendering, input, the ECS, physics, level loading
and audio all come from the engine.

This page is about **how the engine is used to build it**: which module does what, and the calls
the game makes. The game's own rules (movement tuning, enemies, levels) are in the commented source.

<div class="astra-figures">
<div class="astra-figure"><img src="platformer_level1.png" alt="The Ruined Surface: pillars in a plasma lake"/><span>The Ruined Surface: a Scene with sprites, parallax layers and a tile map dressed by the game</span></div>
<div class="astra-figure"><img src="platformer_debug.png" alt="The same moment with the physics debug view"/><span>The same moment with the physics debug view (F3)</span></div>
<div class="astra-figure"><img src="platformer_level2.png" alt="The Crystal Caves, a Tiled map"/><span>The Crystal Caves, loaded from a Tiled map</span></div>
<div class="astra-figure"><img src="platformer_level3.png" alt="The Core: a tunnel of force fields"/><span>The Core: a tunnel of force fields, triggers that switch on and off out of step</span></div>
<div class="astra-figure"><img src="platformer_terminal.png" alt="The hacked computer at the end of a level"/><span>The hacked computer at the end of a level: text typed out in a second font, over the running scene</span></div>
<div class="astra-figure"><img src="platformer_ending.png" alt="The ending"/><span>The ending: sprites and a streaming starfield</span></div>
</div>

```bash
./build/examples/platformer        # A/D run, Space jump, F shoot, W/S climb, P pause, F3 physics view
./build/examples/platformer 2      # start at level 2, e.g. while editing it
```

<div class="astra-summary"><b>In short</b>
<ul>
<li>2,971 lines of game code on top of the engine, 23 % of the engine's size (@ref evaluation "E5"); it names 56 engine types and functions from all eight modules and calls 81 engine member functions.</li>
<li>The game is an <code>Application</code>, its objects are entities in a <code>Scene</code>, its logic is Scene systems, and it reacts to physics through signals.</li>
<li>The parts without OpenGL (level loading, choosing tiles, movement rules) are unit-tested.</li>
</ul></div>

## Code structure

| File | Lines | What |
|---|---|---|
| `main.cpp`, `game.hpp` | 93 | Entry point: reads the level number, runs the game |
| `game.cpp` | 2,140 | The `Application`: entities, systems, physics events, camera, drawing, HUD, sound |
| `components.hpp` | 92 | The game's own components, as plain data |
| `sprites.hpp` | 97 | The frames of the sprite sheets and each zone's enemies |
| `level.hpp/.cpp` | 576 | Levels as data: text maps and Tiled maps into tile grids and spawn points |
| `dressing.hpp/.cpp` | 326 | Which tiles a level is drawn with |
| `controller.hpp/.cpp` | 136 | Movement rules: acceleration, jump, coyote time, jump buffering |
| `looks.hpp` | 134 | Each zone's sky, parallax layers, weather and music, as plain data |

`level`, `dressing` and `controller` do not use OpenGL, so `tests/examples/test_platformer.cpp` tests them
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
`Coin`, `Barrier`, `Checkpoint` and others. An enemy type is a combination of components. A crawler
(a skeleton, a slime, a crab) is `Enemy` + `Walker`; a flyer (a bat, a fly-eye) is
`Enemy` + `Flyer` on a kinematic body.

```cpp
const Entity crawler = m_scene.createEntity("crawler", position);
registry.emplace<astra2d::SpriteRenderer>(crawler, astra2d::SpriteRenderer{.size = {64, 64}, .layer = 2});
registry.emplace<astra2d::Animator>(crawler, astra2d::Animator{.sheet = &m_big}).player.play(m_crawlAnimation);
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
| FixedUpdate | the engine's `physics`, then the game's `movers`, `player control`, `walkers`, `flyers`, `shots`, `barriers`, `dangers` |
| Update | `player look` (which animation) |
| LateUpdate | the engine's `animation`, which advances every `Animator`, and `lifetime` |

Inside a view, an entity is removed with `scene.destroyLater()`, which is safe while iterating.
Effects need no system of their own. Dust, sparkles and the explosion of a defeated enemy are
Animators with `destroyWhenFinished`: they play once and remove themselves.

## Physics (physics, scene)

A @ref astra2d::PhysicsSystem connects the Scene to the physics world: an entity with a `Collider`
(and a `RigidBody` if it moves) becomes a body, and the system writes the simulated positions back to
`Transform`. The game uses all three body types:

- **dynamic**: the player and walking enemies. The controller sets the player's velocity directly
  (`fixedRotation`, no friction), and the solver keeps it out of walls and floors;
- **kinematic**: flying enemies and hover drones, which move only by the velocity the game gives
  them and push dynamic bodies;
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
    // orbs, lives, force fields, checkpoints, the computer, the escape pod and plasma are triggers
});
```

**Queries** answer the questions a platformer asks every step. `isGrounded()` decides whether the
player can jump. `rayCast()` lets a crawler look for a wall or the end of its floor, and finds the
platform the player stands on:

```cpp
const auto below = m_physics.rayCast(feet(), {0.0F, -3.0F}, kPlatformGroup);
if (below && registry.has<Mover>(below->entity)) { /* ride along at its velocity */ }
```

Planks, ledges and hover drones are **one-way** (`Collider::oneWay`, or `OneWay` tiles): the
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
data: the same @ref astra2d::TileLayer and @ref astra2d::TileGrid types, filled with `set()`. Both
formats meet in one `startLevel()` that creates the colliders and entities.

## Drawing (renderer, assets)

An @ref astra2d::AssetCache loads every texture once, and `reloadChanged()` twice a second shows
an edited texture while the game runs; sounds are kept by the `AudioEngine`, and the two fonts are
loaded once by the game itself (`Font::fromFile`). The drawing functions are marked with
`ASTRA_PROFILE_SCOPE`, so the F1 overlay's profiler shows how long the sky, the world and the HUD
take next to the engine's own scopes. All sprites come from
@ref astra2d::SpriteSheet frames, and each frame has a 1-texel extruded border so neighbours never
bleed in. A frame is drawn every frame in this order:

1. **The sky** in screen space: a gradient of quads.
2. **Parallax layers**: up to five per zone (looks.hpp), each tiled with `drawTiled()` over
   the whole view or as a strip, and drawn with a camera from
   `m_camera.withParallax({0.5F, 1.0F})`, so far layers move slower than the world.
3. **Tiles and sprites**: `drawTileLayer()` for the ground, from the zone's own tile sheet, which draws
   only the tiles the camera sees; the escape pod's exhaust smoke, a @ref astra2d::ParticleEmitter; then
   `m_scene.render(m_renderer, alpha)`, which draws every `SpriteRenderer` by layer at its
   interpolated position. Things made of several sprites use the **scene hierarchy**: the escape
   pod's exhaust is its child, so the game moves only the pod when it lifts off:

   ```cpp
   const Entity exhaust = spawnAnimated("exhaust", {0.0F, -kExhaustOffset}, m_exhaustAnimation, 1);
   m_scene.setParent(exhaust, pod); // drawn where the pod is, interpolated with it
   ```
4. **The HUD** in screen space: shadowed text with a pixel font (a
   @ref astra2d::TextStyle with `anchor` and `shadowOffset`), sprites for lives and orbs, and
   pixel-art panels and keycaps built from plain quads. Everything is sized in whole "HUD
   pixels", a scale picked from the window size, so it stays crisp at any resolution. The computer's terminal is drawn the same way,
   with its own font.

Three engine parts move the camera, and none of their maths is in the game:

```cpp
m_camera.setPixelPerfect(320.0F);                    // whole pixels per texel, about 20 tiles high
m_follow.setBounds({0.0F, 0.0F}, m_level.size());    // a CameraFollow: never show outside the level
m_follow.update(player + lookAhead, dt, m_camera);   // eases after the player, at any frame rate
m_shake.apply(m_camera, m_follow.position());        // a CameraShake: trauma from stomps and hits
```

The look-ahead (28 units in the direction the astronaut faces) is the game's own choice.

## Sound (audio)

An @ref astra2d::AudioEngine plays the effects and the music loop; `pitchVariation` keeps repeated
sounds from getting tiring, and mute is one call:

```cpp
m_audio.playMusic(m_audio.sound(currentLook().music), 0.45F); // each zone's own
m_audio.play(*m_sounds.coin, {.volume = 0.45F, .pitchVariation = 0.06F});
m_audio.setMuted(!m_audio.muted());
```

## Debugging (debug)

F3 draws the physics world over the game with @ref astra2d::drawPhysicsDebug, showing bodies
coloured by type, one-way edges, triggers, contacts and velocities (see the second picture above).
F2 logs @ref astra2d::FrameStats, with FPS, frame times and the renderer's draw calls per frame.

## Assets

The pictures, sounds and music are human-made and free to use (CC0), from these packs, kept with
their licence files in `examples/assets/third_party/`. The pictures all come from one pack and its
artist's space background, so the three zones share one palette, pixel density and style:

| Pack | Author | Used for |
|---|---|---|
| [Super Grotto Escape](https://ansimuz.itch.io/super-grotto-escape-pack) | Ansimuz | everything in the levels: the explorer, the three zones' tiles, backgrounds and props, all enemies, the escape pod, terminals, energy cells and orbs, hover drones, force fields, the computer, plasma (its lava), explosions and effects; the Surface's music |
| [Space Background](https://ansimuz.itch.io/space-background) | Ansimuz | the Surface's sky, and the ending's starfield and planets |
| [Warped Caves](https://ansimuz.itch.io/warped-caves) | Ansimuz | the Core's music (only its music is kept) |
| [Digital Audio](https://kenney.nl/assets/digital-audio), [Impact Sounds](https://kenney.nl/assets/impact-sounds), [Music Jingles](https://kenney.nl/assets/music-jingles) | Kenney | sound effects and the win and game-over jingles |
| [33 Free Chiptune Loops](https://hyperpixel.itch.io/33-free-chiptune-loops) | hyperpixel | the Caves' music: three loops played one after another |

`scripts/build_runner_assets.py` cuts the pictures into the sheets the game loads (written to
`examples/assets/runner/`) and converts the sounds to WAV. Nothing is drawn by the script. It
cuts, mirrors, turns and arranges the artist's pixels, and recolours some: the explorer's suit is
white, the caves' rock and the Core's crabs are violet, and the pack's lava is a
cyan plasma, because orange looked out of place in the blue world.

**The ground** is put together as in the pack's own scenes. A level only says what a cell is made of
(rock, a ledge, a pillar, plasma); `dress()` (dressing.cpp) looks at its neighbours and picks the
tile. Every block of rock has one outline: a lit surface two rows deep, whose ends run on down its
sides to its underside, around a plain inside. A floor that meets a wall runs into it, and a raised
block is one rock with the ground it stands on, so no line divides them. The tiles are 8 columns by 6 rows of different
pictures, so nothing repeats at a glance. The Surface is brick on dark rock, the caves rough rock,
and the Core the inside of the pack's temple: its roof's slab, its carved columns and its dark wall.
Ledges have ends (rope bridges with their posts, slabs, steel pipes), pillars stand in their
plasma, and four crates make a big one. Plasma is darker the deeper it is, and flows: the game draws
one of 16 tile layers, each a texel further.

**The backgrounds** are different in every zone: the ruins under Space Background's nebula and
planets; a wall of crystal clusters behind the caves' crystal pillars; and a hall of columns from
floor to ceiling in the Core. What stands on the ground there moves up and down with it (a parallax
of 1 vertically) and only sideways slower, so nothing slides when the player jumps. Nothing in them
looks like a platform, and nothing in front of them is only decoration.

**The rules follow the art**: the game has only what the pack has pictures for. The explorer's
blaster, its shot and its hit, the ladders and his climb, the hover drones (side by side for wider
platforms), the force fields (stacked for taller ones, out of step in a row), and the explosion a
defeated enemy bursts in are all the pack's. It has no spikes or jump pads, so the game has none.
Every animation uses the pack's frames at one anchor, so nothing jitters.

The fonts are Press Start 2P and, for the hacked terminal, VT323 (both SIL Open Font License).

The levels' Tiled maps are made by `scripts/generate_levels.py` from ASCII art and can be edited in
Tiled.

<div class="astra-pager">
<span class="astra-pager-prev">← @ref debug_guide "Debug tools"</span>
<span class="astra-pager-next">Next: @ref evaluation "Evaluation" →</span>
</div>
