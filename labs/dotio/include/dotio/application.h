#pragma once

#include "dotio/debug/layers.h"
#include "dotio/debug/trails.h"
#include "dotio/frame/arrivals.h"
#include "dotio/frame/snapshots.h"
#include "dotio/frame/tick.h"
#include "dotio/navigation/explored.h"
#include "dotio/simulation.h"
#include "dotio/zoom.h"
#include "kinetra_lab/debug.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <istream>
#include <kinetra/simulation/clock.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/frame_rate.h>
#include <kinetra/view/inspector.h>
#include <kinetra/view/time_control.h>
#include <kinetra/view/timing.h>
#include <kinetra/view/trail.h>
#include <memory>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dotio {

inline constexpr float world_units = 25;

inline kinetra::Vec2 to_world(kinetra::Vec2 point) {
    return kinetra::flip_y(point) / world_units;
}
inline kinetra::Vec2 from_world(kinetra::Vec2 point) {
    return kinetra::flip_y(point) * world_units;
}
constexpr float world_length(float length) {
    return length / world_units;
}

namespace tuning_step {
inline constexpr kinetra::DebugStep movement{0.25f, dotio::max_movement_multiplier, 1.25f, true},
    fire_interval{0.2f, 4, 1.25f, true}, projectile_speed{4, 30, 1}, prediction{0, 1.5f, 0.05f},
    state_force{0, dotio::max_state_force, 0.05f}, spawn_rate{0, 8, 0.25f}, crowd_load{0, 2, 0.1f},
    spawn_spacing{100, 600, 25};
inline constexpr int fewest_pursuit_cycles = 1, most_pursuit_cycles = 40, fewest_hits = 1, most_hits = 5,
                     smallest_spawn_limit = 0, largest_spawn_limit = 40;
}

struct Commands {
    kinetra::Vec2 direction{};
    kinetra::Vec2 camera_pan{};
    kinetra::Vec2 aim{};
    bool shoot{};
    bool teleport{};
    float zoom_steps{};
    kinetra::Vec2 teleport_target{};
};

struct FrameInput {
    Commands commands;
    kinetra::Vec2 viewport{};
    std::uint64_t steps{};
    bool ghost{};
    bool invulnerable{};
};

class Application {
    std::unique_ptr<dotio::Simulation> simulation_ = std::make_unique<dotio::Simulation>();
    kinetra::RunClock run_{double(real_time_ups)};
    kinetra::TimeControl time_;
    GameTick tick_;
    std::vector<std::optional<kinetra::Vec2>> before_tick_, after_tick_;
    struct EnemySelection {
        std::size_t slot;
        std::uint64_t generation;
    };
    std::optional<EnemySelection> selected_enemy_;
    std::uint64_t ticks_total_{};
    AidTrails trails_{trail_seconds};
    Arrivals arrivals_;
    bool timing_decisions_{};
    kinetra::SystemTimes<GameTick::size> system_times_;
    double slowest_decision_{};

    ExploredMap explored_;
    std::uint64_t explored_life_{};
    FrameInput last_frame_;
    bool shown_{true};

    void explore(kinetra::Vec2 viewport);
    explicit Application(std::unique_ptr<dotio::Simulation> simulation)
        : simulation_(std::move(simulation)), shown_(false) {}

  public:
    bool debug{}, ghost{};
    bool invulnerable{};
    Layers layers = starting_layers;
    bool statistics{}, frame_times{};
    bool large_map{};
    bool camera_locked{};
    static constexpr double trail_seconds = 3;
    std::uint64_t ups{real_time_ups};
    std::uint64_t tick_limit{default_tick_limit};
    double run_factor{1};
    kinetra::FrameRateSetting frame_rate_setting;
    kinetra::DebugFolds folds{"SIMULATION"};
    kinetra::ZoomControl zoom;
    kinetra::RateCounter frame_rate, update_rate{1}, decision_rate;
    std::vector<kinetra::DebugEntry> debug_entries();
    GameTick &game_tick() { return tick_; }
    std::vector<std::string_view> systems_off() const { return kinetra::systems_off(tick_, game_systems); }
    void time_decisions(bool on) { timing_decisions_ = on; }
    double slowest_decision() const { return slowest_decision_; }
    kinetra::TimeControl &time() { return time_; }
    const kinetra::TimeControl &time() const { return time_; }
    bool paused() const { return time_.paused(); }
    std::vector<dotio::StaticObject *> moving_objects();
    std::vector<std::optional<kinetra::Vec2>> moving_positions();
    const std::vector<std::optional<kinetra::Vec2>> &before_tick() const { return before_tick_; }
    const std::vector<std::optional<kinetra::Vec2>> &after_tick() const { return after_tick_; }
    double interpolation() const { return paused() ? 1.0 : run_.interpolation(); }
    explicit Application(std::uint32_t seed, dotio::Difficulty difficulty = dotio::Difficulty::medium) {
        simulation_->initialize(seed, difficulty);
    }
    Application(std::uint32_t seed, const dotio::Balance &balance) : Application(seed, balance.difficulty) {
        simulation_->settings() = balance.settings;
        simulation_->enemy_tuning() = balance.tuning;
    }
    void restart(std::uint32_t seed, const dotio::Balance &balance) noexcept;

    std::unique_ptr<Application> copy() const;
    void store(std::ostream &out) const;
    static std::unique_ptr<Application> restored(std::istream &in);
    std::uint64_t fingerprint() const;

    struct AgentCounts {
        int loaded{}, active{};
    };
    AgentCounts agent_counts() const;
    dotio::Simulation &simulation() { return *simulation_; }
    void select_enemy(kinetra::Vec2 point);
    void select_enemy_in(std::size_t slot);
    void clear_selected_enemy() { selected_enemy_.reset(); }
    const Enemy *selected_enemy() const;
    const Enemy *camera_target() const { return camera_locked && !ghost ? selected_enemy() : nullptr; }
    const kinetra::Trail *trail(std::size_t slot) const { return trails_.find(slot); }
    std::optional<double> seconds_since_arrival(std::size_t slot) const;
    std::optional<kinetra::InspectorSnapshot> inspect_enemy() const;
    std::optional<kinetra::InspectorSnapshot> inspect_enemy(std::size_t slot, std::uint64_t generation) const;
    static constexpr double tick_seconds = 1.0 / 60;
    static constexpr std::uint64_t real_time_ups = 60;
    static constexpr float ghost_pan_pixels_per_second = 400;
    static constexpr std::uint64_t default_tick_limit = 8;
    static constexpr float active_view = 4.5f;
    const ExploredMap &explored() const { return explored_; }
    static math::GridEntry explored_half(kinetra::Vec2 viewport) {
        const int cell = int(Grid::cell_size);
        return {std::max(0, int(viewport.y * 0.5f)) / cell + 1,
                std::max(0, int(viewport.x * 0.5f)) / cell + 1};
    }
    std::uint64_t ticks_run() const { return run_.ticks(); }
    bool teleport_clear(kinetra::Vec2 point, float radius);

    std::uint64_t ticks_total() const { return ticks_total_; }
    const FrameInput &last_frame() const { return last_frame_; }

    void advance(double elapsed, const Commands &commands, kinetra::Camera2D &camera);
    void run_frame(const FrameInput &frame, bool restart_motion = false);
    void mark_aided();
    void follow_trails();
};
}
