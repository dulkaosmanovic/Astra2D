#include "game.hpp"

#include "../common/example_assets.hpp"
#include "components.hpp"
#include "controller.hpp"
#include "dressing.hpp"
#include "level.hpp"
#include "looks.hpp"
#include "sprites.hpp"

#include <astra2d/assets/asset_cache.hpp>
#include <astra2d/audio/audio_engine.hpp>
#include <astra2d/core/actions.hpp>
#include <astra2d/core/application.hpp>
#include <astra2d/core/log.hpp>
#include <astra2d/core/profiler.hpp>
#include <astra2d/debug/debug_overlay.hpp>
#include <astra2d/debug/frame_stats.hpp>
#include <astra2d/debug/physics_debug_draw.hpp>
#include <astra2d/renderer/animation.hpp>
#include <astra2d/renderer/camera.hpp>
#include <astra2d/renderer/camera_follow.hpp>
#include <astra2d/renderer/camera_shake.hpp>
#include <astra2d/renderer/font.hpp>
#include <astra2d/renderer/particles.hpp>
#include <astra2d/renderer/renderer2d.hpp>
#include <astra2d/renderer/sprite.hpp>
#include <astra2d/renderer/texture.hpp>
#include <astra2d/scene/components.hpp>
#include <astra2d/scene/physics_system.hpp>
#include <astra2d/scene/scene.hpp>

#include <imgui.h>
#include <glm/common.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <format>
#include <optional>
#include <random>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace platformer {

namespace {

using astra2d::Scene;
using astra2d::SystemPhase;
using astra2d::Transform;

// ---------------------------------------------------------------------------------------------
// Tuning

constexpr std::array<std::string_view, 3> kLevelFiles = {"levels/level1.txt", "levels/level2.tmj",
                                                         "levels/level3.tmj"};
constexpr float kViewHeight = 320.0F; // world units shown vertically (about 20 tiles)
constexpr float kGravity = 1200.0F;   // world units/s²
constexpr int kMaxHearts = 3;
constexpr float kInvulnerableTime = 1.5F; // after a hit
constexpr float kHurtPoseTime = 0.35F;    // the hurt frame is shown this long after a hit
constexpr glm::vec2 kKnockback{150.0F, 230.0F};
constexpr float kSpikerSpeed = 22.0F;
constexpr float kFlyerSpeed = 30.0F;
constexpr float kFlyerRange = 3.0F * kTileSize; // flies this far to each side of its start
constexpr float kFlyerBob = 6.0F;               // and this far up and down
constexpr glm::vec2 kPlatformTravel{4.0F * kTileSize, 0.0F};
constexpr glm::vec2 kLiftTravel{0.0F, 4.0F * kTileSize};
// A drone's tip hangs 7 below its tile, so it flies higher: 3 clear of the ground below.
constexpr float kDroneRise = 10.0F;
constexpr float kMoverPeriod = 4.0F;     // seconds there and back
constexpr float kBarrierPeriod = 3.0F;   // a force field is on, then off, in this many seconds
constexpr float kBarrierOnTime = 1.6F;   // of which it is on this long
constexpr float kBarrierWarnTime = 0.5F; // and flickers this long before it comes on
// A force field farther right is this many seconds per world unit later in its period: in a row of
// them 4 tiles apart each opens 0.64 s after the one before, so the player crosses one at a time,
// waiting in the gaps. Stacked fields (one column) switch together.
constexpr float kBarrierStagger = 0.01F;
constexpr float kClimbSpeed = 75.0F; // on ladders
constexpr float kShotSpeed = 300.0F;
constexpr float kShotPause = 0.28F;      // between shots
constexpr float kShootPose = 0.35F;      // the blaster stays raised this long after a shot
constexpr glm::vec2 kMuzzle{8.0F, 6.0F}; // where a shot starts, facing right
constexpr int kSpikerHealth = 3;         // shots; the others take one
constexpr float kPlasmaFlow = 0.25F;     // seconds per texel: a slow drift
constexpr float kLandingSpeed = -220.0F; // landing faster than this raises dust
constexpr float kDropTime = 0.25F;       // planks ignored after dropping through one
constexpr float kFallLimit = -3.0F * kTileSize;
constexpr float kLevelClearTime = 4.0F;
constexpr float kLiftOffPanelTime = 1.8F; // the panel waits until the pod has flown out of view
constexpr float kLiftOffDelay = 0.5F;     // the pod waits this long after the player boards
constexpr float kLiftOffAccel = 260.0F;   // then speeds up like this
constexpr float kTypingSpeed = 48.0F;     // characters per second of the hacked terminal
constexpr float kBannerTime = 3.5F;       // level name shown at the start
constexpr float kLookAhead = 28.0F;       // the camera looks this far ahead of the player
constexpr float kCameraSpeed = 6.0F;      // how quickly the camera catches up (1/s)
constexpr glm::vec2 kSpriteSize{kTileSize};
constexpr int kBigFrame = 64; // texels of a frame of astronaut.png, whose art stands on row 39
constexpr glm::vec2 kBigSize{static_cast<float>(kBigFrame)};

constexpr glm::vec4 kWhite{1.0F};
constexpr glm::vec4 kGold{1.0F, 0.85F, 0.3F, 1.0F};
constexpr glm::vec4 kRed{1.0F, 0.4F, 0.4F, 1.0F};
constexpr glm::vec4 kShadow{0.0F, 0.0F, 0.0F, 0.6F};
constexpr glm::vec4 kOrange{0.85F, 0.4F, 0.15F, 1.0F};   // the title's lower layer
constexpr glm::vec4 kMuted{0.66F, 0.7F, 0.9F, 1.0F};     // labels, next to white values
constexpr glm::vec4 kPhosphor{0.35F, 1.0F, 0.45F, 1.0F}; // the hacked terminal: its text
constexpr glm::vec4 kTube{0.0F, 0.045F, 0.015F, 1.0F};   // and its glass
// Panels of the HUD and the menus.
constexpr glm::vec4 kPanelFill{0.05F, 0.06F, 0.12F, 0.86F};
constexpr glm::vec4 kPanelEdge{0.42F, 0.48F, 0.76F, 1.0F};
constexpr glm::vec4 kPanelHighlight{0.62F, 0.68F, 1.0F, 0.3F};
constexpr glm::vec4 kKeyFill{0.17F, 0.19F, 0.32F, 1.0F};
constexpr glm::vec4 kKeyFront{0.08F, 0.09F, 0.16F, 1.0F};

// Collision groups (Collider::category / mask): what collides with what.
constexpr std::uint16_t kWorldGroup = 1U << 0U;
constexpr std::uint16_t kPlatformGroup = 1U << 1U;
constexpr std::uint16_t kPlayerGroup = 1U << 2U;
constexpr std::uint16_t kEnemyGroup = 1U << 3U;
constexpr std::uint16_t kPickupGroup = 1U << 4U;
constexpr std::uint16_t kHazardGroup = 1U << 5U;

constexpr std::uint16_t kPlayerMask =
    astra2d::collisionGroups(kWorldGroup, kPlatformGroup, kEnemyGroup, kPickupGroup, kHazardGroup);
constexpr std::uint16_t kGround =
    astra2d::collisionGroups(kWorldGroup, kPlatformGroup); // what crawlers walk on

// A piece of a row of the controls on the menus: a key, drawn as a keycap, or text; an empty one is
// a wider gap between two controls.
struct KeySegment {
    std::string_view text;
    bool key = false;
};

constexpr KeySegment key(std::string_view text)
{
    return {.text = text, .key = true};
}
constexpr KeySegment label(std::string_view text)
{
    return {.text = text};
}
constexpr KeySegment kSeparator{};

constexpr std::array kMoveRow = {key("A"),   key("D"),     label("run"),
                                 kSeparator, key("SPACE"), label("jump"),
                                 kSeparator, key("F"),     label("shoot")};
constexpr std::array kClimbRow = {key("W"), key("S"),   label("climb"), kSeparator,
                                  key("S"), label("+"), key("SPACE"),   label("drop")};
constexpr std::array kMenuRow = {key("P"),         label("pause"), kSeparator, key("R"),
                                 label("restart"), kSeparator,     key("M"),   label("mute")};
constexpr std::array kStartRow = {label("press"), key("ENTER"), label("to start")};
constexpr std::array kResumeRow = {key("P"), label("or"), key("ENTER"), label("to continue")};
constexpr std::array kRetryRow = {key("ENTER"), label("try again"), kSeparator, key("ESC"),
                                  label("quit")};
constexpr std::array kAgainRow = {key("ENTER"), label("play again")};

enum class State { Title, Playing, Paused, LevelClear, GameOver, Victory };

class Game : public astra2d::Application {
public:
    Game(int firstLevel, int startColumn)
        : Application({.window = {.title = "Astra Run", .width = 1280, .height = 720}})
        , m_assets(examples::assetsDirectory())
        , m_audio({}, examples::assetsDirectory())
        , m_tiles(tileSheet(kLooks[0]))
        , m_big(m_assets.texture("runner/textures/astronaut.png"), {kBigFrame, kBigFrame},
                {examples::kSpriteMargin, examples::kSpriteMargin},
                {examples::kSpriteSpacing, examples::kSpriteSpacing})
        , m_font(astra2d::Font::fromFile(m_assets.resolve("fonts/PressStart2P-Regular.ttf"), 8.0F))
        , m_terminalFont(
              astra2d::Font::fromFile(m_assets.resolve("fonts/VT323-Regular.ttf"), 16.0F))
        , m_camera(kViewHeight, framebufferSize())
        , m_shake({.maxOffset = {6.0F, 6.0F}, .maxAngle = 0.02F})
        , m_random(std::random_device{}())
        // World units are texels of the 16x16 art, so the tolerances are scaled to 16 per metre.
        , m_physics(m_scene, {.gravity = {0.0F, -kGravity}, .lengthUnitsPerMeter = kTileSize})
    {
        // All levels and backgrounds are loaded up front, so a broken file stops the game at once.
        for (const std::string_view file : kLevelFiles) {
            m_levels.push_back(loadLevel(m_assets.resolve(file)));
        }
        const auto load = [this](const Look& look) {
            if (!look.tiles.empty()) {
                (void)m_assets.texture(look.tiles);
            }
            if (!look.music.empty()) {
                (void)m_audio.sound(look.music);
            }
            for (const Layer& layer : look.layers) {
                if (!layer.texture.empty()) {
                    (void)m_assets.texture(layer.texture, kRepeat);
                }
            }
        };
        std::ranges::for_each(kLooks, load);
        load(kEndingLook);
        if (firstLevel < 0 || std::cmp_greater_equal(firstLevel, m_levels.size())) {
            throw std::out_of_range(
                std::format("There is no level {} (1 to {})", firstLevel + 1, m_levels.size()));
        }
        m_firstLevel = firstLevel;
        m_startColumn = startColumn;
        m_sounds = {.jump = &m_audio.sound("runner/sounds/jump.wav"),
                    .coin = &m_audio.sound("runner/sounds/coin.wav"),
                    .stomp = &m_audio.sound("runner/sounds/stomp.wav"),
                    .hurt = &m_audio.sound("runner/sounds/hurt.wav"),
                    .checkpoint = &m_audio.sound("runner/sounds/checkpoint.wav"),
                    .win = &m_audio.sound("runner/sounds/win.wav"),
                    .gameOver = &m_audio.sound("runner/sounds/gameover.wav")};
        bindControls();
        addSystems();
        connectPhysicsEvents();
        setUpOverlay();
        // Whole screen pixels per texel, about kViewHeight texels high, so the art stays crisp.
        m_camera.setPixelPerfect(kViewHeight);
        startLevel(m_firstLevel); // the title screen's backdrop, and its music
        m_state = State::Title;
    }

protected:
    void onFixedUpdate(float dt) override
    {
        // The world only moves while playing; the other screens show it frozen.
        if (m_state == State::Playing) {
            m_scene.fixedUpdate(dt);
            m_levelTime += dt;
        }
    }

