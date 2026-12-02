#pragma once

#include <kinetra/simulation/diagnostic_record.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/steering.h>

#include <optional>
#include <vector>

namespace demo {

/// A neighbor that a body's steering took into account: a circle around it, in world units.
struct SensedBody {
    kinetra::Vec2 center{};
    float radius{};
};

/// The predicted first contact that a body's steering answers, in world units and seconds.
struct EncounterAid {
    /// Seconds until the contact; zero for a pair that touches already.
    float time{};
    /// Where the body is predicted to be at the contact.
    kinetra::Vec2 agent{};
    /// Where the neighbor stood when the body steered.
    kinetra::Vec2 neighbor{};
    /// The neighbor placed where it is predicted to be at the contact, for its outline:
    /// under legacy steering the obstacle's own body, under reciprocal avoidance the shape
    /// that avoidance gives it: a mover's bounding circle, a terrain box as itself, other
    /// terrain as its bounding circle.
    kinetra::Body other{};
};

/// What one body's steering took into account in the last tick: the debug layer AIDS.
/// Recording it changes no motion.
struct MotionAids {
    /// Where the body was when it steered.
    kinetra::Vec2 position{};
    /// The velocity its steering aims for without neighbors: kinetra::SteerForces::desired,
    /// the arrival toward its target, in units per second.
    kinetra::Vec2 wanted{};
    /// The neighbor its avoidance answers: under legacy steering the obstacle of
    /// kinetra::steer_forces()' nearest hit, under reciprocal avoidance the neighbor that
    /// touches first at the current velocities (kinetra::first_contact()). Empty for none.
    std::optional<EncounterAid> encounter;
    /// Half the side of the square around `position` in which steering takes moving
    /// neighbors, and of the one in which it takes terrain; zero when it takes no terrain.
    float range{}, terrain_range{};
    /// The neighbors it took, moving bodies and terrain, in the order it took them.
    std::vector<SensedBody> sensed;
};

/// What the steering of the last tick recorded per body, for the views that draw it: the
/// steering forces of every steered body while forces are recorded, and the motion aids of the
/// aided bodies, by handle (Kinetra's [diagnostic record](kinetra/simulation/diagnostic_record.h)).
///
/// Under kinetra::AidedBodies::selected the aided body is the selected agent's; under
/// kinetra::AidedBodies::all every steered body: the awake agents and the player while it walks
/// to a goal. The forces of a body are the parts of the steering that set its acceleration.
/// Legacy steering: kinetra::steer_forces(). Reciprocal avoidance: `seek` is the acceleration
/// avoid_collisions() chooses with no neighbor, `avoidance` the result less `seek`,
/// `separation` zero. A body that was not steered (asleep, a prop, the player under manual
/// control, terrain) has neither. Simulation::update() begins it for the tick's movers and
/// keeps their inputs; streaming forgets it when it changes the movers. Recording changes no
/// motion.
using SteeringRecord = kinetra::DiagnosticRecord<MotionAids, kinetra::SteerForces>;

} // namespace demo
