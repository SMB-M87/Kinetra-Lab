#pragma once

#include <kinetra/simulation/distance_field.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/navigation.h>
#include <kinetra/simulation/path_smoothing.h>
#include <kinetra/simulation/state_text.h>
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

/// A field an agent steers along: the field, and where its raster lies in the simulation's
/// coordinates (a position is turned into the field's own by subtracting `origin`).
struct FlowGuide {
    const kinetra::DistanceField *field{};
    kinetra::Vec2 origin{};
    /// The group's anchor goal, the field's sources and how near the anchor the field ends:
    /// the radius plus the farthest of the group's goals from the anchor, the edge of the group.
    kinetra::Vec2 anchor{};
    const std::vector<kinetra::Vec2> *goals{};
    float reach{};
    /// The raster's cell, in world units.
    float cell{};

    /// The unit direction of descent at `position`, in the simulation's coordinates; zero
    /// where the field has none (kinetra::DistanceField::direction()).
    kinetra::Vec2 direction(kinetra::Vec2 position) const { return field->direction(position - origin); }
    /// Whether `position` lies within `reach` of the anchor, at the edge of the group: the agent
    /// leaves the field there for a route of its own, so the agents spread over the ways in.
    bool reached(kinetra::Vec2 position) const;
    /// Whether `position` lies within a cell of one of the field's sources, the bottom of the
    /// field: an agent there plans a route of its own at once, the safety net (settled with
    /// the coordinator on 2026-12-05).
    bool bottom(kinetra::Vec2 position) const;
};

/// Demo's flow fields for crowds heading to one place (#247, step 11): one
/// kinetra::DistanceField serves every agent of a destination group instead of a route each.
///
/// The fields march over a raster of the navigation's grid points: a kinetra::WeightedGrid of
/// cells one resolution wide around each grid point (TerrainStreamer::corridor_grid()), a cell
/// blocked where the agents' clearance envelope covers its point (Navigation::clear() of the
/// point with itself). Destination groups form around anchors (settled with the coordinator and
/// the user on 2026-12-05): the first traveller, in the agents' order, without a field anchors
/// one, which takes every later traveller without a field whose goal lies within `radius` of the
/// anchor's goal; a group of at least `agents` travellers gets one field that marches from all
/// its goals at once (kinetra::DistanceField of several goals). The field ends at the edge of
/// the group, `radius` beyond its goal farthest from the anchor: there each agent leaves it for
/// a route of its own, so the crowd spreads over the ways in. A kept field keeps its group:
/// every traveller without a field whose goal lies within `radius` of its anchor, so a field
/// lasts while its crowd arrives, and goes when none of its travellers is left. A radius of
/// zero groups equal goals alone, one field per goal shared, the design's D7. Every field and
/// the raster are built anew when the navigation changes. Deterministic: the same navigation
/// and travellers give the same fields, bit for bit.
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

    /// Writes what changes while it runs to `out`, as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote into one built with the same rules. Throws
    /// std::runtime_error for text it did not write.
    void restore_state(kinetra::StateReader &in);

  private:
    struct Field {
        kinetra::Vec2 anchor;
        std::vector<kinetra::Vec2> goals;
        float reach;
        kinetra::DistanceField field;
    };
    /// The raster of the navigation, built at the first field it needs.
    std::optional<kinetra::WeightedGrid> raster_;
    /// The extent raster_ was built with, for a restore to build it again.
    kinetra::Vec2 raster_extent_{};
    kinetra::Vec2 origin_{};
    std::optional<std::uint64_t> revision_;
    std::vector<Field> fields_;
};

} // namespace demo