    void onUpdate(float dt) override
    {
        const auto& in = input();
        if (m_actions.isPressed("quit", in)) {
            quit();
        }
        if (m_actions.isPressed("debug", in)) {
            m_showPhysics = !m_showPhysics;
        }
        if (m_actions.isPressed("overlay", in)) {
            m_overlay.toggle();
        }
        if (m_actions.isPressed("stats", in)) {
            m_logStats = !m_logStats;
            m_frameStats.restart();
            ASTRA_INFO("Frame statistics in the log: {}", m_logStats ? "on" : "off");
        }
        if (m_actions.isPressed("mute", in)) {
            m_audio.setMuted(!m_audio.muted());
        }
        switch (m_state) {
        case State::Title:
            if (m_actions.isPressed("confirm", in)) {
                startGame();
            }
            break;
        case State::Playing:
            if (m_actions.isPressed("pause", in)) {
                m_state = State::Paused;
            } else if (m_actions.isPressed("restart", in)) {
                startLevel(m_levelIndex);
            }
            break;
        case State::Paused:
            if (m_actions.isPressed("pause", in) || m_actions.isPressed("confirm", in)) {
                m_state = State::Playing;
                window().input().clearFixedStepPresses(); // the key that resumed is no jump
            }
            break;
        case State::LevelClear:
            updateLevelClear(dt, in);
            break;
        case State::GameOver:
            if (m_actions.isPressed("confirm", in)) {
                startLevel(m_levelIndex); // try the level again
            }
            break;
        case State::Victory:
            m_stateTime += dt;
            if (m_actions.isPressed("confirm", in)) {
                startGame();
            }
            break;
        }
        m_scene.update(dt); // animations and effects keep running on every screen
        m_shake.update(dt);
        m_smoke.update(dt);
        m_audio.update();
        m_reloadTimer += dt;
        if (m_reloadTimer > 0.5F) { // edited textures show up while playing
            m_reloadTimer = 0.0F;
            m_assets.reloadChanged();
        }
        m_banner = std::max(m_banner - dt, 0.0F);
        m_coinPop = std::max(m_coinPop - (dt * 5.0F), 0.0F);
        driftWeather(dt);
        m_time += dt;
        followPlayer(dt, false);
    }

    // The level is over: at a computer, its message waits to be read; at the escape pod, the pod
    // lifts off. Then the next level.
    void updateLevelClear(float dt, const astra2d::Input& in)
    {
        if (m_atComputer) {
            m_stateTime += dt;
            if (m_actions.isPressed("confirm", in)) {
                if (typedCharacters() < messageLength()) {
                    m_stateTime = static_cast<float>(messageLength()) / kTypingSpeed; // skip ahead
                } else {
                    nextLevel();
                }
            }
            return;
        }
        m_stateTime -= dt;
        liftOff(kLevelClearTime - m_stateTime - kLiftOffDelay, dt);
        if (m_stateTime <= 0.0F) {
            nextLevel();
        }
    }

    void onResize(int width, int height) override { m_camera.setViewportSize(width, height); }

    void onRender() override
    {
        // After the last zone the game ends in space instead of in the level.
        const Look& look = m_state == State::Victory ? kEndingLook : currentLook();
        astra2d::Renderer2D::clear({look.skyBottom.r, look.skyBottom.g, look.skyBottom.b, 1.0F});
        if (m_state == State::Victory) {
            drawEnding();
        } else {
            drawWorld(look);
        }
        drawHud();
        m_overlay.addFrame(m_renderer.stats());
        if (m_logStats && m_frameStats.addFrame(frameTime(), m_renderer.stats())) {
            ASTRA_INFO("{}", m_frameStats.summary());
        }
        m_renderer.resetStats();
        m_overlay.draw(); // last, on top of the HUD
    }

private:
    // The level: its sky and background layers, tiles, sprites and weather, and the physics debug
    // view if it is on.
    void drawWorld(const Look& look)
    {
        ASTRA_PROFILE_SCOPE("draw world");
        m_shake.apply(m_camera, m_follow.position());

        drawSky(look);
        for (const Layer& layer : look.layers) {
            drawBackgroundLayer(layer);
        }
        m_renderer.begin(m_camera);
        const auto flow = static_cast<std::size_t>(m_time / kPlasmaFlow) % m_plasma.size();
        m_renderer.drawTileLayer(m_plasma[flow], m_tiles);
        m_renderer.drawTileLayer(m_dressing.ground, m_tiles);
        m_renderer.drawTileLayer(m_dressing.rope, m_tiles);
        m_smoke.draw(m_renderer);                    // behind the pod
        if (m_state != State::Title) {               // the title shows the level without its things
            m_scene.render(m_renderer, drawAlpha()); // every sprite, by layer
        }
        drawWeather(look.weather);
        if (m_showPhysics) {
            astra2d::drawPhysicsDebug(m_renderer, m_physics.world(), m_physicsDebug);
        }
        m_overlay.drawSelection(m_renderer, 1.0F); // the entity picked in the F1 overlay
        m_renderer.end();
    }

    // The ending: the escape pod flies away from the planet. The view climbs with it, so the stars
    // stream down past it (the nebula slower), the planet sinks out of sight below and another one
    // stays far away. In screen space and HUD pixels of s; the sprites are twice as big.
    void drawEnding()
    {
        ASTRA_PROFILE_SCOPE("draw ending");
        constexpr float kClimbSpeed = 14.0F; // world units per second
        drawSky(kEndingLook);
        m_camera.setPosition({0.0F, m_stateTime * kClimbSpeed});
        for (const Layer& layer : kEndingLook.layers) {
            drawBackgroundLayer(layer);
        }
        const glm::vec2 screen(framebufferSize());
        const float s = endingScale(screen);
        const float k = 2.0F * s;
        m_renderer.begin(
            astra2d::OrthographicCamera::screenSpace(framebufferSize().x, framebufferSize().y));
        m_renderer.drawSprite({std::round(screen.x * 0.8F), std::round(screen.y * 0.55F)},
                              kBigSize * s, m_big.frame(kSmallPlanet));
        const float sink = std::min(m_stateTime * 3.0F, 30.0F);
        m_renderer.drawSprite({std::round(screen.x * 0.25F), std::round((30.0F - sink) * k)},
                              kBigSize * k, m_big.frame(kBigPlanet));
        // The pod bobs gently; its jet flickers below it (as when it lifts off in a level).
        const glm::vec2 pod{
            std::round((screen.x * 0.5F) + (36.0F * k)),
            std::round((screen.y * 0.3F) + (std::sin(m_stateTime * 1.5F) * 2.0F * k))};
        const int jet = kPod + 2 + (static_cast<int>(m_stateTime / 0.06F) % 2);
        m_renderer.drawSprite(pod - glm::vec2{0.0F, kExhaustOffset * k}, kBigSize * k,
                              m_big.frame(jet));
        m_renderer.drawSprite(pod, kBigSize * k, m_big.frame(kPod));
        m_renderer.end();
    }

    // The ending's pixel scale: the HUD's, but small enough that the screen is at least 230 HUD
    // pixels high, so the panel (94 from the top) stays clear of the pod (its top at most 133
    // from the bottom) in a wide, short window.
    [[nodiscard]] float endingScale(glm::vec2 screen) const
    {
        return std::max(1.0F, std::min(hudScale(screen), std::floor(screen.y / 230.0F)));
    }

    // The HUD's pixel scale: the world's, but small enough that the HUD fits a narrow window.
    [[nodiscard]] float hudScale(glm::vec2 screen) const
    {
        return std::max(1.0F, std::min(m_camera.pixelsPerUnit(), std::floor(screen.x / 320.0F)));
    }

    // The status bar's pixel scale: smaller than the menus', so it stays a thin strip along the
    // top that leaves the view to the level (3 on a 1920 pixel wide window, 2 on a 1280 one).
    [[nodiscard]] float statusBarScale(glm::vec2 screen) const
    {
        return std::max(1.0F, std::min(hudScale(screen), std::round(screen.x / 560.0F)));
    }

    struct Sounds {
        const astra2d::Sound* jump = nullptr;
        const astra2d::Sound* coin = nullptr;
        const astra2d::Sound* stomp = nullptr;
        const astra2d::Sound* hurt = nullptr;
        const astra2d::Sound* checkpoint = nullptr;
        const astra2d::Sound* win = nullptr;
        const astra2d::Sound* gameOver = nullptr;
        const astra2d::Sound* music = nullptr; ///< The music playing now.
    };

    static constexpr astra2d::TextureSettings kRepeat{.filter = astra2d::TextureFilter::Nearest,
                                                      .wrap = astra2d::TextureWrap::Repeat};

    [[nodiscard]] glm::ivec2 framebufferSize() const
    {
        return {std::max(window().framebufferWidth(), 1),
                std::max(window().framebufferHeight(), 1)};
    }

    // Pixel art looks crisp when every texel is a whole number of screen pixels: picks the largest
    // such scale that still shows about kViewHeight units. (Not onResize() itself: the
    // constructor calls it, where a virtual call would not reach an override.)
    void bindControls()
    {
        using astra2d::GamepadAxis;
        using astra2d::GamepadButton;
        using astra2d::Key;
        m_actions.bindAxis("move_x", Key::A, Key::D)
            .bindAxis("move_x", Key::Left, Key::Right)
            .bindAxis("move_x", GamepadButton::DpadLeft, GamepadButton::DpadRight)
            .bindAxis("move_x", GamepadAxis::LeftX);
        m_actions.bindAxis("move_y", Key::S, Key::W)
            .bindAxis("move_y", Key::Down, Key::Up)
            .bindAxis("move_y", GamepadButton::DpadDown, GamepadButton::DpadUp)
            .bindAxis("move_y", GamepadAxis::LeftY);
        m_actions.bind("jump", Key::Space)
            .bind("jump", Key::W)
            .bind("jump", Key::Up)
            .bind("jump", Key::Z)
            .bind("jump", GamepadButton::A);
        m_actions.bind("shoot", Key::F)
            .bind("shoot", Key::J)
            .bind("shoot", Key::X)
            .bind("shoot", GamepadButton::X);
        m_actions.bind("confirm", Key::Enter)
            .bind("confirm", Key::Space)
            .bind("confirm", GamepadButton::A)
            .bind("confirm", GamepadButton::Start);
        m_actions.bind("pause", Key::P).bind("pause", GamepadButton::Start);
        m_actions.bind("restart", Key::R).bind("restart", GamepadButton::Back);
        m_actions.bind("mute", Key::M);
        m_actions.bind("debug", Key::F3);   // physics debug view
        m_actions.bind("stats", Key::F2);   // FPS and render statistics in the log
        m_actions.bind("overlay", Key::F1); // the ImGui debug overlay
        m_actions.bind("quit", Key::Escape);
    }

    // The F1 overlay: the engine's frame graph, profiler and entity inspector, plus the game's
    // switches, its state and inspectors for its own components.
    void setUpOverlay()
    {
        m_overlay.setScene(&m_scene);
        m_overlay.setCamera(&m_camera); // "Pick" and "Move" with the mouse
        m_overlay.addToggle("Physics debug view (F3)", &m_showPhysics);
        m_overlay.addToggle("  bounding boxes", &m_physicsDebug.boundingBoxes);
        m_overlay.addToggle("  contacts", &m_physicsDebug.contacts);
        m_overlay.addToggle("  velocities", &m_physicsDebug.velocities);
        m_overlay.addToggle("Frame statistics in the log (F2)", &m_logStats);
        m_overlay.addPanel("Game", [this] {
            ImGui::SliderInt("Hearts", &m_hearts, 1, kMaxHearts);
            const int shown = m_levelIndex + 1;
            int level = shown;
            if (ImGui::SliderInt("Level", &level, 1, static_cast<int>(m_levels.size())) &&
                level != shown) {
                startLevel(level - 1);
                m_state = State::Playing;
            }
            if (ImGui::Button("Restart level")) {
                startLevel(m_levelIndex);
                m_state = State::Playing;
            }
        });

        astra2d::EntityInspector& inspector = m_overlay.inspector();
        inspector.addInspector<Player>("Player", [](Player& player) {
            ImGui::BeginDisabled(); // decided by the controller every step
            ImGui::Checkbox("Grounded", &player.grounded);
            ImGui::EndDisabled();
            ImGui::DragFloat("Invulnerable (s)", &player.invulnerable, 0.01F, 0.0F, 10.0F);
            ImGui::DragFloat("Drop time (s)", &player.dropTime, 0.01F, 0.0F, 1.0F);
        });
        inspector.addInspector<Walker>("Walker", [](Walker& walker) {
            ImGui::DragFloat("Speed", &walker.speed, 0.5F, 0.0F, 400.0F);
            ImGui::SliderFloat("Direction", &walker.direction, -1.0F, 1.0F);
        });
        inspector.addInspector<Flyer>(
            "Flyer", [](Flyer& flyer) { ImGui::DragFloat2("Home", &flyer.home.x); });
        inspector.addInspector<Mover>("Mover", [](Mover& mover) {
            ImGui::DragFloat2("Origin", &mover.origin.x);
            ImGui::DragFloat2("Travel", &mover.travel.x);
        });
        inspector.addInspector<Checkpoint>("Checkpoint", [](Checkpoint& checkpoint) {
            ImGui::Checkbox("Active", &checkpoint.active);
        });
        const auto tag = [](auto&) { ImGui::TextUnformatted("(a tag without data)"); };
        inspector.addInspector<Enemy>("Enemy", [](Enemy& enemy) {
            ImGui::Checkbox("Stompable", &enemy.stompable);
            ImGui::InputInt("Health", &enemy.health);
        });
        inspector.addInspector<Coin>("Coin", tag);
        inspector.addInspector<HeartPickup>("Heart pickup", tag);
        inspector.addInspector<Barrier>("Barrier", [](Barrier& barrier) {
            ImGui::SliderFloat("Time", &barrier.time, 0.0F, kBarrierPeriod);
            ImGui::TextUnformatted(barrier.on ? "On" : "Off");
        });
        inspector.addInspector<HazardTile>("Hazard", tag);
        inspector.addInspector<Computer>("Computer", tag);
    }

