#pragma once

#include <kinetra/view/input.h>

#include <array>

namespace dotio {
/// The colors of the debug layers that are drawn in one color, for their menu rows.
namespace layer_color {
inline constexpr kinetra::Color vectors{0.8f, 1, 0.3f}, collisions{0.6f, 0.8f, 1}, active_agents{1, 1, 0},
    hiding_hits{0, 1, 0};
/// The parts of FORCES: what the AI state applied pink, which is no state's color; the
/// approach to a passing target cyan; the push out of neighbors violet; the result of them
/// white, as in every lab.
inline constexpr kinetra::Color state_force{1, 0.4f, 0.9f}, passing_force{0.2f, 0.9f, 1},
    separation_force{0.6f, 0.35f, 1}, result_force{1, 1, 1};
/// The parts of AIDS, as in Demo where the colors allow: the passing partner orange, since
/// pink is STATE's; the wanted velocity teal, the trail light gray and the searched cells
/// pale amber.
inline constexpr kinetra::Color encounter{1, 0.55f, 0.1f}, wanted{0.2f, 0.95f, 0.8f}, trail{0.8f, 0.8f, 0.8f},
    sensing{1, 0.85f, 0.5f};
} // namespace layer_color

/// Dotio's debug layers as one set: which layers the debug menu has on, and which parts of
/// FORCES, AIDS and PATHS. The presentation draws what is on, in Debug Mode only.
struct Layers {
    /// VELOCITY: the velocity arrow of every body.
    bool vectors{};
    /// COLLISION SHAPES.
    bool collisions{};
    /// AI STATES: the label of every enemy's state.
    bool ai{};
    /// FORCES.
    bool forces{};
    /// The parts of FORCES that are drawn while it is on, each as its share of the enemy's
    /// steering limit: what the AI state applied in the last update; the approach to a passing
    /// target, which replaces the state's part; the push out of the neighbors the enemy
    /// touches; and the result, their sum.
    struct ForceParts {
        bool state{true}, passing{true}, separation{true}, result{true};
    } force_parts;
    /// The AIDS layer: for the selected enemy, or with `all_bodies` for every one, the
    /// partner of its planned pass, the velocity it wants as its share of the speed it can
    /// reach, its trail and the neighbor cells it searched for enemies to push out of.
    bool aids{};
    struct AidParts {
        bool encounter{true}, wanted{true}, trail{true}, sensing{true}, all_bodies{};
    } aid_parts;
    /// The PATHS layer and its parts: [0] the layer, [1] WANDER, [2] PURSUE, [3] KAMIKAZE,
    /// [4] RECOVERY, and [5] the separate HIDING HITS layer.
    std::array<bool, 6> paths{};
    /// STATISTICS, ACTIVE AGENTS and FRAME TIMES.
    bool statistics{}, active_agents{}, frame_times{};
};
} // namespace dotio
