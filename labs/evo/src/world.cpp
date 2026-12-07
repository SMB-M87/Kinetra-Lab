#include "evo/world.h"

#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace evo {
namespace {
/// Thickness of the wall shapes outside the meadow; only their inner face is ever sensed.
constexpr float wall_thickness = 1;
/// Tries for a free point before the last draw is taken as it is.
constexpr int placement_tries = 64;
/// The mutation stream's seed is the world's plus this, so the two streams differ.
constexpr std::uint32_t mutation_stream = 0x9e3779b9u;
/// Exploration has its own stream so learning draws do not shift placement or mutation.
constexpr std::uint32_t exploration_stream = 0x45564f58u;
constexpr std::uint32_t tool_stream = 0x544f4f4cu;
constexpr std::uint32_t discovery_stream = 0x46495245u;
/// Steps of a child's diligence: a stream of their own, so a brain mutates the same with or
/// without them.
constexpr std::uint32_t trait_stream = 0x574f524bu;
constexpr float exploration_chance = .25f, exploration_size = .30f;
/// Opposite gaps make a route through the whole maze, with no sealed rooms. Each rectangle
/// is expressed as a share of the habitat's half extents.
constexpr std::array<kinetra::Aabb, 4> maze_layout{{
    {{-.70f, -1}, {-.62f, .35f}},
    {{-.26f, -.35f}, {-.18f, 1}},
    {{.18f, -1}, {.26f, .35f}},
    {{.62f, -.35f}, {.70f, 1}},
}};
/// Keeps the passages and the fallback spawn at the center clear at any supported size.
constexpr float maze_radius_share = .125f;
/// The middle stretch of the boundary makes a broad target for creatures that roam.
constexpr float gate_height_share = .60f;
/// A quarter of the starting food appears beyond the open gate.
constexpr int rift_food_share = 4;
/// A patch fits a maze's narrowest lane, .30 of the half width between the outer wall and the
/// first maze wall, and the gap at a maze wall's end, .65 of the half height: half of each.
constexpr float maze_patch_width_share = .15f, maze_patch_height_share = .325f;
/// The patch regime (with_patches): smell as far as sight, and hearing over 40 units of a
/// default meadow 64 wide. Measured on 2026-12-05 over seeds 1 to 8 and 30 minutes: with these
/// values nearly every piece is eaten and founders walk in rarely; with two patches and smell
/// at half a sense range, three of every fourteen pieces stayed and founders walked in some
/// 350 times, and hearing gained no more there.
constexpr int regime_patches = 3;
constexpr float regime_smell_ranges = 1, regime_hearing_radii = 80;

kinetra::ConvexShape round_shape(kinetra::Vec2 center, float radius) {
    kinetra::ConvexShape shape;
    shape.points[0] = center;
    shape.count = 1;
    shape.radius = radius;
    return shape;
}

kinetra::ConvexShape wall(kinetra::Vec2 low, kinetra::Vec2 high) {
    const std::array corners{low, kinetra::Vec2{high.x, low.y}, high, kinetra::Vec2{low.x, high.y}};
    return kinetra::convex_hull(corners);
}
} // namespace

std::string_view habitat_name(Habitat habitat) {
    switch (habitat) {
    case Habitat::meadow:
        return "meadow";
    case Habitat::maze:
        return "maze";
    case Habitat::rift:
        return "rift";
    case Habitat::open:
        return "open";
    }
    throw std::invalid_argument("Unknown habitat");
}

std::optional<Habitat> habitat_named(std::string_view name) {
    for (const auto habitat : {Habitat::meadow, Habitat::maze, Habitat::rift, Habitat::open})
        if (name == habitat_name(habitat))
            return habitat;
    return std::nullopt;
}