    // --- Systems: the gameplay, run by the Scene in this order -------------------------------

    void addSystems()
    {
        // The "physics" system was added when m_physics was made, so it runs first in every
        // fixed step and its event handlers (connectPhysicsEvents) run inside it. The systems
        // below react to where it left the bodies; the velocities they set move the bodies in the
        // next step.
        // Movers first, so the player is carried at the speed the platform moves next.
        m_scene.addSystem(SystemPhase::FixedUpdate, "movers", moveMovers);
        m_scene.addSystem(SystemPhase::FixedUpdate, "player control",
                          [this](Scene&, float dt) { controlPlayer(dt); });
        m_scene.addSystem(SystemPhase::FixedUpdate, "walkers",
                          [this](Scene& scene, float) { moveWalkers(scene); });
        m_scene.addSystem(SystemPhase::FixedUpdate, "flyers",
                          [this](Scene& scene, float dt) { moveFlyers(scene, dt); });
        m_scene.addSystem(SystemPhase::FixedUpdate, "shots",
                          [this](Scene& scene, float dt) { moveShots(scene, dt); });
        m_scene.addSystem(SystemPhase::FixedUpdate, "barriers",
                          [this](Scene& scene, float dt) { switchBarriers(scene, dt); });
        m_scene.addSystem(SystemPhase::FixedUpdate, "dangers",
                          [this](Scene&, float dt) { checkDangers(dt); });

        m_scene.addSystem(SystemPhase::Update, "player look",
                          [this](Scene& scene, float) { animatePlayer(scene); });
        // The built-in "animation" system (LateUpdate) then advances every Animator.
    }

    void controlPlayer(float dt)
    {
        auto& registry = m_scene.registry();
        auto& player = registry.get<Player>(m_player);
        auto& body = registry.get<astra2d::RigidBody>(m_player);
        auto& collider = registry.get<astra2d::Collider>(m_player);
        const auto& in = input();
        player.feetBefore = {bottomCenter(m_player), player.feetBefore[0]};
        const float moveX = m_actions.axis("move_x", in);
        const float moveY = m_actions.axis("move_y", in);
        const bool down = moveY < -0.5F;
        bool jumpPressed = m_actions.isPressed("jump", in); // since the previous step

        shoot(player, dt);
        if (moveX != 0.0F) {
            player.facingLeft = moveX < 0.0F;
        }
        if (climb(player, body, moveY, jumpPressed)) {
            collider.mask = astra2d::withoutGroups(kPlayerMask, kPlatformGroup); // through its top
            return;
        }

        // Standing on a moving platform carries the player along with it.
        const auto below = m_physics.rayCast(feet(), {0.0F, -3.0F}, kPlatformGroup);
        glm::vec2 carry{0.0F};
        if (below && registry.has<Mover>(below->entity)) {
            carry = registry.get<astra2d::RigidBody>(below->entity).velocity;
        }
        // On a rising lift the player moves up too, and still counts as standing. The tolerance
        // covers a lift slowing down: its speed for the next step is a little below the player's.
        player.grounded =
            m_physics.isGrounded(m_player) && body.velocity.y <= std::max(carry.y, 0.0F) + 4.0F;
        if (player.grounded && !player.wasGrounded && player.lastVelocityY < kLandingSpeed) {
            spawnEffect(registry.get<Transform>(m_player).position, m_dustAnimation);
        }
        player.wasGrounded = player.grounded;
        if (jumpPressed && down && player.grounded && below) {
            player.dropTime = kDropTime; // drop through instead of jumping
            jumpPressed = false;
        }
        player.dropTime = std::max(player.dropTime - dt, 0.0F);
        // Planks are ignored while dropping; enemies while blinking after a hit.
        std::uint16_t mask = kPlayerMask;
        if (player.dropTime > 0.0F) {
            mask = astra2d::withoutGroups(mask, kPlatformGroup);
        }
        if (player.invulnerable > 0.0F) {
            mask = astra2d::withoutGroups(mask, kEnemyGroup);
        }
        collider.mask = mask; // applied by the physics only when it changes

        const bool jumping = player.jump.update(dt, player.grounded, jumpPressed);
        // The platform's speed is added on top of the player's own, which accelerates as usual.
        body.velocity.x = horizontalVelocity(body.velocity.x - player.carryX, moveX,
                                             player.grounded, m_tuning, dt) +
                          carry.x;
        player.carryX = carry.x;
        player.launched = player.launched && body.velocity.y > 0.0F;
        body.velocity.y = verticalVelocity(
            body.velocity.y, jumping, m_actions.isHeld("jump", in) || player.launched, m_tuning);
        body.gravityScale = body.velocity.y < 0.0F ? m_tuning.fallGravityScale : 1.0F;
        player.lastVelocityY = body.velocity.y;
        if (jumping) {
            playSound(*m_sounds.jump, 0.5F);
            if (player.grounded) {
                spawnEffect(registry.get<Transform>(m_player).position, m_dustAnimation);
            }
        }
    }

    // What the cell @p offset from the player's position is made of.
    [[nodiscard]] bool ladderAt(float offsetY) const
    {
        const glm::vec2 at = m_scene.registry().get<Transform>(m_player).position / kTileSize;
        return m_level.ground.at(static_cast<int>(std::floor(at.x)),
                                 static_cast<int>(std::floor(at.y + (offsetY / kTileSize)))) ==
               tile::kLadder;
    }

    // On a ladder the player goes up and down at an even speed, held to its middle; jumping (not
    // with the key for up) lets go. Up or down at a ladder grabs it, down also from its top.
    // Returns whether the player is climbing.
    bool climb(Player& player, astra2d::RigidBody& body, float moveY, bool& jumpPressed)
    {
        const bool up = moveY > 0.5F;
        const bool down = moveY < -0.5F;
        if (!player.climbing) {
            if (!((up && ladderAt(0.0F)) || (down && !player.grounded && ladderAt(0.0F)) ||
                  (down && !jumpPressed && player.grounded && ladderAt(-12.0F)))) {
                return false;
            }
            player.climbing = true;
            player.launched = false;
            player.carryX = 0.0F;
            player.jump.reset();
        }
        const bool letGo = jumpPressed && !up;
        // Going down from its top the player starts with the feet just above it.
        const bool atEnd = !ladderAt(down ? -12.0F : -7.9F);
        if (letGo || atEnd) {
            player.climbing = false;
            player.grounded = !letGo;
            body.velocity = {0.0F, letGo && !down ? m_tuning.jumpSpeed * 0.6F : 0.0F};
            jumpPressed = false;
            return false;
        }
        const float x = m_scene.registry().get<Transform>(m_player).position.x;
        const float middle = (std::floor(x / kTileSize) + 0.5F) * kTileSize;
        body.velocity = {(middle - x) * 12.0F,
                         (static_cast<float>(up) - static_cast<float>(down)) * kClimbSpeed};
        body.gravityScale = 0.0F;
        player.grounded = false;
        player.wasGrounded = true; // no landing dust at its end
        jumpPressed = false;
        return true;
    }

    void shoot(Player& player, float dt)
    {
        player.shotPause = std::max(player.shotPause - dt, 0.0F);
        player.shootPose = std::max(player.shootPose - dt, 0.0F);
        if (!m_actions.isHeld("shoot", input()) || player.shotPause > 0.0F || player.climbing) {
            return;
        }
        player.shotPause = kShotPause;
        player.shootPose = kShootPose;
        const float side = player.facingLeft ? -1.0F : 1.0F;
        auto& registry = m_scene.registry();
        const Entity shot = spawnAnimated(
            "shot", registry.get<Transform>(m_player).position + (kMuzzle * glm::vec2{side, 1.0F}),
            m_shotAnimation, 3);
        registry.remove<astra2d::Collider>(shot); // moved and tested by moveShots()
        registry.emplace<Shot>(shot, Shot{.direction = side});
        registry.emplace<astra2d::Interpolated>(shot);
        registry.get<astra2d::SpriteRenderer>(shot).flipX = player.facingLeft;
        m_audio.play(*m_sounds.jump, {.volume = 0.3F, .pitch = 1.9F, .pitchVariation = 0.08F});
    }

    // Shots fly straight until they hit rock or an enemy, or fade at the end of their range.
    void moveShots(Scene& scene, float dt)
    {
        scene.registry().view<Shot, Transform>().each(
            [&](Entity entity, Shot& shot, Transform& transform) {
            if (shot.left <= 0.0F) {
                return; // already hit; removed at the end of the step
            }
            const glm::vec2 step{shot.direction * kShotSpeed * dt, 0.0F};
            const auto hit = m_physics.rayCast(transform.position, step,
                                               astra2d::collisionGroups(kWorldGroup, kEnemyGroup));
            transform.position += step;
            shot.left -= std::abs(step.x);
            if (hit) {
                m_shotHits.push_back({.at = hit->point, .thing = hit->entity});
                shot.left = 0.0F;
            }
            if (shot.left <= 0.0F) {
                scene.destroyLater(entity);
            }
        });
        // After the loop: hits make and remove entities.
        for (const ShotHit& hit : std::exchange(m_shotHits, {})) {
            spawnEffect(hit.at, m_shotHitAnimation);
            auto* enemy = scene.registry().tryGet<Enemy>(hit.thing);
            if (enemy != nullptr && --enemy->health <= 0) {
                defeat(hit.thing);
            }
        }
    }

    // Just below the bottom of the player's box.
    [[nodiscard]] glm::vec2 feet() const
    {
        return m_scene.registry().get<Transform>(m_player).position - glm::vec2{0.0F, 7.5F};
    }

    // Moves each platform along a smooth back-and-forth path. A kinematic body moves only by its
    // velocity, so the velocity is the one that reaches the next point of the path in one step.
    static void moveMovers(Scene& scene, float dt)
    {
        scene.registry().view<Mover, astra2d::RigidBody, Transform>().each(
            [dt](Mover& mover, astra2d::RigidBody& body, const Transform& transform) {
            mover.time += dt;
            const float phase =
                0.5F - (0.5F * std::cos(2.0F * glm::pi<float>() * mover.time / kMoverPeriod));
            body.velocity = (mover.origin + (mover.travel * phase) - transform.position) / dt;
        });
    }

    void moveWalkers(Scene& scene)
    {
        // Walkers go until a wall or the end of their floor, then turn around. Rays look ahead:
        // one forward at body height, just past the box, one down just inside its front edge.
        scene.registry()
            .view<Walker, astra2d::RigidBody, Transform, astra2d::SpriteRenderer,
                  astra2d::Collider>()
            .each([&](Entity entity, Walker& walker, astra2d::RigidBody& body,
                      const Transform& transform, astra2d::SpriteRenderer& sprite,
                      const astra2d::Collider& collider) {
            // From the bottom middle of its box (its art may stand off its position).
            const glm::vec2 p =
                transform.position + collider.offset - glm::vec2{0.0F, collider.halfExtents.y};
            const float d = walker.direction;
            const float half = collider.halfExtents.x;
            if (m_physics.isGrounded(entity)) {
                const bool wall =
                    m_physics
                        .rayCast(p + glm::vec2{0.0F, 5.0F}, {d * (half + 2.0F), 0.0F}, kWorldGroup)
                        .has_value();
                const bool floor =
                    m_physics
                        .rayCast(p + glm::vec2{d * (half - 1.0F), 4.0F}, {0.0F, -10.0F}, kGround)
                        .has_value();
                if (wall || !floor) {
                    walker.direction = -d;
                }
            }
            body.velocity.x = walker.direction * walker.speed;
            sprite.flipX = walker.direction < 0.0F; // the art faces right
            if (p.y < kFallLimit) {
                scene.destroyLater(entity);
            }
        });
    }

