#include "evo/bonds.h"

#include "evo/births_deaths.h"
#include "evo/relations.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/point_index.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <tuple>

namespace evo {
namespace {
constexpr std::size_t no_fire = 0;

const Acquaintance *entry_of(std::span<const Acquaintance> known, std::uint32_t id) {
    const auto found = std::ranges::find(known, id, &Acquaintance::id);
    return found == known.end() ? nullptr : &*found;
}

bool met_now(std::span<const Meeting> met, std::uint32_t id) {
    return std::ranges::find(met, id, &Meeting::id) != met.end();
}
}

void validate(const BondSettings &settings) {
    const auto share = [](float value) { return value > 0 && value <= 1; };
    const auto addition = [](float value) { return value >= 0 && value <= 1; };
    if (!(settings.reach > 0 && settings.reach <= 1e6f) || !share(settings.closeness) ||
        !addition(settings.fire) || !addition(settings.meal) || !share(settings.fading) ||
        !share(settings.bond) || !addition(settings.preference_drift))
        throw std::invalid_argument("Invalid settings of the bonds");
}

float familiarity_with(std::span<const Acquaintance> known, std::uint32_t id) {
    const auto *entry = entry_of(known, id);
    return entry ? entry->familiarity : 0;
}

void remember(std::vector<Acquaintance> &known, std::vector<Meeting> met, const BondSettings &settings,
              std::span<const std::uint32_t> one_sided) {
    const auto is_bond = [&](const Acquaintance &entry) {
        return entry.familiarity >= settings.bond &&
               std::ranges::find(one_sided, entry.id) == one_sided.end();
    };
    for (auto &entry : known) {
        const auto meeting = std::ranges::find(met, entry.id, &Meeting::id);
        entry.familiarity = meeting == met.end() ? entry.familiarity - settings.fading
                                                 : std::min(1.f, entry.familiarity + meeting->gain);
    }
    std::erase_if(known, [](const Acquaintance &entry) { return entry.familiarity <= 0; });
    std::ranges::sort(met, {},
                      [](const Meeting &meeting) { return std::tuple(meeting.distance, meeting.id); });
    for (const auto &meeting : met) {
        if (entry_of(known, meeting.id))
            continue;
        const Acquaintance stranger{meeting.id, std::min(1.f, meeting.gain)};
        if (known.size() < most_known) {
            known.push_back(stranger);
            continue;
        }
        auto faintest = known.end();
        for (auto entry = known.begin(); entry != known.end(); ++entry)
            if (!is_bond(*entry) && !met_now(met, entry->id) &&
                (faintest == known.end() || entry->familiarity < faintest->familiarity))
                faintest = entry;
        if (faintest == known.end())
            return;
        *faintest = stranger;
    }
}

void World::meet() {
    const auto &bonds = settings_.bonds;
    std::vector<kinetra::Vec2> points;
    std::vector<std::size_t> fire_near;
    points.reserve(creatures_.size());
    fire_near.reserve(creatures_.size());
    for (const auto &creature : creatures_) {
        points.push_back(creature.position);
        const auto fire = std::ranges::find_if(camps_, [&](const Camp &camp) {
            return camp.fire && kinetra::distance(camp.center, creature.position) <= settings_.fire_glow;
        });
        fire_near.push_back(fire == camps_.end() ? no_fire
                                                 : static_cast<std::size_t>(fire - camps_.begin()) + 1);
    }
    const float wide = bonds.reach * 1.001f + 0.001f;
    const kinetra::Vec2 around{wide, wide};
    kinetra::PointIndex places{wide};
    places.rebuild(points);
    for (auto &creature : creatures_)
        std::erase_if(creature.known,
                      [this](const Acquaintance &entry) { return !creature_with(creatures_, entry.id); });
    std::vector<std::vector<std::uint32_t>> one_sided(creatures_.size());
    for (std::size_t index = 0; index < creatures_.size(); ++index)
        for (const auto &entry : creatures_[index].known) {
            const auto &back = creature_with(creatures_, entry.id)->known;
            if (familiarity_with(back, creatures_[index].id) - bonds.fading < bonds.bond)
                one_sided[index].push_back(entry.id);
        }
    std::vector<std::size_t> found;
    std::vector<Meeting> met;
    for (std::size_t index = 0; index < creatures_.size(); ++index) {
        auto &creature = creatures_[index];
        if (creature.role != Role::grazer)
            continue;
        places.query({creature.position - around, creature.position + around}, found);
        met.clear();
        for (const auto place : found) {
            const auto &other = creatures_[place];
            const float distance = kinetra::distance(creature.position, other.position);
            if (place == index || other.role != Role::grazer || distance > bonds.reach ||
                kin(creature, other))
                continue;
            float gain = bonds.closeness;
            if (fire_near[index] != no_fire && fire_near[index] == fire_near[place])
                gain += bonds.fire;
            if (creature.ate && other.ate)
                gain += bonds.meal;
            if (bonds.two_parents)
                gain *= kinetra::exp(attraction(creature, other) * std::numbers::ln2_v<float>);
            met.push_back({other.id, distance, gain});
        }
        remember(creature.known, met, bonds, one_sided[index]);
    }
    for (auto &creature : creatures_)
        creature.ate = false;
}

ParentIds parents_of(const Creature &creature) {
    ParentIds parents;
    if (creature.parent != creature.id)
        parents.ids[parents.count++] = creature.parent;
    if (creature.second_parent)
        parents.ids[parents.count++] = *creature.second_parent;
    return parents;
}

bool is_parent_of(std::uint32_t id, const Creature &child) {
    return std::ranges::count(parents_of(child), id) > 0;
}

bool kin(const Creature &one, const Creature &other) {
    const auto is_of = [](std::uint32_t id, const Creature &creature) {
        return creature.parent == id || creature.second_parent == id;
    };
    return is_of(one.parent, other) || (one.second_parent && is_of(*one.second_parent, other)) ||
           is_of(other.id, one) || is_of(one.id, other);
}

float mutual_familiarity(const Creature &one, const Creature &other) {
    return std::min(familiarity_with(one.known, other.id), familiarity_with(other.known, one.id));
}

bool bonded(const Creature &one, const Creature &other, const BondSettings &settings) {
    return mutual_familiarity(one, other) >= settings.bond;
}

Preferences traits_seen(const Creature &by, const Creature &other) {
    const float size = other.body.size;
    const float turned = std::abs(by.body.hue - other.body.hue);
    const auto known = std::popcount(static_cast<std::uint8_t>(other.know_how & ~across_know_how));
    return {.size = std::clamp(size < 1 ? 2 * (size - 1) : size - 1, -1.f, 1.f),
            .color = 1 - 4 * std::min(turned, 1 - turned),
            .diligence = 2 * other.temperament.diligence - 1,
            .know_how = 2 * static_cast<float>(known) / static_cast<float>(craft_count) - 1,
            .calling = 2 * std::clamp(other.action.call, 0.f, 1.f) - 1};
}

float attraction(const Creature &by, const Creature &other) {
    const auto &likes = by.preferences;
    if (neutral(likes))
        return 0;
    const auto traits = traits_seen(by, other);
    return std::clamp(likes.size * traits.size + likes.color * traits.color +
                          likes.diligence * traits.diligence + likes.know_how * traits.know_how +
                          likes.calling * traits.calling,
                      -1.f, 1.f);
}

Creature *World::mate_of(const Creature &creature) {
    const auto &bonds = settings_.bonds;
    if (!bonds.two_parents || creature.role != Role::grazer)
        return nullptr;
    std::optional<std::size_t> best;
    std::tuple<float, float, std::uint32_t> foremost;
    for (const auto &entry : creature.known) {
        const auto *other = creature_with(creatures_, entry.id);
        if (!other || other->role != Role::grazer || !fed(*other) || !bonded(creature, *other, bonds) ||
            kin(creature, *other) || kinetra::distance(creature.position, other->position) > bonds.reach)
            continue;
        const auto place = static_cast<std::size_t>(other - creatures_.data());
        if (place >= caught_.size() || caught_[place])
            continue;
        const float both = attraction(creature, *other) + attraction(*other, creature);
        const std::tuple order{-both, -mutual_familiarity(creature, *other), other->id};
        if (best && !(order < foremost))
            continue;
        best = place;
        foremost = order;
    }
    return best ? &creatures_[*best] : nullptr;
}

Relations relations_of(const World &world, const Creature &creature) {
    const auto creatures = world.creatures();
    const auto &bonds = world.settings().bonds;
    Relations relations;
    for (const auto parent : parents_of(creature))
        relations.parents.push_back({parent, creature_with(creatures, parent) != nullptr});
    for (const auto &other : creatures)
        if (is_parent_of(creature.id, other))
            relations.children.push_back(other.id);
    relations.acquainted = bonds.on && creature.role == Role::grazer;
    if (!relations.acquainted)
        return relations;
    for (const auto &entry : creature.known) {
        const auto *other = creature_with(creatures, entry.id);
        if (!other)
            continue;
        relations.known.push_back(entry);
        const float both = mutual_familiarity(creature, *other);
        if (both >= bonds.bond &&
            (!relations.partner || both > relations.partner->familiarity ||
             (both == relations.partner->familiarity && entry.id < relations.partner->id)))
            relations.partner = Acquaintance{entry.id, both};
    }
    std::ranges::sort(relations.known, {},
                      [](const Acquaintance &entry) { return std::tuple(-entry.familiarity, entry.id); });
    return relations;
}

std::vector<Link> links_shown(const World &world, const Creature *followed, bool everybody) {
    const auto creatures = world.creatures();
    const auto &bonds = world.settings().bonds;
    std::vector<Link> links;
    const auto of = [&](const Creature &creature) {
        const auto is_followed = [&](std::uint32_t id) { return followed && followed->id == id; };
        for (const auto parent : parents_of(creature)) {
            const bool own = is_followed(creature.id) || is_followed(parent);
            if ((own || everybody) && creature_with(creatures, parent))
                links.push_back({parent, creature.id, LinkKind::family, 1, own});
        }
        if (!bonds.on)
            return;
        for (const auto &entry : creature.known) {
            const auto *other = creature_with(creatures, entry.id);
            if (!other)
                continue;
            const float back = familiarity_with(other->known, creature.id);
            const bool own = is_followed(creature.id);
            const bool from_other_side = back > 0 && (is_followed(entry.id) || entry.id < creature.id);
            if (!own && (!everybody || from_other_side))
                continue;
            const auto kind = bonded(creature, *other, bonds) ? LinkKind::bond : LinkKind::known;
            const float familiarity = own ? entry.familiarity : std::max(entry.familiarity, back);
            links.push_back({creature.id, entry.id, kind, familiarity, own});
        }
    };
    if (followed || everybody)
        for (const auto &creature : creatures)
            of(creature);
    std::ranges::stable_partition(links, [](const Link &link) { return !link.own; });
    return links;
}

std::size_t bond_count(const World &world) {
    return static_cast<std::size_t>(
        std::ranges::count(links_shown(world, nullptr, true), LinkKind::bond, &Link::kind));
}

std::size_t of_two_parents(const World &world) {
    return static_cast<std::size_t>(std::ranges::count_if(
        world.creatures(), [](const Creature &creature) { return creature.second_parent.has_value(); }));
}

}
