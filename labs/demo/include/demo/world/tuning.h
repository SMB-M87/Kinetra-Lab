#pragma once

#include <kinetra/simulation/avoidance.h>
#include <kinetra/simulation/path_smoothing.h>

namespace demo {

enum class WanderMode {
    steering,
    route,
};

inline constexpr float slow_radius = 1;
inline constexpr float stop_radius = 0.08f;

inline constexpr float reference_tick_seconds = float(1.0 / 120);

struct GeometrySettings {
    bool exact_predicates{};
    bool rotational_sweep{};
    bool guaranteed_avoidance{};
    kinetra::GuaranteeMutation guarantee_mutation{kinetra::GuaranteeMutation::none};
};

struct MotionTuning {
    float max_speed{4};
    float max_acceleration{12};
    float response_time{0.25f};
    float lookahead{0.8f};
    float clearance{0.05f};
    float separation_radius{1.6f};
    float separation_weight{0.65f};
    float horizon{1.5f};
    float passing_bias{0.05f};
    GeometrySettings geometry;
};

struct PathSettings {
    kinetra::PathSmoothing smoothing{kinetra::PathSmoothing::funnel_catmull_rom};
    bool pursuit{true};
    bool flow_fields{};
    int flow_field_agents{2};
    float flow_field_radius{3};
    float flow_field_walk{3};
    bool slot_assignment{true};
    friend bool operator==(const PathSettings &, const PathSettings &) = default;
};
inline constexpr PathSettings grid_paths{
    .smoothing = kinetra::PathSmoothing::none, .pursuit = false, .slot_assignment = false};

struct WanderTuning {
    WanderMode mode{WanderMode::steering};
    float range{12};
    float reach{3};
    float jitter{4};
};

struct Tuning {
    MotionTuning motion;
    WanderTuning wander;
    PathSettings paths;
};

void validate(const Tuning &tuning);

}
