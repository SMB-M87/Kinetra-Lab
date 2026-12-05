#include "evo/world.h"

#include <kinetra/simulation/random.h>

#include <algorithm>

namespace evo {
namespace {
/// A creature picks up a loose piece within this many body radii of its center.
constexpr float pickup_reach = 2;
/// Of every three pieces that appear, the last is stone.
constexpr std::uint64_t material_turn = 3;
/// Ticks between two looks at whether the tribe of each camp still lives.
constexpr std::uint64_t leave_ticks = 60;

constexpr std::size_t wood = static_cast<std::size_t>(Material::wood);
constexpr std::size_t stone = static_cast<std::size_t>(Material::stone);

bool knows(const Creature &creature, Craft craft) {
    return (creature.know_how & static_cast<std::uint8_t>(craft)) != 0;
}

int held(const Creature &creature) {
    return creature.carried[wood] + creature.carried[stone];
}
} // namespace

bool World::lit(kinetra::Vec2 point) const {
    return std::any_of(camps_.begin(), camps_.end(), [&](const Camp &camp) {
        return camp.fire && kinetra::distance(camp.center, point) <= settings_.fire_glow;
    });
}

bool World::can_settle(const Creature &creature) const {
    return settings_.settling && creature.role == Role::grazer &&
           creature.energy >= settings_.birth_energy * work_energy_share;
}

std::optional<std::size_t> World::home_of(const Creature &creature) const {
    std::optional<std::size_t> home;
    float nearest = 0;
    for (std::size_t index = 0; index < camps_.size(); ++index) {
        const float away = kinetra::distance(camps_[index].center, creature.position);
        if (camps_[index].tribe == creature.tribe && (!home || away < nearest)) {
            nearest = away;
            home = index;
        }
    }
    return home;
}

std::optional<std::size_t> World::wanted_piece(kinetra::Vec2 position, float reach, const Camp *home) const {
    std::optional<std::size_t> nearest;
    for (std::size_t index = 0; index < materials_.size(); ++index) {
        const auto &piece = materials_[index];
        // A creature without a camp takes what it finds: its camp will start with it.
        const bool wanted = !home || (piece.kind == Material::wood
                                          ? home->stock[wood] < settings_.pile_limit
                                          : !home->hearth && home->stock[stone] < settings_.hearth_stones);
        const float away = kinetra::distance(piece.position, position);
        if (wanted && away < reach) {
            nearest = index;
            reach = away;
        }
    }
    return nearest;
}

bool World::camp_fits(kinetra::Vec2 center) const {
    // The light of its fire stays inside the outer walls; rocks and inner walls may stand in it.
    const float radius = settings_.camp_radius, glow = settings_.fire_glow;
    const kinetra::Vec2 reach{radius, radius};
    if (center.x - glow < bounds_.min.x || center.x + glow > bounds_.max.x ||
        center.y - glow < bounds_.min.y || center.y + glow > bounds_.max.y)
        return false;
    const bool on_rock = std::any_of(rocks_.begin(), rocks_.end(), [&](const Neighbor &rock) {
        return kinetra::distance(center, rock.position) < rock.radius + radius;
    });
    const bool on_wall = std::any_of(walls_.begin(), walls_.end(), [&](kinetra::Aabb bounds) {
        return bounds.expanded(reach).overlaps({center, center});
    });
    const bool crowded = std::any_of(camps_.begin(), camps_.end(), [&](const Camp &camp) {
        return kinetra::distance(center, camp.center) < settings_.camp_spacing;
    });
    return !on_rock && !on_wall && !crowded;
}

bool World::hunter_in_sight(const Creature &creature) const {
    const float sight = (settings_.sense.radii + 2) * settings_.creature_radius;
    return std::any_of(creatures_.begin(), creatures_.end(), [&](const Creature &other) {
        return other.role == Role::hunter && kinetra::distance(other.position, creature.position) < sight;
    });
}

std::optional<kinetra::Vec2> World::settle_target(const Creature &creature, float reach) const {
    if (!can_settle(creature))
        return std::nullopt;
    const auto home_index = home_of(creature);
    const Camp *home = home_index ? &camps_[*home_index] : nullptr;
    // A creature that knows fire goes to the fire of its camp when a hunter comes into sight.
    if (home && home->fire && knows(creature, Craft::fire) &&
        kinetra::distance(home->center, creature.position) < settings_.camp_spacing &&
        hunter_in_sight(creature))
        return home->center;
    const int carrying = held(creature);
    if (carrying < carry_limit)
        if (const auto piece = wanted_piece(creature.position, reach, home))
            return materials_[*piece].position;
    if (home && carrying > 0)
        return home->center;
    // The first of a tribe carries full hands toward the middle of the world, and founds
    // the camp where one fits.
    if (carrying == carry_limit)
        return bounds_.center();
    return std::nullopt;
}

void World::settle(Creature &creature) {
    if (creature.role != Role::grazer)
        return;
    // In the light of a fire of its tribe a grazer learns fire, hungry or not.
    if (!knows(creature, Craft::fire) && std::any_of(camps_.begin(), camps_.end(), [&](const Camp &camp) {
            return camp.fire && camp.tribe == creature.tribe &&
                   kinetra::distance(camp.center, creature.position) <= settings_.fire_glow;
        }))
        creature.know_how |= static_cast<std::uint8_t>(Craft::fire);
    if (!can_settle(creature))
        return;
    auto home = home_of(creature);
    if (held(creature) < carry_limit)
        if (const auto piece = wanted_piece(creature.position, pickup_reach * settings_.creature_radius,
                                            home ? &camps_[*home] : nullptr)) {
            ++creature.carried[static_cast<std::size_t>(materials_[*piece].kind)];
            materials_[*piece] = materials_.back();
            materials_.pop_back();
            ++tally_.gathered;
        }
    // With full hands and no camp of its tribe near, it founds one where it stands.
    const bool near =
        home && kinetra::distance(camps_[*home].center, creature.position) < settings_.camp_spacing;
    if (!near && held(creature) == carry_limit && camp_fits(creature.position)) {
        Camp camp;
        camp.center = creature.position;
        camp.tribe = creature.tribe;
        camps_.push_back(camp);
        chronicle_.push_back({ticks_, EventKind::camp_founded, creature.tribe});
        home = camps_.size() - 1;
    }
    if (!home || held(creature) == 0)
        return;
    auto &camp = camps_[*home];
    if (kinetra::distance(creature.position, camp.center) >= settings_.camp_radius)
        return;
    for (const auto kind : {wood, stone}) {
        camp.stock[kind] += creature.carried[kind];
        tally_.delivered += creature.carried[kind];
        creature.carried[kind] = 0;
    }
    use_camp(camp, creature);
}

void World::use_camp(Camp &camp, Creature &creature) {
    const bool knowing = knows(creature, Craft::fire);
    if (knowing && !camp.hearth && camp.stock[stone] >= settings_.hearth_stones) {
        camp.stock[stone] -= settings_.hearth_stones;
        camp.hearth = true;
    }
    const bool stones = camp.hearth || camp.stock[stone] >= settings_.hearth_stones;
    if (camp.fire || !stones || camp.stock[wood] < settings_.fire_wood)
        return;
    // Lighting a fire takes its wood, whether it catches or not. A creature that knows fire
    // lights it; one that does not tries, and learns fire if it catches.
    camp.stock[wood] -= settings_.fire_wood;
    if (!knowing) {
        ++tally_.tries;
        if (kinetra::uniform_unit(discovery_) >= settings_.discovery_chance)
            return;
        creature.know_how |= static_cast<std::uint8_t>(Craft::fire);
        ++tally_.found;
        chronicle_.push_back({ticks_, EventKind::fire_found, creature.tribe});
        if (!camp.hearth) {
            camp.stock[stone] -= settings_.hearth_stones;
            camp.hearth = true;
        }
    }
    camp.fire = true;
    camp.burn_left = static_cast<float>(settings_.fire_wood) * settings_.fire_wood_seconds;
    ++tally_.fires_lit;
    chronicle_.push_back({ticks_, EventKind::fire_lit, camp.tribe});
}

void World::grow_materials() {
    material_due_ += settings_.material_per_second * settings_.tick_seconds;
    while (material_due_ >= 1) {
        material_due_ -= 1;
        const auto kind =
            material_turns_++ % material_turn == material_turn - 1 ? Material::stone : Material::wood;
        const auto loose = std::count_if(materials_.begin(), materials_.end(),
                                         [kind](const Loose &piece) { return piece.kind == kind; });
        if (loose < settings_.material_limit)
            materials_.push_back({free_point(settings_.creature_radius), kind});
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

void World::leave_camps() {
    if (camps_.empty() || ticks_ % leave_ticks != 0)
        return;
    std::erase_if(camps_, [&](const Camp &camp) {
        const bool lives = std::any_of(creatures_.begin(), creatures_.end(), [&](const Creature &creature) {
            return creature.role == Role::grazer && creature.tribe == camp.tribe;
        });
        if (!lives)
            chronicle_.push_back({ticks_, EventKind::camp_left, camp.tribe});
        return !lives;
    });
}

void World::drop_carried(const Creature &creature) {
    for (const auto kind : {Material::wood, Material::stone})
        for (int piece = 0; piece < creature.carried[static_cast<std::size_t>(kind)]; ++piece)
            materials_.push_back({creature.position, kind});
}

} // namespace evo
