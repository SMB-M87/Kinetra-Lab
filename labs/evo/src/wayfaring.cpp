#include "evo/world.h"

#include <algorithm>

namespace evo {

namespace {

constexpr float leaves_camp_at = 0.8f, on_the_way_at = 0.48f;

bool knows_across(const Creature &creature) {
    return (creature.know_how & across_know_how) != 0;
}

bool empty_handed(const Creature &creature) {
    return std::ranges::all_of(creature.carried, [](std::uint8_t pieces) { return pieces == 0; });
}

}

void World::begin_trip(Creature &creature) const {
    auto &way = creature.wayfare;
    way.started = river_->near_bank().overlaps({creature.position, creature.position});
    way.since = ticks_;
    way.walked = 0;
    way.from = creature.position;
    way.last = creature.position;
    way.ford.reset();
    way.stone_across = false;
    way.set_out.reset();
    way.turns = 0;
    way.path.clear();
    if (way.started)
        way.path.push_back(creature.position);
}

void World::begin_trip_knowing_ford(Creature &creature) const {
    const auto ford = creature.wayfare.ford;
    begin_trip(creature);
    if (!creature.wayfare.started)
        creature.wayfare.ford = ford;
}

void World::wayfare(Creature &creature) {
    auto &way = creature.wayfare;
    if (!way.started) {
        begin_trip_knowing_ford(creature);
        return;
    }
    if (!way.stone_across) {
        way.walked += kinetra::distance(way.last, creature.position);
        if ((ticks_ - way.since) % trip_path_ticks == 0 && way.path.size() + 1 < trip_path_limit)
            way.path.push_back(creature.position);
    }
    way.last = creature.position;
    const bool followed_from_the_start = !way.path.empty() && way.path.front() == way.from;
    if (!way.stone_across && followed_from_the_start && knows_across(creature) &&
        !river_->across(creature.position)) {
        const bool free = can_settle(creature) && empty_handed(creature);
        const auto to_the_ford =
            free ? way_across(creature, 0,
                              demand_of(creature.tribe)[static_cast<std::size_t>(Material::stone)])
                 : std::nullopt;
        const auto goal = to_the_ford || (free && way.set_out) ? attractor_of(creature) : std::nullopt;
        const bool for_a_stone_across = way.set_out && goal && river_->across(*goal) &&
                                        std::ranges::any_of(materials_, [&](const auto &piece) {
                                            return piece.kind == Material::stone && piece.position == *goal;
                                        });
        const bool goes = (goal && goal == to_the_ford) || for_a_stone_across;
        if (goes && !way.set_out) {
            way.set_out = SetOut{.tick = ticks_, .walked = way.walked, .from = creature.position};
        } else if (!goes && way.set_out) {
            way.set_out.reset();
            ++way.turns;
        }
    }
    if (const auto ford = river_->ford_at(creature.position))
        way.ford = ford;
}

void World::end_trip(Creature &creature, kinetra::Vec2 stone) {
    auto &way = creature.wayfare;
    if (!way.started || way.stone_across || !river_->across(stone) || !way.ford)
        return;
    way.stone_across = true;
    Trip trip;
    trip.id = creature.id;
    trip.generation = creature.generation;
    trip.tribe = creature.tribe;
    trip.start_tick = way.since;
    trip.end_tick = ticks_;
    trip.walked = way.walked;
    trip.shortest = river_->shortest(way.from, creature.position);
    trip.ford = *way.ford;
    trip.knew = knows_across(creature);
    trip.set_out = way.set_out;
    if (trip.set_out)
        trip.set_out->shortest = river_->shortest(trip.set_out->from, creature.position);
    trip.turns = way.turns;
    if (trip_paths_.size() <= creature.generation)
        trip_paths_.resize(creature.generation + std::size_t{1});
    if (trip_paths_[creature.generation] < trip_paths_per_generation) {
        ++trip_paths_[creature.generation];
        trip.path = way.path;
        trip.path.push_back(stone);
    }
    way.path.clear();
    trips_.push_back(std::move(trip));
}

void World::bring_across(Creature &creature, Camp &camp) {
    auto &way = creature.wayfare;
    way.stone_across = false;
    ++tally_.crossings;
    if (!way.ford)
        return;
    const auto took = ticks_ - way.since;
    if (!camp.ford)
        chronicle_.push_back({ticks_, EventKind::crossed, camp.tribe});
    if (!camp.ford || took < camp.ford_ticks) {
        camp.ford = way.ford;
        camp.ford_ticks = took;
    }
    if (settings_.across) {
        camp.shows |= across_know_how;
        creature.know_how |= across_know_how;
    }
}

std::optional<Ford> World::dry_ford(Ford known) const {
    const auto dry = [&](Ford ford) {
        return !water_between(river_->ford_beyond(ford, false), river_->ford_beyond(ford, true));
    };
    if (dry(known))
        return known;
    const auto other = std::ranges::find_if(fords, dry);
    return other != fords.end() ? std::optional(*other) : std::nullopt;
}

float World::off_the_way(kinetra::Vec2 position, const Camp &camp) const {
    const auto ford = dry_ford(*camp.ford).value_or(*camp.ford);
    const auto entry = river_->ford_beyond(ford, false), exit = river_->ford_beyond(ford, true);
    return std::min(kinetra::distance_to_segment(position, camp.center, entry),
                    kinetra::distance_to_segment(position, entry, exit));
}

const Camp *World::camp_whose_way(const Creature &creature) const {
    const Camp *nearest = nullptr;
    float least = 0;
    for (const auto &camp : camps_) {
        if (camp.tribe != creature.tribe || !camp.ford)
            continue;
        const float off = off_the_way(creature.position, camp);
        if (!nearest || off < least) {
            nearest = &camp;
            least = off;
        }
    }
    return nearest;
}

std::optional<Ford> World::sets_out(const Creature &creature, int stone_wanted) const {
    if (!settings_.across || !knows_across(creature) || stone_wanted <= 0 ||
        flooded(river_->stone_ground.center()))
        return std::nullopt;
    const auto *camp = camp_whose_way(creature);
    if (!camp)
        return std::nullopt;
    const float reach = settings_.camp_radius;
    const bool at_camp = kinetra::distance(creature.position, camp->center) < reach;
    const auto in_ford = river_->ford_at(creature.position);
    const bool on_the_way = in_ford || off_the_way(creature.position, *camp) < reach;
    const float share = at_camp ? leaves_camp_at : on_the_way_at;
    if (!on_the_way || creature.energy < settings_.breed_energy * scale_of(creature.body).mass * share)
        return std::nullopt;
    return dry_ford(in_ford ? *in_ford : *camp->ford);
}

std::optional<kinetra::Vec2> World::way_across(const Creature &creature, int carrying,
                                               int stone_wanted) const {
    const auto &way = creature.wayfare;
    const bool far = river_->across(creature.position);
    const auto *camp = settings_.across && knows_across(creature) ? camp_whose_way(creature) : nullptr;
    std::optional<Ford> ford;
    bool to_far = false;
    if (carrying > 0 && far) {
        ford = way.ford ? way.ford : camp ? camp->ford : std::nullopt;
        if (ford)
            ford = dry_ford(*ford);
    } else if (carrying == 0 && far && camp && stone_wanted > 0 &&
               creature.energy >= settings_.breed_energy * scale_of(creature.body).mass * on_the_way_at) {
        const auto stones = river_->stone_ground.center();
        return flooded(stones) ? std::nullopt : std::optional(stones);
    } else if (carrying == 0 && !far) {
        ford = sets_out(creature, stone_wanted);
        to_far = true;
    }
    if (!ford)
        return std::nullopt;
    const auto entry = river_->ford_beyond(*ford, !to_far);
    const auto exit = river_->ford_beyond(*ford, to_far);
    const float step = river_->far_x - river_->near_x;
    const bool entered =
        river_->ford_at(creature.position) == ford || kinetra::distance(creature.position, entry) < step;
    return entered ? exit : entry;
}

void World::lay_hearth_stones() {
    const auto bank = river_->near_bank();
    const kinetra::Vec2 reach{settings_.camp_spacing / 4, settings_.camp_spacing / 4};
    kinetra::Vec2 center = creatures_.empty() ? bank.center() : creatures_.front().position;
    if (has_regions())
        center.x = std::min(center.x, river_->near_x - reach.x);
    const kinetra::Aabb around{
        {std::max(center.x - reach.x, bank.min.x), std::max(center.y - reach.y, bank.min.y)},
        {std::min(center.x + reach.x, bank.max.x), std::min(center.y + reach.y, bank.max.y)}};
    for (int stone = 0; stone < settings_.hearth_stones; ++stone)
        materials_.push_back({free_point(settings_.creature_radius, around), Material::stone});
}

}
