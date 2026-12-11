#pragma once

#include "demo/application.h"
#include "demo/debug/layers.h"
#include "demo/input/mapping.h"
#include <array>
#include <functional>
#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/inspector_view.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <span>
#include <string>
#include <string_view>

namespace demo {
/// The colors of a body by its motion, and the player's own: they tell the bodies apart, so
/// they stay kinetra::distinct_distance apart under every color vision (palette_tests).
namespace motion_color {
inline constexpr kinetra::Color fixed{0.3f, 0.36f, 0.45f}, controlled{0.18f, 0.75f, 0.82f},
    dynamic{0.95f, 0.53f, 0.2f}, player{0.55f, 1, 0.35f};
/// Every motion color: fixed, controlled, dynamic, then the player's.
inline constexpr std::array all{fixed, controlled, dynamic, player};
} // namespace motion_color

/// World length of a debug arrow at its limit: a velocity at MAX SPEED and a force at
/// ACCELERATION are this long, a few times an agent's size, so a full arrow reaches clear of
/// the body it starts in and half of it is half as long (kinetra::arrow_vector).
inline constexpr float arrow_reference = 1.5f;

/// What a Demo frame draws in screen space, over the world. Everything is borrowed for the
/// call; a null pointer or a false flag leaves that piece out.
struct FrameOverlays {
    /// The debug menu and the rows it draws; pass the rows the menu was updated with.
    const kinetra::DebugMenu *menu{};
    std::span<const kinetra::DebugEntry> entries{};
    /// The statistics line at the bottom, with `fps` frames per second and, when the UPS row
    /// is not at real time, the `ups` measured and the `target_ups` it asks for.
    bool statistics{};
    double fps{}, ups{};
    std::uint64_t target_ups{real_time_ups};
    /// The settings panel or its toolbar.
    const kinetra::SettingsOverlay *settings{};
    /// The frame-time graph.
    const kinetra::FrameTimes *frame_times{};
    /// Inspector and its current snapshot, or null when there is no selected agent.
    const kinetra::InspectorView *inspector{};
    const kinetra::InspectorSnapshot *inspection{};
    /// The on-screen controls, drawn over the world and the statistics, under the menu and the
    /// overlays, while touch shows them (kinetra::ui::TouchControls::shown()); the statistics
    /// line then sits in the bottom middle, between them.
    const kinetra::ui::TouchControls<Action> *controls{};
    /// Drawn last, over everything, before the frame ends: the explain mode, tour, hints and
    /// `?` button of the session. Gets the camera the world was drawn with.
    std::function<void(const kinetra::Camera2D &)> on_top{};
};

/// Demo's on-screen controls for touch: the move stick bottom left, and the turn buttons bottom
/// right, `>` (turn right) in the corner and `<` (turn left) above it. explain_screen() gives
/// the controls their cards in this order: keep the two the same.
kinetra::ui::TouchControls<Action> touch_controls();
/// Where render() draws the statistics line `text` in a window of `viewport` logical pixels:
/// its band, the top left of its text and the text's scale. At the bottom left, or, while
/// `controls` show, in the bottom middle between the left and the right corner's controls,
/// scaled down where it would not fit between them.
struct StatisticsPlace {
    kinetra::ui::Rect band;
    kinetra::Vec2 origin{};
    float scale{};
};
StatisticsPlace statistics_place(kinetra::Vec2 viewport, std::string_view text,
                                 const kinetra::ui::TouchControls<Action> *controls = nullptr);

/// Present the latest simulation without changing application state: the bodies between their
/// last two ticks, the debug `layers` that show (DebugChoices::drawn_layers), and the `overlays`.
/// FORCES and AIDS draw what the simulation recorded in the last tick, which the frame's commands
/// asked for. Draws one complete frame, from Runtime::begin() to Runtime::end(); the
/// runtime's camera is unchanged afterwards.
void render(kinetra::Runtime &runtime, const Application &application, const Layers &layers = {},
            const FrameOverlays &overlays = {});
/// How far render() moves the camera for this frame: by the drawn minus the simulated position
/// of the body the camera follows (the player in Terrain, or a locked agent), so that body does
/// not jitter; zero when the camera follows none. The UI kit's frame in a session's advance()
/// uses the camera moved by it too, so explain mode sees the screen that is drawn.
kinetra::Vec2 drawn_camera_shift(const Application &application);
/// Registers with `frame`, for explain mode, what render() draws for the same `application`
/// and `overlays` with `camera`, in its drawing order: the bodies in view (terrain, then the
/// movers: the player, agents and props), the statistics line, the touch controls while they
/// show, the debug menu, the inspector, the frame-time graph and the settings panel or its
/// toolbar, each with its card from labs/demo/README.md ("On screen"). Draws nothing.
void explain_screen(kinetra::ui::Frame &frame, const Application &application, const FrameOverlays &overlays,
                    const kinetra::Camera2D &camera);
/// State summary for DemoSession::status(): agents, pause, chunks, camera, whether `layers`
/// show PATHS, avoidance, the last pointer action and, while a system of the tick is off, the
/// `systems off` line (kinetra_lab::systems_off_line).
std::string status_text(const Application &application, const Layers &layers);

} // namespace demo
