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
#include <utility>
#include <vector>

namespace demo {

struct FlowTraveller {
    kinetra::Vec2 position, goal;
};

struct FlowField {
    kinetra::Vec2 anchor;
    std::vector<kinetra::Vec2> goals;
    float reach;
    std::optional<kinetra::DistanceField> distances{};
    std::vector<kinetra::Vec2> ahead{};

    const kinetra::DistanceField &marched(const kinetra::WeightedGrid &raster, kinetra::Vec2 origin);
};

struct FlowGuide {
    FlowField *field{};
    const kinetra::WeightedGrid *raster{};
    kinetra::Vec2 origin{};
    kinetra::Vec2 anchor{};
    float reach{};
    float cell{};

    void walk(kinetra::Vec2 position, float length, std::vector<kinetra::Vec2> &route) const {
        field->marched(*raster, origin).walk(position - origin, length, cell / 2, route);
        for (auto &point : route)
            point += origin;
    }
    kinetra::Vec2 direction(kinetra::Vec2 position) const {
        return field->marched(*raster, origin).direction(position - origin);
    }
    bool covers(kinetra::Vec2 position) const { return raster->cell(position - origin) >= 0; }
    bool reached(kinetra::Vec2 position) const;
    bool bottom(kinetra::Vec2 position) const;
};

class FlowFields {
  public:
    std::size_t update(const kinetra::Navigation &navigation, kinetra::CorridorGrid grid, kinetra::Aabb area,
                       std::uint64_t revision, std::span<const FlowTraveller> travellers, int agents,
                       float radius, std::vector<std::optional<FlowGuide>> &guides);
    std::size_t size() const { return fields_.size(); }
    void clear();

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    std::size_t assign(const kinetra::Navigation &navigation, kinetra::CorridorGrid grid, kinetra::Aabb area,
                       std::span<const FlowTraveller> travellers, int agents, float radius);

    std::optional<kinetra::WeightedGrid> raster_;
    kinetra::Vec2 raster_extent_{};
    kinetra::Vec2 origin_{};
    std::optional<std::uint64_t> revision_;
    std::vector<FlowField> fields_;
    std::vector<kinetra::Vec2> goals_;
    std::vector<std::optional<std::size_t>> field_of_;
    std::optional<std::pair<int, float>> settled_;
};

}