void validate(const WorldSettings &s) {
    const auto positive = [](float value) { return std::isfinite(value) && value > 0; };
    const auto share = [](float value) { return value >= 0 && value <= 1; };
    const bool sizes =
        positive(s.half_extents.x) && positive(s.half_extents.y) && positive(s.creature_radius) &&
        positive(s.rock_radius_min) && s.rock_radius_max >= s.rock_radius_min && positive(s.food_radius) &&
        positive(s.sense.radii) && positive(s.sense.hearing_radii) && positive(s.smell_ranges) &&
        positive(s.hand_radius) &&
        std::min(s.half_extents.x, s.half_extents.y) > 2 * s.rock_radius_max + 4 * s.creature_radius;
    const bool motion = positive(s.tick_seconds) && s.decision_ticks >= 1 && positive(s.max_speed) &&
                        positive(s.max_acceleration);
    const bool counts = s.rocks >= 0 && s.food_limit >= 0 && s.food_at_start >= 0 && s.founders >= 0 &&
                        s.hunters >= 0 && s.population_limit >= 0 && s.rescue_below >= 0 &&
                        s.hunter_rescue_below >= 0 && s.hand_pieces >= 0;
    const bool energy = positive(s.food_energy) && positive(s.birth_energy) &&
                        s.breed_energy > s.birth_energy && s.energy_limit >= s.breed_energy &&
                        std::isfinite(s.energy_limit) && s.rest_cost >= 0 && s.speed_cost >= 0 &&
                        std::isfinite(s.rest_cost) && std::isfinite(s.speed_cost) && s.call_cost >= 0 &&
                        std::isfinite(s.call_cost) && positive(s.lifespan) && positive(s.rescue_seconds) &&
                        positive(s.prey_energy) && s.food_per_second >= 0 && std::isfinite(s.food_per_second);
    const bool mutation = share(s.mutation_chance) && s.mutation_strength >= 0 &&
                          std::isfinite(s.mutation_strength) && s.imitation_rate >= 0 &&
                          std::isfinite(s.imitation_rate) && share(s.experience_rate);
    if (!sizes || !motion || !counts || !energy || !mutation || s.food_patches < 0)
        throw std::invalid_argument("Invalid world settings");
    if (s.habitat != Habitat::meadow && s.habitat != Habitat::maze && s.habitat != Habitat::rift &&
        s.habitat != Habitat::open)
        throw std::invalid_argument("Unknown habitat");
    if (s.tools && s.habitat != Habitat::rift)
        throw std::invalid_argument("--tools requires --habitat rift");
    if (s.habitat == Habitat::rift &&
        (!std::isfinite(s.half_extents.x * 2) ||
         std::max(s.creature_radius, s.food_radius) >=
             std::min((s.half_extents.x - wall_thickness) / 2, s.half_extents.y)))
        throw std::invalid_argument("The rift's second biome needs room for its creatures and food");
    if (s.habitat == Habitat::maze && std::max(s.creature_radius, s.food_radius) >=
                                          std::min(s.half_extents.x, s.half_extents.y) * maze_radius_share)
        throw std::invalid_argument("The maze needs more room for its creatures and food");
    if (s.settling && s.tools)
        throw std::invalid_argument("--settle and --tools do not go together yet");
    if (s.settling &&
        !(s.material_per_second >= 0 && std::isfinite(s.material_per_second) && s.material_limit >= 1 &&
          positive(s.camp_radius) && std::isfinite(s.fire_glow) && s.fire_glow > s.camp_radius &&
          std::isfinite(s.camp_spacing) && s.camp_spacing >= 2 * s.fire_glow && s.pile_limit >= 1 &&
          s.hearth_stones >= 1 && s.fire_wood >= 1 && positive(s.fire_wood_seconds) &&
          share(s.fire_rest_share) && share(s.discovery_chance)))
        throw std::invalid_argument("Invalid settling settings");
    // What the later crafts make stands in the camp's light, so a camp that fits holds it.
    if (s.settling &&
        !(s.crafts >= 1 && s.crafts <= static_cast<int>(craft_count) && positive(s.site_distance) &&
          share(s.craft_chance) && positive(s.hut_shelter) && s.field_radius > s.food_radius &&
          std::isfinite(s.field_radius) &&
          s.site_distance + std::max(s.hut_shelter, s.field_radius) <= s.fire_glow && s.hut_wood >= 1 &&
          s.hut_stone >= 0 && s.field_wood >= 1 && s.sow_cost >= 0 && std::isfinite(s.sow_cost) &&
          s.sow_seeds >= 1 && s.field_seeds >= s.sow_seeds && s.field_pieces >= 1 &&
          positive(s.ripen_seconds) && s.cart_wood >= 1 && s.cart_limit >= 1 && s.cart_load >= carry_limit &&
          (s.crafts == 1 ||
           s.pile_limit / 2 + std::max({s.hut_wood, s.field_wood, s.cart_wood}) <= s.pile_limit)))
        throw std::invalid_argument("Invalid settings for the crafts after fire");
    if (s.settling &&
        !(s.kiln_wood >= 1 && s.kiln_stone >= 1 && s.metal_limit >= 1 && s.smelt_stones >= 1 &&
          positive(s.smelt_seconds) && s.smoke_reach >= 0 && std::isfinite(s.smoke_reach) &&
          s.engine_metal >= 1 && s.engine_metal <= s.metal_limit && s.engine_wood >= 0 &&
          s.engine_wear >= 1 && positive(s.engine_seconds) && positive(s.engine_ripen) &&
          s.engine_ripen <= 1 &&
          (s.crafts <= 4 || s.pile_limit / 2 + std::max(s.kiln_wood, s.engine_wood) <= s.pile_limit)))
        throw std::invalid_argument("Invalid settings for the kiln and the engine");
    if (s.settling && !(share(s.diligence) && s.diligence_drift >= 0 && std::isfinite(s.diligence_drift)))
        throw std::invalid_argument("Invalid diligence settings");
    if (s.food_patches == 0)
        return;
    if (!std::isfinite(s.patch_radius) || s.patch_radius <= s.food_radius || s.patch_pieces < 1)
        throw std::invalid_argument("A patch needs a radius larger than a piece of food and a piece to grow");
    const bool fits = s.habitat == Habitat::maze
                          ? s.patch_radius < std::min(s.half_extents.x * maze_patch_width_share,
                                                      s.half_extents.y * maze_patch_height_share)
                          : 2 * s.patch_radius < std::min(s.half_extents.x, s.half_extents.y);
    if (!fits)
        throw std::invalid_argument("The patches need more room");
}

WorldSettings with_patches(WorldSettings settings) {
    settings.food_patches = regime_patches;
    settings.smell_ranges = regime_smell_ranges;
    settings.sense.hearing_radii = regime_hearing_radii;
    return settings;
}

