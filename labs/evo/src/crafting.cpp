#include "evo/world.h"

#include <kinetra/simulation/random.h>

#include <algorithm>

namespace evo {
namespace {
constexpr float site_exploration = .20f;
constexpr int initial_stones = 24, stones_per_wedge = 2, wedge_damage = 3;
/// A work site sits off the wall to leave room for steering around obstacles. Reach,
/// the setback and the pickup distance are in body radii.
constexpr float work_setback = 3.f, work_reach = 2.5f, pickup_reach = 2.f;
/// Below this share of its starting energy a grazer goes back to looking for food.
constexpr float work_energy_share = .65f;
/// Simulated seconds to pull a wedge free after a failed placement.
constexpr double retrieve_seconds = .5;

std::size_t site_index(WedgeSite site) {
    return static_cast<std::size_t>(site);
}
} // namespace

WedgeSite WedgeMemory::choose(std::mt19937 &random) const {
    if (value_[0] == value_[1] || kinetra::uniform_unit(random) < site_exploration)
        return static_cast<WedgeSite>(kinetra::uniform_index(random, 2));
    return value_[0] > value_[1] ? WedgeSite::gate : WedgeSite::wall;
}

void WedgeMemory::observe(WedgeSite site, bool advanced, float rate) {
    auto &value = value_[site_index(site)];
    const float reward = advanced ? 1.f : -1.f;
    value += rate * (reward - value);
}

int World::rift_damage() const {
    // Useful placements are capped by the opening threshold, so their count fits in an int.
    return std::min(rift_hits_to_open, rift_hits_ + static_cast<int>(tally_.useful_wedges) * wedge_damage);
}

void World::set_up_crafting() {
    const auto gate = *rift_gate_;
    const float x = bounds_.max.x - work_setback * settings_.creature_radius;
    const kinetra::Vec2 gate_site{x, gate.center().y}, wall_site{x, (gate.max.y + bounds_.max.y) / 2};
    work_sites_ = std::array{gate_site, wall_site};
    add_stones(initial_stones);
}

void World::add_stones(int count) {
    for (int i = 0; i < count; ++i)
        stones_.push_back(free_point(settings_.creature_radius));
}

bool World::can_work(const Creature &creature) const {
    return work_sites_ && creature.role == Role::grazer &&
           creature.energy >= settings_.birth_energy * work_energy_share;
}

std::optional<std::size_t> World::nearest_stone(kinetra::Vec2 position, float reach) const {
    std::optional<std::size_t> nearest;
    for (std::size_t index = 0; index < stones_.size(); ++index) {
        const float distance = kinetra::distance(stones_[index], position);
        if (distance < reach) {
            nearest = index;
            reach = distance;
        }
    }
    return nearest;
}

std::optional<kinetra::Vec2> World::work_target(const Creature &creature, float reach) const {
    if (!can_work(creature))
        return std::nullopt;
    if (creature.crafting.materials == Materials::wedge)
        return (*work_sites_)[site_index(creature.crafting.destination)];
    if (const auto stone = nearest_stone(creature.position, reach))
        return stones_[*stone];
    return std::nullopt;
}

void World::work(Creature &creature) {
    if (!can_work(creature) || rift_damage() >= rift_hits_to_open)
        return;
    auto &craft = creature.crafting;
    switch (craft.materials) {
    case Materials::empty:
    case Materials::one_stone:
        if (const auto stone = nearest_stone(creature.position, pickup_reach * settings_.creature_radius)) {
            stones_[*stone] = stones_.back();
            stones_.pop_back();
            craft.materials =
                craft.materials == Materials::empty ? Materials::one_stone : Materials::two_stones;
            ++tally_.stones_collected;
        }
        break;
    case Materials::two_stones:
        craft.materials = Materials::wedge;
        craft.destination = craft.memory.choose(tool_choice_);
        ++tally_.wedges_crafted;
        break;
    case Materials::wedge:
        if (seconds() >= craft.ready_at &&
            kinetra::distance(creature.position, (*work_sites_)[site_index(craft.destination)]) <
                work_reach * settings_.creature_radius) {
            const bool advanced = craft.destination == WedgeSite::gate;
            ++tally_.wedges_used;
            craft.memory.observe(craft.destination, advanced, settings_.experience_rate);
            if (advanced) {
                ++tally_.useful_wedges;
                craft.materials = Materials::empty;
                // Replace the spent material where it can be gathered again.
                add_stones(stones_per_wedge);
            } else {
                // A failed placement can teach this creature where to carry the same wedge next.
                craft.destination = craft.memory.choose(tool_choice_);
                craft.ready_at = seconds() + retrieve_seconds;
            }
        }
        break;
    }
}

void World::drop_materials(const Creature &creature) {
    switch (creature.crafting.materials) {
    case Materials::two_stones:
    case Materials::wedge:
        stones_.push_back(creature.position);
        [[fallthrough]];
    case Materials::one_stone:
        stones_.push_back(creature.position);
        break;
    case Materials::empty:
        break;
    }
}

} // namespace evo