    void moveFlyers(Scene& scene, float dt)
    {
        // Flyers are kinematic: they go through nothing but turn at walls and at the end of their
        // range, and bob on a sine wave.
        constexpr float kBobSpeed = 3.0F; // radians per second
        scene.registry().view<Flyer, astra2d::RigidBody, Transform, astra2d::SpriteRenderer>().each(
            [&](Flyer& flyer, astra2d::RigidBody& body, const Transform& transform,
                astra2d::SpriteRenderer& sprite) {
            flyer.time += dt;
            const float offset = transform.position.x - flyer.home.x;
            const bool wall =
                m_physics.rayCast(transform.position, {flyer.direction * 9.0F, 0.0F}, kWorldGroup)
                    .has_value();
            if (wall || (std::abs(offset) > kFlyerRange && offset * flyer.direction > 0.0F)) {
                flyer.direction = -flyer.direction;
            }
            body.velocity = {flyer.direction * kFlyerSpeed,
                             kFlyerBob * kBobSpeed * std::cos(kBobSpeed * flyer.time)};
            sprite.flipX = flyer.direction < 0.0F; // the art faces right
        });
    }

    void checkDangers(float dt)
    {
        auto& registry = m_scene.registry();
        auto& player = registry.get<Player>(m_player);
        player.invulnerable = std::max(player.invulnerable - dt, 0.0F);
        if (m_reachedComputer && player.grounded) {
            readComputer();
            return;
        }
        // Plasma (the pack's lava) costs a life and goes back to the last checkpoint, like a fall:
        // a wide or deep pool has no edge to be thrown back onto. Not while standing: landing on
        // the rock beside a pool, a fast fall sinks below its surface for a step.
        if (m_hazardContacts > 0 && !player.grounded) {
            player.invulnerable = 0.0F; // also right after another hit
            hurt({0.0F, 0.0F});
            m_hazardContacts = 0; // left behind
            if (m_state == State::Playing) {
                respawn();
            }
        }
        // So do force fields, while they are on: thrown back away from the field.
        for (const Entity barrier : m_barrierContacts) {
            if (player.invulnerable <= 0.0F && registry.valid(barrier) &&
                registry.get<Barrier>(barrier).on) {
                const float side = registry.get<Transform>(m_player).position.x <
                                           registry.get<Transform>(barrier).position.x
                                       ? -1.0F
                                       : 1.0F;
                hurt({side * kKnockback.x, kKnockback.y});
            }
        }
        // A fall out of the level costs a heart and goes back to the last checkpoint.
        if (registry.get<Transform>(m_player).position.y < kFallLimit) {
            player.invulnerable = 0.0F; // also right after another hit
            hurt({0.0F, 0.0F});
            if (m_state == State::Playing) {
                respawn();
            }
        }
    }

    // Force fields: on for part of their period, then off, flickering faintly just before they
    // come back on; invisible while off.
    void switchBarriers(Scene& scene, float dt)
    {
        scene.registry().view<Barrier, astra2d::Animator, astra2d::SpriteRenderer>().each(
            [&](Barrier& barrier, astra2d::Animator& animator, astra2d::SpriteRenderer& sprite) {
            barrier.time = std::fmod(barrier.time + dt, kBarrierPeriod);
            barrier.on = barrier.time < kBarrierOnTime;
            const bool warning = barrier.time > kBarrierPeriod - kBarrierWarnTime;
            animator.player.play(barrier.on ? m_barrierAnimation : m_barrierWarningAnimation);
            sprite.visible = barrier.on || (warning && std::fmod(barrier.time, 0.2F) < 0.1F);
        });
    }

    // The explorer's animation for what he is doing.
    [[nodiscard]] const astra2d::SpriteAnimation& poseOf(const Player& player,
                                                         const astra2d::RigidBody& body) const
    {
        const bool shooting = player.shootPose > 0.0F;
        if (m_atComputer) {
            return m_idleAnimation; // reading the terminal
        }
        if (player.invulnerable > kInvulnerableTime - kHurtPoseTime) {
            return m_hurtAnimation;
        }
        if (player.climbing) {
            return body.velocity.y != 0.0F ? m_climbAnimation : m_hangAnimation;
        }
        if (!player.grounded) {
            if (shooting) {
                return m_airShootAnimation;
            }
            return body.velocity.y > 0.0F ? m_jumpAnimation : m_fallAnimation;
        }
        // Running relative to the platform stood on, not to the world.
        if (std::abs(body.velocity.x - player.carryX) > 8.0F) {
            return shooting ? m_runShootAnimation : m_runAnimation;
        }
        return shooting ? m_shootAnimation : m_idleAnimation;
    }

    void animatePlayer(Scene& scene)
    {
        scene.registry()
            .view<Player, astra2d::RigidBody, astra2d::Animator, astra2d::SpriteRenderer>()
            .each([&](const Player& player, const astra2d::RigidBody& body,
                      astra2d::Animator& animator, astra2d::SpriteRenderer& sprite) {
            animator.player.play(poseOf(player, body));
            sprite.flipX = player.facingLeft;
            // Blink while invulnerable; hidden once inside the pod.
            sprite.visible = (m_state != State::LevelClear || m_atComputer) &&
                             m_state != State::Victory && m_state != State::GameOver &&
                             (player.invulnerable <= 0.0F || std::fmod(m_time, 0.16F) < 0.08F);
        });
    }

    // --- Physics events -----------------------------------------------------------------------

    void connectPhysicsEvents()
    {
        m_connections.push_back(m_physics.onCollisionBegin().connect(
            [this](const astra2d::CollisionEvent& event) { onCollision(event); }));
        m_connections.push_back(m_physics.onTriggerEnter().connect(
            [this](const astra2d::TriggerContact& contact) { onTriggerEnter(contact); }));
        m_connections.push_back(
            m_physics.onTriggerExit().connect([this](const astra2d::TriggerContact& contact) {
            const auto& registry = m_scene.registry();
            // Only the player's exits: moving platforms (kinematic) pass through hazards too.
            if (contact.other != m_player || !registry.valid(contact.trigger)) {
                return;
            }
            if (registry.has<HazardTile>(contact.trigger)) {
                m_hazardContacts = std::max(m_hazardContacts - 1, 0);
            }
            std::erase(m_barrierContacts, contact.trigger);
            if (registry.has<Computer>(contact.trigger)) {
                m_reachedComputer = false; // jumped past it
            }
        }));
    }

    // The player touched an enemy: from above it is stomped (unless it is spiky), otherwise the
    // player is hurt.
    void onCollision(const astra2d::CollisionEvent& event)
    {
        auto& registry = m_scene.registry();
        if (m_state != State::Playing || (event.a != m_player && event.b != m_player)) {
            return;
        }
        const Entity other = event.other(m_player);
        const auto* enemy = registry.tryGet<Enemy>(other);
        if (enemy == nullptr) {
            return;
        }
        if (enemy->stompable && landsOn(other)) {
            stomp(other);
        } else if (registry.get<Player>(m_player).invulnerable <= 0.0F) {
            const float side = registry.get<Transform>(m_player).position.x <
                                       registry.get<Transform>(other).position.x
                                   ? -1.0F
                                   : 1.0F;
            hurt({side * kKnockback.x, kKnockback.y});
        }
    }

    void onTriggerEnter(const astra2d::TriggerContact& contact)
    {
        auto& registry = m_scene.registry();
        const Entity thing = contact.trigger;
        if (m_state != State::Playing || contact.other != m_player || !registry.valid(thing)) {
            return;
        }
        const glm::vec2 position = registry.get<Transform>(thing).position;
        if (registry.has<Coin>(thing)) {
            registry.remove<Coin>(thing); // counted once, even if the trigger fires again
            m_scene.destroyLater(thing);
            ++m_coins;
            m_coinPop = 1.0F;
            playSound(*m_sounds.coin, 0.45F);
            spawnEffect(position, m_sparkleAnimation);
        } else if (registry.has<HeartPickup>(thing)) {
            registry.remove<HeartPickup>(thing);
            m_scene.destroyLater(thing);
            m_hearts = std::min(m_hearts + 1, kMaxHearts);
            m_audio.play(*m_sounds.coin, {.volume = 0.5F, .pitch = 0.75F});
            spawnEffect(position, m_sparkleAnimation);
        } else if (registry.has<Barrier>(thing)) {
            m_barrierContacts.push_back(thing);
        } else if (registry.has<HazardTile>(thing)) {
            ++m_hazardContacts;
        } else if (auto* checkpoint = registry.tryGet<Checkpoint>(thing);
                   checkpoint != nullptr && !checkpoint->active) {
            checkpoint->active = true;
            registry.get<astra2d::Animator>(thing).player.play(m_checkpointOnAnimation);
            m_respawn = position;
            playSound(*m_sounds.checkpoint, 0.6F);
            spawnEffect(position + glm::vec2{0.0F, 6.0F}, m_sparkleAnimation);
        } else if (registry.has<Computer>(thing)) {
            m_reachedComputer = true; // read once the player stands (see checkDangers())
        } else if (registry.has<Goal>(thing)) {
            // The player boards the escape pod (and is hidden), which lifts off to the next zone.
            m_state = State::LevelClear;
            m_stateTime = kLevelClearTime;
            m_pod = thing;
            m_totalCoins += m_coins;
            m_totalTime += m_levelTime;
            m_audio.play(*m_sounds.win, {.volume = 0.6F});
            spawnEffect(position + glm::vec2{0.0F, 8.0F}, m_sparkleAnimation);
        }
    }

    // The player stops at the computer at the end of the level, which tells where to go next.
    void readComputer()
    {
        m_state = State::LevelClear;
        m_stateTime = 0.0F;
        m_atComputer = true;
        m_totalCoins += m_coins;
        m_totalTime += m_levelTime;
        playSound(*m_sounds.checkpoint, 0.6F);
    }

    // Moves the boarded pod @p time seconds into its lift-off (nothing before 0).
    // The pod @p time seconds after it started, in a frame of @p dt seconds.
    void liftOff(float time, float dt)
    {
        auto& registry = m_scene.registry();
        const auto* goal = registry.tryGet<Goal>(m_pod);
        if (goal == nullptr || time <= 0.0F) {
            return;
        }
        auto& exhaust = registry.get<astra2d::SpriteRenderer>(goal->exhaust);
        if (!exhaust.visible) { // the first frame of the lift-off
            exhaust.visible = true;
            spawnEffect(goal->base, m_dustAnimation);
            playSound(*m_sounds.stomp, 0.8F);
        }
        m_shake.addTrauma(time < 1.0F ? 0.03F : 0.0F);
        const glm::vec2 at = goal->base + glm::vec2{0.0F, 0.5F * kLiftOffAccel * time * time};
        registry.get<Transform>(m_pod).position = at; // the exhaust follows
        m_smoke.stream(at - glm::vec2{0.0F, kExhaustOffset + 14.0F}, 40.0F, dt); // the jet's end
    }

    // A stomp: in one of the last two steps the player's feet were at or above the enemy's top,
    // over it. Not the contact normal: a fast fall sinks several units into the enemy in the
    // step before the contact exists, and near its edge the normal then comes out sideways.
    [[nodiscard]] bool landsOn(Entity enemy) const
    {
        const auto& registry = m_scene.registry();
        const auto& collider = registry.get<astra2d::Collider>(enemy);
        const glm::vec2 enemyBottom = bottomCenter(enemy);
        const float top = enemyBottom.y + (2.0F * collider.halfExtents.y);
        const float reach =
            collider.halfExtents.x + registry.get<astra2d::Collider>(m_player).halfExtents.x;
        return std::ranges::any_of(registry.get<Player>(m_player).feetBefore, [&](glm::vec2 f) {
            return f.y >= top - 1.0F && std::abs(f.x - enemyBottom.x) < reach;
        });
    }

    // The middle of the bottom edge of an entity's collider.
    [[nodiscard]] glm::vec2 bottomCenter(Entity entity) const
    {
        const auto& registry = m_scene.registry();
        const auto& collider = registry.get<astra2d::Collider>(entity);
        return registry.get<Transform>(entity).position + collider.offset -
               glm::vec2{0.0F, collider.halfExtents.y};
    }

    // It bursts like the pack's enemies do: its explosion where it was.
    void defeat(Entity enemy)
    {
        auto& registry = m_scene.registry();
        registry.remove<Enemy>(enemy); // no second hit from the same contact
        spawnEffect(registry.get<Transform>(enemy).position, m_explosionAnimation);
        m_scene.destroyLater(enemy);
        playSound(*m_sounds.stomp, 0.7F);
        m_shake.addTrauma(0.25F);
    }

