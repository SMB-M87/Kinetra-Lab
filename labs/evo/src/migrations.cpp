#include "evo/migrations.h"

#include <algorithm>
#include <functional>
#include <map>
#include <utility>

namespace evo {

void Migrations::clear() {
    steps_.clear();
    shown_.clear();
    roots_.clear();
    slid_ = false;
}

float Migrations::strength(const Migration &migration, double seconds) {
    const auto faded = [](double passed) {
        return static_cast<float>(std::clamp(passed / fade_seconds, 0.0, 1.0));
    };
    const float come = faded(seconds - migration.began);
    return migration.ended ? come * (1 - faded(seconds - *migration.ended)) : come;
}

void Migrations::remember(const World &world) {
    std::vector<Stood> step;
    step.reserve(world.creatures().size());
    const auto last = [&](std::uint32_t id) -> std::optional<std::uint32_t> {
        if (steps_.empty())
            return std::nullopt;
        const auto &before = steps_.back();
        const auto found = std::ranges::lower_bound(before, id, {}, &Stood::id);
        if (found == before.end() || found->id != id)
            return std::nullopt;
        return static_cast<std::uint32_t>(found - before.begin());
    };
    for (const auto &creature : world.creatures()) {
        if (creature.role != Role::grazer)
            continue;
        auto before = last(creature.id);
        if (!before)
            before = last(creature.parent);
        step.push_back({creature.id, creature.tribe, creature.position, before});
    }
    slid_ = steps_.size() > memory_seconds;
    if (slid_)
        steps_.pop_front();
    steps_.push_back(std::move(step));
}

void Migrations::carried(const World &world, std::uint32_t id) {
    if (steps_.empty())
        return;
    auto &last = steps_.back();
    const auto place_of = [&](std::uint32_t whom) {
        return std::ranges::lower_bound(last, whom, {}, &Stood::id);
    };
    const auto known = [&](std::uint32_t whom) {
        const auto found = place_of(whom);
        return found != last.end() && found->id == whom;
    };
    const auto way_here = known(id) ? place_of(id)->before : std::nullopt;
    for (const auto &creature : world.creatures()) {
        if (creature.role != Role::grazer)
            continue;
        if (creature.id == id) {
            if (known(id))
                last.erase(place_of(id));
            last.insert(place_of(id), {creature.id, creature.tribe, creature.position, {}});
        } else if (creature.parent == id && !known(creature.id)) {
            last.insert(place_of(creature.id), {creature.id, creature.tribe, creature.position, way_here});
        }
    }
}

Migrations::Root Migrations::root_of(std::uint32_t index) const {
    Root root{steps_.size() - 1, index};
    while (root.step > 0) {
        const auto before = stood(root).before;
        if (!before)
            break;
        root = {root.step - 1, *before};
    }
    return root;
}

std::vector<Migrations::Family> Migrations::families() const {
    std::map<Root, Family> found;
    const auto &now = steps_.back();
    for (std::uint32_t index = 0; index < now.size(); ++index) {
        const auto root = root_of(index);
        auto &family = found[root];
        family.root = root;
        ++family.grazers;
        family.middle += now[index].at;
        family.walked += kinetra::length(now[index].at - stood(root).at);
    }
    std::vector<Family> families;
    families.reserve(found.size());
    for (auto &[root, family] : found) {
        const auto count = static_cast<float>(family.grazers);
        family.middle = family.middle / count;
        family.walked /= count;
        families.push_back(family);
    }
    std::ranges::stable_sort(families, std::greater{}, &Family::grazers);
    return families;
}

void Migrations::observe(const World &world) {
    if (!world.open_terrain() ||
        world.ticks() % static_cast<std::uint64_t>(ticks_per_second(world.settings())) != 0)
        return;
    remember(world);
    const double now = world.seconds();
    std::vector<bool> goes_on(shown_.size());
    std::vector<Migration> begun;
    std::vector<std::optional<Root>> begun_roots;
    for (const auto &family : families()) {
        const auto from = stood(family.root).at;
        const float distance = kinetra::length(family.middle - from);
        const auto far = [&](std::size_t grazers, float away, float together) {
            return family.grazers >= grazers && distance >= away && distance >= together * family.walked;
        };
        auto earlier = family.root;
        if (slid_ && earlier.step == 0) {
            const auto before = stood(earlier).before;
            earlier = before ? Root{0, *before} : Root{1, earlier.index};
        } else if (slid_) {
            ++earlier.step;
        }
        const auto known = std::ranges::find(roots_, std::optional{earlier});
        const auto index = static_cast<std::size_t>(known - roots_.begin());
        if (known != roots_.end() && !goes_on[index]) {
            if (!far(fewest_grazers, shortest_distance, loosest_together))
                continue;
            auto &migration = shown_[index];
            migration.from = from;
            migration.to = family.middle;
            migration.grazers = family.grazers;
            goes_on[index] = true;
            begun.push_back(migration);
            begun_roots.emplace_back(family.root);
        } else if (far(least_grazers, least_distance, least_together)) {
            begun.push_back({stood(family.root).tribe, from, family.middle, family.grazers, now, {}});
            begun_roots.emplace_back(family.root);
        }
    }
    for (std::size_t index = 0; index < shown_.size(); ++index) {
        if (goes_on[index])
            continue;
        auto &migration = shown_[index];
        if (!migration.ended)
            migration.ended = now;
        if (now - *migration.ended < fade_seconds) {
            begun.push_back(migration);
            begun_roots.emplace_back();
        }
    }
    shown_ = std::move(begun);
    roots_ = std::move(begun_roots);
}

}