World::World(const WorldSettings &settings, std::uint32_t seed, std::span<const Founder> founders)
    : settings_(settings), seed_(seed), founders_(founders.begin(), founders.end()),
      bounds_{-settings.half_extents, settings.half_extents}, placement_(seed),
      mutation_(seed + mutation_stream), exploration_(seed + exploration_stream),
      tool_choice_(seed + tool_stream), discovery_(seed + discovery_stream), trait_(seed + trait_stream) {
    validate(settings_);
    if (!has_founder(Role::grazer) && (settings_.founders > 0 || settings_.rescue_below > 0))
        throw std::invalid_argument("A world with creatures needs a founder");
    if (!has_founder(Role::hunter) && settings_.hunters > 0)
        throw std::invalid_argument("A world with hunters needs a hunter founder");
    const auto half = settings_.half_extents;
    if (settings_.habitat == Habitat::open) {
        open_.emplace(seed, 2 * settings_.creature_radius,
                      settings_.rocks > 0 ? settings_.rock_radius_min : 0.f,
                      settings_.rocks > 0 ? settings_.rock_radius_max : 0.f);
        explore(bounds_);
    }
    if (settings_.habitat == Habitat::maze) {
        const auto scale = [half](kinetra::Vec2 point) {
            return kinetra::Vec2{half.x * point.x, half.y * point.y};
        };
        for (const auto &box : maze_layout)
            add_wall({scale(box.min), scale(box.max)});
    }
    if (settings_.habitat == Habitat::rift) {
        const float gate_half = half.y * gate_height_share;
        rift_gate_ = kinetra::Aabb{{half.x, -gate_half}, {half.x + wall_thickness, gate_half}};
    }
    // Rocks keep a creature's width from each other and from the walls, so a creature put
    // back at one surface is never inside another. A rock that finds no such place is left out.
    const int rock_count = walls_.empty() && !open_ ? settings_.rocks : 0;
    const float clearance = 2 * settings_.creature_radius;
    for (int rock = 0; rock < rock_count; ++rock) {
        const float radius =
            kinetra::uniform_between(placement_, settings_.rock_radius_min, settings_.rock_radius_max);
        const float margin = radius + clearance;
        for (int attempt = 0; attempt < placement_tries; ++attempt) {
            const kinetra::Vec2 center{
                kinetra::uniform_between(placement_, margin - half.x, half.x - margin),
                kinetra::uniform_between(placement_, margin - half.y, half.y - margin)};
            const bool clear = std::none_of(rocks_.begin(), rocks_.end(), [&](const Neighbor &other) {
                return kinetra::distance(center, other.position) < other.radius + margin;
            });
            if (clear) {
                rocks_.push_back({center, radius});
                obstacles_.push_back(round_shape(center, radius));
                break;
            }
        }
    }
    if (!open_)
        add_boundary_obstacles();
    // Each patch starts a share of its life further on than the one before, so they wilt in
    // turn and not all at once. In 64 bits, because the product can pass an int.
    for (int patch = 0; patch < settings_.food_patches; ++patch) {
        const auto grown = std::int64_t{patch} * settings_.patch_pieces / settings_.food_patches;
        patches_.push_back({free_point(settings_.patch_radius), static_cast<int>(grown)});
    }
    for (int piece = 0; piece < std::min(settings_.food_at_start, settings_.food_limit); ++piece)
        grow_piece();
    for (int creature = 0; creature < settings_.founders; ++creature)
        creatures_.push_back(founder_creature(settings_.mutate_founders, Role::grazer));
    for (int creature = 0; creature < settings_.hunters; ++creature)
        creatures_.push_back(founder_creature(settings_.mutate_founders, Role::hunter));
    if (settings_.tools)
        set_up_crafting();
}

World::World(const WorldSettings &settings, Restored)
    : settings_(settings), bounds_{-settings.half_extents, settings.half_extents} {
    validate(settings_);
}

void World::rebuild_obstacles() {
    obstacles_.clear();
    for (const auto &rock : rocks_)
        obstacles_.push_back(round_shape(rock.position, rock.radius));
    for (const auto &bounds : walls_)
        obstacles_.push_back(wall(bounds.min, bounds.max));
    if (!open_)
        add_boundary_obstacles();
}

void World::add_wall(kinetra::Aabb bounds) {
    walls_.push_back(bounds);
    obstacles_.push_back(wall(bounds.min, bounds.max));
}

void World::add_boundary_obstacles() {
    const auto [low, high] = bounds_;
    const float t = wall_thickness;
    obstacles_.push_back(wall({low.x - t, low.y - t}, {low.x, high.y + t}));
    obstacles_.push_back(wall({high.x, low.y - t}, {high.x + t, high.y + t}));
    obstacles_.push_back(wall({low.x - t, low.y - t}, {high.x + t, low.y}));
    obstacles_.push_back(wall({low.x - t, high.y}, {high.x + t, high.y + t}));
}