    void stomp(Entity enemy)
    {
        auto& registry = m_scene.registry();
        defeat(enemy);
        auto& player = registry.get<Player>(m_player);
        auto& body = registry.get<astra2d::RigidBody>(m_player);
        // Holding jump bounces as high as a jump.
        body.velocity.y =
            m_actions.isHeld("jump", input()) ? m_tuning.jumpSpeed : m_tuning.stompBounce;
        player.launched = true; // not cut short like a jump whose button was let go
        player.jump.reset();
    }

    void hurt(glm::vec2 knockback)
    {
        auto& registry = m_scene.registry();
        auto& player = registry.get<Player>(m_player);
        // Not after the level ended in this step (e.g. reaching the pod while on spikes):
        // its coins and time are already counted.
        if (player.invulnerable > 0.0F || m_state != State::Playing) {
            return;
        }
        --m_hearts;
        player.invulnerable = kInvulnerableTime;
        registry.get<astra2d::RigidBody>(m_player).velocity = knockback;
        player.launched = true; // the knockback's height is not cut like a jump's
        player.climbing = false;
        m_shake.addTrauma(0.6F);
        if (m_hearts <= 0) {
            m_state = State::GameOver;
            spawnEffect(registry.get<Transform>(m_player).position, m_bigExplosionAnimation);
            m_audio.play(*m_sounds.gameOver, {.volume = 0.7F});
        } else {
            playSound(*m_sounds.hurt, 0.6F);
        }
    }

    void respawn()
    {
        auto& registry = m_scene.registry();
        registry.get<Transform>(m_player).position = m_respawn;
        registry.get<astra2d::RigidBody>(m_player).velocity = glm::vec2{0.0F};
        registry.get<Player>(m_player).jump.reset();
        registry.get<Player>(m_player).feetBefore.fill(bottomCenter(m_player)); // not where it was
        m_scene.resetInterpolation(m_player); // a teleport, not a slide
        followPlayer(0.0F, true);
    }

    // --- Levels -------------------------------------------------------------------------------

    void startGame()
    {
        m_totalCoins = 0;
        m_totalTime = 0.0F;
        startLevel(m_firstLevel);
    }

    void nextLevel()
    {
        if (m_levelIndex + 1 < static_cast<int>(m_levels.size())) {
            startLevel(m_levelIndex + 1);
        } else {
            m_state = State::Victory;
            m_stateTime = 0.0F; // the ending's clock
        }
    }

    // Replaces the scene with level @p index and starts playing it.
    void startLevel(int index)
    {
        m_scene.clear(); // the physics system drops the bodies with their components
        m_levelIndex = index;
        m_level = m_levels[static_cast<std::size_t>(index)];
        m_state = State::Playing;
        m_hearts = kMaxHearts;
        m_coins = 0;
        m_levelTime = 0.0F;
        m_hazardContacts = 0;
        m_barrierContacts.clear();
        m_atComputer = false;
        m_reachedComputer = false;
        m_banner = kBannerTime;
        // Each zone has its own tiles, music and weather.
        m_tiles = tileSheet(currentLook());
        dressLevel();
        const astra2d::Sound& music = m_audio.sound(currentLook().music);
        if (&music != m_sounds.music) { // a restart keeps the music going
            m_audio.playMusic(music, 0.45F);
            m_sounds.music = &music;
        }
        m_weather.resize(static_cast<std::size_t>(currentLook().weather.count));
        std::uniform_real_distribution<float> unit(0.0F, 1.0F);
        for (glm::vec3& particle : m_weather) { // x, y in a view-sized box; z: a phase
            particle = {unit(m_random) * 640.0F, unit(m_random) * kViewHeight,
                        unit(m_random) * 6.28F};
        }
        window().input().clearFixedStepPresses(); // e.g. the Space that confirmed a menu
        m_shake.reset();
        m_smoke.clear();
        auto& registry = m_scene.registry();

        // The tile map as two static colliders: solid tiles, and one-way planks in their own
        // group so the player can drop through them.
        const Entity solid = m_scene.createEntity("solid");
        registry.emplace<astra2d::TilemapCollider>(
            solid, astra2d::TilemapCollider{.grid = m_level.solid, .category = kWorldGroup});
        const Entity planks = m_scene.createEntity("planks");
        registry.emplace<astra2d::TilemapCollider>(
            planks,
            astra2d::TilemapCollider{.grid = m_level.platforms, .category = kPlatformGroup});
        spawnHazards();
        for (const Thing& thing : m_level.things) {
            spawn(thing);
        }
        m_follow.setBounds({0.0F, 0.0F}, m_level.size());
        followPlayer(0.0F, true);
    }

    // The tiles the level is drawn with; the plasma once per frame of its flow.
    void dressLevel()
    {
        m_dressing = dress(m_level, currentLook().style);
        for (std::size_t i = 0; i < m_plasma.size(); ++i) {
            m_plasma[i] = m_dressing.plasma;
            for (int& frame : m_plasma[i].frames) {
                frame = frame == tile::kNone ? frame : frame + static_cast<int>(i);
            }
        }
    }

    void spawnPlayer(glm::vec2 position)
    {
        m_player = m_scene.createEntity("player", position);
        m_respawn = position;
        auto& registry = m_scene.registry();
        registry.emplace<Player>(m_player);
        registry.emplace<astra2d::SpriteRenderer>(
            m_player, astra2d::SpriteRenderer{.size = kBigSize, .layer = 3});
        registry.emplace<astra2d::Animator>(m_player, astra2d::Animator{.sheet = &m_big})
            .player.play(m_idleAnimation);
        // A box around the explorer's body (12x26 of the 64x64 frame, from the boots to the
        // visor; the helmet's top may graze a ceiling), its bottom 8 below the position like the
        // tile it starts on. Without friction so it slides along walls; the controller sets its
        // velocity directly.
        registry.emplace<astra2d::RigidBody>(
            m_player, astra2d::RigidBody{.fixedRotation = true, .allowSleep = false});
        registry.emplace<astra2d::Collider>(m_player,
                                            astra2d::Collider{.halfExtents = {6.0F, 13.0F},
                                                              .offset = {0.0F, 5.0F},
                                                              .friction = 0.0F,
                                                              .category = kPlayerGroup,
                                                              .mask = kPlayerMask});
        registry.emplace<astra2d::Interpolated>(m_player);
    }

    void spawn(const Thing& thing)
    {
        auto& registry = m_scene.registry();
        const glm::vec2 at = thing.position;
        switch (thing.kind) {
        case ThingKind::Player: {
            const auto ground = m_levelIndex == m_firstLevel && m_startColumn >= 0
                                    ? m_level.groundAt(m_startColumn)
                                    : std::nullopt;
            spawnPlayer(ground.value_or(at));
            break;
        }
        case ThingKind::Coin:
            registry.emplace<Coin>(spawnAnimated("coin", at, m_spinAnimation, 1, &m_tiles));
            break;
        case ThingKind::Heart: {
            const Entity cell = spawnAnimated("energy cell", at, m_lifeAnimation, 1);
            registry.emplace<HeartPickup>(cell);
            registry.get<astra2d::Collider>(cell) = trigger({7.0F, 10.0F}, {0.0F, 2.0F});
            break;
        }
        case ThingKind::Crawler: {
            const EnemyKind& kind = kEnemies[zoneIndex()].crawler;
            spawnWalker(spawnAnimated("crawler", at + glm::vec2{0.0F, kind.lift},
                                      enemyAnimations().crawl, 2),
                        kCrawlerSpeed, kind, true);
            break;
        }
        case ThingKind::Spiker: {
            const EnemyKind& kind = kEnemies[zoneIndex()].spiker;
            spawnWalker(spawnAnimated("spiker", at + glm::vec2{0.0F, kind.lift},
                                      enemyAnimations().spike, 2),
                        kSpikerSpeed, kind, false);
            break;
        }
        case ThingKind::Flyer:
            spawnFlyer(at);
            break;
        case ThingKind::Barrier: {
            // Its tile and the one above, out of step with the fields beside it.
            const Entity barrier = spawnAnimated("force field", at, m_barrierAnimation, 1);
            registry.emplace<Barrier>(
                barrier, Barrier{.time = std::fmod(at.x * kBarrierStagger, kBarrierPeriod)});
            registry.get<astra2d::Collider>(barrier) =
                trigger({3.0F, 15.0F}, {0.0F, 7.0F}, kHazardGroup);
            break;
        }
        case ThingKind::Platform:
            spawnMover(at, kPlatformTravel);
            break;
        case ThingKind::Lift:
            spawnMover(at, kLiftTravel);
            break;
        case ThingKind::Checkpoint: {
            const Entity checkpoint = spawnAnimated("checkpoint", at, m_checkpointAnimation, 1);
            registry.emplace<Checkpoint>(checkpoint);
            registry.get<astra2d::Collider>(checkpoint) = trigger({9.0F, 9.0F}, {0.0F, 1.0F});
            break;
        }
        case ThingKind::Goal: {
            if (!m_level.message.empty()) { // a computer that points the way
                const Entity computer = spawnAnimated("computer", at, m_computerAnimation, 1);
                registry.emplace<Computer>(computer);
                registry.get<astra2d::Collider>(computer) = trigger({14.0F, 18.0F}, {0.0F, 10.0F});
                break;
            }
            const Entity goal = spawnAnimated("pod", at, m_podAnimation, 1);
            // A child, positioned relative to the pod: it follows it up.
            const Entity exhaust =
                spawnAnimated("exhaust", {0.0F, -kExhaustOffset}, m_exhaustAnimation, 1);
            registry.remove<astra2d::Collider>(exhaust);
            m_scene.setParent(exhaust, goal);
            registry.get<astra2d::SpriteRenderer>(exhaust).visible = false;
            registry.emplace<Goal>(goal, Goal{.base = at, .exhaust = exhaust});
            registry.get<astra2d::Collider>(goal) = trigger({12.0F, 18.0F}, {0.0F, 10.0F});
            break;
        }
        }
    }

    // An entity with a sprite playing @p animation from @p sheet (astronaut.png unless given) and,
    // for orbs, a trigger of their size (changed or replaced by the caller where needed).
    Entity spawnAnimated(std::string_view name, glm::vec2 position,
                         const astra2d::SpriteAnimation& animation, int layer,
                         const astra2d::SpriteSheet* sheet = nullptr)
    {
        const Entity entity = m_scene.createEntity(name, position);
        auto& registry = m_scene.registry();
        const bool tile = sheet == &m_tiles;
        registry.emplace<astra2d::SpriteRenderer>(
            entity, astra2d::SpriteRenderer{.size = tile ? kSpriteSize : kBigSize, .layer = layer});
        registry
            .emplace<astra2d::Animator>(
                entity, astra2d::Animator{.sheet = sheet != nullptr ? sheet : &m_big})
            .player.play(animation);
        registry.emplace<astra2d::Collider>(entity, trigger({6.0F, 6.0F}));
        return entity;
    }

    void spawnWalker(Entity entity, float speed, const EnemyKind& kind, bool stompable)
    {
        auto& registry = m_scene.registry();
        registry.emplace<Enemy>(
            entity, Enemy{.stompable = stompable, .health = stompable ? 1 : kSpikerHealth});
        registry.emplace<Walker>(entity, Walker{.speed = speed});
        registry.emplace<astra2d::RigidBody>(
            entity, astra2d::RigidBody{.fixedRotation = true, .allowSleep = false});
        // Feet at the bottom of the tile (the entity is kind.lift higher). Enemies pass through
        // each other, so two never get stuck turning back and forth.
        registry.get<astra2d::Collider>(entity) =
            astra2d::Collider{.halfExtents = kind.halfExtents,
                              .offset = {0.0F, kind.halfExtents.y - 8.0F - kind.lift},
                              .friction = 0.0F,
                              .category = kEnemyGroup,
                              .mask = astra2d::collisionGroups(kGround, kPlayerGroup)};
        registry.emplace<astra2d::Interpolated>(entity);
    }

    void spawnFlyer(glm::vec2 position)
    {
        const Entity entity = spawnAnimated("flyer", position, enemyAnimations().fly, 2);
        auto& registry = m_scene.registry();
        registry.emplace<Enemy>(entity);
        registry.emplace<Flyer>(entity, Flyer{.home = position});
        registry.emplace<astra2d::RigidBody>(
            entity, astra2d::RigidBody{.type = astra2d::BodyType::Kinematic, .allowSleep = false});
        registry.get<astra2d::Collider>(entity) =
            astra2d::Collider{.halfExtents = kEnemies[zoneIndex()].flyer.halfExtents,
                              .category = kEnemyGroup,
                              .mask = kPlayerGroup};
        registry.emplace<astra2d::Interpolated>(entity);
    }

