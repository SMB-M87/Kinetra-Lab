#pragma once

#include "demo/input/player_control.h"
#include "demo/world/motion_aids.h"
#include <cstdint>
#include <optional>

namespace demo {
inline constexpr double tick_seconds = 1.0 / 120;
inline constexpr std::uint64_t real_time_ups = 120;
inline constexpr std::uint64_t default_tick_limit = 16;

enum class PointerAction {
    walk,
    walk_player,
    teleport,
    target_agents,
    clear_selection,
};
struct PointerCommand {
    PointerAction action{PointerAction::walk};
    kinetra::Vec2 screen_position{};
};

struct FrameCommands {
    PlayerControl player;
    kinetra::Vec2 camera_pan{};
    float zoom_steps{};
    bool debug{}, ghost{}, forces{};
    kinetra::AidedBodies aids{kinetra::AidedBodies::none};
    bool trails{};
    bool toggle_lock{};
    bool reciprocal_avoidance{true};
    bool passing{};
    std::uint64_t ups{real_time_ups};
    std::uint64_t tick_limit{default_tick_limit};
    std::optional<PointerCommand> pointer;
};

enum class ActionResult {
    none,
    walking,
    no_route,
    teleported,
    teleport_blocked,
    agent_goals_set,
};

}
