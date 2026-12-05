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
/// coordinates, so that a position is turned into the field's own by subtracting `origin`, and
/// how near the field's goal, in the simulation's coordinates, the agent leaves the field for
/// a route of its own.
struct FlowGuide {
    const kinetra::DistanceField *field{};
    kinetra::Vec2 origin{};
    kinetra::Vec2 goal{};
    float reach{};

    /// Whether `position` lies within `reach` of the field's goal: the agent plans its own
    /// route from here.
    bool reached(kinetra::Vec2 position) const { return kinetra::length(goal - position) <= reach; }

    /// The unit direction of descent at `position`, in the simulation's coordinates; zero
    /// where the field has none (kinetra::DistanceField::direction()).
    kinetra::Vec2 direction(kinetra::Vec2 position) const { return field->direction(position - origin); }
};

/// Demo's flow fields for crowds heading to one place (#247, step 11): one
/// kinetra::DistanceField serves every agent of a destination group instead of a route each.
///
/// The fields march over a raster of the navigation's grid points: a kinetra::WeightedGrid of
/// cells one resolution wide around each grid point (TerrainStreamer::corridor_grid()), a cell
/// blocked where the agents' clearance envelope covers its point (Navigation::clear() of the
/// point with itself). A destination group is the goals of travelling agents that lie within
/// `radius` of one another, transitively; a group of at least `agents` travellers gets a field
/// to its middle goal, the one nearest the mean of its goals (the first such in the agents'
/// order), and its agents leave the field within the group's reach of that goal: `radius`
/// plus the farthest of the group's goals from it. Fields are kept while their goal is a
/// group's and dropped otherwise, and every field and the raster are built anew when the
/// navigation changes. Deterministic: the same navigation and travellers give the same fields,
/// bit for bit.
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
        kinetra::Vec2 goal;
        kinetra::DistanceField field;
    };
    /// The raster of the navigation, built at the first field it needs.
    std::optional<kinetra::WeightedGrid> raster_;
    kinetra::Vec2 origin_{};
    std::optional<std::uint64_t> revision_;
    std::vector<Field> fields_;
};

} // namespace demo