    // A hover drone: a kinematic one-way platform, a tile wide, in the planks' group (so the player
    // can drop through it too).
    void spawnMover(glm::vec2 position, glm::vec2 travel)
    {
        position.y += kDroneRise;
        const Entity entity = m_scene.createEntity("drone", position);
        auto& registry = m_scene.registry();
        registry.emplace<Mover>(entity, Mover{.origin = position, .travel = travel});
        registry.emplace<astra2d::RigidBody>(
            entity, astra2d::RigidBody{.type = astra2d::BodyType::Kinematic, .allowSleep = false});
        // Its flat top is the top 7 rows of the tile.
        registry.emplace<astra2d::Collider>(entity, astra2d::Collider{.halfExtents = {8.0F, 3.5F},
                                                                      .offset = {0.0F, 4.5F},
                                                                      .friction = 0.0F,
                                                                      .oneWay = true,
                                                                      .category = kPlatformGroup,
                                                                      .mask = kPlayerGroup});
        registry.emplace<astra2d::Interpolated>(entity);
        registry.emplace<astra2d::SpriteRenderer>(
            entity, astra2d::SpriteRenderer{.sprite = m_big.frame(kDrone), .size = kBigSize});
    }

    // Drawn as tiles, so only the triggers are entities.
    void spawnHazards()
    {
        const auto spawnTrigger = [this](std::string_view name, glm::vec2 at,
                                         const astra2d::Collider& collider) {
            const Entity entity = m_scene.createEntity(name, at);
            m_scene.registry().emplace<HazardTile>(entity);
            m_scene.registry().emplace<astra2d::Collider>(entity, collider);
        };
        for (const PlasmaPool& pool : plasmaPools(m_level)) {
            spawnTrigger("plasma", pool.center, trigger(pool.halfExtents, {}, kHazardGroup));
        }
        for (const Hazard& hazard : m_level.hazards) {
            if (hazard.frame == tile::kSpikes) { // they hurt in their lower half
                spawnTrigger("spikes", m_level.cellCenter(hazard.x, hazard.y),
                             trigger({6.5F, 3.0F}, {0.0F, -5.0F}, kHazardGroup));
            }
        }
    }

    // A one-shot animation (sparkle, dust) that the Scene removes when it ends.
    void spawnEffect(glm::vec2 position, const astra2d::SpriteAnimation& animation)
    {
        const Entity effect = m_scene.createEntity({}, position);
        auto& registry = m_scene.registry();
        registry.emplace<astra2d::SpriteRenderer>(
            effect, astra2d::SpriteRenderer{.size = kBigSize, .layer = 4});
        registry
            .emplace<astra2d::Animator>(
                effect, astra2d::Animator{.sheet = &m_big, .destroyWhenFinished = true})
            .player.play(animation);
    }

    // A static trigger box that only the player sets off.
    static astra2d::Collider trigger(glm::vec2 halfExtents, glm::vec2 offset = {},
                                     std::uint16_t category = kPickupGroup)
    {
        return {.halfExtents = halfExtents,
                .offset = offset,
                .isTrigger = true,
                .category = category,
                .mask = kPlayerGroup};
    }

    void playSound(const astra2d::Sound& sound, float volume)
    {
        // A slightly different pitch every time keeps repeated sounds from getting tiring.
        m_audio.play(sound, {.volume = volume, .pitchVariation = 0.06F});
    }

    // --- Camera and drawing -------------------------------------------------------------------

    // How far between the last two steps things are drawn. Frozen while the world is not
    // stepped (paused, game over, level clear): the application's alpha keeps running, which
    // would draw every moving thing at a different in-between position each frame.
    [[nodiscard]] float drawAlpha()
    {
        if (m_state == State::Playing) {
            m_frozenAlpha = interpolationAlpha();
        }
        return m_frozenAlpha;
    }

    // Moves the camera towards the player (at once if @p snap), a little ahead in the direction
    // they face; m_follow keeps it inside the level.
    void followPlayer(float dt, bool snap)
    {
        const auto& registry = m_scene.registry();
        if (!registry.valid(m_player)) {
            return;
        }
        const glm::vec2 player = m_scene.worldTransform(m_player, drawAlpha()).position;
        const bool left = registry.get<Player>(m_player).facingLeft;
        const glm::vec2 target = player + glm::vec2{left ? -kLookAhead : kLookAhead, 16.0F};
        if (snap) {
            m_follow.snap(target, m_camera);
        } else {
            m_follow.update(target, dt, m_camera);
        }
    }

    // The sky as horizontal bands from skyTop to skyBottom, in screen space (a stepped gradient
    // that suits the pixel art); the cave wall is drawn over it (Look::layers).
    void drawSky(const Look& look)
    {
        ASTRA_PROFILE_SCOPE("draw sky");
        constexpr int kBands = 24;
        const glm::vec2 screen(framebufferSize());
        const float band = std::ceil(screen.y / kBands);
        m_renderer.begin(
            astra2d::OrthographicCamera::screenSpace(framebufferSize().x, framebufferSize().y));
        for (int i = 0; i < kBands; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kBands - 1);
            const float top = screen.y - (band * static_cast<float>(i));
            m_renderer.drawQuad({screen.x * 0.5F, top - (band * 0.5F)}, {screen.x, band},
                                glm::mix(look.skyTop, look.skyBottom, t));
        }
        m_renderer.end();
    }

    // An endless strip of a tiling texture that scrolls slower than the world (parallax), filled
    // below with its fill colour; or, for a layer that fills the view, the texture everywhere.
    void drawBackgroundLayer(const Layer& layer)
    {
        if (layer.texture.empty()) {
            return; // an unused slot
        }
        const astra2d::Texture2D& texture = m_assets.texture(layer.texture, kRepeat);
        const astra2d::OrthographicCamera camera = m_camera.withParallax(layer.parallax);
        const glm::vec2 min = camera.visibleMin();
        const glm::vec2 max = camera.visibleMax();
        const glm::vec2 tile(texture.size());
        const float width = max.x - min.x;
        const float centerX = (min.x + max.x) * 0.5F;
        m_renderer.begin(camera);
        if (layer.fillsView) {
            m_renderer.drawTiled((min + max) * 0.5F, max - min, texture, tile, layer.tint);
        } else {
            // Half a texel short at the top: the texture repeats vertically too, and its top edge
            // could otherwise sample the opposite (bottom) row, a dark line across the sky.
            const float bottom = layer.y - (tile.y * 0.5F);
            const float height = tile.y - 0.5F;
            m_renderer.drawTiled({centerX, bottom + (height * 0.5F)}, {width, height}, texture,
                                 tile, layer.tint, {0.0F, bottom});
            if (layer.fill.a > 0.0F && bottom > min.y) {
                m_renderer.drawQuad({centerX, (bottom + min.y) * 0.5F}, {width, bottom - min.y},
                                    layer.fill);
            }
        }
        m_renderer.end();
    }

    [[nodiscard]] astra2d::SpriteSheet tileSheet(const Look& look)
    {
        return {m_assets.texture(look.tiles),
                {examples::kSpriteFrame, examples::kSpriteFrame},
                {examples::kSpriteMargin, examples::kSpriteMargin},
                {examples::kSpriteSpacing, examples::kSpriteSpacing}};
    }

    [[nodiscard]] int zoneIndex() const { return m_levelIndex % static_cast<int>(kLooks.size()); }

    [[nodiscard]] const Look& currentLook() const
    {
        return kLooks[static_cast<std::size_t>(zoneIndex())];
    }

    [[nodiscard]] const EnemyAnimations& enemyAnimations() const
    {
        return m_enemyAnimations[static_cast<std::size_t>(zoneIndex())];
    }

    void driftWeather(float dt)
    {
        const Weather& weather = currentLook().weather;
        for (glm::vec3& particle : m_weather) {
            particle.x +=
                (weather.velocity.x + (weather.sway * std::sin((m_time * 1.3F) + particle.z))) * dt;
            particle.y += weather.velocity.y * dt;
        }
    }

    // The weather particles, wrapped into the camera's view so they fill it wherever it goes.
    void drawWeather(const Weather& weather)
    {
        const glm::vec2 min = m_camera.visibleMin();
        const glm::vec2 size = m_camera.visibleSize();
        const auto wrap = [](float value, float range) {
            const float r = std::fmod(value, range);
            return r < 0.0F ? r + range : r;
        };
        for (const glm::vec3& particle : m_weather) {
            glm::vec4 color = weather.color;
            if (weather.flicker) {
                color.a *= 0.55F + (0.45F * std::sin((m_time * 4.0F) + (particle.z * 3.0F)));
            }
            const glm::vec2 at =
                min + glm::vec2{wrap(particle.x - min.x, size.x), wrap(particle.y - min.y, size.y)};
            m_renderer.drawQuad(at, glm::vec2{weather.size}, color);
        }
    }

    // --- HUD, in screen pixels ----------------------------------------------------------------

    void drawText(std::string_view text, glm::vec2 topLeft, float size, glm::vec4 color)
    {
        const float shadow = std::max(1.0F, size / 8.0F);
        m_renderer.drawText(m_font, text, topLeft,
                            {.size = size,
                             .color = color,
                             .shadowOffset = {shadow, -shadow},
                             .shadowColor = faded(kShadow, color.a)});
    }

    // Centred text, made smaller (in whole steps of the 8 pixel font, so it stays crisp) if it
    // does not fit the window's width.
    void drawCentered(std::string_view text, float y, float size, glm::vec4 color,
                      bool shadow = true)
    {
        const float width = static_cast<float>(framebufferSize().x);
        const float fits = 0.94F * width / m_font.atlas().measure(text, 1.0F).x;
        size = std::max(8.0F, std::min(size, std::floor(fits / 8.0F) * 8.0F));
        const float offset = shadow ? std::max(1.0F, size / 8.0F) : 0.0F;
        m_renderer.drawText(m_font, text, {std::round(width * 0.5F), y},
                            {.size = size,
                             .color = color,
                             .anchor = {0.5F, 1.0F},
                             .shadowOffset = {offset, -offset},
                             .shadowColor = faded(kShadow, color.a)});
    }

    [[nodiscard]] float textWidth(std::string_view text, float s) const
    {
        return m_font.atlas().measure(text, 8.0F * s).x;
    }

    void drawHud()
    {
        ASTRA_PROFILE_SCOPE("draw HUD");
        const glm::vec2 screen(framebufferSize());
        const float s = hudScale(screen);
        const float text = 8.0F * s;
        m_renderer.begin(
            astra2d::OrthographicCamera::screenSpace(framebufferSize().x, framebufferSize().y));
        if (m_state != State::Title && m_state != State::Victory) {
            drawStatusBar(screen, statusBarScale(screen));
        }
        const float middle = screen.y * 0.5F;
        const float pulse = 0.75F + (0.25F * std::sin(m_time * 4.0F)); // for "press ..." prompts
        switch (m_state) {
        case State::Title:
            drawTitle(screen, middle, s, pulse);
            break;
        case State::Playing:
            if (m_banner > 0.0F) {
                drawBanner(screen, statusBarScale(screen), std::min(m_banner, 1.0F));
            }
            break;
        case State::Paused:
            dim(screen, 0.4F);
            panel(screen, 120.0F * s, middle - (34.0F * s), middle + (28.0F * s), s);
            drawCentered("PAUSED", middle + (16.0F * s), 16.0F * s, kWhite);
            drawKeyRow(kResumeRow, middle - (16.0F * s), s, faded(kWhite, pulse));
            break;
        case State::LevelClear: {
            if (m_atComputer) {
                drawComputerMessage(screen, middle, s);
                break;
            }
            if (kLevelClearTime - m_stateTime < kLiftOffPanelTime) {
                break; // watching the pod go
            }
            // The next zone; after the last level, open space.
            const int next = m_levelIndex + 1;
            const std::string_view nextName =
                std::cmp_less(next, m_levels.size())
                    ? std::string_view(m_levels[static_cast<std::size_t>(next)].name)
                    : "open space";
            panel(screen, 120.0F * s, middle - (30.0F * s), middle + (26.0F * s), s);
            drawCentered("LIFT OFF!", middle + (14.0F * s), 16.0F * s, kGold);
            drawCentered(std::format("next stop: {}", nextName), middle - (6.0F * s), text, kWhite);
            drawCentered(std::format("orbs {}/{}", m_coins, m_level.count(ThingKind::Coin)),
                         middle - (20.0F * s), text, kGold);
            break;
        }
        case State::GameOver:
            dim(screen, 0.45F);
            panel(screen, 140.0F * s, middle - (34.0F * s), middle + (34.0F * s), s);
            drawCentered("GAME OVER", middle + (22.0F * s), 24.0F * s, kRed);
            drawKeyRow(kRetryRow, middle - (18.0F * s), s, faded(kWhite, pulse));
            break;
        case State::Victory: {
            int allCoins = 0;
            for (const Level& level : m_levels) {
                allCoins += level.count(ThingKind::Coin);
            }
            const float e = endingScale(screen); // as the pod below the panel
            const float top = screen.y;
            panel(screen, 160.0F * e, top - (94.0F * e), top - (10.0F * e), e);
            drawCentered("YOU ESCAPED!", top - (22.0F * e), 16.0F * e, kGold);
            drawCentered("the escape pod is on its way home", top - (46.0F * e), 8.0F * e, kMuted);
            drawCentered(std::format("orbs {}/{}   time {}:{:02}", m_totalCoins, allCoins,
                                     static_cast<int>(m_totalTime) / 60,
                                     static_cast<int>(m_totalTime) % 60),
                         top - (60.0F * e), 8.0F * e, kWhite);
            drawKeyRow(kAgainRow, top - (80.0F * e), e, faded(kWhite, pulse));
            break;
        }
        }
        m_renderer.end();
    }

