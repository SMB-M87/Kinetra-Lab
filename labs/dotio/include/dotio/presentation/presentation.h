#pragma once
#include "dotio/application.h"
#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/view/ui/layout.h>

#include <array>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kinetra {
class InspectorView;
}

namespace dotio {
/// The player's color: it moves among the enemies, so it stays kinetra::distinct_distance
/// from every state color (state_color) under every color vision (palette_tests).
inline constexpr kinetra::Color player_color{0.4f, 0, 1};
/// The HUD's bar colors, in the order of HudLayout::bars: health, mana, bullet speed. Each bar
/// carries its label, so the colors only have to stay apart (palette_tests).
inline constexpr std::array hud_bar_colors{kinetra::Color{0.8f, 0, 0}, kinetra::Color{0, 0.3f, 1},
                                           kinetra::Color{0.3f, 0.9f, 0}};

/// Simulation length of a debug arrow at its limit, three times the radius of an enemy or the
/// player (20 legacy pixels, 0.8 world units): a velocity at the body's top speed and a
/// force at the enemy's steering limit are this long, and half of either is half as long
/// (kinetra::arrow_vector).
inline constexpr float arrow_reference = 2.4f;

/// Smooth, bounded wall gradient in absolute cell coordinates; stable across rebasing.
kinetra::Color wall_color(int absolute_row, int absolute_column);

/// Dotio's own actions, beyond the Lab's move.
enum class Action {
    /// Shoot a bolt where the player aims: the left mouse button, or the FIRE stick while it
    /// points.
    fire,
    count
};
using Actions = kinetra::Actions<Action>;
/// Dotio's bindings: the Lab's move (WASD or the arrow keys, kinetra_lab::bindings()) and fire
/// on the left mouse button, written out so they do not follow Kinetra's defaults.
const kinetra::Bindings<Action> &bindings();
/// Dotio's on-screen controls for touch: the move stick bottom left, the FIRE stick bottom
/// right, which fires along its direction while it points.
kinetra::ui::TouchControls<Action> touch_controls();
/// The commands of a frame whose actions are `actions` (read through bindings(), with the
/// touch controls or without), over `input` for the mouse and the wheel and `camera` for the
/// mouse's world point. The player aims at the mouse, or along the FIRE stick from `player`,
/// the player's world position, while the stick points: at a point far along it, so the
/// player's own movement in the frame's ticks does not turn the shot. Teleport and the
/// wheel's zoom stay the mouse's: Debug Mode is mouse and keyboard.
Commands read_commands(const Actions &actions, const kinetra::Input &input, const kinetra::Camera2D &camera,
                       kinetra::Vec2 player);
/// The commands of `input` alone: read_commands() over its actions through bindings().
Commands read_commands(const kinetra::Input &input, const kinetra::Camera2D &camera);
/// Moves the player, enemies, arrows and bolts to their interpolated positions for one
/// frame's drawing, and puts the simulated positions back when destroyed. The ported logic
/// draws itself from `Position`, so the positions are swapped in rather than passed down.
/// An object whose current position differs from its snapshot after the last tick (a
/// teleport, a respawn into the slot) keeps its exact position. `application` is borrowed
/// and must outlive the object.
class PresentedPositions {
  public:
    explicit PresentedPositions(Application &application);
    ~PresentedPositions();
    PresentedPositions(const PresentedPositions &) = delete;
    PresentedPositions &operator=(const PresentedPositions &) = delete;

  private:
    std::vector<std::pair<dotio::StaticObject *, kinetra::Vec2>> simulated_;
};
/// How far the camera is moved for drawing, in world units: by how far the body it follows,
/// the player or the enemy it is locked on, is drawn from where it is simulated, so that body
/// does not jitter on screen; zero for the ghost camera, which moves per frame.
kinetra::Vec2 drawn_camera_shift(Application &application);
/// Draws the world, the HUD, `menu` with the application's debug rows while it is visible,
/// the settings overlay and, last, `on_top` with the camera the world was drawn with, when
/// given. `controls`, when given, are drawn over the world and the HUD, under the menu and
/// the overlays, while touch shows them. Moving objects are drawn between their last two ticks
/// (PresentedPositions).
void render(kinetra::Runtime &runtime, Application &application, const kinetra::SettingsOverlay &settings,
            const kinetra::DebugMenu &menu, const kinetra::InspectorView *inspector = nullptr,
            const std::function<void(const kinetra::Camera2D &)> &on_top = {},
            const kinetra::ui::TouchControls<Action> *controls = nullptr);

/// Where render() draws the HUD in a window of `viewport` logical pixels, with text as wide as
/// `width` measures it at scale 1: the HEALTH, MANA and BULLET SPEED bars, and the statistics'
/// rows while STATISTICS is on (the population row in Debug Mode only).
struct HudLayout {
    /// The bars' scale; the statistics have their own (statistics_scale).
    float scale{};
    std::array<kinetra::ui::Rect, 3> bars{};
    /// The rows' text, empty for a row not shown, and where each is drawn.
    std::string rates{}, population{};
    float statistics_scale{};
    kinetra::Vec2 rates_origin{}, population_origin{};
    /// The rectangles around the rows' text, for explain mode.
    kinetra::ui::Rect rates_rect{}, population_rect{};
    /// The top of the highest line of the HUD, for the hint strip to stay above.
    float top{};
};
/// Width of `text` in the HUD's font at scale 1, in screen pixels, without a window: Dotio's
/// theme (dotio::theme(), the pixel font). The `width` hud_layout() measures with where no
/// Runtime is at hand; render() measures as it draws.
float hud_text_width(std::string_view text);
/// While `controls` show (kinetra::ui::TouchControls::shown()), the bars sit in the bottom
/// middle between the sticks, scaled down where the window leaves too little room, the
/// statistics stand above the FIRE stick at the window's scale, and `top` clears the controls,
/// so the hint strip stays above the move stick. Keyboard and mouse
/// players see the bars bottom left.
HudLayout hud_layout(Application &application, kinetra::Vec2 viewport,
                     const std::function<float(std::string_view)> &width,
                     const kinetra::ui::TouchControls<Action> *controls = nullptr);

/// The card of `enemy`'s AI state (labs/dotio/README.md, "AI states").
std::string_view state_card(const Enemy &enemy);
/// Registers with `frame`, for explain mode, what render() draws for the same arguments with
/// `camera` (the camera moved by drawn_camera_shift()), in its drawing order: the walls in
/// view, the crates, the enemies by their state, the arrows, the bolts and the player, the
/// HUD, the debug menu, the inspector, the frame-time graph and the settings panel or its
/// toolbar, each with its card from labs/dotio/README.md ("On screen"). Draws nothing. The HUD
/// is where render() draws it beside `controls`.
void explain_screen(kinetra::ui::Frame &frame, Application &application,
                    const kinetra::SettingsOverlay &settings, const kinetra::DebugMenu &menu,
                    const kinetra::InspectorView *inspector, const kinetra::Camera2D &camera,
                    const kinetra::ui::TouchControls<Action> *controls = nullptr);
/// State summary for DotioSession::status(): difficulty, pause, health, mana, kills, the
/// debug and ghost modes and, while a system of the game tick is off, the `systems off` line
/// (kinetra_lab::systems_off_line).
std::string status_text(Application &application);
} // namespace dotio