void World::open_rift(kinetra::Aabb gate) {
    rift_gate_.reset();
    work_sites_.reset();
    // Replace the former eastern boundary with the portions on either side of the opening.
    constexpr std::size_t boundary_sides = 4;
    obstacles_.resize(obstacles_.size() - boundary_sides);
    add_wall({{gate.min.x, bounds_.min.y}, {gate.max.x, gate.min.y}});
    add_wall({{gate.min.x, gate.max.y}, {gate.max.x, bounds_.max.y}});
    bounds_.max.x += settings_.half_extents.x;
    add_boundary_obstacles();
    beyond_rift_ = kinetra::Aabb{{gate.max.x, bounds_.min.y}, bounds_.max};

    // Make space in a full food supply as well, so discovery always has a reward.
    const auto limit = static_cast<std::size_t>(settings_.food_limit);
    const auto cache = std::min(static_cast<std::size_t>(settings_.food_at_start / rift_food_share), limit);
    food_.resize(std::min(food_.size(), limit - cache));
    for (std::size_t piece = 0; piece < cache; ++piece)
        food_.push_back(free_point(settings_.food_radius, *beyond_rift_));
}

int World::scatter_food(kinetra::Vec2 center) {
    if (!std::isfinite(center.x) || !std::isfinite(center.y))
        return 0;
    const float margin = settings_.food_radius, radius = settings_.hand_radius;
    kinetra::Aabb square{center - kinetra::Vec2{radius, radius}, center + kinetra::Vec2{radius, radius}};
    if (!open_) {
        // A walled world has no ground outside its bounds.
        const auto inside = bounds_.expanded({-margin, -margin});
        square = {{std::max(square.min.x, inside.min.x), std::max(square.min.y, inside.min.y)},
                  {std::min(square.max.x, inside.max.x), std::min(square.max.y, inside.max.y)}};
        if (square.min.x > square.max.x || square.min.y > square.max.y)
            return 0;
    }
    int scattered = 0;
    for (int piece = 0; piece < settings_.hand_pieces; ++piece)
        for (int attempt = 0; attempt < placement_tries; ++attempt) {
            const kinetra::Vec2 point{kinetra::uniform_between(placement_, square.min.x, square.max.x),
                                      kinetra::uniform_between(placement_, square.min.y, square.max.y)};
            if (kinetra::distance(point, center) > radius)
                continue;
            if (open_)
                explore(kinetra::Aabb{point, point}.expanded({margin, margin}));
            if (!clear(point, margin))
                continue;
            food_.push_back(point);
            ++scattered;
            break;
        }
    tally_.scattered += static_cast<std::uint64_t>(scattered);
    return scattered;
}

bool World::has_founder(Role role) const {
    return std::any_of(founders_.begin(), founders_.end(),
                       [role](const Founder &founder) { return founder.role == role; });
}

kinetra::Vec2 World::free_point(float margin) {
    return free_point(margin, bounds_);
}

kinetra::Vec2 World::free_point(float margin, kinetra::Aabb region) {
    kinetra::Vec2 point;
    for (int attempt = 0; attempt < placement_tries; ++attempt) {
        point = {kinetra::uniform_between(placement_, region.min.x + margin, region.max.x - margin),
                 kinetra::uniform_between(placement_, region.min.y + margin, region.max.y - margin)};
        if (open_)
            explore(kinetra::Aabb{point, point}.expanded({margin, margin}));
        if (clear(point, margin))
            return point;
    }
    return walls_.empty() ? point : region.center();
}

void World::explore(kinetra::Aabb view) {
    if (open_)
        open_->reveal(view);
}

kinetra::Vec2 World::resource_point(float margin) {
    if (!open_ || creatures_.empty())
        return free_point(margin);
    const auto index = kinetra::uniform_index(placement_, static_cast<int>(creatures_.size()));
    const auto center = creatures_[static_cast<std::size_t>(index)].position;
    return free_point(margin, {center - settings_.half_extents, center + settings_.half_extents});
}

bool World::far_from_creatures(kinetra::Vec2 point) const {
    constexpr float resource_reach = 2 * OpenTerrain::tile_size;
    return std::none_of(creatures_.begin(), creatures_.end(), [&](const Creature &creature) {
        return kinetra::distance(point, creature.position) < resource_reach;
    });
}

Creature World::founder_creature(bool mutate, Role role) {
    // The founders of `role` in turn: the n-th of them, counted in the order given.
    const auto of_role = static_cast<std::size_t>(std::count_if(
        founders_.begin(), founders_.end(), [role](const Founder &founder) { return founder.role == role; }));
    auto turn = next_founder_[static_cast<std::size_t>(role)]++ % of_role;
    const Founder *chosen = nullptr;
    for (const auto &founder : founders_)
        if (founder.role == role && turn-- == 0) {
            chosen = &founder;
            break;
        }
    return make_founder_creature(*chosen, mutate);
}

Creature World::make_founder_creature(const Founder &founder, bool mutate) {
    Creature creature;
    creature.position = free_point(settings_.creature_radius);
    // It faces the middle of the meadow; straight along +X when it stands there.
    const auto inward = kinetra::normalized(-creature.position);
    creature.facing = inward == kinetra::Vec2{} ? kinetra::Vec2{1, 0} : inward;
    creature.energy = settings_.birth_energy;
    creature.brain =
        mutate ? founder.brain.mutated(mutation_, settings_.mutation_chance, settings_.mutation_strength)
               : founder.brain;
    creature.learned = creature.brain;
    creature.id = creature.parent = next_id_++;
    creature.tribe = founder.tribe;
    creature.role = founder.role;
    creature.handicap = founder.handicap;
    creature.know_how = founder.know_how;
    creature.diligence = settings_.diligence;
    return creature;
}