    // The lines of the level's message: what the hacked terminal prints, split at '|'.
    [[nodiscard]] std::vector<std::string_view> messageLines() const
    {
        std::vector<std::string_view> lines;
        for (const auto line : std::views::split(std::string_view(m_level.message), '|')) {
            lines.emplace_back(line.begin(), line.end());
        }
        return lines;
    }

    [[nodiscard]] std::size_t messageLength() const
    {
        std::size_t length = 0;
        for (const std::string_view line : messageLines()) {
            length += line.size();
        }
        return length;
    }

    [[nodiscard]] std::size_t typedCharacters() const
    {
        return static_cast<std::size_t>(std::max(m_stateTime, 0.0F) * kTypingSpeed);
    }

    // Text of the hacked terminal, green; or dark on a green bar if @p inverse.
    void drawTerminalText(std::string_view text, glm::vec2 topLeft, float s, bool inverse = false)
    {
        const float size = 16.0F * s;
        if (inverse) {
            const glm::vec2 box{m_terminalFont.atlas().measure(text, size).x + (4.0F * s),
                                12.0F * s};
            m_renderer.drawQuad(topLeft + glm::vec2{(box.x * 0.5F) - (2.0F * s), -8.0F * s}, box,
                                kPhosphor);
        }
        m_renderer.drawText(m_terminalFont, text, topLeft,
                            {.size = size, .color = inverse ? kTube : kPhosphor});
    }

    // The terminal's blinking block, after @p text at @p topLeft.
    void drawCursor(std::string_view text, glm::vec2 topLeft, float s)
    {
        if (std::fmod(m_time, 0.6F) < 0.35F) {
            const float x = m_terminalFont.atlas().measure(text, 16.0F * s).x;
            m_renderer.drawQuad(topLeft + glm::vec2{x + (4.0F * s), -8.0F * s},
                                {6.0F * s, 10.0F * s}, kPhosphor);
        }
    }

    // The screen of an old computer from @p min to @p max: dark glass in a green frame with the
    // program's name in a bar at its top.
    void drawTube(glm::vec2 min, glm::vec2 max, float s)
    {
        const glm::vec2 center = (min + max) * 0.5F;
        const glm::vec2 size = max - min;
        m_renderer.drawQuad(center, size + (8.0F * s), {0.0F, 0.0F, 0.0F, 1.0F});
        m_renderer.drawQuad(center, size, kPhosphor);
        m_renderer.drawQuad(center, size - (2.0F * s), kTube);
        m_renderer.drawQuad({center.x, max.y - (8.0F * s)}, {size.x, 16.0F * s}, kPhosphor);
        m_renderer.drawText(m_terminalFont, "ANCIENT OS V1.07", {min.x + (8.0F * s), max.y},
                            {.size = 16.0F * s, .color = kTube});
        m_renderer.drawText(m_terminalFont, "REMOTE LINK", {max.x - (8.0F * s), max.y},
                            {.size = 16.0F * s, .color = kTube, .anchor = {1.0F, 1.0F}});
    }

    // Over it: the tube's dark lines and a brighter band rolling down.
    void drawScanlines(glm::vec2 min, glm::vec2 max, float s)
    {
        const float x = (min.x + max.x) * 0.5F;
        const float width = max.x - min.x;
        const int count = static_cast<int>((max.y - min.y) / (2.0F * s));
        for (int i = 0; i < count; ++i) {
            const float y = min.y + ((static_cast<float>(i) + 0.25F) * 2.0F * s);
            m_renderer.drawQuad({x, y}, {width, s}, {0.0F, 0.0F, 0.0F, 0.28F});
        }
        constexpr float kRollTime = 5.0F; // seconds from top to bottom
        const float band = 24.0F * s;
        const float roll = std::fmod(m_time, kRollTime) / kRollTime;
        m_renderer.drawQuad({x, max.y - (band * 0.5F) - (roll * (max.y - min.y - band))},
                            {width, band}, faded(kPhosphor, 0.05F));
    }

    // The computer at the end of the level, hacked: its screen types out the program's lines (the
    // level's message), a block cursor after the last character; then where it leads, the orbs
    // found and the prompt.
    void drawComputerMessage(glm::vec2 screen, float middle, float s)
    {
        const std::vector<std::string_view> lines = messageLines();
        const float lineHeight = 13.0F * s;
        const float halfWidth = std::round(std::min(130.0F * s, (screen.x * 0.5F) - (8.0F * s)));
        const float height = (68.0F * s) + (lineHeight * static_cast<float>(lines.size()));
        const glm::vec2 max{std::round(screen.x * 0.5F) + halfWidth,
                            std::round(middle + (height * 0.5F))};
        const glm::vec2 min = max - glm::vec2{2.0F * halfWidth, height};
        drawTube(min, max, s);
        glm::vec2 at{min.x + (12.0F * s), max.y - (22.0F * s)};
        std::size_t typed = typedCharacters();
        const bool done = typed >= messageLength();
        for (const std::string_view line : lines) {
            const std::string_view shown = line.substr(0, typed);
            drawTerminalText(shown, at, s);
            if (shown.size() < line.size()) {
                drawCursor(shown, at, s);
                break; // the rest is not typed yet
            }
            typed -= shown.size();
            at.y -= lineHeight;
        }
        const int next = m_levelIndex + 1;
        if (done && std::cmp_less(next, m_levels.size())) {
            at.y -= 5.0F * s;
            std::string name = m_levels[static_cast<std::size_t>(next)].name;
            std::ranges::transform(name, name.begin(), [](unsigned char c) {
                return static_cast<char>(std::toupper(c));
            });
            drawTerminalText(std::format("NEXT: {}   ORBS: {}/{}", name, m_coins,
                                         m_level.count(ThingKind::Coin)),
                             at, s);
            at.y -= 16.0F * s;
            constexpr std::string_view kPrompt = "PRESS ENTER TO CONTINUE";
            drawTerminalText(kPrompt, at, s, true);
            drawCursor(kPrompt, at + glm::vec2{4.0F * s, 0.0F}, s);
        }
        drawScanlines(min, max, s);
    }

    // The title screen over the frozen first level: a panel with the title between the astronaut
    // and the escape pod, the story, the controls as keycaps and the prompt.
    void drawTitle(glm::vec2 screen, float middle, float s, float pulse)
    {
        dim(screen, 0.4F);
        panel(screen, 200.0F * s, middle - (94.0F * s), middle + (64.0F * s), s);
        drawTitleArt(screen, middle + (16.0F * s), s);
        // Two-tone lettering: a darker copy a little lower gives the title some depth.
        drawCentered("ASTRA RUN", middle + (49.0F * s), 32.0F * s, kOrange);
        drawCentered("ASTRA RUN", middle + (52.0F * s), 32.0F * s, kGold, false);
        drawCentered("stranded on an alien planet, one way home", middle + (6.0F * s), 8.0F * s,
                     kMuted);
        m_renderer.drawQuad({std::round(screen.x * 0.5F), middle - (8.0F * s)},
                            {std::min(240.0F * s, screen.x - (24.0F * s)), s},
                            faded(kPanelEdge, 0.5F));
        drawKeyRow(kMoveRow, middle - (22.0F * s), s, kMuted);
        drawKeyRow(kClimbRow, middle - (39.0F * s), s, kMuted);
        drawKeyRow(kMenuRow, middle - (56.0F * s), s, kMuted);
        drawKeyRow(kStartRow, middle - (78.0F * s), s, faded(kGold, pulse));
    }

    // The level's name and hint on a panel below the status bar (at its scale @p s), fading out
    // with @p alpha.
    void drawBanner(glm::vec2 screen, float s, float alpha)
    {
        const float top = screen.y - (34.0F * s); // the status bar is 28 high, with its margin
        const float halfWidth =
            (std::max(textWidth(m_level.name, s) * 2.0F, textWidth(m_level.hint, s)) * 0.5F) +
            (14.0F * s);
        panel(screen, halfWidth, top - (50.0F * s), top, s, alpha);
        drawCentered(m_level.name, top - (10.0F * s), 16.0F * s, faded(kGold, alpha));
        drawCentered(m_level.hint, top - (34.0F * s), 8.0F * s, faded(kWhite, alpha));
    }

    // Small panels along the top: hearts and coins on the left, the time on the right and the
    // level in the middle if there is room. @p s is the HUD's pixel scale.
    void drawStatusBar(glm::vec2 screen, float s)
    {
        const float margin = 6.0F * s;
        const float height = 22.0F * s;
        const float top = screen.y - margin;
        const float row = top - (height * 0.5F); // centre line of the panels
        const float textTop = row + (4.0F * s);
        const float text = 8.0F * s;

        // Left: the hearts (the last one beats), then the coins (the icon pops on a pickup).
        const std::string coins = std::format("{}/{}", m_coins, m_level.count(ThingKind::Coin));
        const float coinX = margin + ((8.0F + (17.0F * kMaxHearts) + 8.0F) * s);
        const float leftEnd = coinX + (11.0F * s) + textWidth(coins, s) + (8.0F * s);
        pixelPanel({margin, top - height}, {leftEnd, top}, s);
        for (int i = 0; i < kMaxHearts; ++i) {
            const bool full = i < m_hearts;
            const float beat =
                full && m_hearts == 1 ? std::max(0.0F, std::sin(m_time * 8.0F)) : 0.0F;
            m_renderer.drawSprite({margin + ((16.0F + (17.0F * static_cast<float>(i))) * s), row},
                                  kBigSize * std::round(16.0F + (3.0F * beat)) / 16.0F * s,
                                  m_big.frame(full ? kLifeFull : kLifeEmpty));
        }
        m_renderer.drawSprite({coinX, row}, glm::vec2{std::round(16.0F + (5.0F * m_coinPop)) * s},
                              m_tiles.frame(kCoinIcon));
        drawText(coins, {coinX + (11.0F * s), textTop}, text, kGold);

        // Right: the time, with a muted label (and a note while the sound is off).
        const std::string time = std::format("{}:{:02}", static_cast<int>(m_levelTime) / 60,
                                             static_cast<int>(m_levelTime) % 60);
        const std::string_view label = m_audio.muted() ? "MUTED  TIME " : "TIME ";
        const float rightWidth = textWidth(label, s) + textWidth(time, s) + (16.0F * s);
        const float rightStart = screen.x - margin - rightWidth;
        pixelPanel({rightStart, top - height}, {screen.x - margin, top}, s);
        drawText(label, {rightStart + (8.0F * s), textTop}, text, kMuted);
        drawText(time, {rightStart + (8.0F * s) + textWidth(label, s), textTop}, text, kWhite);

        // Middle: the level's number and name, or only the number, or nothing if neither fits.
        const std::string number = std::format("{} ", m_levelIndex + 1);
        const float free = rightStart - leftEnd - (16.0F * s);
        std::string_view name = m_level.name;
        float width = textWidth(number, s) + textWidth(name, s) + (16.0F * s);
        if (width > free) {
            name = {};
            width = textWidth(number, s) + (14.0F * s);
        }
        if (width > free) {
            return;
        }
        // Centred on the screen, or as close to it as the side panels allow.
        const float left = std::round(std::clamp((screen.x - width) * 0.5F, leftEnd + (8.0F * s),
                                                 rightStart - (8.0F * s) - width));
        pixelPanel({left, top - height}, {left + width, top}, s);
        drawText(number, {left + (8.0F * s), textTop}, text, kGold);
        drawText(name, {left + (8.0F * s) + textWidth(number, s), textTop}, text, kWhite);
    }

