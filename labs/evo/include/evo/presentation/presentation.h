#pragma once

#include "evo/application.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace evo {

/// The body color of a creature of `tribe` at full energy; one hue per tribe, repeating
/// after eight.
kinetra::Color tribe_color(std::uint8_t tribe);
/// The color of a creature of `tribe` with `body` at full energy: its tribe's color turned
/// around the color wheel by its hue (evo::Body::hue), with the same saturation and value;
/// exactly its tribe's color at a hue of 0.
kinetra::Color creature_color(std::uint8_t tribe, const Body &body);

/// The points a creature's body is drawn through, from its head to its tail: on its facing
/// for a long body, `core` (the distance from its middle to the center of each round end) each
/// way of its pose, its tail bent sideways by its gait's `phase` up to tail_swing body radii
/// (`radius`); all at its pose for a round body (`core` 0 or less). At phase 0 it is straight.
/// The whole body shifts to its left by its lean (Pose::lean, a share of up to 0.3 radii),
/// into its turn, over limbs that stay; a long body's tail also bends to its right by its
/// swing (Pose::swing, a share of up to 0.8 radii), to the outside of a turn to its left.
inline constexpr std::size_t spine_beads = 5;
std::array<kinetra::Vec2, spine_beads> body_spine(const Pose &pose, float core, float radius, float phase);

/// The centers of a creature's limbs: four legs at the edge of a round body (`core` 0 or less)
/// that swing forward and back by its gait's `phase`, the diagonal pairs together as in a trot,
/// or two fins at the shoulders of a long body that row the same way. At phase 0 they stand in
/// their middle place.
struct Limbs {
    std::array<kinetra::Vec2, 4> at{};
    std::size_t count{};
    const kinetra::Vec2 *begin() const { return at.data(); }
    const kinetra::Vec2 *end() const { return at.data() + count; }
};
Limbs limbs(const Pose &pose, float core, float radius, float phase);

struct BrainPanel {
    kinetra::Aabb bounds, camera_button, name_button;
};

/// Screen rectangles shared by the rendered panel and its pointer controls.
BrainPanel brain_panel(kinetra::Vec2 viewport);

/// The screen center of hidden unit `unit`'s square in the brain panel. A mind's slow unit, of
/// a time constant of two decisions or more, has a frame in slow_unit_color around it and its
/// time constant beside it; a small square right of every mind's unit shows what it leaks
/// toward, the input it trails.
kinetra::Vec2 brain_unit(kinetra::Vec2 viewport, std::size_t unit);
/// The color of a slow unit's frame in the brain panel.
inline constexpr kinetra::Color slow_unit_color{0.35f, 0.95f, 0.75f};

/// Where a mind's attention is listed, below the brain panel: a row per object slot with its
/// kind, its weight as a number and as a bar, the slot with the most attention in
/// attention_color. In the habitat a line of attention_color runs from a selected mind to the
/// object it attends to most, as wide as one pixel plus six times its weight.
kinetra::Aabb attention_panel(kinetra::Vec2 viewport);
/// The color of a mind's attention in the habitat and the panel.
inline constexpr kinetra::Color attention_color{0.95f, 0.45f, 0.95f};

/// In a world with reward (#651 step 3), the brain panel of a selected mind flashes the error
/// of its last expectation (MindState::surprise): a frame three pixels wide around the panel,
/// in surprise_better_color when the decision went better than its critic expected and in
/// surprise_worse_color when worse, as bright as the error's size up to one, and the error as a
/// number below the actions.
inline constexpr kinetra::Color surprise_better_color{0.30f, 0.95f, 0.35f};
inline constexpr kinetra::Color surprise_worse_color{0.95f, 0.25f, 0.20f};

/// Builds the Evo settings panel, borrowing flags from `application` for its lifetime.
kinetra::SettingsOverlay make_settings(Application &application);

/// Draws one frame of `application`: the meadow and everything in it, the selected
/// creature's senses and brain, the statistics lines and the population graph while
/// Application::statistics is on, the frame times, the debug menu and the settings panel.
/// `name_draft`, when present, is the text being entered in the selected creature's name field.
void render(kinetra::Runtime &runtime, Application &application, const kinetra::SettingsOverlay &settings,
            const kinetra::DebugMenu &menu, std::optional<std::string_view> name_draft = std::nullopt);

} // namespace evo