void World::admit_founders(std::span<const Founder> arrivals) {
    if (arrivals.empty())
        return;
    const auto limit = static_cast<std::size_t>(settings_.population_limit);
    if (creatures_.size() > limit || arrivals.size() > limit - creatures_.size())
        throw std::runtime_error("The release world has no room for all its school graduates");
    if (arrivals.size() > std::numeric_limits<std::uint32_t>::max() - next_id_)
        throw std::runtime_error("The release world has no creature IDs left for its school graduates");

    creatures_.reserve(creatures_.size() + arrivals.size());
    for (const auto &founder : arrivals) {
        creatures_.push_back(make_founder_creature(founder, false));
        ++tally_.rescued;
    }
}

std::optional<kinetra::Vec2> World::attractor_of(const Creature &creature) const {
    std::optional<kinetra::Vec2> attractor;
    float nearest = settings_.sense.radii * settings_.creature_radius * settings_.smell_ranges;
    if (const auto work = work_target(creature, nearest))
        return work;
    // A piece of wood or stone has no smell: a creature sees it, as far as its other senses reach.
    if (const auto target = settle_target(creature, settings_.sense.radii * settings_.creature_radius))
        return target;
    if (creature.role == Role::hunter) {
        const auto consider = [&](const Creature &prey) {
            const float away = kinetra::distance(prey.position, creature.position);
            // A hunter smells no grazer that stands in the light of a fire or by a hut.
            if (prey.role == Role::grazer && away < nearest && !sheltered(prey.position)) {
                nearest = away;
                attractor = prey.position;
            }
        };
        if (creatures_indexed_)
            for (const auto index : creatures_near(creature.position, nearest))
                consider(creatures_[index]);
        else
            for (const auto &prey : creatures_)
                consider(prey);
        return attractor;
    }
    const auto consider = [&](kinetra::Vec2 piece) {
        const float away = kinetra::distance(piece, creature.position);
        if (away < nearest) {
            nearest = away;
            attractor = piece;
        }
    };
    if (food_indexed_)
        for (const auto index : food_near(creature.position, nearest))
            consider(food_[index]);
    else
        for (const auto piece : food_)
            consider(piece);
    return attractor;
}

void World::index_food() {
    index_boxes_.clear();
    for (const auto piece : food_)
        index_boxes_.push_back({piece, piece});
    food_index_.rebuild(index_boxes_);
    food_indexed_ = true;
}

void World::index_creatures() {
    index_boxes_.clear();
    for (const auto &creature : creatures_)
        index_boxes_.push_back({creature.position, creature.position});
    creature_index_.rebuild(index_boxes_);
    creatures_indexed_ = true;
}

const std::vector<std::size_t> &World::food_near(kinetra::Vec2 center, float reach) const {
    food_index_.query(kinetra::Aabb{center, center}.expanded({reach, reach}), nearby_);
    return nearby_;
}

const std::vector<std::size_t> &World::creatures_near(kinetra::Vec2 center, float reach) const {
    creature_index_.query(kinetra::Aabb{center, center}.expanded({reach, reach}), nearby_);
    return nearby_;
}

Senses World::senses_of(const Creature &creature, std::optional<std::uint32_t> *heard_from) const {
    // Every body within the farther of seeing and hearing; sense() tells the two apart.
    const float reach =
        std::max(settings_.sense.radii, settings_.sense.hearing_radii) * settings_.creature_radius;
    std::vector<Neighbor> near;
    const float within = reach + 2 * settings_.creature_radius;
    const auto consider = [&](const Creature &other) {
        if (&other != &creature && kinetra::distance(other.position, creature.position) < within)
            near.push_back({other.position, settings_.creature_radius, other.role == Role::hunter,
                            other.action.call, other.id});
    };
    if (creatures_indexed_)
        for (const auto index : creatures_near(creature.position, within))
            consider(creatures_[index]);
    else
        for (const auto &other : creatures_)
            consider(other);
    Sensor sensor;
    sensor.position = creature.position;
    sensor.velocity = creature.velocity;
    sensor.facing = creature.facing;
    sensor.radius = settings_.creature_radius;
    sensor.max_speed = settings_.max_speed;
    sensor.hunger = std::clamp(1 - creature.energy / settings_.energy_limit, 0.f, 1.f);
    sensor.attractor = attractor_of(creature);
    std::vector<kinetra::ConvexShape> local_obstacles;
    if (open_) {
        const float radius = settings_.creature_radius;
        const float sight = (1 + settings_.sense.radii) * radius;
        const auto area = kinetra::Aabb{creature.position, creature.position}.expanded({sight, sight});
        open_->each(area, [&](const OpenTile &tile) {
            if (tile.rock.radius > 0)
                local_obstacles.push_back(round_shape(tile.rock.position, tile.rock.radius));
        });
    }
    const auto shapes = open_ ? std::span<const kinetra::ConvexShape>(local_obstacles)
                              : std::span<const kinetra::ConvexShape>(obstacles_);
    auto felt = sense(sensor, near, shapes, settings_.sense, heard_from);
    if (creature.handicap == Handicap::deaf) {
        felt[senses::heard_forward] = felt[senses::heard_left] = felt[senses::heard_loud] = 0;
        if (heard_from)
            heard_from->reset();
    }
    return felt;
}

