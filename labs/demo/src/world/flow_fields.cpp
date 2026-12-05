#include "demo/world/flow_fields.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace demo {

bool FlowGuide::reached(kinetra::Vec2 position, kinetra::Vec2 own_goal) const {
    return kinetra::length(own_goal - position) <= radius;
}

bool FlowGuide::bottom(kinetra::Vec2 position) const {
    return std::any_of(goals->begin(), goals->end(),
                       [&](kinetra::Vec2 goal) { return kinetra::length(goal - position) <= cell; });
}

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
    // Destination groups around anchors (settled with the coordinator on 2026-12-05): the
    // first traveller in the agents' order that no group holds yet anchors a group, which
    // takes every later traveller without one whose goal lies within the radius of the
    // anchor's goal.
    std::vector<std::optional<std::size_t>> group_of(travellers.size());
    std::vector<std::vector<std::size_t>> groups;
    for (std::size_t anchor = 0; anchor < travellers.size(); ++anchor) {
        if (group_of[anchor])
            continue;
        std::vector<std::size_t> members{anchor};
        group_of[anchor] = groups.size();
        for (std::size_t other = anchor + 1; other < travellers.size(); ++other)
            if (!group_of[other] &&
                kinetra::length(travellers[other].goal - travellers[anchor].goal) <= radius) {
                group_of[other] = groups.size();
                members.push_back(other);
            }
        groups.push_back(std::move(members));
    }

    std::size_t built = 0;
    std::vector<bool> used(fields_.size(), false);
    std::vector<std::optional<std::size_t>> field_of_group(groups.size());
    for (std::size_t g = 0; g < groups.size(); ++g) {
        if (groups[g].size() < std::size_t(agents))
            continue;
        // The field marches from every goal of the group, in the agents' order.
        std::vector<kinetra::Vec2> goals;
        for (const auto member : groups[g])
            goals.push_back(travellers[member].goal);
        auto kept = std::find_if(fields_.begin(), fields_.end(),
                                 [&](const Field &field) { return field.goals == goals; });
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
            std::vector<kinetra::Vec2> local;
            for (const auto goal : goals)
                local.push_back(goal - origin_);
            fields_.push_back(
                {goals, kinetra::DistanceField(*raster_, std::span<const kinetra::Vec2>(local))});
            used.push_back(false);
            kept = fields_.end() - 1;
            ++built;
        }
        const auto index = std::size_t(kept - fields_.begin());
        used[index] = true;
        field_of_group[g] = index;
    }
    // Fields whose group ended go; the others keep their order.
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
        if (const auto index = field_of_group[*group_of[i]]) {
            const auto &field = fields_[moved[*index]];
            guides[i] = FlowGuide{&field.field, origin_, &field.goals, radius, grid.cell.x};
        }
    return built;
}
} // namespace demo
