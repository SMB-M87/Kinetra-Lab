#include "demo/world/flow_fields.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace demo {

bool FlowGuide::reached(kinetra::Vec2 position) const {
    return kinetra::length(anchor - position) <= reach;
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
    const auto near = [&](kinetra::Vec2 goal, kinetra::Vec2 anchor) {
        return kinetra::length(goal - anchor) <= radius;
    };
    std::vector<std::optional<std::size_t>> field_of(travellers.size());
    // A kept field keeps its group: every traveller without a field whose goal lies within the
    // radius of its anchor, so a field lasts while its crowd arrives and is not built again at
    // each arrival. It goes when no traveller is left in its group.
    std::vector<Field> kept;
    for (auto &field : fields_) {
        bool members = false;
        for (std::size_t i = 0; i < travellers.size(); ++i)
            if (!field_of[i] && near(travellers[i].goal, field.anchor)) {
                field_of[i] = kept.size();
                members = true;
            }
        if (members)
            kept.push_back(std::move(field));
    }
    fields_ = std::move(kept);
    // New groups form around anchors (settled with the coordinator on 2026-12-05): the first
    // traveller, in the agents' order, without a field anchors one, which takes every later
    // traveller without a field whose goal lies within the radius of the anchor's goal; a group
    // of at least `agents` gets a field.
    std::size_t built = 0;
    std::vector<bool> grouped(travellers.size(), false);
    for (std::size_t anchor = 0; anchor < travellers.size(); ++anchor) {
        if (field_of[anchor] || grouped[anchor])
            continue;
        std::vector<std::size_t> members{anchor};
        for (std::size_t other = anchor + 1; other < travellers.size(); ++other)
            if (!field_of[other] && !grouped[other] && near(travellers[other].goal, travellers[anchor].goal))
                members.push_back(other);
        for (const auto member : members)
            grouped[member] = true;
        if (members.size() < std::size_t(agents))
            continue;
        if (!raster_) {
            // One cell around each grid point of the navigation, covering its area; a cell is
            // blocked where the clearance envelope covers its point.
            origin_ = grid.origin;
            raster_extent_ = area.max - area.min + grid.cell * 1.25f;
            raster_.emplace(raster_extent_, grid.cell);
            for (int cell = 0; cell < raster_->width() * raster_->height(); ++cell) {
                const kinetra::Vec2 point = raster_->center(cell) + origin_;
                if (!navigation.clear(point, point))
                    raster_->block(cell);
            }
        }
        const kinetra::Vec2 goal = travellers[anchor].goal;
        // The field ends at the edge of the group: the radius beyond its farthest goal.
        float reach = radius;
        std::vector<kinetra::Vec2> goals;
        for (const auto member : members) {
            goals.push_back(travellers[member].goal);
            reach = std::max(reach, radius + kinetra::length(travellers[member].goal - goal));
        }
        // The field marches from every goal of the group (kinetra::DistanceField of several
        // goals), which measured better than from the anchor alone (#247, step 11).
        std::vector<kinetra::Vec2> local;
        for (const auto source : goals)
            local.push_back(source - origin_);
        for (const auto member : members)
            field_of[member] = fields_.size();
        fields_.push_back(
            {goal, goals, reach, kinetra::DistanceField(*raster_, std::span<const kinetra::Vec2>(local))});
        ++built;
    }
    guides.assign(travellers.size(), std::nullopt);
    for (std::size_t i = 0; i < travellers.size(); ++i)
        if (field_of[i]) {
            const auto &field = fields_[*field_of[i]];
            guides[i] =
                FlowGuide{&field.field, origin_, field.anchor, &field.goals, field.reach, grid.cell.x};
        }
    return built;
}
} // namespace demo
