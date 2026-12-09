#pragma once

#include "evo/brain.h"

#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/math.h>

#include <cstdint>
#include <optional>
#include <span>

namespace evo {

/// A moving body near a sensing one: its center and radius in world units, whether it
/// hunts, which the hunter senses tell apart, and how loud it calls (Action::call), zero or
/// below for silent.
struct Neighbor {
    kinetra::Vec2 position;
    float radius{};
    bool hunter{};
    float call{};
    /// The caller's identity when the sensing scene has creature IDs.
    std::optional<std::uint32_t> id{};
    /// Its velocity in world units per second, and whether it is of the sensor's own tribe:
    /// what a mind's attention sees of it (evo::objects), not the senses.
    kinetra::Vec2 velocity{};
    bool kin{};
};

/// The body that senses, in world units and seconds. A creature of this lab and an agent of
/// another lab are described alike, which is what lets one learn from the other.
struct Sensor {
    kinetra::Vec2 position, velocity;
    /// Unit vector of the way it faces (facing()).
    kinetra::Vec2 facing{1, 0};
    /// Body radius, positive.
    float radius{0.5f};
    /// Top speed, positive: the speed sense is a share of it.
    float max_speed{1};
    /// 0 with a full store of energy, 1 with an empty one.
    float hunger{};
    /// The point it is drawn to: food for a creature, where it is heading for a teacher.
    std::optional<kinetra::Vec2> attractor;
};

/// How far the senses reach: `radii` body radii beyond the sensor's own surface, and calls
/// `hearing_radii`.
struct SenseRange {
    float radii{12}, hearing_radii{24};
};

/// Which way a body faces: along `velocity` while it moves faster than a twentieth of
/// `max_speed`, otherwise `previous`. A creature turns with its travel and keeps its last
/// direction while it stands.
kinetra::Vec2 facing(kinetra::Vec2 velocity, float max_speed, kinetra::Vec2 previous);

/// `world`, a direction or velocity in world axes, in the frame of a body that faces along the
/// unit vector `facing`: x forward, y to the left.
kinetra::Vec2 to_body(kinetra::Vec2 world, kinetra::Vec2 facing);
/// The inverse of to_body().
kinetra::Vec2 to_world(kinetra::Vec2 body, kinetra::Vec2 facing);

/// The sector of evo::senses that the body-frame direction `direction` lies in, 0 to 7;
/// sector 0 for a zero direction.
std::size_t sector_of(kinetra::Vec2 direction);

/// What `sensor` perceives among `neighbors`, which must not hold the sensor itself, and the
/// fixed `obstacles`. A neighbor or obstacle counts in the sector its nearest point lies in,
/// with the gap between the two surfaces; one that the sensor overlaps counts as touching,
/// in the sector of its center. A hunter among the neighbors counts in the neighbor senses and
/// in the hunter senses alike. Of the neighbors that call, the loudest as heard decides the
/// hearing senses, also beyond sight. The first of equals wins. If `heard_from` is given,
/// it receives that neighbor's ID, or no ID when there is no audible, identified caller.
/// Obstacle distances are Kinetra's (kinetra::distance, GJK). Throws std::invalid_argument
/// for an invalid obstacle shape.
///
/// If `objects` is given, it receives the objects a mind can attend to (evo::objects): the
/// nearest objects::slots of the attractor, the neighbors and the burning `fires` (points)
/// that lie within the sense range, nearest first, the first of equals first in that order;
/// the slots beyond are empty. A neighbor's distance is the gap between the two surfaces, the
/// attractor's and a fire's that from the sensor's center, as the attractor sense measures. A teacher's scene
/// fills them as a creature's does.
Senses sense(const Sensor &sensor, std::span<const Neighbor> neighbors,
             std::span<const kinetra::ConvexShape> obstacles, SenseRange range = {},
             std::optional<std::uint32_t> *heard_from = nullptr, Objects *objects = nullptr,
             std::span<const kinetra::Vec2> fires = {});

} // namespace evo
