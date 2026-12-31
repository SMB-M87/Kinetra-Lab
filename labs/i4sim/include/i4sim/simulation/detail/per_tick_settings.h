#pragma once
#include "i4sim/simulation/detail/simulation_constants.h"
#include "i4sim/simulation/model.h"

#include <kinetra/simulation/physics.h>

#include <cstdint>

namespace i4sim::detail {
struct PerTickSettings {
    MotionSettings settings;
    float speed{}, acceleration_limit{}, horizon{};
    float stop_speed{};
    float response_time{}, border_lookahead{};
    float reaction{};
    float travel_speed{}, border_strength{};
    float push_acceleration{};
    float negligible_cut{};
    float passing_progress{};
    float passing_bias{};
    float length_scale{1};
    float scaled(float millimeters) const { return millimeters * length_scale; }
    Vec2 clearance() const { return {scaled(clearance_mm), scaled(clearance_mm)}; }
    static constexpr kinetra::ToleranceMode tolerances() { return kinetra::ToleranceMode::relative; }
    static constexpr kinetra::Relaxation relaxation() { return kinetra::Relaxation::exact; }
    kinetra::ContactSettings contact() const {
        kinetra::ContactSettings result;
        result.penetration_slop *= length_scale;
        result.bounce_speed *= length_scale;
        result.tolerances = tolerances();
        return result;
    }
    float linear_response_time() const;
    float same_point(Vec2 a, Vec2 b) const;
    std::uint64_t obstruction{}, replan{}, stall{}, route_recovery_backoff{}, departure_wait{},
        corridor_retry{}, passing_retry{}, passing_timeout{}, passing_resume{}, passing_sample{},
        processing{}, heatmap_period{}, right_of_way{}, stranded{}, make_way_timeout{}, make_way_retry{},
        wait_retry{}, yield_timeout{}, generation{};
};
MotionSettings policies_in_force(MotionSettings settings);
PerTickSettings per_tick_settings(const MotionSettings &settings, float length_scale = 1);
}
