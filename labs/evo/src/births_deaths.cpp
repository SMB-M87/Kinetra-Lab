#include "evo/births_deaths.h"

#include <algorithm>
#include <utility>

namespace evo {

const Creature *creature_with(std::span<const Creature> creatures, std::uint32_t id) {
    const auto found = std::ranges::lower_bound(creatures, id, {}, &Creature::id);
    return found == creatures.end() || found->id != id ? nullptr : &*found;
}

float shown_size(const Creature &creature, const WorldSettings &settings) {
    return creature.body.size * grown_size(settings.growth, youth_of(creature, settings));
}

namespace {
std::uint32_t children_of(const World &world, std::uint32_t parent) {
    if (const auto *living = creature_with(world.creatures(), parent))
        return living->children;
    const auto deaths = world.deaths();
    const auto dead = std::ranges::find(deaths, parent, &Death::id);
    return dead == deaths.end() ? 1 : dead->children;
}
}

BirthsDeaths::BirthsDeaths(const World &world)
    : pictured_(world.settings().carcasses, ticks_per_second(world.settings())),
      last_id_(world.creatures().empty() ? 0 : world.creatures().back().id) {
}

float BirthsDeaths::shown_grown(const Carcass &body) const {
    const auto seen = pictured_.lying();
    const auto found = std::ranges::find(seen, body.id, &Carcass::id);
    return found == seen.end() ? body.grown : found->grown;
}

void BirthsDeaths::observe(const World &world, const Names &names) {
    welcome(world, names);
    bury(world, names);
}

void BirthsDeaths::bury(const World &world, const Names &names) {
    pictured_.decay(world.ticks());
    for (const auto &death : world.deaths()) {
        if (death.cause == Cause::left)
            continue;
        pictured_.lay({.id = death.id,
                       .tribe = death.tribe,
                       .role = death.role,
                       .cause = death.cause,
                       .position = death.position,
                       .facing = death.facing,
                       .body = death.body,
                       .grown = death.grown,
                       .tick = world.ticks(),
                       .laid = 1,
                       .left = 1});
        if (const auto name = names.find(death.id); name != names.end())
            tell({.tick = world.ticks(),
                  .id = death.id,
                  .tribe = death.tribe,
                  .name = name->second,
                  .death = death.cause});
    }
}

void BirthsDeaths::welcome(const World &world, const Names &names) {
    const auto creatures = world.creatures();
    auto first = creatures.size();
    while (first > 0 && creatures[first - 1].id > last_id_)
        --first;
    for (const auto &child : creatures.subspan(first)) {
        last_id_ = child.id;
        const auto parent = names.find(child.parent);
        if (child.parent == child.id || parent == names.end())
            continue;
        std::erase_if(told_,
                      [&](const LifeEvent &event) { return event.id == child.parent && !event.death; });
        const auto name = names.find(child.id);
        tell({.tick = world.ticks(),
              .id = child.parent,
              .tribe = child.tribe,
              .name = parent->second,
              .children = children_of(world, child.parent),
              .child = name == names.end() ? std::string() : name->second});
    }
}

void BirthsDeaths::tell(LifeEvent event) {
    if (told_.size() == told_limit)
        told_.erase(told_.begin());
    told_.push_back(std::move(event));
}

}
