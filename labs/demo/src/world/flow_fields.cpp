#include "demo/world/flow_fields.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>

namespace demo {
namespace {
/// The root of `i` in `parent`, a union-find forest, halving the path on the way.
std::size_t root(std::vector<std::size_t> &parent, std::size_t i) {
    while (parent[i] != i) {
        parent[i] = parent[parent[i]];
        i = parent[i];
    }
    return i;
}
} // namespace

void FlowFields::clear() {
    raster_.reset();
    revision_.reset();
    fields_.clear();
}

std::size_t FlowFields::update(const kinetra::Navigation &navigation, kinetra::CorridorGrid grid,
                               kinetra::Aabb area, std::uint64_t revision,
                               std::span<const FlowTraveller> travellers, int agents, float radius,
                               std::vector<std::optional<FlowGuide>> &guides) {
    if (agents < 2 || !std::isfinite(radius) || radius < 0)
        throw std::invalid_argument(
            "Flow fields need at least two agents per field and a finite radius of zero "
            "or more");
    if (revision_ != revision) {
        raster_.reset();
        fields_.clear();
        revision_ = revision;
    }
    // Destination groups: goals within the radius of one another, transitively. A group is
    // named by its first traveller, so the order of the travellers decides.
    std::vector<std::size_t> parent(travellers.size());
    std::iota(parent.begin(), parent.end(), std::size_t{0});
    for (std::size_t i = 0; i < travellers.size(); ++i)
        for (std::size_t j = 0; j < i; ++j)
            if (kinetra::length(travellers[i].goal - travellers[j].goal) <= radius) {
                const auto a = root(parent, i), b = root(parent, j);
                parent[std::max(a, b)] = std::min(a, b);
            }
    std::vector<std::size_t> members(travellers.size(), 0);
    for (std::size_t i = 0; i < travellers.size(); ++i)
        ++members[root(parent, i)];

    // Each group's middle goal, the one nearest the mean of its goals, and its reach.
    std::vector<kinetra::Vec2> sum(travellers.size());
    for (std::size_t i = 0; i < travellers.size(); ++i)
        sum[root(parent, i)] += travellers[i].goal;
    std::vector<std::optional<std::size_t>> middle(travellers.size());
    for (std::size_t i = 0; i < travellers.size(); ++i) {
        const auto group = root(parent, i);
        const kinetra::Vec2 mean = sum[group] / float(members[group]);
        if (!middle[group] || kinetra::length(travellers[i].goal - mean) <
                                  kinetra::length(travellers[*middle[group]].goal - mean))
            middle[group] = i;
    }
    std::vector<float> reach(travellers.size(), radius);
    for (std::size_t i = 0; i < travellers.size(); ++i) {
        const auto group = root(parent, i);
        reach[group] = std::max(
            reach[group], radius + kinetra::length(travellers[i].goal - travellers[*middle[group]].goal));
    }

    std::size_t built = 0;
    std::vector<bool> used(fields_.size(), false);
    std::vector<std::optional<std::size_t>> field_of(travellers.size());
    for (std::size_t i = 0; i < travellers.size(); ++i) {
        const auto first = root(parent, i);
        if (first != i || members[first] < std::size_t(agents))
            continue;
        const kinetra::Vec2 goal = travellers[*middle[first]].goal;
        auto kept = std::find_if(fields_.begin(), fields_.end(),
                                 [&](const Field &field) { return field.goal == goal; });
        if (kept == fields_.end()) {
            if (!raster_) {
                // One cell around each grid point of the navigation, covering its area; a cell
                // is blocked where the clearance envelope covers its point.
                origin_ = grid.origin;
                raster_.emplace(area.max - area.min + grid.cell * 1.25f, grid.cell);
                for (int cell = 0; cell < raster_->width() * raster_->height(); ++cell) {
                    const kinetra::Vec2 point = raster_->center(cell) + origin_;
                    if (!navigation.clear(point, point))
                        raster_->block(cell);
                }
            }
            fields_.push_back({goal, kinetra::DistanceField(*raster_, goal - origin_)});
            used.push_back(false);
            kept = fields_.end() - 1;
            ++built;
        }
        const auto index = std::size_t(kept - fields_.begin());
        used[index] = true;
        field_of[first] = index;
    }
    // Fields whose group ended go.
    std::vector<Field> kept_fields;
    std::vector<std::size_t> moved(fields_.size(), 0);
    for (std::size_t f = 0; f < fields_.size(); ++f)
        if (used[f]) {
            moved[f] = kept_fields.size();
            kept_fields.push_back(std::move(fields_[f]));
        }
    fields_ = std::move(kept_fields);
    guides.assign(travellers.size(), std::nullopt);
    for (std::size_t i = 0; i < travellers.size(); ++i)
        if (const auto index = field_of[root(parent, i)])
            guides[i] = FlowGuide{&fields_[moved[*index]].field, origin_, fields_[moved[*index]].goal,
                                  reach[root(parent, i)]};
    return built;
}
} // namespace demo
