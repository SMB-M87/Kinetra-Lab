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
    /// Gives stone to the camp under the point (World::give_stone), in a settling world.
    stone,
    /// Starts a drought over the whole world, wherever the click is (World::start_drought), in
    /// every world; nothing while one runs.
    drought,
    /// Releases a pack of hunters around the point (World::release_hunters), where the program
    /// gave the hand a hunter founder.
    hunters,
};

/// The tools in toolbar order; the key of the tool at index i is the digit i + 1.
inline constexpr std::array<HandTool, 5> hand_tools{HandTool::food, HandTool::fire, HandTool::stone,
                                                    HandTool::drought, HandTool::hunters};

/// One flag per tool of hand_tools, in its order: which tools a world offers, or which tools'
/// keys or touch buttons started this frame.
using HandToolFlags = std::array<bool, hand_tools.size()>;

/// The digit keys in order, as far as kinetra::Key has them: the tool at index i of
/// hand_tools is picked by tool_keys[i].
inline constexpr std::array<kinetra::Key, 6> tool_keys{kinetra::Key::one,   kinetra::Key::two,
                                                       kinetra::Key::three, kinetra::Key::four,
                                                       kinetra::Key::five,  kinetra::Key::six};
static_assert(hand_tools.size() <= tool_keys.size(), "every tool has a digit key");

/// The tool's name on its button and in the touched counter: FOOD, FIRE, STONE, DROUGHT or
/// HUNTERS.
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
///
/// Where the row grows as tools are added (#694, choice U1) is decided by `named_cells` alone:
/// true is (a), a cell of 60 pixels per tool with its digit and name, so the habitat's title
/// moves right of the last one; false is (b), a narrow cell per tool with its digit and a
/// swatch of the tool's color, the name in the preview's hint beside the pointer (FOOD, the
/// first tool, has none: its green ring is its hint). (b), the user's pick of 2026-12-12:
/// with (a) four tools already push the title past the launcher's smallest window.
struct HandToolbar {
    static constexpr bool named_cells = false;
    static constexpr float left = 224, height = 24, inset = 3, label_width = 44,
                           cell_width = named_cells ? 60 : 32;

    /// Screen rectangle of the HAND label, the row's first cell; a click there picks nothing.
    static kinetra::Aabb label();
    /// Screen rectangle of the cell of `hand_tools[index]`. Requires index < hand_tools.size().
    static kinetra::Aabb button(std::size_t index);
    /// Screen rectangle around the label and all the cells.
    static kinetra::Aabb bounds();
};

/// The tool this frame's input picks: the digit key of a tool (tool_keys), or a left click on
/// its button. A tool is picked only where `available` holds for it; otherwise its key and its
/// button do nothing. Returns nullopt when the input picks nothing.
std::optional<HandTool> picked_tool(const kinetra::Input &input, const HandToolFlags &available);
/// The tool a frame picks from its actions: `started[i]` when the key or the touch button of
/// `hand_tools[i]` started, or a `clicked` press at `pointer` on its toolbar button (a left
/// click or a tap); only a tool `available` holds for. picked_tool(input, available) is this
/// with the digit keys' hits and the left click.
std::optional<HandTool> picked_tool(const HandToolFlags &started, bool clicked, kinetra::Vec2 pointer,
                                    const HandToolFlags &available);

/// Whether the screen point is on the toolbar, its label included, where a click picks a tool
/// or nothing and does not reach the world.
bool over_toolbar(kinetra::Vec2 screen_point);

/// What the selected tool shows under the pointer before a right click: the ring a click
/// would reach and the hint beside it.
struct HandPreview {
    /// Center and radius of the ring, in world units; a radius of zero draws no ring, as for
    /// DROUGHT, which has no target.
    kinetra::Vec2 center{};
    float radius{};
    /// Whether a right click there would act: false for FIRE away from a cold hearth, for
    /// STONE away from a camp, for DROUGHT while one runs, and for HUNTERS where no hunter
    /// fits (World::pack_size()).
    bool ready{};
    /// The text beside the ring; empty for FOOD, whose green ring is the hint.
    std::string_view hint{};
    /// The hunters a right click would release (HUNTERS' pack, World::pack_size()); zero for
    /// every other tool.
    int pack{};
};

} // namespace evo
