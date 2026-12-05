#pragma once

#include <kinetra/simulation/distance_field.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/navigation.h>
#include <kinetra/simulation/path_smoothing.h>
#include <kinetra/simulation/weighted_grid.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace demo {

/// What a travelling agent asks the flow fields: where it is and where it goes.
struct FlowTraveller {
    kinetra::Vec2 position, goal;
};

/// A field an agent steers along: the field, where its raster lies in the simulation's
/// coordinates (a position is turned into the field's own by subtracting `origin`), the goals
/// of its group, which are its sources, the group's radius and the raster's cell.
struct FlowGuide {
    const kinetra::DistanceField *field{};
    kinetra::Vec2 origin{};
    const std::vector<kinetra::Vec2> *goals{};
    float radius{};
    float cell{};

    /// The unit direction of descent at `position`, in the simulation's coordinates; zero
    /// where the field has none (kinetra::DistanceField::direction()).
    kinetra::Vec2 direction(kinetra::Vec2 position) const { return field->direction(position - origin); }
    /// Whether `position` lies within the radius of `own_goal`: the agent leaves the field
    /// there for a route of its own, the last metre.
    bool reached(kinetra::Vec2 position, kinetra::Vec2 own_goal) const;
    /// Whether `position` lies within a cell of one of the group's goals, the bottom of the
    /// field: an agent there that has not reached its own goal plans a route of its own at
    /// once, the safety net (settled with the coordinator on 2026-12-05).
    bool bottom(kinetra::Vec2 position) const;
};

/// Demo's flow fields for crowds heading to one place (#247, step 11): one
/// kinetra::DistanceField serves every agent of a destination group instead of a route each.
///
/// The fields march over a raster of the navigation's grid points: a kinetra::WeightedGrid of
/// cells one resolution wide around each grid point (TerrainStreamer::corridor_grid()), a cell
/// blocked where the agents' clearance envelope covers its point (Navigation::clear() of the
/// point with itself). Destination groups form around anchors (settled with the coordinator on
/// 2026-12-05): the first traveller, in the agents' order, that no group holds yet anchors one,
/// which takes every later traveller without a group whose goal lies within `radius` of the
/// anchor's goal, so every goal of a group lies within the radius of its anchor. A group of at
/// least `agents` travellers gets one field that marches from all its goals at once
/// (kinetra::DistanceField of several goals), so each agent descends to the group's goal nearest
/// it and the crowd spreads over the group. A radius of zero groups equal goals alone, one field
/// per goal shared, as the design's D7 says. Fields are kept while a group has the same goals and
/// dropped otherwise, and every field and the raster are built anew when the navigation
/// changes. Deterministic: the same navigation and travellers give the same fields, bit for
/// bit.
class FlowFields {
  public:
    /// Rebuilds what `travellers` need, parallel to them: for each, the guide of its group's
    /// field, or none. `navigation` with its corridor raster `grid` and the rectangle `area`
    /// it was rebuilt for, and `revision`, which changes whenever the navigation does.
    /// Returns the fields built in this call. Throws std::invalid_argument for an `agents`
    /// below 2 or a negative or nonfinite `radius`.
    std::size_t update(const kinetra::Navigation &navigation, kinetra::CorridorGrid grid, kinetra::Aabb area,
                       std::uint64_t revision, std::span<const FlowTraveller> travellers, int agents,
                       float radius, std::vector<std::optional<FlowGuide>> &guides);
    /// The fields kept, for drawing and tests.
    std::size_t size() const { return fields_.size(); }
    /// Drops every field and the raster.
    void clear();

  private:
    struct Field {
        std::vector<kinetra::Vec2> goals;
        kinetra::DistanceField field;
    };
    /// The raster of the navigation, built at the first field it needs.
    std::optional<kinetra::WeightedGrid> raster_;
    kinetra::Vec2 origin_{};
    std::optional<std::uint64_t> revision_;
    std::vector<Field> fields_;
};

} // namespace demo