void World::decide() {
    if (open_) {
        const float sight = (1 + settings_.sense.radii) * settings_.creature_radius;
        // A camp's building sites lie inside its firelight.
        const float build = settings_.fire_glow;
        const float reach = settings_.settling ? std::max(sight, build) : sight;
        for (const auto &creature : creatures_)
            explore(kinetra::Aabb{creature.position, creature.position}.expanded({reach, reach}));
        for (const auto &camp : camps_)
            explore(kinetra::Aabb{camp.center, camp.center}.expanded({build, build}));
    }
    if (work_sites_)
        for (auto &creature : creatures_)
            work(creature);
    if (settings_.settling)
        for (auto &creature : creatures_)
            settle(creature);
    // Nobody moves while the world decides, so the creatures are indexed once for every sense.
    index_creatures();
    for (auto &creature : creatures_) {
        creature.felt = senses_of(creature, &creature.heard_from);
        creature.action = creature.learned.decide(creature.felt);
        if (creature.handicap == Handicap::mute)
            creature.action.call = 0;
    }
    if (settings_.imitation_rate > 0)
        imitate();
    creatures_indexed_ = false;
    if (settings_.experience_rate > 0)
        for (auto &creature : creatures_) {
            creature.exploring = kinetra::uniform_unit(exploration_) < exploration_chance;
            if (!creature.exploring)
                continue;
            // Around its own policy, try a nearby move. Calls have no reward here.
            creature.action.forward = std::clamp(
                creature.action.forward + kinetra::uniform_signed_unit(exploration_) * exploration_size, -1.f,
                1.f);
            creature.action.left = std::clamp(
                creature.action.left + kinetra::uniform_signed_unit(exploration_) * exploration_size, -1.f,
                1.f);
        }
}

void World::imitate() {
    const float sight = (settings_.sense.radii + 2) * settings_.creature_radius;
    for (auto &pupil : creatures_) {
        const Creature *model = nullptr;
        const auto consider = [&](const Creature &other) {
            if (&other != &pupil && other.role == pupil.role &&
                other.energy > (model ? model->energy : pupil.energy) &&
                kinetra::distance(other.position, pupil.position) < sight)
                model = &other;
        };
        if (creatures_indexed_)
            for (const auto index : creatures_near(pupil.position, sight))
                consider(creatures_[index]);
        else
            for (const auto &other : creatures_)
                consider(other);
        if (model)
            pupil.learned.learn(model->felt, model->action, settings_.imitation_rate);
    }
}

kinetra::Vec2 World::clear_maze_step(kinetra::Vec2 position, kinetra::Vec2 step) const {
    const float radius = settings_.creature_radius;
    for (const auto &bounds : walls_)
        step = kinetra::clear_box_move(position, bounds.center(), step,
                                       bounds.half_extents() + kinetra::Vec2{radius, radius}, 0);
    return step;
}

void World::move(Creature &creature) {
    const float dt = settings_.tick_seconds, radius = settings_.creature_radius;
    const auto push = to_world({creature.action.forward, creature.action.left}, creature.facing);
    creature.velocity =
        kinetra::limited(creature.velocity + push * (settings_.max_acceleration * dt), settings_.max_speed);
    const auto step = creature.velocity * dt;
    if (walls_.empty()) {
        creature.position += step;
    } else {
        // Sweep one axis at a time: sliding along one wall must still respect the next
        // wall. A square envelope gives the round creature room at each corner.
        const auto across = clear_maze_step(creature.position, {step.x, 0});
        creature.position += across;
        const auto along = clear_maze_step(creature.position, {0, step.y});
        creature.position += along;
        if (across.x != step.x)
            creature.velocity.x = 0;
        if (along.y != step.y)
            creature.velocity.y = 0;
    }
    // Rocks and walls stop a creature: it is put back at their surface and keeps only the
    // part of its velocity along it.
    const auto stop_at_rock = [&](const Neighbor &rock) {
        const auto offset = creature.position - rock.position;
        const float away = kinetra::length(offset), least = rock.radius + radius;
        if (away >= least)
            return;
        const auto normal = away > 0 ? offset / away : kinetra::Vec2{1, 0};
        creature.position = rock.position + normal * least;
        const float inward = kinetra::dot(creature.velocity, normal);
        if (inward < 0)
            creature.velocity -= normal * inward;
    };
    if (open_) {
        explore({creature.position, creature.position});
        if (const auto *tile = open_->at(creature.position); tile && tile->rock.radius > 0)
            stop_at_rock(tile->rock);
        creature.facing = facing(creature.velocity, settings_.max_speed, creature.facing);
        return;
    }
    for (const auto &rock : rocks_)
        stop_at_rock(rock);
    const auto inset = kinetra::Vec2{radius, radius};
    const auto low = bounds_.min + inset, high = bounds_.max - inset;
    if (rift_gate_) {
        // Staying against the wall, even with repeated acceleration, is one impact.
        if (creature.position.x < high.x - radius)
            creature.at_rift_gate = false;
        if (creature.position.x > high.x && !creature.at_rift_gate &&
            creature.position.y >= rift_gate_->min.y + radius &&
            creature.position.y <= rift_gate_->max.y - radius && rift_damage() < rift_hits_to_open) {
            ++rift_hits_;
            creature.at_rift_gate = true;
        }
    }
    if (creature.position.x < low.x || creature.position.x > high.x) {
        creature.position.x = std::clamp(creature.position.x, low.x, high.x);
        creature.velocity.x = 0;
    }
    if (creature.position.y < low.y || creature.position.y > high.y) {
        creature.position.y = std::clamp(creature.position.y, low.y, high.y);
        creature.velocity.y = 0;
    }
    creature.facing = facing(creature.velocity, settings_.max_speed, creature.facing);
}

