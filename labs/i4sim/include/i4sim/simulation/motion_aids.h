#pragma once

#include <kinetra/simulation/math.h>

#include <cstddef>
#include <optional>
#include <vector>

namespace i4sim {

/// For which movers a tick records the motion aids (Simulation::record_aids()).
enum class AidedMovers {
    /// None: a tick computes no aid, as in a headless run.
    none,
    /// The one mover the caller names.
    selected,
    /// Every mover that steers in a tick.
    all,
};

/// The predicted first contact that a mover's steering answers, in millimeters and steps.
struct MoverEncounter {
    /// Index of the neighbor in Simulation::fleet().movers.
    std::size_t neighbor{};
    /// Steps until the contact; zero for a pair that touches already.
    float steps{};
    /// Where the mover and the neighbor are predicted to be at the contact, as the solver
    /// predicts them: under Original the mover at its step and the neighbor at its own, which
    /// may be another one (kinetra::SteeringForces::encounter).
    kinetra::Vec2 mover{}, other{};
};

/// What one mover's steering took into account in the last tick: the debug layer AIDS.
/// Recording it changes no decision.
struct MoverAids {
    /// Where the mover was when it steered, in millimeters.
    kinetra::Vec2 position{};
    /// The velocity its steering aims for without neighbors, the arrival toward its target, in
    /// millimeters per step: kinetra::SteeringForces::desired or kinetra::SteerForces::desired
    /// of the solver its profile steers with.
    kinetra::Vec2 wanted{};
    /// The neighbor its steering answers: under Original the one priority steering predicts
    /// to overlap soonest, under Improved the obstacle of steering's nearest hit, under
    /// Reciprocal the one that touches first at the current velocities
    /// (kinetra::first_contact()). Empty for none, and always under Experimental RVO, whose
    /// tangent steering names none.
    std::optional<MoverEncounter> encounter;
    /// Half the side of the square around `position` in which steering takes movers, and the
    /// distance within which it takes borders, in millimeters.
    float range{}, border_range{};
    /// The movers it took, by index in Simulation::fleet().movers, and the borders, by index in
    /// Simulation::floor_plan().borders(), in the order it took them.
    std::vector<std::size_t> movers, borders;
};

} // namespace i4sim