    // A row of the controls (see KeySegment), centred on @p y.
    template <std::size_t N>
    void drawKeyRow(const std::array<KeySegment, N>& row, float y, float s, glm::vec4 color)
    {
        constexpr float kGap = 5.0F;
        constexpr float kSeparator = 10.0F;
        const auto widthOf = [&](const KeySegment& segment) {
            if (segment.text.empty()) {
                return kSeparator * s;
            }
            const float width = textWidth(segment.text, s);
            return segment.key ? std::max(width + (8.0F * s), 13.0F * s) : width;
        };
        float total = 0.0F;
        for (const KeySegment& segment : row) {
            total += widthOf(segment) + (kGap * s);
        }
        float x = std::round((static_cast<float>(framebufferSize().x) - total + (kGap * s)) * 0.5F);
        for (const KeySegment& segment : row) {
            const float width = widthOf(segment);
            if (segment.key) {
                drawKeycap(segment.text, {x, y}, width, s, color.a);
            } else if (!segment.text.empty()) {
                drawText(segment.text, {x, y + (4.0F * s)}, 8.0F * s, color);
            }
            x += width + (kGap * s);
        }
    }

    // A key of the keyboard: a raised cap with a darker front edge, @p width wide, whose left
    // edge is at left.x and centre line at left.y.
    void drawKeycap(std::string_view key, glm::vec2 left, float width, float s, float alpha)
    {
        const float height = 13.0F * s;
        const glm::vec2 min{left.x, std::round(left.y - (height * 0.5F))};
        const glm::vec2 max{left.x + width, min.y + height};
        pixelPanel(min, max, s, alpha, kKeyFill);
        m_renderer.drawQuad({(min.x + max.x) * 0.5F, min.y + (1.5F * s)}, {width - (2.0F * s), s},
                            faded(kKeyFront, alpha));
        m_renderer.drawText(
            m_font, key, {(min.x + max.x) * 0.5F, max.y - (2.0F * s)},
            {.size = 8.0F * s, .color = faded(kWhite, alpha), .anchor = {0.5F, 1.0F}});
    }

    // The explorer (breathing, as he idles in the game) left of the title and the escape pod right
    // of it, both standing on @p ground.
    void drawTitleArt(glm::vec2 screen, float ground, float s)
    {
        const float x = 166.0F * s;
        const int idle = kAstronautIdle + (static_cast<int>(m_time / kIdleFrameTime) % kIdleFrames);
        // A frame's art stands on row 39 of 64, 8 texels below its centre.
        m_renderer.drawSprite({std::round((screen.x * 0.5F) - x), ground + (8.0F * s)},
                              kBigSize * s, m_big.frame(idle));
        m_renderer.drawSprite({std::round((screen.x * 0.5F) + x), ground + (8.0F * s)},
                              kBigSize * s, m_big.frame(kPod));
    }

    // A panel centred horizontally, @p halfWidth to each side (at most the window's width), from
    // @p bottom to @p top.
    void panel(glm::vec2 screen, float halfWidth, float bottom, float top, float s,
               float alpha = 1.0F)
    {
        halfWidth = std::round(std::min(halfWidth, (screen.x * 0.5F) - (4.0F * s)));
        pixelPanel({std::round(screen.x * 0.5F) - halfWidth, bottom},
                   {std::round(screen.x * 0.5F) + halfWidth, top}, s, alpha);
    }

    // A pixel-art panel from @p min to @p max: a one-pixel border (in HUD pixels of @p s) with
    // the corners left out, so it looks rounded, and a light line inside its top edge.
    void pixelPanel(glm::vec2 min, glm::vec2 max, float s, float alpha = 1.0F,
                    glm::vec4 fill = kPanelFill)
    {
        const glm::vec2 center = (min + max) * 0.5F;
        const glm::vec2 size = max - min;
        m_renderer.drawQuad(center, size - (2.0F * s), faded(fill, alpha));
        const glm::vec4 edge = faded(kPanelEdge, alpha);
        m_renderer.drawQuad({center.x, max.y - (0.5F * s)}, {size.x - (2.0F * s), s}, edge);
        m_renderer.drawQuad({center.x, min.y + (0.5F * s)}, {size.x - (2.0F * s), s}, edge);
        m_renderer.drawQuad({min.x + (0.5F * s), center.y}, {s, size.y - (2.0F * s)}, edge);
        m_renderer.drawQuad({max.x - (0.5F * s), center.y}, {s, size.y - (2.0F * s)}, edge);
        m_renderer.drawQuad({center.x, max.y - (1.5F * s)}, {size.x - (4.0F * s), s},
                            faded(kPanelHighlight, alpha));
    }

    void dim(glm::vec2 screen, float alpha)
    {
        m_renderer.drawQuad(screen * 0.5F, screen, {0.0F, 0.0F, 0.0F, alpha});
    }

    static constexpr glm::vec4 faded(glm::vec4 color, float alpha)
    {
        return {color.r, color.g, color.b, color.a * alpha};
    }

    // --- State --------------------------------------------------------------------------------

    astra2d::AssetCache m_assets;
    astra2d::AudioEngine m_audio;
    Sounds m_sounds;
    astra2d::SpriteSheet m_tiles;
    astra2d::SpriteSheet m_big; // astronaut.png: everything but the tiles, 64x64 frames
    astra2d::Font m_font;
    astra2d::Font m_terminalFont; // the hacked terminal's
    astra2d::OrthographicCamera m_camera;
    astra2d::CameraShake m_shake;
    astra2d::CameraFollow m_follow{kCameraSpeed};
    // Exhaust smoke of a lifting pod: puffs pushed down and aside that grow and fade.
    astra2d::ParticleEmitter m_smoke{{.lifetime = 1.2F,
                                      .lifetimeVariation = 0.3F,
                                      .direction = {0.0F, -1.0F},
                                      .spread = 1.4F,
                                      .speed = 45.0F,
                                      .speedVariation = 0.4F,
                                      .gravity = {0.0F, 30.0F},
                                      .damping = 1.5F,
                                      .area = {3.0F, 1.0F},
                                      .startSize = 3.0F,
                                      .endSize = 9.0F,
                                      .startColor = {0.95F, 0.85F, 0.7F, 0.8F},
                                      .endColor = {0.55F, 0.55F, 0.6F, 0.0F}}};
    astra2d::Renderer2D m_renderer;
    astra2d::ActionMap m_actions;
    std::mt19937 m_random;
    MoveTuning m_tuning;

    // Animations are data that Animators point to, so they are declared before the scene. All of
    // them are in m_big but the orb's (m_tiles). Their speeds suit the art: the explorer's run
    // about matches his speed, enemies' walks theirs.
    const astra2d::SpriteAnimation m_idleAnimation{.frames = frameRun(kAstronautIdle, kIdleFrames),
                                                   .frameDuration = kIdleFrameTime};
    const astra2d::SpriteAnimation m_runAnimation{.frames = frameRun(8, 6), .frameDuration = 0.08F};
    const astra2d::SpriteAnimation m_runShootAnimation{.frames = frameRun(kRunShoot, 6),
                                                       .frameDuration = 0.08F};
    const astra2d::SpriteAnimation m_shootAnimation{
        .frames = frameRun(kShoot + 2, 2), .frameDuration = 0.04F, .loop = false};
    const astra2d::SpriteAnimation m_airShootAnimation{.frames = {kRunShoot}};
    const astra2d::SpriteAnimation m_climbAnimation{.frames = frameRun(kClimb, 4),
                                                    .frameDuration = 0.12F};
    const astra2d::SpriteAnimation m_hangAnimation{.frames = {kClimb + 1}};
    const astra2d::SpriteAnimation m_shotAnimation{
        .frames = frameRun(kShot, 4), .frameDuration = 0.05F, .loop = false};
    const astra2d::SpriteAnimation m_shotHitAnimation{
        .frames = frameRun(kShotHit, 4), .frameDuration = 0.05F, .loop = false};
    const astra2d::SpriteAnimation m_bigExplosionAnimation{
        .frames = frameRun(kBigExplosion, 9), .frameDuration = 0.08F, .loop = false};
    const astra2d::SpriteAnimation m_jumpAnimation{.frames = {6}};
    const astra2d::SpriteAnimation m_fallAnimation{.frames = {7}};
    const astra2d::SpriteAnimation m_hurtAnimation{
        .frames = frameRun(kHurt, 3), .frameDuration = 0.1F, .loop = false};
    const std::array<EnemyAnimations, 3> m_enemyAnimations{
        enemyAnimationsOf(0), enemyAnimationsOf(1), enemyAnimationsOf(2)};
    const astra2d::SpriteAnimation m_podAnimation{.frames = {kPod, kPod + 1},
                                                  .frameDuration = 0.5F};
    const astra2d::SpriteAnimation m_exhaustAnimation{.frames = {kPod + 2, kPod + 3},
                                                      .frameDuration = 0.06F};
    const astra2d::SpriteAnimation m_checkpointAnimation{.frames = {kCheckpointOff}};
    const astra2d::SpriteAnimation m_checkpointOnAnimation{.frames = {kCheckpointOn}};
    const astra2d::SpriteAnimation m_spinAnimation{.frames = {56, 57, 58, 59}, // m_tiles
                                                   .frameDuration = 0.15F};
    const astra2d::SpriteAnimation m_sparkleAnimation{
        .frames = frameRun(kSparkle, 7), .frameDuration = 0.05F, .loop = false};
    const astra2d::SpriteAnimation m_lifeAnimation{.frames = {kEnergyPack, kEnergyPack + 1},
                                                   .frameDuration = 0.4F};
    const astra2d::SpriteAnimation m_dustAnimation{
        .frames = frameRun(kDust, 4), .frameDuration = 0.06F, .loop = false};
    // The force field crackles through its bright frames; the faint one is its warning.
    const astra2d::SpriteAnimation m_barrierAnimation{
        .frames = {kForceField, kForceField + 1, kForceField + 2, kForceField + 4},
        .frameDuration = 0.06F};
    const astra2d::SpriteAnimation m_barrierWarningAnimation{.frames = {kForceField + 3}};
    const astra2d::SpriteAnimation m_explosionAnimation{
        .frames = frameRun(kExplosion, 4), .frameDuration = 0.07F, .loop = false};
    const astra2d::SpriteAnimation m_computerAnimation{.frames = {kComputer}};
    Scene m_scene;
    astra2d::PhysicsSystem m_physics; // after the scene: it must be destroyed first
    std::vector<astra2d::Connection> m_connections;

    std::vector<Level> m_levels;
    int m_firstLevel = 0;
    int m_startColumn = -1;     ///< Where the first level starts instead (-1: at its start).
    float m_frozenAlpha = 1.0F; // see drawAlpha()
    Level m_level;              // the one being played
    int m_levelIndex = 0;
    Entity m_player;
    Entity m_pod; // the goal the player boarded
    glm::vec2 m_respawn{0.0F};
    bool m_showPhysics = false;
    // Sizes in world units, where a tile is 16. Shows the merged tile boxes (inner edges faint),
    // triggers, contacts and velocities.
    astra2d::PhysicsDebugSettings m_physicsDebug{
        .lineWidth = 0.75F, .contactSize = 4.0F, .normalLength = 8.0F, .velocityScale = 0.1F};
    astra2d::DebugOverlay m_overlay{*this};
    bool m_logStats = false;
    astra2d::FrameStats m_frameStats;

    State m_state = State::Title;
    float m_stateTime = 0.0F;
    int m_hearts = kMaxHearts;
    int m_coins = 0;
    int m_totalCoins = 0;
    int m_hazardContacts = 0;
    std::vector<Entity> m_barrierContacts; // force fields the player touches
    bool m_reachedComputer = false;        // the player touches it, maybe in the air
    struct ShotHit {
        glm::vec2 at{0.0F};
        Entity thing;
    };
    std::vector<ShotHit> m_shotHits; // of this step
    Dressing m_dressing;             // the tiles of the level being played
    std::array<astra2d::TileLayer, art::kFlowFrames> m_plasma; // its plasma, flowing
    bool m_atComputer = false; // the level ended at its computer (not the pod)
    float m_levelTime = 0.0F;
    float m_totalTime = 0.0F;
    float m_banner = 0.0F;
    float m_coinPop = 0.0F; // 1 right after a coin, then down to 0
    float m_time = 0.0F;
    float m_reloadTimer = 0.0F;
    std::vector<glm::vec3> m_weather; // see driftWeather()
};

} // namespace

void runGame(int firstLevel, int startColumn)
{
    Game game(firstLevel, startColumn);
    game.run();
}

} // namespace platformer
