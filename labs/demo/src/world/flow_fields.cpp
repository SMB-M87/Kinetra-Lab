#include "demo/world/flow_fields.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <stdexcept>
#include <utility>

namespace demo {

const kinetra::DistanceField &FlowField::marched(const kinetra::WeightedGrid &raster, kinetra::Vec2 origin) {
    if (!distances) {
        std::vector<kinetra::Vec2> local;
        for (const auto goal : goals)
            local.push_back(goal - origin);
        distances.emplace(raster, std::span<const kinetra::Vec2>(local));
    }
    return *distances;
}

bool FlowGuide::reached(kinetra::Vec2 position) const {
    return kinetra::length(anchor - position) <= reach;
}

bool FlowGuide::bottom(kinetra::Vec2 position) const {
    return std::any_of(field->goals.begin(), field->goals.end(),
                       [&](kinetra::Vec2 goal) { return kinetra::length(goal - position) <= cell; });
}

void FlowFields::clear() {
    raster_.reset();
    revision_.reset();
    fields_.clear();
    settled_.reset();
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
        settled_.reset();
        revision_ = revision;
    }
    const bool same = settled_ == std::pair{agents, radius} &&
                      std::ranges::equal(travellers, goals_, std::ranges::equal_to{}, &FlowTraveller::goal);
    const std::size_t built = same ? 0 : assign(navigation, grid, area, travellers, agents, radius);
    guides.assign(travellers.size(), std::nullopt);
    for (std::size_t i = 0; i < travellers.size(); ++i)
        if (field_of_[i]) {
            auto &field = fields_[*field_of_[i]];
            guides[i] = FlowGuide{&field, &*raster_, origin_, field.anchor, field.reach, grid.cell.x};
        }
    return built;
}

std::size_t FlowFields::assign(const kinetra::Navigation &navigation, kinetra::CorridorGrid grid,
                               kinetra::Aabb area, std::span<const FlowTraveller> travellers, int agents,
                               float radius) {
    const auto near = [&](kinetra::Vec2 goal, kinetra::Vec2 anchor) {
        return kinetra::length(goal - anchor) <= radius;
    };
    const std::size_t before = fields_.size();
    field_of_.assign(travellers.size(), std::nullopt);
    std::vector<FlowField> kept;
    for (auto &field : fields_) {
        bool members = false;
        for (std::size_t i = 0; i < travellers.size(); ++i)
            if (!field_of_[i] && near(travellers[i].goal, field.anchor)) {
                field_of_[i] = kept.size();
                members = true;
            }
        if (members)
            kept.push_back(std::move(field));
    }
    fields_ = std::move(kept);
    settled_.reset();
    if (fields_.size() == before)
        settled_.emplace(agents, radius);
    goals_.clear();
    for (const auto &traveller : travellers)
        goals_.push_back(traveller.goal);
    std::size_t built = 0;
    std::vector<bool> grouped(travellers.size(), false);
    for (std::size_t anchor = 0; anchor < travellers.size(); ++anchor) {
        if (field_of_[anchor] || grouped[anchor])
            continue;
        std::vector<std::size_t> members{anchor};
        for (std::size_t other = anchor + 1; other < travellers.size(); ++other)
            if (!field_of_[other] && !grouped[other] && near(travellers[other].goal, travellers[anchor].goal))
                members.push_back(other);
        for (const auto member : members)
            grouped[member] = true;
        if (members.size() < std::size_t(agents))
            continue;
        if (!raster_) {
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
        float reach = radius;
        std::vector<kinetra::Vec2> goals;
        for (const auto member : members) {
            goals.push_back(travellers[member].goal);
            reach = std::max(reach, radius + kinetra::length(travellers[member].goal - goal));
        }
        for (const auto member : members)
            field_of_[member] = fields_.size();
        fields_.push_back({goal, std::move(goals), reach, std::nullopt});
        ++built;
        settled_.reset();
    }
    return built;
}
}