void World::eat(Creature &creature) {
    const float touch = settings_.creature_radius + settings_.food_radius;
    // Most creatures touch no food in a tick. The index, from the start of the tick, holds
    // every piece still lying, so finding nothing in it is exact; otherwise the scan below
    // eats as it always did, in its order.
    if (food_indexed_ && food_near(creature.position, touch).empty())
        return;
    for (std::size_t piece = 0; piece < food_.size();) {
        if (creature.energy >= settings_.energy_limit ||
            kinetra::distance(food_[piece], creature.position) >= touch) {
            ++piece;
            continue;
        }
        creature.energy = std::min(settings_.energy_limit, creature.energy + settings_.food_energy);
        ++creature.eaten;
        ++tally_.eaten;
        food_[piece] = food_.back();
        food_.pop_back();
    }
}

void World::hunt(Creature &hunter) {
    const float touch = 2 * settings_.creature_radius;
    for (std::size_t index = 0; index < creatures_.size(); ++index) {
        const auto &prey = creatures_[index];
        if (hunter.energy >= settings_.energy_limit || prey.role != Role::grazer || caught_[index] ||
            kinetra::distance(prey.position, hunter.position) >= touch || sheltered(prey.position))
            continue;
        caught_[index] = true;
        hunter.energy = std::min(settings_.energy_limit, hunter.energy + settings_.prey_energy);
        ++hunter.eaten;
        ++tally_.caught;
    }
}

void World::breed_and_die() {
    const std::size_t parents = creatures_.size();
    for (std::size_t index = 0; index < parents; ++index) {
        if (caught_[index] || creatures_[index].energy < settings_.breed_energy ||
            creatures_.size() >= static_cast<std::size_t>(settings_.population_limit))
            continue;
        auto &parent = creatures_[index];
        parent.energy -= settings_.birth_energy;
        ++parent.children;
        // The child leaves the way its parent came from, so the two part at once.
        Creature child;
        child.position = parent.position;
        child.velocity = -parent.velocity;
        child.facing = -parent.facing;
        child.energy = settings_.birth_energy;
        child.brain = parent.brain.mutated(mutation_, settings_.mutation_chance, settings_.mutation_strength);
        child.learned = child.brain;
        child.id = next_id_++;
        child.parent = parent.id;
        child.generation = parent.generation + 1;
        child.tribe = parent.tribe;
        child.role = parent.role;
        child.handicap = parent.handicap;
        // What its parent knows it is taught; what its parent carries stays with the parent.
        child.know_how = parent.know_how;
        // How much it works it has from its parent too, a little changed.
        child.diligence = parent.diligence;
        if (settings_.settling && settings_.diligence_drift > 0 && child.role == Role::grazer)
            child.diligence =
                std::clamp(parent.diligence + static_cast<float>(kinetra::standard_normal(trait_)) *
                                                  settings_.diligence_drift,
                           0.f, 1.f);
        ++tally_.births;
        creatures_.push_back(child);
    }
    // The caught leave first, in place and in order; children, appended last, are never
    // among them.
    std::size_t kept = 0;
    for (std::size_t index = 0; index < creatures_.size(); ++index) {
        if (index >= parents || !caught_[index]) {
            if (kept != index)
                creatures_[kept] = creatures_[index];
            ++kept;
        } else {
            drop_materials(creatures_[index]);
            drop_carried(creatures_[index]);
        }
    }
    creatures_.resize(kept);
    std::erase_if(creatures_, [&](const Creature &creature) {
        const bool starved = creature.energy <= 0;
        if (!starved && creature.age < settings_.lifespan)
            return false;
        ++(starved ? tally_.starved : tally_.aged);
        drop_materials(creature);
        drop_carried(creature);
        return true;
    });
}

void World::grow_food() {
    food_due_ += settings_.food_per_second * settings_.tick_seconds;
    while (food_due_ >= 1) {
        food_due_ -= 1;
        const auto limit = static_cast<std::size_t>(settings_.food_limit);
        if (open_ && !creatures_.empty() && food_.size() >= limit) {
            // Redistribute abandoned food when it would otherwise keep new land barren.
            const auto distant =
                std::ranges::find_if(food_, [this](auto piece) { return far_from_creatures(piece); });
            if (distant != food_.end())
                food_.erase(distant);
        }
        if (food_.size() < limit)
            grow_piece();
    }
}

void World::grow_piece() {
    // A piece whose place lies in a kiln's smoke does not grow; its place is drawn all the same.
    const auto grow = [&](kinetra::Vec2 point) {
        if (smoky(point))
            ++tally_.smothered;
        else
            food_.push_back(point);
    };
    if (patches_.empty()) {
        grow(resource_point(settings_.food_radius));
        return;
    }
    auto &patch = patches_[next_patch_];
    next_patch_ = (next_patch_ + 1) % patches_.size();
    grow(patch_point(patch));
    // A wilted patch leaves its pieces behind and sprouts somewhere else.
    if (++patch.grown >= settings_.patch_pieces)
        patch = {resource_point(settings_.patch_radius)};
}

