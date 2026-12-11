#pragma once

#include "kinetra_lab/input.h"

#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

/// The hand of someone who watches: the tools a right click uses, and the toolbar that picks
/// one (#628). Headless: the toolbar's buttons are screen rectangles from fixed numbers, and
/// the keys and clicks that pick a tool are read from a kinetra::Input, so the mapping is
/// tested without a window. The presentation only draws the toolbar and the preview.
namespace evo {

/// What a right click on the world does.
enum class HandTool : std::uint8_t {
    /// Scatters food around the point (World::scatter_food), in every world.
    food,
    /// Lights the cold hearth under the point (World::light_camp_fire), in a settling world.
    fire,
};

/// The tools in toolbar order; the key of the tool at index i is the digit i + 1.
inline constexpr std::array<HandTool, 2> hand_tools{HandTool::food, HandTool::fire};

/// The tool's name on its button and in the touched counter: FOOD or FIRE.
std::string_view hand_tool_label(HandTool tool);

/// The toolbar's place and size in screen pixels (Y down): on the row of the settings
/// overlay's SETTINGS and DEBUG buttons and its time controls, right of the explain guide's `?`
/// button, which sits in a square cell right of where the time controls end
/// (kinetra_lab::Guide::help_rect), also while DEBUG or the time controls are not shown, so the
/// tools never move (#643, #728). The row starts with a HAND label, which names
/// what the buttons are, then a cell per tool, clickable as a whole; a button is drawn `inset`
/// inside its cell, as SETTINGS and DEBUG are. `height` and `inset` equal
/// kinetra::SettingsOverlay's public `toolbar_height` and `toolbar_inset`, and `left` is its
/// `time_controls_right` plus a square cell; logic may not include that runtime header, so the
/// presentation holds the equalities with static_asserts (src/presentation/presentation.cpp),
/// and a graphics test reads a drawn frame to hold that the rows do not overlap.
struct HandToolbar {
    static constexpr float left = 224, height = 24, inset = 3, label_width = 44, cell_width = 60;

    /// Screen rectangle of the HAND label, the row's first cell; a click there picks nothing.
    static kinetra::Aabb label();
    /// Screen rectangle of the cell of `hand_tools[index]`. Requires index < hand_tools.size().
    static kinetra::Aabb button(std::size_t index);
    /// Screen rectangle around the label and all the cells.
    static kinetra::Aabb bounds();
};

/// The tool this frame's input picks: the digit key of a tool, or a left click on its button.
/// FIRE is picked only when `fire_available`; otherwise its key and its button do nothing.
/// Returns nullopt when the input picks nothing.
std::optional<HandTool> picked_tool(const kinetra::Input &input, bool fire_available);
/// The tool a frame picks from its actions: `started[i]` when the key or the touch button of
/// `hand_tools[i]` started, or a `clicked` press at `pointer` on its toolbar button (a left
/// click or a tap). FIRE only when `fire_available`. picked_tool(input) is this with the
/// digit keys' hits and the left click.
std::optional<HandTool> picked_tool(const std::array<bool, hand_tools.size()> &started, bool clicked,
                                    kinetra::Vec2 pointer, bool fire_available);

/// Whether the screen point is on the toolbar, its label included, where a click picks a tool
/// or nothing and does not reach the world.
bool over_toolbar(kinetra::Vec2 screen_point);

/// What the selected tool shows under the pointer before a right click: the ring a click
/// would reach and the hint beside it.
struct HandPreview {
    /// Center and radius of the ring, in world units.
    kinetra::Vec2 center{};
    float radius{};
    /// Whether a right click there would act: false for FIRE away from a cold hearth.
    bool ready{};
    /// The text beside the ring; empty for FOOD.
    std::string_view hint{};
};

} // namespace evo
