#include "evo/world.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <span>

namespace evo {

BuiltWords built_words(Craft craft) {
    switch (craft) {
    case Craft::fire:
        return {"lit", "fire", "a"};
    case Craft::building:
        return {"raised", "hut", "a"};
    case Craft::farming:
        return {"laid out", "field", "a"};
    case Craft::wheel:
        return {"made", "cart", "a"};
    case Craft::smelting:
        return {"built", "kiln", "a"};
    case Craft::engine:
        return {"made", "engine", "an"};
    case Craft::mining:
        return {"opened", "mine", "a"};
    }
    return {"built", "thing", "a"};
}

std::string_view craft_words(Craft craft) {
    switch (craft) {
    case Craft::fire:
        return "fire";
    case Craft::building:
        return "building";
    case Craft::farming:
        return "farming";
    case Craft::wheel:
        return "the wheel";
    case Craft::smelting:
        return "smelting";
    case Craft::engine:
        return "the engine";
    case Craft::mining:
        break;
    }
    return "mining";
}
namespace {
constexpr float pickup_reach = 2;
constexpr std::uint64_t material_turn = 3;
constexpr std::uint64_t leave_ticks = 60;
constexpr float hut_ground = 1, site_taken = 1;
constexpr int mine_wood = 2, mine_metal = 2, vein_size = 24;
constexpr double mining_seconds = 3;
constexpr float mining_energy = .08f;
constexpr std::array<kinetra::Vec2, 6> sites{
    {{1, 0}, {.5f, .866f}, {-.5f, .866f}, {-1, 0}, {-.5f, -.866f}, {.5f, -.866f}}};

constexpr std::size_t wood = static_cast<std::size_t>(Material::wood);
constexpr std::size_t stone = static_cast<std::size_t>(Material::stone);

std::uint8_t bit(Craft craft) {
    return static_cast<std::uint8_t>(craft);
}

bool knows(const Creature &creature, Craft craft) {
    return (creature.know_how & bit(craft)) != 0;
}

int held(const Creature &creature) {
    return creature.carried[wood] + creature.carried[stone];
}

std::span<const kinetra::Vec2> huts_of(const Camp &camp) {
    return std::span(camp.huts).first(camp.hut_count);
}
}

bool World::lit(kinetra::Vec2 point) const {
    return std::any_of(camps_.begin(), camps_.end(), [&](const Camp &camp) {
        return camp.fire && kinetra::distance(camp.center, point) <= settings_.fire_glow;
    });
}

bool World::sheltered(kinetra::Vec2 point) const {
    if (settings_.night.on && !settings_.night.shelter)
        return false;
    return std::any_of(camps_.begin(), camps_.end(), [&](const Camp &camp) {
        if (camp.fire && kinetra::distance(camp.center, point) <= settings_.fire_glow)
            return true;
        const auto huts = huts_of(camp);
        return std::any_of(huts.begin(), huts.end(), [&](kinetra::Vec2 hut) {
            return kinetra::distance(hut, point) <= settings_.hut_shelter && !flooded(hut);
        });
    });
}

bool World::smoky(kinetra::Vec2 point) const {
    return std::any_of(camps_.begin(), camps_.end(), [&](const Camp &camp) {
        return camp.kiln && camp.kiln->working &&
               kinetra::distance(camp.kiln->center, point) <= settings_.smoke_reach;
    });
}

std::vector<PlantMark> World::plant_marks() const {
    std::vector<PlantMark> marks;
    for (const auto &camp : camps_) {
        if (camp.field) {
            const auto &field = *camp.field;
            std::uint8_t bits = PlantMark::field;
            if (field.seeds > 0)
                bits |= PlantMark::sown;
            if (camp.engine && camp.fire && camp.metal > 0)
                bits |= PlantMark::engine;
            marks.push_back({field.center, settings_.field_radius, bits});
        }
        if (camp.kiln && camp.kiln->working)
            marks.push_back({camp.kiln->center, settings_.smoke_reach, PlantMark::smoke});
    }
    if (flood_)
        marks.push_back({flood_->center, flood_->radius, PlantMark::water});
    return marks;
}

bool World::can_settle(const Creature &creature) const {
    return settings_.settling && creature.role == Role::grazer &&
           creature.energy >=
               settings_.breed_energy * scale_of(creature.body).mass * (1 - creature.temperament.diligence);
}

int World::load_limit(const Creature &creature) const {
    return creature.cart ? settings_.cart_load : carry_limit;
}

std::optional<std::size_t> World::home_of(const Creature &creature, bool dry) const {
    std::optional<std::size_t> home;
    float nearest = 0;
    for (std::size_t index = 0; index < camps_.size(); ++index) {
        const float away = kinetra::distance(camps_[index].center, creature.position);
        if (camps_[index].tribe == creature.tribe && (!home || away < nearest) &&
            !(dry && flooded(camps_[index].center))) {
            nearest = away;
            home = index;
        }
    }
    return home;
}

int World::stones_wanted(const Camp &camp) const {
    if (!camp.hearth)
        return settings_.hearth_stones;
    int wanted = settings_.crafts > 1 && wants(camp, Craft::building) ? settings_.hut_stone : 0;
    if (settings_.crafts > 4 && (camp.shows & bit(Craft::wheel)) != 0 && wants(camp, Craft::smelting))
        wanted = std::max(wanted, settings_.kiln_stone);
    if (camp.kiln && camp.metal < settings_.metal_limit)
        wanted = std::max(wanted, settings_.smelt_stones);
    return wanted;
}

int World::pile_wanted(const Camp &camp, std::size_t kind) const {
    return kind == wood ? settings_.pile_limit : stones_wanted(camp);
}

int World::pile_limit_of(const Camp &camp, std::size_t kind) const {
    const int wanted = pile_wanted(camp, kind);
    if (!camp.store)
        return wanted;
    return std::max(kind == wood ? settings_.stores.wood : settings_.stores.stone, wanted);
}

bool World::takes(const Camp &camp, std::size_t kind) const {
    return camp.stock[kind] < pile_limit_of(camp, kind);
}

std::array<int, material_kinds> World::demand_of(std::uint8_t tribe) const {
    std::array<int, material_kinds> demand{}, room{};
    bool settled = false;
    for (const auto &camp : camps_) {
        if (camp.tribe != tribe)
            continue;
        settled = true;
        for (const auto kind : {wood, stone}) {
            demand[kind] += std::max(0, pile_wanted(camp, kind) - camp.stock[kind]);
            if (camp.store)
                room[kind] += std::max(0, pile_limit_of(camp, kind) - camp.stock[kind]);
        }
    }
    if (!settled)
        return {1, 1};
    if (demand[wood] == 0 && demand[stone] == 0)
        demand = room;
    if (carried_counted_) {
        for (const auto kind : {wood, stone})
            demand[kind] -= carried_by_tribe_[tribe][kind];
        if (settling_ && settling_->tribe == tribe && settling_->role == Role::grazer)
            for (const auto kind : {wood, stone})
                demand[kind] -= settling_->carried[kind];
        return demand;
    }
    for (const auto &creature : creatures_)
        if (creature.tribe == tribe && creature.role == Role::grazer)
            for (const auto kind : {wood, stone})
                demand[kind] -= creature.carried[kind];
    return demand;
}

void World::count_carried() {
    carried_by_tribe_ = {};
    for (const auto &creature : creatures_)
        count_carried(creature, 1);
    carried_counted_ = true;
}

void World::count_carried(const Creature &creature, int sign) {
    if (creature.role != Role::grazer)
        return;
    for (const auto kind : {wood, stone})
        carried_by_tribe_[creature.tribe][kind] += sign * creature.carried[kind];
}

std::optional<std::size_t> World::camp_for(const Creature &creature) const {
    if (const auto end = haul_end(creature))
        return end;
    std::optional<std::size_t> nearest, taking;
    float nearest_away = 0, taking_away = 0;
    bool taking_wants = false;
    for (std::size_t index = 0; index < camps_.size(); ++index) {
        const auto &camp = camps_[index];
        if (camp.tribe != creature.tribe || flooded(camp.center))
            continue;
        const float away = kinetra::distance(camp.center, creature.position);
        if (!nearest || away < nearest_away) {
            nearest = index;
            nearest_away = away;
        }
        const bool takes_it = (creature.carried[wood] > 0 && takes(camp, wood)) ||
                              (creature.carried[stone] > 0 && takes(camp, stone));
        const bool wants_it =
            camp.store ? (creature.carried[wood] > 0 && camp.stock[wood] < pile_wanted(camp, wood)) ||
                             (creature.carried[stone] > 0 && camp.stock[stone] < pile_wanted(camp, stone))
                       : takes_it;
        if (takes_it &&
            (!taking || (wants_it && !taking_wants) || (wants_it == taking_wants && away < taking_away))) {
            taking = index;
            taking_wants = wants_it;
            taking_away = away;
        }
    }
    return taking ? taking : nearest;
}

std::optional<std::size_t> World::wanted_piece(kinetra::Vec2 position, float reach,
                                               const std::array<int, material_kinds> &demand) const {
    std::optional<std::size_t> nearest;
    for (std::size_t index = 0; index < materials_.size(); ++index) {
        const auto &piece = materials_[index];
        const float away = kinetra::distance(piece.position, position);
        if (demand[static_cast<std::size_t>(piece.kind)] > 0 && away < reach &&
            !walled_off(position, piece.position) && !flooded(piece.position)) {
            nearest = index;
            reach = away;
        }
    }
    return nearest;
}

bool World::shut_in(kinetra::Vec2 point, float margin) const {
    if (!rift_gate_)
        return false;
    return in_gate(point, margin) || region_place(Region::rift).area.overlaps({point, point});
}

bool World::walled_off(kinetra::Vec2 from, kinetra::Vec2 to) const {
    return has_regions() && region_wall_between(from, to);
}

bool World::blocked(kinetra::Vec2 from, kinetra::Vec2 to) const {
    const auto crossed = [&](const kinetra::Aabb &wall) {
        return kinetra::swept_box_overlaps(from, to, {}, kinetra::box_body(wall));
    };
    if (has_regions() &&
        std::ranges::any_of(region_walls(kinetra::Aabb{from, from}.merged({to, to})), crossed))
        return true;
    if (water_between(from, to))
        return true;
    return std::ranges::any_of(walls_, crossed) || (rift_gate_ && crossed(*rift_gate_));
}

bool World::water_between(kinetra::Vec2 from, kinetra::Vec2 to) const {
    return flood_ && kinetra::distance_to_segment(flood_->center, from, to) < flood_->radius;
}

bool World::clear(kinetra::Vec2 center, float radius) const {
    return off_rocks(center, radius) && !flooded(center, radius);
}

bool World::off_rocks(kinetra::Vec2 center, float radius, bool also_unseen) const {
    const kinetra::Vec2 reach{radius, radius};
    if (open_) {
        bool on_rock = false;
        bool on_wall = has_regions() && shut_in(center, radius);
        const auto look = [&](const OpenTile &tile) {
            on_rock |= tile.rock.radius > 0 &&
                       kinetra::distance(center, tile.rock.position) < tile.rock.radius + radius;
            for (const auto &box : tile.walls())
                on_wall |= box.expanded(reach).overlaps({center, center});
        };
        const kinetra::Aabb around{center - reach, center + reach};
        if (also_unseen)
            open_->each_also_unseen(around, look);
        else
            open_->each(around, look);
        return !on_rock && !on_wall;
    }
    const bool on_rock = std::any_of(rocks_.begin(), rocks_.end(), [&](const Neighbor &rock) {
        return kinetra::distance(center, rock.position) < rock.radius + radius;
    });
    const bool on_wall = std::any_of(walls_.begin(), walls_.end(), [&](kinetra::Aabb bounds) {
        return bounds.expanded(reach).overlaps({center, center});
    });
    return !on_rock && !on_wall;
}

bool World::region_camp_fits(kinetra::Vec2 center, std::uint8_t tribe) const {
    const kinetra::Vec2 inward{-settings_.fire_glow, -settings_.fire_glow};
    const auto places = homes();
    const bool near_home = std::ranges::any_of(places, [&](kinetra::Vec2 home) {
        return box_round(home).expanded(inward).overlaps({center, center});
    });
    const bool awaits_stones =
        tally_.fires_lit == 0 && std::ranges::any_of(camps_, [&](const Camp &camp) {
            return camp.tribe == tribe && !camp.hearth && camp.stock[stone] < settings_.hearth_stones;
        });
    return near_home && !awaits_stones;
}

bool World::camp_fits(kinetra::Vec2 center, std::uint8_t tribe) const {
    if (has_regions() && !region_camp_fits(center, tribe))
        return false;
    if (river_ && !river_->near_bank().overlaps({center, center}))
        return false;
    const float glow = settings_.fire_glow;
    if (!open_ && (center.x - glow < bounds_.min.x || center.x + glow > bounds_.max.x ||
                   center.y - glow < bounds_.min.y || center.y + glow > bounds_.max.y))
        return false;
    const bool crowded = std::any_of(camps_.begin(), camps_.end(), [&](const Camp &camp) {
        return kinetra::distance(center, camp.center) < settings_.camp_spacing;
    });
    return clear(center, settings_.camp_radius) && !crowded;
}

std::optional<kinetra::Vec2> World::free_site(const Camp &camp, float radius) const {
    const auto huts = huts_of(camp);
    for (const auto direction : sites) {
        const auto site = camp.center + direction * settings_.site_distance;
        const bool taken = (camp.field && kinetra::distance(camp.field->center, site) < site_taken) ||
                           (camp.kiln && kinetra::distance(camp.kiln->center, site) < site_taken) ||
                           (camp.mine && kinetra::distance(camp.mine->center, site) < site_taken) ||
                           (camp.store && kinetra::distance(*camp.store, site) < site_taken) ||
                           std::any_of(huts.begin(), huts.end(), [&](kinetra::Vec2 hut) {
                               return kinetra::distance(hut, site) < site_taken;
                           });
        if (!taken && clear(site, radius))
            return site;
    }
    return std::nullopt;
}

bool World::wants(const Camp &camp, Craft craft) const {
    switch (craft) {
    case Craft::building:
        return camp.hut_count <
                   (settings_.stores.on ? static_cast<std::size_t>(settings_.stores.huts) : hut_limit) &&
               free_site(camp, hut_ground).has_value();
    case Craft::farming:
        return !camp.field && free_site(camp, settings_.field_radius).has_value();
    case Craft::wheel: {
        int fleet = 0, room = 0;
        for (const auto &other : camps_)
            if (other.tribe == camp.tribe) {
                fleet += other.carts;
                room += settings_.cart_limit;
            }
        fleet +=
            static_cast<int>(std::count_if(creatures_.begin(), creatures_.end(), [&](const Creature &puller) {
                return puller.cart && puller.tribe == camp.tribe;
            }));
        return fleet < room;
    }
    case Craft::smelting:
        return !camp.kiln && free_site(camp, hut_ground).has_value();
    case Craft::engine:
        return camp.field && !camp.engine;
    case Craft::mining:
        return camp.engine && !camp.mine && camp.metal >= mine_metal && free_site(camp, hut_ground);
    case Craft::fire:
        break;
    }
    return false;
}

World::Cost World::cost_of(Craft craft) const {
    switch (craft) {
    case Craft::building:
        return {settings_.hut_wood, settings_.hut_stone, 0};
    case Craft::farming:
        return {settings_.field_wood, 0, 0};
    case Craft::wheel:
        return {settings_.cart_wood, 0, 0};
    case Craft::smelting:
        return {settings_.kiln_wood, settings_.kiln_stone, 0};
    case Craft::engine:
        return {settings_.engine_wood, 0, settings_.engine_metal};
    case Craft::mining:
        return {mine_wood, 0, mine_metal};
    case Craft::fire:
        break;
    }
    return {settings_.fire_wood, 0, 0};
}

bool World::hunter_in_sight(const Creature &creature) const {
    const float sight =
        (settings_.sense.radii + 2) * settings_.creature_radius * (2 - creature.temperament.boldness);
    return std::any_of(creatures_.begin(), creatures_.end(), [&](const Creature &other) {
        return other.role == Role::hunter && kinetra::distance(other.position, creature.position) < sight;
    });
}

float World::home_range(const Creature &creature) const {
    return settings_.camp_spacing * creature.temperament.sociability;
}

float World::haul_reach() const {
    return settings_.sense.radii * settings_.creature_radius * settings_.smell_ranges;
}

std::optional<std::size_t> World::mine_for(const Creature &creature, float reach, int stone_needed) const {
    if (!knows(creature, Craft::mining) || stone_needed <= 0 || creature.carried[stone] != 0 ||
        creature.energy < mining_energy)
        return std::nullopt;
    std::optional<std::size_t> nearest;
    for (std::size_t index = 0; index < camps_.size(); ++index) {
        const auto &camp = camps_[index];
        if (camp.tribe != creature.tribe || !camp.mine || camp.mine->remaining == 0 ||
            flooded(camp.mine->center))
            continue;
        const float away = kinetra::distance(camp.mine->center, creature.position);
        if (away < reach) {
            nearest = index;
            reach = away;
        }
    }
    return nearest;
}

bool World::mine_stone(Creature &creature, int stone_needed) {
    const auto index = mine_for(creature, pickup_reach * settings_.creature_radius, stone_needed);
    if (!index)
        return false;
    auto &mine = *camps_[*index].mine;
    if (seconds() < mine.ready_at)
        return false;
    mine.ready_at = seconds() + mining_seconds;
    --mine.remaining;
    ++creature.carried[stone];
    const float before = creature.energy;
    creature.energy -= mining_energy;
    if (plants_)
        plants_->book_body(before, creature.energy, 0, false, level_of(creature.role));
    ++tally_.mined;
    return true;
}

std::optional<World::Errand> World::settle_target(const Creature &creature, float reach) const {
    if (!can_settle(creature))
        return std::nullopt;
    const auto home_index = home_of(creature);
    const Camp *home = home_index ? &camps_[*home_index] : nullptr;
    const bool near = home && kinetra::distance(home->center, creature.position) < home_range(creature);
    if (near && hunter_in_sight(creature)) {
        if (home->fire && knows(creature, Craft::fire))
            return Errand{home->center};
        std::optional<kinetra::Vec2> refuge;
        if (knows(creature, Craft::building))
            for (const auto hut : huts_of(*home))
                if (!flooded(hut) && (!refuge || kinetra::distance(hut, creature.position) <
                                                     kinetra::distance(*refuge, creature.position)))
                    refuge = hut;
        if (refuge)
            return Errand{*refuge};
    }
    const auto demand = demand_of(creature.tribe);
    const int carrying = held(creature);
    if (!creature.haul && carrying < load_limit(creature)) {
        const float work_reach = creature.cart ? haul_reach() : reach;
        if (const auto mine = mine_for(creature, work_reach, demand[stone]))
            return Errand{camps_[*mine].mine->center};
        if (const auto piece = wanted_piece(creature.position, work_reach, demand))
            return Errand{materials_[*piece].position};
    }
    if (river_) {
        if (const auto way = way_across(creature, carrying, demand[stone]))
            return Errand{*way, carrying > 0};
        if (carrying > 0 && river_->across(creature.position) && !dry_ford(Ford::narrow))
            return std::nullopt;
    }
    if (carrying > 0) {
        if (const auto camp = camp_for(creature))
            return Errand{camps_[*camp].center, true, true};
        if (home || carrying < carry_limit || has_regions() || flooded(bounds_.center()))
            return std::nullopt;
        return Errand{bounds_.center()};
    }
    const auto dry_index = home_of(creature, true);
    const Camp *depot = dry_index ? &camps_[*dry_index] : nullptr;
    if (creature.cart)
        return depot ? std::optional(Errand{depot->center}) : std::nullopt;
    if (depot && depot->carts > 0 && knows(creature, Craft::wheel) &&
        kinetra::distance(depot->center, creature.position) < home_range(creature) &&
        (wanted_piece(creature.position, haul_reach(), demand) || load_to_haul(*depot)))
        return Errand{depot->center};
    if (near && home->field && !flooded(home->field->center) && knows(creature, Craft::farming) &&
        home->field->seeds + settings_.sow_seeds <= settings_.field_seeds)
        return Errand{home->field->center};
    return std::nullopt;
}

bool World::in_camp(kinetra::Vec2 point) const {
    return std::ranges::any_of(camps_, [&](const Camp &camp) {
        return kinetra::distance(camp.center, point) <= settings_.roads.camp_edge;
    });
}

void World::settle(Creature &creature) {
    if (creature.role != Role::grazer)
        return;
    for (const auto &camp : camps_)
        if (camp.fire && camp.tribe == creature.tribe &&
            kinetra::distance(camp.center, creature.position) <= settings_.fire_glow)
            creature.know_how |= static_cast<std::uint8_t>(bit(Craft::fire) | camp.shows);
    if (!can_settle(creature))
        return;
    auto home = home_of(creature);
    if (creature.haul)
        if (const auto end = haul_end(creature))
            creature.haul->to = camps_[*end].center;
    if (!creature.haul && held(creature) < load_limit(creature)) {
        const auto demand = demand_of(creature.tribe);
        if (!mine_stone(creature, demand[stone]))
            if (const auto piece =
                    wanted_piece(creature.position, pickup_reach * settings_.creature_radius, demand)) {
                const auto taken = materials_[*piece];
                ++creature.carried[static_cast<std::size_t>(taken.kind)];
                materials_[*piece] = materials_.back();
                materials_.pop_back();
                ++tally_.gathered;
                if (river_ && taken.kind == Material::stone)
                    end_trip(creature, taken.position);
            }
    }
    const bool near =
        home && kinetra::distance(camps_[*home].center, creature.position) < home_range(creature);
    if (!near && !creature.haul && held(creature) >= carry_limit &&
        camp_fits(creature.position, creature.tribe)) {
        Camp camp;
        camp.center = creature.position;
        camp.tribe = creature.tribe;
        camps_.push_back(camp);
        chronicle_.push_back({ticks_, EventKind::camp_founded, creature.tribe});
        home = camps_.size() - 1;
    }
    if (!home)
        return;
    auto &camp = camps_[*home];
    if (camp.field && !flooded(camp.field->center) && knows(creature, Craft::farming) &&
        kinetra::distance(creature.position, camp.field->center) < settings_.field_radius &&
        camp.field->seeds + settings_.sow_seeds <= settings_.field_seeds) {
        if (camp.field->seeds == 0)
            camp.field->ripe_due = settings_.ripen_seconds;
        camp.field->seeds += settings_.sow_seeds;
        const float before = creature.energy;
        creature.energy -= settings_.sow_cost;
        if (plants_) {
            const auto quanta = static_cast<std::int64_t>(static_cast<double>(settings_.sow_cost) *
                                                          static_cast<double>(quanta_per_unit));
            const auto sown = plants_->sow_field(camp.field->center, settings_.field_radius, quanta);
            plants_->book_body(before, creature.energy,
                               -static_cast<double>(sown) / static_cast<double>(quanta_per_unit), false,
                               level_of(creature.role));
        }
        ++tally_.sown;
    }
    if (held(creature) == 0) {
        if (kinetra::distance(creature.position, camp.center) >= settings_.camp_radius ||
            flooded(camp.center))
            return;
        if (river_)
            begin_trip(creature);
        if (set_out_with_load(creature, camp))
            return;
        const bool work =
            wanted_piece(creature.position, haul_reach(), demand_of(creature.tribe)).has_value();
        if (creature.cart && !work) {
            creature.cart = false;
            ++camp.carts;
        } else if (!creature.cart && work && camp.carts > 0 && knows(creature, Craft::wheel)) {
            --camp.carts;
            creature.cart = true;
        }
        return;
    }
    const auto end = camp_for(creature);
    if (!end)
        return;
    auto &store = camps_[*end];
    if (kinetra::distance(creature.position, store.center) >= settings_.camp_radius || flooded(store.center))
        return;
    int laid = 0;
    int stone_laid = 0;
    for (const auto kind : {wood, stone}) {
        const int carried = creature.carried[kind];
        const bool wanted = std::any_of(camps_.begin(), camps_.end(), [&](const Camp &other) {
            return other.tribe == creature.tribe && takes(other, kind);
        });
        const int given = takes(store, kind)
                              ? std::min(carried, pile_limit_of(store, kind) - store.stock[kind])
                              : (wanted ? 0 : carried);
        store.stock[kind] += given;
        creature.carried[kind] = static_cast<std::uint8_t>(carried - given);
        laid += given;
        if (kind == stone)
            stone_laid = given;
    }
    if (river_ && stone_laid > 0 && creature.wayfare.stone_across)
        bring_across(creature, store);
    if (!creature.haul)
        tally_.delivered += static_cast<std::uint64_t>(laid);
    else if (store.center != creature.haul->from)
        tally_.hauled += static_cast<std::uint64_t>(laid);
    if (held(creature) == 0)
        creature.haul.reset();
    if (laid > 0)
        use_camp(store, creature);
}

const Camp *World::camp_at(kinetra::Vec2 point) const {
    if (!settings_.settling || !kinetra::finite(point))
        return nullptr;
    const auto distance = [&](const Camp &camp) { return kinetra::distance(camp.center, point); };
    const auto nearest = std::ranges::min_element(camps_, {}, distance);
    if (nearest == camps_.end() || distance(*nearest) > settings_.camp_radius)
        return nullptr;
    return &*nearest;
}

const Camp *World::camp_for_hand(kinetra::Vec2 point) const {
    const auto *camp = camp_at(point);
    return camp && !flooded(camp->center) ? camp : nullptr;
}

const Camp *World::hearth_to_light(kinetra::Vec2 point) const {
    const auto *camp = camp_for_hand(point);
    return camp && camp->hearth && !camp->fire ? camp : nullptr;
}

bool World::give_stone(kinetra::Vec2 point) {
    const auto *camp = camp_for_hand(point);
    if (!camp)
        return false;
    camps_[static_cast<std::size_t>(camp - camps_.data())].stock[stone] += settings_.hand_stones;
    tally_.hand_stones += static_cast<std::uint64_t>(settings_.hand_stones);
    return true;
}

bool World::give_wood(kinetra::Vec2 point) {
    const auto *camp = camp_for_hand(point);
    if (!camp)
        return false;
    camps_[static_cast<std::size_t>(camp - camps_.data())].stock[wood] += settings_.hand_wood;
    tally_.hand_wood += static_cast<std::uint64_t>(settings_.hand_wood);
    return true;
}

bool World::light_camp_fire(kinetra::Vec2 point) {
    const auto *camp = hearth_to_light(point);
    if (!camp)
        return false;
    start_fire(camps_[static_cast<std::size_t>(camp - camps_.data())]);
    ++tally_.hand_fires;
    return true;
}

bool World::tend_fire(Camp &camp, Creature &creature) {
    const bool knowing = knows(creature, Craft::fire);
    if (knowing && !camp.hearth && camp.stock[stone] >= settings_.hearth_stones) {
        camp.stock[stone] -= settings_.hearth_stones;
        camp.hearth = true;
    }
    const bool stones = camp.hearth || camp.stock[stone] >= settings_.hearth_stones;
    if (camp.fire || !stones || camp.stock[wood] < settings_.fire_wood)
        return false;
    camp.stock[wood] -= settings_.fire_wood;
    if (!knowing) {
        ++tally_.tries;
        if (kinetra::uniform_unit(discovery_) >= settings_.discovery_chance)
            return true;
        creature.know_how |= bit(Craft::fire);
        ++tally_.found;
        chronicle_.push_back({ticks_, EventKind::craft_found, creature.tribe, Craft::fire});
        if (!camp.hearth) {
            camp.stock[stone] -= settings_.hearth_stones;
            camp.hearth = true;
        }
    }
    start_fire(camp);
    return true;
}

void World::start_fire(Camp &camp) {
    chronicle_.push_back({ticks_, EventKind::fire_lit, camp.tribe});
    camp.fire = true;
    camp.burn_left = static_cast<float>(settings_.fire_wood) * settings_.fire_wood_seconds;
    ++tally_.fires_lit;
}

void World::use_camp(Camp &camp, Creature &creature) {
    if (tend_fire(camp, creature) || !camp.fire || raise_store(camp, creature))
        return;
    const int reserve = settings_.pile_limit / 2;
    for (std::size_t rung = 1; rung < static_cast<std::size_t>(settings_.crafts); ++rung) {
        const Craft craft = ladder[rung];
        const bool knowing = knows(creature, craft);
        if ((!knowing && !knows(creature, ladder[rung - 1])) || !wants(camp, craft))
            continue;
        const Cost cost = cost_of(craft);
        if (camp.stock[wood] < cost.wood + reserve || camp.stock[stone] < cost.stone ||
            camp.metal < cost.metal)
            continue;
        camp.stock[wood] -= cost.wood;
        camp.stock[stone] -= cost.stone;
        camp.metal -= cost.metal;
        if (!knowing) {
            ++tally_.tries;
            if (kinetra::uniform_unit(discovery_) >= settings_.craft_chance) {
                if (has_regions())
                    camp.stock[stone] += cost.stone;
                return;
            }
            creature.know_how |= bit(craft);
            ++tally_.found;
            chronicle_.push_back({ticks_, EventKind::craft_found, creature.tribe, craft});
        }
        raise(camp, craft);
        return;
    }
}

void World::raise(Camp &camp, Craft craft) {
    camp.shows |= bit(craft);
    switch (craft) {
    case Craft::building:
        if (const auto site = free_site(camp, hut_ground)) {
            camp.huts[camp.hut_count++] = *site;
            ++tally_.huts;
            chronicle_.push_back({ticks_, EventKind::built, camp.tribe, craft});
        }
        break;
    case Craft::farming:
        if (const auto site = free_site(camp, settings_.field_radius)) {
            camp.field = Field{*site};
            ++tally_.fields;
            chronicle_.push_back({ticks_, EventKind::built, camp.tribe, craft});
        }
        break;
    case Craft::wheel:
        ++camp.carts;
        ++tally_.carts;
        break;
    case Craft::smelting:
        if (const auto site = free_site(camp, hut_ground)) {
            camp.kiln = Kiln{*site, settings_.smelt_seconds};
            ++tally_.kilns;
            chronicle_.push_back({ticks_, EventKind::built, camp.tribe, craft});
        }
        break;
    case Craft::engine:
        camp.engine = true;
        camp.engine_due = settings_.engine_seconds;
        ++tally_.engines;
        chronicle_.push_back({ticks_, EventKind::built, camp.tribe, craft});
        break;
    case Craft::mining:
        if (const auto site = free_site(camp, hut_ground)) {
            camp.mine = Mine{*site, vein_size, seconds()};
            ++tally_.mines;
            chronicle_.push_back({ticks_, EventKind::built, camp.tribe, craft});
        }
        break;
    case Craft::fire:
        break;
    }
}

void World::grow_wood_near_bank() {
    constexpr float start_share = 0.7f;
    const float margin = settings_.creature_radius;
    auto box = region_resource_box(1, placement_).area;
    if (settings_.settling && tally_.fires_lit == 0)
        box = {box.center() - settings_.half_extents * start_share,
               box.center() + settings_.half_extents * start_share};
    box.max.x = std::min(box.max.x, river_->near_x);
    if (box.max.x - box.min.x <= 2 * margin)
        return;
    const auto point = free_point(margin, box);
    if (clear(point, margin))
        lay_material(point, Material::wood);
}

void World::grow_stone_across() {
    lay_material(free_point(settings_.creature_radius, river_->stone_ground), Material::stone);
}

void World::lay_material(kinetra::Vec2 point, Material kind) {
    if (!flooded(point))
        materials_.push_back({point, kind});
}

bool World::on_stone_ground(const Loose &piece) const {
    return has_regions() && piece.kind == Material::stone &&
           river_->stone_ground.overlaps({piece.position, piece.position});
}

void World::grow_materials() {
    material_due_ += settings_.material_per_second * settings_.tick_seconds;
    while (material_due_ >= 1) {
        material_due_ -= 1;
        const auto kind =
            material_turns_++ % material_turn == material_turn - 1 ? Material::stone : Material::wood;
        auto loose = std::count_if(materials_.begin(), materials_.end(),
                                   [kind](const Loose &piece) { return piece.kind == kind; });
        if (open_ && !creatures_.empty() && loose >= settings_.material_limit) {
            const auto distant = std::ranges::find_if(materials_, [&](const Loose &piece) {
                return piece.kind == kind && far_from_creatures(piece.position) && !on_stone_ground(piece);
            });
            if (distant != materials_.end()) {
                materials_.erase(distant);
                --loose;
            }
        }
        if (loose < settings_.material_limit && has_regions())
            kind == Material::stone ? grow_stone_across() : grow_wood_near_bank();
        else if (loose < settings_.material_limit && river_)
            lay_material(free_point(settings_.creature_radius,
                                    kind == Material::stone ? river_->stone_ground : river_->near_bank()),
                         kind);
        else if (loose < settings_.material_limit)
            lay_material(resource_point(settings_.creature_radius, placement_).at, kind);
    }
}

void World::burn_fires() {
    for (auto &camp : camps_) {
        if (!camp.fire)
            continue;
        camp.burn_left -= settings_.tick_seconds;
        if (camp.burn_left > 0)
            continue;
        if (camp.stock[wood] > 0) {
            --camp.stock[wood];
            camp.burn_left += settings_.fire_wood_seconds;
        } else {
            camp.fire = false;
            chronicle_.push_back({ticks_, EventKind::fire_out, camp.tribe});
        }
    }
}

void World::smelt() {
    const int reserve = settings_.pile_limit / 2;
    for (auto &camp : camps_) {
        if (!camp.kiln)
            continue;
        auto &kiln = *camp.kiln;
        kiln.working = camp.fire && !flooded(kiln.center) && camp.metal < settings_.metal_limit &&
                       camp.stock[stone] > 0 && camp.stock[wood] > reserve;
        if (!kiln.working)
            continue;
        kiln.smelt_due -= settings_.tick_seconds;
        if (kiln.smelt_due > 0)
            continue;
        --camp.stock[stone];
        --camp.stock[wood];
        ++camp.metal;
        ++tally_.smelted;
        kiln.smelt_due += settings_.smelt_seconds;
    }
}

void World::run_engines() {
    for (auto &camp : camps_) {
        if (!camp.engine || !camp.field || !camp.fire || camp.metal == 0 || flooded(camp.field->center))
            continue;
        camp.engine_due -= settings_.tick_seconds;
        if (camp.engine_due > 0)
            continue;
        auto &field = *camp.field;
        if (field.seeds + settings_.sow_seeds > settings_.field_seeds) {
            camp.engine_due = 0;
            continue;
        }
        if (field.seeds == 0)
            field.ripe_due = settings_.ripen_seconds;
        field.seeds += settings_.sow_seeds;
        camp.engine_due += settings_.engine_seconds;
        ++tally_.engine_sown;
        if (++camp.engine_sowings >= settings_.engine_wear) {
            camp.engine_sowings = 0;
            --camp.metal;
        }
    }
}

float World::field_pace(kinetra::Vec2 field) const {
    return settings_.ground.mode == GroundMode::on ? ground_->richness(field) : 1.f;
}

void World::wear_ground() {
    for (const auto &creature : creatures_)
        ground_->tread(creature.position);
    for (const auto &camp : camps_) {
        if (camp.fire)
            ground_->feed_ash(camp.center);
        if (camp.kiln && camp.kiln->working)
            ground_->smoke(camp.kiln->center, settings_.smoke_reach);
    }
    ground_->recover();
}

void World::ripen_fields() {
    for (auto &camp : camps_) {
        if (!camp.field || camp.field->seeds == 0 || flooded(camp.field->center))
            continue;
        auto &field = *camp.field;
        field.ripe_due -= settings_.tick_seconds * field_pace(field.center);
        if (field.ripe_due > 0)
            continue;
        const auto lying = std::count_if(food_.begin(), food_.end(), [&](kinetra::Vec2 piece) {
            return kinetra::distance(piece, field.center) <= settings_.field_radius;
        });
        if (lying >= settings_.field_pieces) {
            field.ripe_due = 0;
            continue;
        }
        if (!plants_)
            lay_food(disc_point(field.center, settings_.field_radius, placement_), FoodSource::steady);
        --field.seeds;
        const bool engine = camp.engine && camp.fire && camp.metal > 0;
        field.ripe_due += settings_.ripen_seconds * (engine ? settings_.engine_ripen : 1);
        ++tally_.ripened;
    }
}

void World::leave_camps() {
    if (camps_.empty() || ticks_ % leave_ticks != 0)
        return;
    std::erase_if(camps_, [&](const Camp &camp) {
        const bool lives = std::any_of(creatures_.begin(), creatures_.end(), [&](const Creature &creature) {
            return creature.role == Role::grazer && creature.tribe == camp.tribe;
        });
        if (!lives) {
            chronicle_.push_back({ticks_, EventKind::camp_left, camp.tribe});
            camps_left_.push_back(camp);
        }
        return !lives;
    });
}

void World::drop_carried(const Creature &creature) {
    for (const auto kind : {Material::wood, Material::stone})
        for (int piece = 0; piece < creature.carried[static_cast<std::size_t>(kind)]; ++piece)
            materials_.push_back({creature.position, kind});
    for (int piece = 0; creature.cart && piece < settings_.cart_wood; ++piece)
        materials_.push_back({creature.position, Material::wood});
}

}