kinetra::Vec2 World::patch_point(const Patch &patch) {
    return disc_point(patch.center, settings_.patch_radius);
}

kinetra::Vec2 World::disc_point(kinetra::Vec2 center, float radius) {
    // Drawn in the square around the disc until a point falls inside it, which about four of
    // five do; free_point() keeps it out of a rock or wall the disc touches.
    const kinetra::Vec2 reach{radius, radius};
    const kinetra::Aabb square{center - reach, center + reach};
    auto point = center;
    for (int attempt = 0; attempt < placement_tries; ++attempt) {
        point = free_point(settings_.food_radius, square);
        if (kinetra::distance(point, center) <= radius - settings_.food_radius)
            break;
    }
    return point;
}

void World::rescue() {
    // One clock per role; a role without founders is never rescued.
    for (const auto role : {Role::grazer, Role::hunter}) {
        const auto below = static_cast<std::size_t>(role == Role::grazer ? settings_.rescue_below
                                                                         : settings_.hunter_rescue_below);
        auto &due = rescue_due_[static_cast<std::size_t>(role)];
        const auto living = static_cast<std::size_t>(std::count_if(
            creatures_.begin(), creatures_.end(), [role](const Creature &c) { return c.role == role; }));
        if (living >= below || !has_founder(role)) {
            due = 0;
            continue;
        }
        due += settings_.tick_seconds;
        if (due < settings_.rescue_seconds)
            continue;
        due = 0;
        creatures_.push_back(founder_creature(true, role));
        ++tally_.rescued;
    }
}

void World::tick() {
    // Food only goes until the creatures have moved and eaten, so this index holds until then.
    index_food();
    if (ticks_ % static_cast<std::uint64_t>(settings_.decision_ticks) == 0)
        decide();
    const float dt = settings_.tick_seconds;
    caught_.assign(creatures_.size(), false);
    for (std::size_t index = 0; index < creatures_.size(); ++index) {
        // A grazer caught earlier in this tick does nothing more.
        if (caught_[index])
            continue;
        auto &creature = creatures_[index];
        move(creature);
        const auto eaten_before = creature.eaten;
        if (creature.role == Role::hunter)
            hunt(creature);
        else
            eat(creature);
        if (creature.exploring && creature.eaten != eaten_before) {
            // One lesson per decision, even if the same short move reaches several meals.
            creature.learned.learn(creature.felt, creature.action, settings_.experience_rate);
            creature.exploring = false;
        }
        const float share = kinetra::length(creature.velocity) / settings_.max_speed;
        const float call = std::max(0.f, creature.action.call);
        // By a fire a creature rests at a share of the cost.
        const float rest = settings_.rest_cost * (lit(creature.position) ? settings_.fire_rest_share : 1);
        creature.energy -= (rest + settings_.speed_cost * share * share + settings_.call_cost * call) * dt;
        creature.age += dt;
    }
    food_indexed_ = false;
    if (rift_gate_ && rift_damage() == rift_hits_to_open)
        open_rift(*rift_gate_);
    breed_and_die();
    grow_food();
    if (settings_.settling) {
        burn_fires();
        smelt();
        run_engines();
        ripen_fields();
        leave_camps();
        grow_materials();
    }
    rescue();
    ++ticks_;
}

Census census(const World &world) {
    Census count;
    count.population = world.creatures().size();
    count.food = world.food().size();
    double generations = 0, energy = 0, diligence = 0;
    std::size_t grazers = 0;
    for (const auto &creature : world.creatures()) {
        generations += creature.generation;
        energy += creature.energy;
        count.max_generation = std::max(count.max_generation, creature.generation);
        if (creature.action.call > 0)
            ++count.calling;
        if (creature.role == Role::hunter) {
            ++count.hunters;
            continue;
        }
        for (std::size_t rung = 0; rung < craft_count; ++rung)
            if ((creature.know_how & static_cast<std::uint8_t>(ladder[rung])) != 0)
                ++count.knowing[rung];
        if (creature.cart)
            ++count.carts;
        diligence += creature.diligence;
        count.least_diligence =
            grazers == 0 ? creature.diligence : std::min(count.least_diligence, creature.diligence);
        count.most_diligence = std::max(count.most_diligence, creature.diligence);
        ++grazers;
        if (count.tribes.size() <= creature.tribe)
            count.tribes.resize(std::size_t{creature.tribe} + 1);
        ++count.tribes[creature.tribe];
    }
    count.camps = world.camps().size();
    for (const auto &camp : world.camps()) {
        count.fires += camp.fire ? 1u : 0u;
        count.huts += camp.hut_count;
        count.fields += camp.field ? 1u : 0u;
        count.kilns += camp.kiln ? 1u : 0u;
        count.smoking += camp.kiln && camp.kiln->working ? 1u : 0u;
        count.engines += camp.engine ? 1u : 0u;
        count.metal += static_cast<std::size_t>(camp.metal);
        count.mines += static_cast<std::size_t>(camp.mine.has_value());
    }
    if (count.population > 0) {
        count.mean_generation = static_cast<float>(generations / static_cast<double>(count.population));
        count.mean_energy = static_cast<float>(energy / static_cast<double>(count.population));
    }
    if (grazers > 0)
        count.diligence = static_cast<float>(diligence / static_cast<double>(grazers));
    return count;
}

} // namespace evo
