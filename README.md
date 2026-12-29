# Astra2D

<p align="center">
  <img src="docs/logo2.png" width="500" alt="Astra2D logo"/>
</p>

<p align="center">
  <a href="https://github.com/dulkaosmanovic/Astra2D/actions/workflows/ci.yml"><img src="https://github.com/dulkaosmanovic/Astra2D/actions/workflows/ci.yml/badge.svg" alt="Build and test"/></a>
  <a href="https://github.com/dulkaosmanovic/Astra2D/actions/workflows/docs.yml"><img src="https://github.com/dulkaosmanovic/Astra2D/actions/workflows/docs.yml/badge.svg" alt="Documentation"/></a>
  <a href="https://dulkaosmanovic.github.io/Astra2D/"><img src="https://img.shields.io/badge/docs-online-2a7fae" alt="Documentation online"/></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-2a7fae" alt="MIT License"/></a>
</p>

Astra2D is a modular 2D game engine written in C++20 on OpenGL 3.3 core. It is a university
diploma project about the architecture and core systems of a real-time game engine: rendering, an
entity component system, physics simulation and collision detection.

Astra2D is a library that games and tools are built on, not a single game. The **entity component
system and the physics engine are written from scratch**, without third-party engine libraries.
The project puts clean architecture, modularity, testability and measurable performance first.
Every design claim is backed by a benchmark (E1–E5) or a test.

<p align="center">
  <img src="docs/images/screenshots/platformer_level1.png" width="49%" alt="Astra Run, level 1: pillars in a plasma lake on the Ruined Surface"/>
  <img src="docs/images/screenshots/platformer_debug.png" width="49%" alt="The same moment with the physics debug view"/>
</p>
<p align="center"><em><b>Astra Run</b> (<code>examples/platformer</code>), the showcase game, and the same moment with the physics debug view (F3)</em></p>

---

## Quick start

On Arch Linux (other distributions: see [Getting started](https://dulkaosmanovic.github.io/Astra2D/getting-started.html)):

```bash
git clone --recurse-submodules https://github.com/dulkaosmanovic/Astra2D.git
cd Astra2D
./scripts/setup.sh                 # installs the compiler, Meson, Ninja and libraries; configures build/
ninja -C build                     # the engine, the tests and every example
./build/examples/platformer        # A/D run, Space jump, F shoot, F3 physics view, F1 debug overlay
meson test -C build                # the unit tests
```

Or with no local dependencies and no GPU, in Docker: `docker build -t astra2d . && docker run --rm astra2d`.

## What is inside

| Module | What it does |
|---|---|
| **core** | Application loop with a fixed timestep, window, input and action mapping, events, logging, a scoped CPU profiler |
| **renderer** | Batched 2D renderer, camera with parallax, follow, shake and pixel-perfect mode, sprite animation, tile layers, aligned text, particles, post-processing |
| **assets** | Texture, shader and post-processing effect loading with a cache and hot reloading |
| **ecs** | Sparse-set entity component system with views and signals |
| **physics** | Rigid bodies, three broad phases, SAT, an impulse solver, triggers, one-way platforms, tile maps, ray casts |
| **scene** | Scenes with systems, components, hierarchy, JSON scene files and Tiled maps |
| **audio** | Sound effects and music on miniaudio |
| **debug** | Physics debug view, frame statistics, and an ImGui overlay with a frame graph, the profiler and an entity inspector |

Around the engine: *Astra Run*, a complete platformer, eleven smaller examples in `examples/`, 400+
unit tests, benchmarks E1–E5, CI with sanitizers and Valgrind, and a Docker image.

## Examples

`ninja -C build` builds them; run them from the repository root. Each shows how a part of the
engine is used, in one commented `main.cpp` in `examples/`:

| Example | Engine parts it uses |
|---|---|
| `hello_window` | `Application` and the main loop |
| `shapes`, `sprites`, `text` | `Renderer2D`, `OrthographicCamera`, `SpriteSheet` and animation, `Font` |
| `input` | `ActionMap` (keyboard and gamepad, rebinding), presses read in the fixed step, `EventDispatcher` |
| `post_processing` | `Framebuffer` render targets and `PostProcess` effects |
| `scene` | `Scene`, entities and systems, hierarchy, signals, scene files |
| `coin_collector` | A small game on the `Scene` with `PhysicsSystem` triggers and collisions, `Lifetime`, particles |
| `physics_playground` | The physics module: body types, stacks, bullets, one-way platforms, tile maps |
| `platformer` | **Astra Run**: every module together, from Tiled maps to physics events and audio ([guide](https://dulkaosmanovic.github.io/Astra2D/platformer_guide.html)) |
| `Sandbox`, `renderer_stress` | Hot reloading and parallax; the batcher under load (E1) |

## Key results

| | Question | Result |
|---|---|---|
| **E1** | Does sprite batching pay off? | 100,000 sprites in **10 draw calls instead of 100,000**, render time 2.8× shorter (82.3 → 29.2 ms) |
| **E2** | Is the ECS faster than OOP game objects? | At 1M objects **3.4× faster** than objects with a virtual `update()` while its pools are in the same order; with components added in random order it is **slower** than shuffled objects (no pool sorting or groups yet); at 10k objects there is no real difference |
| **E3** | How much does a broad phase save? | At 5,000 bodies the uniform grid steps **67× faster** than brute force (1.4 vs. 94 ms), sort-and-sweep 40× |
| **E4** | Is the solver stable? | Aligned towers of 5–20 boxes stand with no drift; towers with small random offsets stand up to 10 boxes at the default 8 iterations, 20 boxes need 20; a ball with restitution 1 bounces back to 99.94 % of its height every time |
| **E5** | Is the API usable? | The whole platformer is 2,971 lines, 23 % of the engine's size; compared with raylib and Godot in the docs |


Tests cover 75 % of the engine's lines. Method and full tables: [Evaluation](https://dulkaosmanovic.github.io/Astra2D/evaluation.html).

## Documentation

**https://dulkaosmanovic.github.io/Astra2D/** has the getting-started guide (building, examples, your first game), the
architecture, a guide per module, the example game, the evaluation and the API reference. Build
it locally with `ninja -C build docs`.

## License

This project is licensed under the [MIT License](LICENSE). Vendored third-party code keeps its own
license: GLAD (MIT/Apache-2.0 generated code), stb_image and stb_truetype (public domain / MIT),
miniaudio (public domain / MIT-0), Dear ImGui (MIT, `external/imgui/LICENSE.txt`).

The example font in `examples/assets/fonts/` is *Press Start 2P* by CodeMan38, licensed under the
SIL Open Font License 1.1 (`examples/assets/fonts/OFL.txt`); the platformer's terminal uses
*VT323* by Peter Hull under the same license (`examples/assets/fonts/VT323-OFL.txt`).

The platformer's pictures, sounds and music are human-made CC0 packs by Ansimuz (Super Grotto
Escape, Space Background, Warped Caves' music), Kenney and hyperpixel, kept with their licence files in `examples/assets/third_party/` and arranged for the game by
`scripts/build_runner_assets.py`. The other examples' assets and the levels are original and CC0,
generated by `scripts/generate_assets.py` and `scripts/generate_levels.py`.

---

## Author

**Đulka Osmanović**: diploma thesis (Diplomski rad)

- Thesis title: Razvoj 2D game engine-a pomoću C++ programskog jezika i OpenGL biblioteke
- University / faculty: Fakultet elektrotehnike
- Mentor: Emir Skejić
