#include "evo/lineage.h"

#include <algorithm>

namespace evo {

std::optional<std::size_t> Lineage::place_of(std::uint32_t id) const {
    const auto found = std::ranges::lower_bound(kin_, id, {}, &Kin::id);
    if (found == kin_.end() || found->id != id)
        return std::nullopt;
    return static_cast<std::size_t>(found - kin_.begin());
}

void Lineage::bury(const World &world) {
    for (const auto &death : world.deaths()) {
        const auto place = death.role == Role::grazer ? place_of(death.id) : std::nullopt;
        if (!place || kin_[*place].died)
            continue;
        kin_[*place].died = world.ticks();
        --living_;
    }
}

void Lineage::take_in(const World &world) {
    const auto creatures = world.creatures();
    auto first = creatures.size();
    while (first > 0 && creatures[first - 1].id > last_id_)
        --first;
    for (const auto &creature : creatures.subspan(first)) {
        last_id_ = creature.id;
        if (creature.role != Role::grazer)
            continue;
        const auto parent = creature.parent == creature.id ? std::nullopt : place_of(creature.parent);
        const auto second = creature.second_parent ? place_of(*creature.second_parent) : std::nullopt;
        kin_.push_back({creature.id, creature.generation, parent, {}, second});
        generation_ = std::max(generation_, creature.generation);
        ++living_;
    }
    most_alive_ = std::max(most_alive_, living_);
}

void Lineage::observe(const World &world) {
    if (begun_)
        bury(world);
    begun_ = true;
    take_in(world);
}

}
