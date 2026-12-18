#include "evo/world.h"

#include "evo/open_world.h"

#include <kinetra/simulation/clock.h>
#include <kinetra/simulation/heading_body.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <stdexcept>
#include <tuple>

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
constexpr float exploration_size = .30f;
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

/// Passes of World::part() a tick takes at most. Each takes 60 % of a pair's depth, as
/// Kinetra's contacts do: a hundred creatures pressed toward one point overlapped by up to
/// 0.37 of a body's width after one pass, and by 0.058 after four.
constexpr int part_passes = 4;

/// The bounds of a point, as the indices of places hold it.
kinetra::Aabb point_bounds(kinetra::Vec2 point) {
    return {point, point};
}

/// A piece of food eaten this tick, in World::food_now_.
constexpr std::size_t gone = std::numeric_limits<std::size_t>::max();

/// The box around a convex shape: its core points, widened by its radius.
kinetra::Aabb shape_bounds(const kinetra::ConvexShape &shape) {
    kinetra::Aabb box{shape.points[0], shape.points[0]};
    for (std::size_t point = 1; point < shape.count; ++point) {
        box.min = {std::min(box.min.x, shape.points[point].x), std::min(box.min.y, shape.points[point].y)};
        box.max = {std::max(box.max.x, shape.points[point].x), std::max(box.max.y, shape.points[point].y)};
    }
    return box.expanded({shape.radius, shape.radius});
}

/// The half side of the square each_near() looks in for `reach`: a point at a distance just
/// below `reach` lies inside the exact square, and the margin keeps it inside when the
/// square's corners round inward. part() and index_places() list neighbors against it.
float widened(float reach) {
    return reach * 1.001f + 0.001f;
}

/// How far a creature senses others, to their centers, when the largest body alive has
/// `largest` radius: the farther of seeing and hearing in its radii, and the width of two such
/// bodies more, since sense() measures from surface to surface.
float sense_within(const WorldSettings &settings, float largest) {
    const float reach = std::max(settings.sense.radii, settings.sense.hearing_radii) * largest;
    return reach + 2 * largest;
}

/// Calls `visit` with the index of each point within `reach` of `center`, and maybe of some
/// farther ones, in ascending order: with `grid`, the points it holds in the square around
/// `center`, widened by a margin for rounding, and without it every index below `count`. The
/// caller tests the distance itself, so both ways visit the same matches in the same order.
template <class Grid, class Visit>
void each_near(const Grid *grid, std::vector<std::size_t> &found, std::size_t count, kinetra::Vec2 center,
               float reach, Visit visit) {
    if (!grid) {
        for (std::size_t index = 0; index < count; ++index)
            visit(index);
        return;
    }
    const float wide = widened(reach);
    grid->query(point_bounds(center).expanded({wide, wide}), found);
    for (const auto index : found)
        visit(index);
}

/// A creature as a body for parting: controlled, round, without bounce or friction.
kinetra::Body parting_body(const Creature &creature, float radius) {
    kinetra::Body body;
    body.motion = kinetra::Motion::controlled;
    body.position = creature.position;
    body.velocity = creature.velocity;
    body.radius = radius;
    body.restitution = body.friction = 0;
    return body;
}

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

std::string_view movement_name(Movement movement) {
    return movement == Movement::body ? "body" : "glide";
}

std::optional<Movement> movement_named(std::string_view name) {
    if (name == "glide")
        return Movement::glide;
    if (name == "body")
        return Movement::body;
    return std::nullopt;
}

int ticks_per_second(const WorldSettings &settings) {
    const float per_second = 1 / settings.tick_seconds;
    if (!(per_second >= 1 && per_second < 1e6f))
        return 0;
    // 1 / (1.f / n) may fall just below n (59.999996 for 60), so the whole numbers on either
    // side are tried: the one whose tick is exactly tick_seconds.
    const int below = static_cast<int>(per_second);
    for (const int ticks : {below, below + 1})
        if (1 / static_cast<float>(ticks) == settings.tick_seconds)
            return ticks;
    return 0;
}

namespace {
/// The checks of validate() for a world of Ecology::flow.
void validate_flow(const WorldSettings &s) {
    if (s.food_patches > 0)
        throw std::invalid_argument("--ecology flow grows its food on plants: leave --patches out");
    const auto &f = s.flow;
    // The open world's squares hold whole blocks of cells.
    const float per_square = OpenTerrain::tile_size / f.cell_size;
    if (s.habitat == Habitat::open &&
        !(per_square >= 1 && per_square <= 1024 &&
          static_cast<float>(static_cast<int>(per_square)) * f.cell_size == OpenTerrain::tile_size))
        throw std::invalid_argument(
            "--ecology flow in the open world needs a cell size that divides a square");
    const auto positive = [](float value) { return std::isfinite(value) && value > 0; };
    const auto rate = [](float value) { return std::isfinite(value) && value >= 0; };
    const double quanta = static_cast<double>(s.food_energy) * static_cast<double>(quanta_per_unit);
    const bool fits =
        ticks_per_second(s) > 0 && f.day_seconds >= 1 && f.day_seconds <= 1'000'000 &&
        positive(f.mean_temperature) && rate(f.temperature_swing) &&
        f.temperature_swing < f.mean_temperature && rate(f.activation) && positive(f.reference_temperature) &&
        positive(f.cell_size) && f.cell_size > 2 * s.food_radius && positive(f.plant_capacity) &&
        f.plant_capacity >= s.food_energy && f.plant_capacity <= 1e6f && rate(f.plants_at_start) &&
        f.plants_at_start <= f.plant_capacity && rate(f.growth_rate) && rate(f.respiration_rate) &&
        rate(f.dieback_rate) && rate(f.decay_rate) && f.respiration_rate + f.dieback_rate < 1 &&
        f.decay_rate <= 1 && f.soil_at_start >= 0 && f.soil_at_start <= 1'000'000 && positive(f.soil_half) &&
        f.grains_per_unit >= 1 && f.grains_per_unit <= quanta_per_unit &&
        quanta_per_unit % f.grains_per_unit == 0 && quanta <= 1e12 &&
        static_cast<double>(static_cast<std::int64_t>(quanta)) == quanta && rate(f.fruit_rate) &&
        f.fruit_rate <= 1 && f.fruit_per_cell >= 1 && f.spread_denominator >= 1 && f.spread_numerator >= 0 &&
        f.spread_numerator <= f.spread_denominator && rate(f.body_grains) && f.body_grains <= 1e6f &&
        rate(f.birth_grains) && f.birth_grains <= f.body_grains && rate(f.catch_share) &&
        f.catch_share <= 1 && rate(f.field_growth) && f.field_growth <= 100 && f.smoke_loss >= 0 &&
        f.smoke_loss <= 1'000'000 && positive(f.bare_cover) && rate(f.erosion_rate) && f.erosion_rate <= 1 &&
        rate(f.weathering) && f.weathering <= 1'000'000 && rate(f.open_fruit_budget) &&
        f.open_fruit_budget <= 1e6f && rate(f.smoke_dieback) &&
        f.respiration_rate + f.dieback_rate + f.smoke_dieback < 1;
    if (!fits)
        throw std::invalid_argument("Invalid settings of the flow ecology");
}

/// Grains of `per_mass` for a body of `mass` (FlowSettings::body_grains, birth_grains),
/// truncated to whole grains and at most a billion.
std::int32_t grains_of(float per_mass, float mass) {
    constexpr double most = 1e9;
    return static_cast<std::int32_t>(
        std::min(static_cast<double>(per_mass) * static_cast<double>(mass), most));
}
} // namespace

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
                        positive(s.max_acceleration) && std::isfinite(s.turn_time) && s.turn_time >= 0 &&
                        positive(s.turn_rate);
    const bool counts = s.rocks >= 0 && s.food_limit >= 0 && s.food_at_start >= 0 && s.founders >= 0 &&
                        s.hunters >= 0 && s.population_limit >= 0 && s.rescue_below >= 0 &&
                        s.hunter_rescue_below >= 0 && s.hand_pieces >= 0 && s.hand_stones >= 0 &&
                        s.hand_hunters >= 0;
    const bool energy =
        positive(s.food_energy) && positive(s.birth_energy) && s.breed_energy > s.birth_energy &&
        s.energy_limit >= s.breed_energy && std::isfinite(s.energy_limit) && s.rest_cost >= 0 &&
        s.speed_cost >= 0 && std::isfinite(s.rest_cost) && std::isfinite(s.speed_cost) && s.call_cost >= 0 &&
        std::isfinite(s.call_cost) && positive(s.lifespan) && positive(s.rescue_seconds) &&
        positive(s.prey_energy) && s.food_per_second >= 0 && std::isfinite(s.food_per_second) &&
        positive(s.drought_seconds) && share(s.drought_factor);
    const bool mutation = share(s.mutation_chance) && s.mutation_strength >= 0 &&
                          std::isfinite(s.mutation_strength) && s.imitation_rate >= 0 &&
                          std::isfinite(s.imitation_rate) && share(s.experience_rate) && s.reward_rate >= 0 &&
                          std::isfinite(s.reward_rate);
    if (!sizes || !motion || !counts || !energy || !mutation || s.food_patches < 0)
        throw std::invalid_argument("Invalid world settings");
    if (s.habitat != Habitat::meadow && s.habitat != Habitat::maze && s.habitat != Habitat::rift &&
        s.habitat != Habitat::open)
        throw std::invalid_argument("Unknown habitat");
    if (s.reward_rate > 0 && s.brain_kind != BrainKind::mind)
        throw std::invalid_argument("Reward learning needs a world of minds (--brain-kind mind)");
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
    if (!(s.temperament_drift >= 0 && std::isfinite(s.temperament_drift)))
        throw std::invalid_argument("Invalid temperament drift");
    if (!(s.body_drift >= 0 && std::isfinite(s.body_drift)))
        throw std::invalid_argument("Invalid body drift");
    if (!(s.mutation_adaptation >= 0 && std::isfinite(s.mutation_adaptation)))
        throw std::invalid_argument("Invalid mutation adaptation");
    if (s.ecology != Ecology::pieces && s.ecology != Ecology::flow)
        throw std::invalid_argument("Unknown ecology");
    if (s.ecology == Ecology::flow)
        validate_flow(s);
    if (s.night.on &&
        !(positive(s.night.day_seconds) && positive(s.night.night_seconds) && s.night.pack >= 0 &&
          positive(s.night.pack_share) && s.night.pack_share <= 1 && s.night.pack_limit >= 1 &&
          positive(s.night.edge) && 2 * s.night.edge < std::min(s.half_extents.x, s.half_extents.y) &&
          s.hunters == 0 && s.hunter_rescue_below == 0 && s.ecology == Ecology::pieces))
        throw std::invalid_argument(
            "A night needs a positive day and night, a pack, an edge within the meadow, "
            "no hunters of the world's own, and food in pieces");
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
      tool_choice_(seed + tool_stream), discovery_(seed + discovery_stream), trait_(seed + trait_stream),
      genome_(seed + genome_stream) {
    validate(settings_);
    // The brains of one world are of one kind: a reflex founder becomes the mind that decides as it does.
    for (auto &founder : founders_)
        founder.brain = kind_of_world(founder.brain);
    if (settings_.night.on) {
        night_hunter_ = stored_open_world_hunter();
        night_hunter_->brain = kind_of_world(night_hunter_->brain);
    }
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
    if (settings_.ecology == Ecology::flow && open_) {
        // The open world has plants on every square it reveals, from the first ones on.
        plants_.emplace(settings_.flow, OpenTerrain::tile_size, ticks_per_second(settings_),
                        settings_.food_energy, settings_.food_radius, seed + plants_stream);
        cover_revealed(true);
    } else if (settings_.ecology == Ecology::flow) {
        // The plants reach over the rift's second biome from the start; it bears fruit behind
        // its gate until the gate opens.
        auto box = bounds_;
        if (rift_gate_)
            box.max.x += settings_.half_extents.x;
        plants_.emplace(settings_.flow, box, ticks_per_second(settings_), settings_.food_energy,
                        settings_.food_radius, seed + plants_stream,
                        [this](kinetra::Vec2 center) { return clear(center, 0) && !in_gate(center, 0); });
    }
    if (plants_) {
        // The food at the start is the fruit of the plants sown there.
        const auto fits = [this](kinetra::Vec2 point) { return fruit_fits(point); };
        for (int piece = 0; piece < settings_.food_at_start; ++piece)
            if (const auto point = plants_->bear_anywhere(fits)) {
                food_.push_back(*point);
                food_by_hand_.push_back(0);
            }
    } else {
        for (int piece = 0; piece < std::min(settings_.food_at_start, settings_.food_limit); ++piece)
            grow_piece();
    }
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
    if (settings_.night.on) {
        night_hunter_ = stored_open_world_hunter();
        night_hunter_->brain = kind_of_world(night_hunter_->brain);
    }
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

    // Under flow, the plants beyond the gate have borne their fruit there already.
    if (plants_)
        return;
    // Make space in a full food supply as well, so discovery always has a reward.
    const auto limit = static_cast<std::size_t>(settings_.food_limit);
    const auto cache = std::min(static_cast<std::size_t>(settings_.food_at_start / rift_food_share), limit);
    food_.resize(std::min(food_.size(), limit - cache));
    food_by_hand_.resize(food_.size());
    for (std::size_t piece = 0; piece < cache; ++piece) {
        food_.push_back(free_point(settings_.food_radius, *beyond_rift_));
        food_by_hand_.push_back(0);
    }
}

std::optional<kinetra::Aabb> World::hand_square(kinetra::Vec2 center, float radius, float margin) const {
    if (!std::isfinite(center.x) || !std::isfinite(center.y))
        return std::nullopt;
    kinetra::Aabb square{center - kinetra::Vec2{radius, radius}, center + kinetra::Vec2{radius, radius}};
    if (!open_) {
        // A walled world has no ground outside its bounds.
        const auto inside = bounds_.expanded({-margin, -margin});
        square = {{std::max(square.min.x, inside.min.x), std::max(square.min.y, inside.min.y)},
                  {std::min(square.max.x, inside.max.x), std::min(square.max.y, inside.max.y)}};
        if (square.min.x > square.max.x || square.min.y > square.max.y)
            return std::nullopt;
    }
    return square;
}

std::optional<kinetra::Vec2> World::hand_point(kinetra::Vec2 center, kinetra::Aabb square, float radius,
                                               float margin) {
    for (int attempt = 0; attempt < placement_tries; ++attempt) {
        const kinetra::Vec2 point{kinetra::uniform_between(placement_, square.min.x, square.max.x),
                                  kinetra::uniform_between(placement_, square.min.y, square.max.y)};
        if (kinetra::distance(point, center) > radius)
            continue;
        if (open_)
            explore(kinetra::Aabb{point, point}.expanded({margin, margin}));
        if (clear(point, margin))
            return point;
    }
    return std::nullopt;
}

int World::scatter_food(kinetra::Vec2 center) {
    const float margin = settings_.food_radius, radius = settings_.hand_radius;
    const auto square = hand_square(center, radius, margin);
    if (!square)
        return 0;
    int scattered = 0;
    for (int piece = 0; piece < settings_.hand_pieces; ++piece) {
        const auto point = hand_point(center, *square, radius, margin);
        if (!point)
            continue;
        food_.push_back(*point);
        food_by_hand_.push_back(1);
        if (plants_)
            plants_->import_fruit(*point);
        ++scattered;
    }
    tally_.scattered += static_cast<std::uint64_t>(scattered);
    return scattered;
}

float World::pack_margin(const Founder &founder) const {
    return settings_.creature_radius * founder.body.size;
}

int World::pack_size(kinetra::Vec2 center, const Founder &founder) const {
    if (!hand_square(center, settings_.hand_radius, pack_margin(founder)))
        return 0;
    const auto limit = static_cast<std::size_t>(settings_.population_limit);
    const std::size_t room = creatures_.size() >= limit ? 0 : limit - creatures_.size();
    const std::size_t ids = std::numeric_limits<std::uint32_t>::max() - next_id_;
    return static_cast<int>(std::min({static_cast<std::size_t>(settings_.hand_hunters), room, ids}));
}

int World::release_hunters(kinetra::Vec2 center, const Founder &founder) {
    if (founder.role != Role::hunter)
        throw std::invalid_argument("The hand releases hunters only from a hunter founder");
    // Refuses a mind in a world of reflex brains before anything is drawn.
    static_cast<void>(kind_of_world(founder.brain));
    // The same inputs as pack_size(), so the click does what the preview said.
    const int pack = pack_size(center, founder);
    const float margin = pack_margin(founder), radius = settings_.hand_radius;
    const auto square = hand_square(center, radius, margin);
    if (pack == 0 || !square)
        return 0;
    int released = 0;
    for (int hunter = 0; hunter < pack; ++hunter) {
        const auto point = hand_point(center, *square, radius, margin);
        if (!point)
            continue;
        creatures_.push_back(make_founder_creature(founder, true, point));
        ++released;
    }
    tally_.hand_hunters += static_cast<std::uint64_t>(released);
    return released;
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
    if (!open_)
        return;
    open_->reveal(view);
    if (plants_)
        cover_revealed();
}

void World::cover_revealed(bool at_start) {
    if (open_->size() == plants_->blocks().size())
        return;
    // A rock keeps to its own square, so a cell's ground does not depend on its neighbors.
    const auto ground = [this](kinetra::Vec2 center) { return clear(center, 0); };
    for (const auto square : open_->revealed())
        plants_->add_square(square, ground, at_start);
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

Creature World::make_founder_creature(const Founder &founder, bool mutate, std::optional<kinetra::Vec2> at) {
    Creature creature;
    creature.position = at ? *at : free_point(settings_.creature_radius * founder.body.size);
    // It faces the middle of the meadow; straight along +X when it stands there.
    const auto inward = kinetra::normalized(-creature.position);
    creature.facing = inward == kinetra::Vec2{} ? kinetra::Vec2{1, 0} : inward;
    creature.energy = settings_.birth_energy * scale_of(founder.body).mass;
    // A founder arrives from outside the books.
    if (plants_) {
        plants_->book_body(0, creature.energy, static_cast<double>(creature.energy), true,
                           level_of(founder.role));
        creature.grains = grains_of(settings_.flow.birth_grains, scale_of(founder.body).mass);
        plants_->import_grains(creature.grains);
    }
    const auto brain = kind_of_world(founder.brain);
    creature.brain = mutate ? brain.mutated(mutation_, settings_.mutation_chance * founder.mutation.chance,
                                            settings_.mutation_strength * founder.mutation.strength)
                            : brain;
    creature.learned = creature.brain;
    creature.id = creature.parent = next_id_++;
    creature.tribe = founder.tribe;
    creature.role = founder.role;
    creature.handicap = founder.handicap;
    creature.know_how = founder.know_how;
    creature.body = founder.body;
    creature.temperament = founder.temperament;
    creature.temperament.diligence = settings_.diligence;
    creature.mutation = founder.mutation;
    return creature;
}

Brain World::kind_of_world(const Brain &brain) const {
    if (brain.kind() == BrainKind::mind && settings_.brain_kind == BrainKind::reflex)
        throw std::invalid_argument("A mind cannot found a world of reflex brains: pass --brain-kind mind");
    return brain.as(settings_.brain_kind);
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
    return attractor_near(creature, nullptr);
}

std::optional<kinetra::Vec2> World::attractor_near(const Creature &creature, Places *places) const {
    const float smell = settings_.sense.radii * radius_of(creature) * settings_.smell_ranges;
    if (const auto work = work_target(creature, smell))
        return work;
    // A piece of wood or stone has no smell: a creature sees it, as far as its other senses reach.
    if (const auto target = settle_target(creature, settings_.sense.radii * settings_.creature_radius))
        return target;
    // The nearest point it smells, by distance and then by index, as a pass in index order
    // that keeps each point nearer than the nearest so far finds it.
    const bool hunter = creature.role == Role::hunter;
    std::optional<kinetra::Vec2> attractor;
    float nearest = smell;
    const auto consider = [&](std::size_t index) {
        const auto point = hunter ? creatures_[index].position : food_[index];
        const float away = kinetra::distance(point, creature.position);
        // A hunter smells no grazer that stands in the light of a fire or by a hut.
        if (away < nearest && (!hunter || (creatures_[index].role == Role::grazer && !sheltered(point)))) {
            nearest = away;
            attractor = point;
        }
    };
    const std::size_t count = hunter ? creatures_.size() : food_.size();
    if (!places) {
        std::vector<std::size_t> all;
        each_near(static_cast<const kinetra::PointIndex *>(nullptr), all, count, creature.position, smell,
                  consider);
        return attractor;
    }
    // Most creatures smell something close by: look within a cell first, and twice as far
    // each time nothing lies within the distance looked. A point found nearer than that
    // distance is the answer, as every point at most as near lies inside the square looked
    // in; otherwise the search starts again over the wider square.
    const auto *grid = hunter ? &places->creatures : &places->food;
    for (float reach = places_cell;; reach *= 2) {
        const float within = std::min(reach, smell);
        attractor.reset();
        nearest = smell;
        each_near(grid, places->found, count, creature.position, within, consider);
        if (within >= smell || (attractor && nearest < within))
            return attractor;
    }
}

Senses World::senses_of(const Creature &creature, std::optional<std::uint32_t> *heard_from,
                        Objects *objects) const {
    return senses_near(creature, heard_from, nullptr, objects);
}

Senses World::senses_near(const Creature &creature, std::optional<std::uint32_t> *heard_from, Places *places,
                          Objects *objects) const {
    std::vector<std::size_t> none;
    // Every body within the farther of seeing and hearing; sense() tells the two apart.
    const float within = sense_within(settings_, places ? places->largest : largest_radius());
    std::vector<Neighbor> own_near;
    auto &near = places ? places->near : own_near;
    near.clear();
    const auto consider = [&](std::size_t index) {
        const auto &other = creatures_[index];
        if (&other != &creature && kinetra::distance(other.position, creature.position) < within)
            near.push_back({other.position, radius_of(other), other.role == Role::hunter, other.action.call,
                            other.id, other.velocity, other.tribe == creature.tribe});
    };
    if (places) {
        // The listed neighbors hold every creature within `within`, in index order, as a
        // lookup would find them (index_places()).
        const auto self = static_cast<std::size_t>(&creature - creatures_.data());
        for (auto entry = places->heard_starts[self]; entry < places->heard_starts[self + 1]; ++entry)
            consider(places->heard_near[entry]);
    } else {
        each_near(static_cast<const kinetra::PointIndex *>(nullptr), none, creatures_.size(),
                  creature.position, within, consider);
    }
    Sensor sensor;
    sensor.position = creature.position;
    sensor.velocity = creature.velocity;
    sensor.facing = creature.facing;
    const auto scale = scale_of(creature.body);
    sensor.radius = radius_of(creature);
    sensor.max_speed = settings_.max_speed * scale.speed;
    sensor.hunger = std::clamp(1 - creature.energy / (settings_.energy_limit * scale.mass), 0.f, 1.f);
    sensor.attractor = attractor_near(creature, places);
    // A shape holds room for 128 points, over a kilobyte, so the obstacles near are written
    // into shapes kept from the creature before instead of into new ones (#649); sense() reads
    // only a shape's first `count` points.
    std::vector<kinetra::ConvexShape> own_obstacles;
    auto &local_obstacles = places ? places->obstacles_near : own_obstacles;
    std::size_t used = 0;
    const auto next_obstacle = [&]() -> kinetra::ConvexShape & {
        if (used == local_obstacles.size())
            local_obstacles.emplace_back();
        return local_obstacles[used++];
    };
    if (open_) {
        const float radius = radius_of(creature);
        const float sight = (1 + settings_.sense.radii) * radius;
        const auto area = kinetra::Aabb{creature.position, creature.position}.expanded({sight, sight});
        open_->each(area, [&](const OpenTile &tile) {
            if (tile.rock.radius > 0) {
                auto &shape = next_obstacle();
                shape.points[0] = tile.rock.position;
                shape.count = 1;
                shape.radius = tile.rock.radius;
            }
        });
    }
    bool local = open_.has_value();
    if (!open_ && places) {
        // sense() passes over an obstacle whose surface lies a sight or more from the body's,
        // so beyond a sight and a body's radius from its center; the rest keep their order.
        const float beyond = (1 + settings_.sense.radii) * radius_of(creature);
        each_near(&places->obstacles, places->found, obstacles_.size(), creature.position, beyond,
                  [&](std::size_t index) { next_obstacle() = obstacles_[index]; });
        local = true;
    }
    const auto shapes = local ? std::span<const kinetra::ConvexShape>(local_obstacles.data(), used)
                              : std::span<const kinetra::ConvexShape>(obstacles_);
    std::vector<kinetra::Vec2> own_fires;
    if (objects && !places)
        own_fires = fires();
    auto felt =
        sense(sensor, near, shapes, settings_.sense, heard_from, objects, places ? places->fires : own_fires);
    if (creature.handicap == Handicap::deaf) {
        felt[senses::heard_forward] = felt[senses::heard_left] = felt[senses::heard_loud] = 0;
        if (heard_from)
            heard_from->reset();
    }
    return felt;
}

void World::decide() {
    if (open_) {
        // A camp's building sites lie inside its firelight.
        const float build = settings_.fire_glow;
        for (const auto &creature : creatures_) {
            const float sight = (1 + settings_.sense.radii) * radius_of(creature);
            const float reach = settings_.settling ? std::max(sight, build) : sight;
            explore(kinetra::Aabb{creature.position, creature.position}.expanded({reach, reach}));
        }
        for (const auto &camp : camps_)
            explore(kinetra::Aabb{camp.center, camp.center}.expanded({build, build}));
    }
    if (work_sites_)
        for (auto &creature : creatures_)
            work(creature);
    if (settings_.settling) {
        // Only the grazer that settles changes its load: it is left out of the count while
        // it settles, read as it stands, and counted again with what it then carries.
        count_carried();
        for (auto &creature : creatures_) {
            count_carried(creature, -1);
            settling_ = &creature;
            settle(creature);
            settling_ = nullptr;
            count_carried(creature, 1);
        }
    }
    index_places();
    // Only a mind attends to the objects near (#651): a world of reflex brains looks for none.
    const bool minds = settings_.brain_kind == BrainKind::mind;
    const bool rewarded = settings_.reward_rate > 0;
    if (rewarded)
        earlier_minds_.assign(creatures_.size(), {});
    for (std::size_t index = 0; index < creatures_.size(); ++index) {
        auto &creature = creatures_[index];
        if (rewarded)
            earlier_minds_[index] = creature.mind;
        creature.felt =
            senses_near(creature, &creature.heard_from, &places_, minds ? &creature.seen : nullptr);
        creature.action = creature.learned.decide(
            creature.felt, creature.mind, mood_of(creature.temperament, settings_.diligence), creature.seen);
        if (creature.handicap == Handicap::mute)
            creature.action.call = 0;
    }
    // The count holds only while no load changes: until the creatures move.
    carried_counted_ = false;
    if (settings_.imitation_rate > 0)
        imitate();
    if (settings_.experience_rate > 0)
        for (auto &creature : creatures_) {
            creature.exploring = kinetra::uniform_unit(exploration_) < creature.temperament.curiosity;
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
    // Reward learning comes last, from what each creature does now (#651 step 3).
    if (rewarded)
        for (std::size_t index = 0; index < creatures_.size(); ++index) {
            auto &creature = creatures_[index];
            creature.learned.reinforce(earlier_minds_[index], creature.mind, creature.action,
                                       settings_.reward_rate);
        }
}

float World::radius_of(const Creature &creature) const {
    return settings_.creature_radius * creature.body.size;
}

float World::largest_radius() const {
    float largest = settings_.creature_radius;
    for (const auto &creature : creatures_)
        largest = std::max(largest, radius_of(creature));
    return largest;
}

void World::index_places() {
    std::vector<kinetra::Vec2> points;
    points.reserve(creatures_.size());
    for (const auto &creature : creatures_)
        points.push_back(creature.position);
    places_.creatures.rebuild(points);
    // senses_near() takes the creatures nearer than sense_within() to one, in index order:
    // each of them lies within the square a lookup would look in, so the lists hold them all
    // (#649). The cells stay a little larger than that square, as neighbors_within() needs;
    // the reach is the largest body's, as the creatures alive at this decision have them.
    places_.largest = largest_radius();
    const float listed = widened(sense_within(settings_, places_.largest));
    places_.heard.set_cell(listed / 0.98f);
    places_.heard.rebuild(points);
    places_.heard.neighbors_within(listed, places_.heard_starts, places_.heard_near);
    places_.food.rebuild(food_);
    std::vector<kinetra::Aabb> bounds;
    if (!open_)
        for (const auto &obstacle : obstacles_)
            bounds.push_back(shape_bounds(obstacle));
    places_.obstacles.rebuild(bounds);
    places_.fires = fires();
}

std::vector<kinetra::Vec2> World::fires() const {
    std::vector<kinetra::Vec2> burning;
    for (const auto &camp : camps_)
        if (camp.fire)
            burning.push_back(camp.center);
    return burning;
}

void World::imitate() {
    // Learning changes brains only, so the places indexed at this decision still hold.
    const float sight = (settings_.sense.radii + 2) * settings_.creature_radius;
    for (auto &pupil : creatures_) {
        const Creature *model = nullptr;
        each_near(&places_.creatures, places_.found, creatures_.size(), pupil.position, sight,
                  [&](std::size_t index) {
                      const auto &other = creatures_[index];
                      if (&other != &pupil && other.role == pupil.role &&
                          other.energy > (model ? model->energy : pupil.energy) &&
                          kinetra::distance(other.position, pupil.position) < sight)
                          model = &other;
                  });
        if (model)
            pupil.learned.learn(model->felt, model->action, settings_.imitation_rate, pupil.mind,
                                mood_of(pupil.temperament, settings_.diligence), model->seen);
    }
}

kinetra::Vec2 World::clear_maze_step(kinetra::Vec2 position, kinetra::Vec2 step, float radius) const {
    for (const auto &bounds : walls_)
        step = kinetra::clear_box_move(position, bounds.center(), step,
                                       bounds.half_extents() + kinetra::Vec2{radius, radius}, 0);
    return step;
}

void World::move(Creature &creature) {
    const float dt = settings_.tick_seconds;
    // A body pushes forward and sideways by its own strength (BodyScale), up to its own top speed.
    const auto scale = scale_of(creature.body);
    if (settings_.movement == Movement::body) {
        move_body(creature, scale);
        return;
    }
    const auto push = to_world(
        {creature.action.forward * scale.forward, creature.action.left * scale.sideways}, creature.facing);
    creature.velocity = kinetra::limited(creature.velocity + push * (settings_.max_acceleration * dt),
                                         settings_.max_speed * scale.speed);
    travel(creature, creature.velocity * dt);
}

void World::move_body(Creature &creature, const BodyScale &scale) {
    const float dt = settings_.tick_seconds;
    // Its largest push and its top speed, as a glider has them; its drag forward is the one
    // over the other (scale.forward_drag is forward / speed), so full thrust ends there.
    const float push = settings_.max_acceleration * scale.forward,
                top_speed = settings_.max_speed * scale.speed;
    const float drag = settings_.max_acceleration / settings_.max_speed;
    const float speed = kinetra::length(creature.velocity);
    const kinetra::HeadingLimits limits{.forward_drag = drag * scale.forward_drag,
                                        .side_drag = drag * scale.side_drag,
                                        .turn_time = settings_.turn_time * scale.turn_time,
                                        .turn_rate =
                                            settings_.turn_rate * scale.turn_rate / (1 + speed / top_speed)};
    // Left asks for a centripetal acceleration of left * push, a turn of that over the speed,
    // which Kinetra clamps to the turn rate. Below the speed at which the full push needs the
    // full turn rate at rest, the turn is left times that rate instead: a slow body turns on
    // the spot as far as it is asked to, continuously, and never by 0 / 0.
    const float slow = push / (settings_.turn_rate * scale.turn_rate);
    const float turn = creature.action.left * push / std::max(speed, slow);
    const kinetra::HeadingBody body{.velocity = creature.velocity,
                                    .heading = creature.facing,
                                    .angular_velocity = creature.angular_velocity};
    const auto next = kinetra::step_heading_body(
        body, {.thrust = creature.action.forward * push, .turn = turn}, limits, dt);
    creature.velocity = next.velocity;
    creature.facing = next.heading;
    creature.angular_velocity = next.angular_velocity;
    travel(creature, creature.velocity * dt);
}

void World::part() {
    Parting parting;
    // The closest two bodies can touch from is twice the largest radius alive; the lists and
    // the cells of parted_ grow with it from where they stand for bodies of size 1 (#650).
    parting.touch = 2 * largest_radius();
    // A touch of a unit, two bodies of size 1, is listed as far as before; a longer one as
    // many times farther, in cells kept above the lists' reach as neighbors_within() needs.
    parting.listed = parting.touch > 1 ? parting_listed * parting.touch : parting_listed;
    parted_.set_cell(parting.touch > 1 ? touch_cell * parting.touch : touch_cell);
    auto &bounds = parting.bounds;
    bounds.reserve(creatures_.size());
    for (const auto &creature : creatures_)
        bounds.push_back(creature.position);
    parted_.rebuild(bounds);
    // The first pass takes every pair once, the lower index first, in index order, each as
    // it stands after the pushes before it. A later pass takes only the pairs with a creature
    // that touched another in the pass before: only those can have been pushed into another.
    parting.active.resize(creatures_.size());
    parting.touched.resize(creatures_.size());
    for (std::size_t index = 0; index < creatures_.size(); ++index)
        parting.active[index] = !caught_[index];
    // The index can list every pair that close at once, without a lookup per creature
    // (#649): of the creatures up to `parting.listed` from one where the index holds them,
    // those inside its lookup's square are the ones the lookup finds, in the same order, as
    // long as that square, widened by how far the creature was pushed from where the index
    // holds it, stays within `parting.listed` (part_lists_hold()). Once pushes carry it beyond
    // that, a lookup takes over.
    parted_.neighbors_within(parting.listed, near_starts_, near_at_tick_);
    crowded_at_tick_.clear();
    for (std::size_t index = 0; index < creatures_.size(); ++index)
        if (near_starts_[index + 1] > near_starts_[index])
            crowded_at_tick_.push_back(static_cast<std::uint32_t>(index));
    part_pass(parting);
    for (int pass = 1;; ++pass) {
        if (!parting.pressed)
            return;
        std::swap(parting.active, parting.touched);
        if (pass == part_passes)
            return;
        parting.pressed = false;
        parting.touched.assign(parting.touched.size(), false);
        part_pass(parting);
    }
}

void World::part_pair(Parting &parting, std::size_t first, std::size_t second) {
    // A pair of two active creatures is taken from the lower of them.
    if (second == first || caught_[second] || (parting.active[second] && second < first))
        return;
    auto &one = creatures_[first], &other = creatures_[second];
    // Most pairs found are apart; collide() decides the rest.
    const float radius = radius_of(one), other_radius = radius_of(other);
    if (kinetra::distance(one.position, other.position) > (radius + other_radius) * 1.001f)
        return;
    const kinetra::ContactSettings contacts;
    auto a = parting_body(one, radius), b = parting_body(other, other_radius);
    const auto contact = kinetra::collide(a, b, contacts);
    if (!contact)
        return;
    kinetra::resolve_contact(a, b, *contact, contacts);
    parting.pressed = parting.pressed || contact->penetration > contacts.penetration_slop;
    parting.touched[first] = parting.touched[second] = true;
    for (auto [creature, body, index] : {std::tuple{&one, &a, first}, {&other, &b, second}}) {
        creature->velocity = body->velocity;
        travel(*creature, body->position - creature->position);
        parting.pushed =
            std::max(parting.pushed, kinetra::distance(creature->position, parting.bounds[index]));
    }
}

void World::part_by_lookup(Parting &parting, std::size_t first) {
    // The creatures the index holds in the square around `first` as it stands now, widened
    // for rounding as each_near() widens it, in index order.
    each_near(&parted_, found_at_tick_, creatures_.size(), creatures_[first].position,
              parting.touch + 2 * parting.pushed,
              [&](std::size_t second) { part_pair(parting, first, second); });
}

bool World::part_lists_hold(const Parting &parting) const {
    return widened(widened(parting.touch + 2 * parting.pushed) + parting.pushed) <= parting.listed;
}

void World::part_pass(Parting &parting) {
    // Only the creatures with a neighbor listed are looked at while the lists hold; a creature
    // without one finds nobody to take. The lists stop holding only when a push grows
    // `pushed`, and then every creature from the one after the last taken on is looked up,
    // as each would have been at its turn.
    std::size_t next = 0;
    for (const auto first : crowded_at_tick_) {
        if (!part_lists_hold(parting))
            break;
        next = first + 1;
        if (!parting.active[first])
            continue;
        // The square each_near() would look in, as part_by_lookup() widens it.
        const float wide = widened(parting.touch + 2 * parting.pushed);
        const auto square = point_bounds(creatures_[first].position).expanded({wide, wide});
        for (auto entry = near_starts_[first]; entry < near_starts_[first + 1]; ++entry) {
            const auto second = near_at_tick_[entry];
            const auto at = parting.bounds[second];
            if (at.x >= square.min.x && at.x <= square.max.x && at.y >= square.min.y && at.y <= square.max.y)
                part_pair(parting, first, second);
        }
    }
    if (!part_lists_hold(parting))
        for (std::size_t first = next; first < creatures_.size(); ++first)
            if (parting.active[first])
                part_by_lookup(parting, first);
}

void World::travel(Creature &creature, kinetra::Vec2 step) {
    const float radius = radius_of(creature);
    const float top_speed = settings_.max_speed * scale_of(creature.body).speed;
    if (walls_.empty()) {
        creature.position += step;
    } else {
        // Sweep one axis at a time: sliding along one wall must still respect the next
        // wall. A square envelope gives the round creature room at each corner.
        const auto across = clear_maze_step(creature.position, {step.x, 0}, radius);
        creature.position += across;
        const auto along = clear_maze_step(creature.position, {0, step.y}, radius);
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
        if (const auto &tile = open_->reveal_at(creature.position); tile.rock.radius > 0)
            stop_at_rock(tile.rock);
        if (settings_.movement == Movement::glide)
            creature.facing = facing(creature.velocity, top_speed, creature.facing);
        return;
    }
    // A rock stops only a creature that overlaps it, and moves only that one: with none in
    // reach as the creature stands, every rock leaves it where it is.
    bool rock_near = false;
    each_near(&rocks_at_tick_, found_at_tick_, rocks_.size(), creature.position, radius,
              [&](std::size_t) { rock_near = true; });
    if (rock_near)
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
    // A body faces its heading, which only its turn changes (move_body()).
    if (settings_.movement == Movement::glide)
        creature.facing = facing(creature.velocity, top_speed, creature.facing);
}

void World::eat(Creature &creature) {
    const float touch = radius_of(creature) + settings_.food_radius;
    const float limit = settings_.energy_limit * scale_of(creature.body).mass;
    if (creature.energy >= limit)
        return;
    // The rule is a pass over food_ in order that eats each piece in touch and fills its
    // place with the last piece, which it then looks at first. The pieces in touch are found
    // instead among those that lay near at the tick's start (no piece is added during the
    // moves), by where each lies now, and eaten in the order that pass would eat them.
    std::vector<std::size_t> touching;
    each_near(&food_at_tick_, found_at_tick_, food_.size(), creature.position, touch, [&](std::size_t first) {
        const auto piece = food_now_[first];
        if (piece != gone && kinetra::distance(food_[piece], creature.position) < touch)
            touching.push_back(piece);
    });
    // Highest place first, so the next to eat is at the back.
    std::ranges::sort(touching, std::greater{});
    while (!touching.empty() && creature.energy < limit) {
        // The lowest place in touch; every lower one is out of touch, or already eaten.
        const auto piece = touching.back();
        touching.pop_back();
        const float before = creature.energy;
        creature.energy = std::min(limit, creature.energy + settings_.food_energy);
        if (plants_) {
            // The body keeps the piece's grains up to what it holds; the rest is dung.
            const auto room = std::max(
                grains_of(settings_.flow.body_grains, scale_of(creature.body).mass) - creature.grains, 0);
            const auto kept = std::min(plants_->fruit_grains(), room);
            creature.grains += kept;
            plants_->eat_fruit(food_[piece], kept);
            plants_->book_body(before, creature.energy, static_cast<double>(settings_.food_energy), false,
                               level_of(creature.role));
        }
        ++creature.eaten;
        ++tally_.eaten;
        const auto last = food_.size() - 1;
        food_now_[food_first_[piece]] = gone;
        if (piece != last) {
            food_[piece] = food_.back();
            food_by_hand_[piece] = food_by_hand_.back();
            food_first_[piece] = food_first_[last];
            food_now_[food_first_[piece]] = piece;
            // The last piece, now in the eaten one's place, is looked at next.
            if (const auto moved = std::ranges::find(touching, last); moved != touching.end()) {
                touching.erase(moved);
                touching.push_back(piece);
            }
        }
        food_.pop_back();
        food_by_hand_.pop_back();
        food_first_.pop_back();
    }
}

void World::hunt(Creature &hunter) {
    // A grazer touches the hunter within their two radii, at most its own and the largest
    // radius of the tick (#650). It stands at most moved_most_ from where the tick found it, so
    // one in touch now stood within the widest touch and that distance of the hunter then; the
    // rest keep their order.
    const float radius = radius_of(hunter);
    const float limit = settings_.energy_limit * scale_of(hunter.body).mass;
    each_near(&creatures_at_tick_, found_at_tick_, creatures_.size(), hunter.position,
              radius + largest_at_tick_ + moved_most_, [&](std::size_t index) {
                  const auto &prey = creatures_[index];
                  if (hunter.energy >= limit || prey.role != Role::grazer || caught_[index] ||
                      kinetra::distance(prey.position, hunter.position) >= radius + radius_of(prey) ||
                      sheltered(prey.position))
                      return;
                  caught_[index] = true;
                  if (plants_)
                      take_share(hunter, creatures_[index]);
                  else
                      // A larger grazer feeds its hunter more, in proportion to its mass.
                      hunter.energy =
                          std::min(limit, hunter.energy + settings_.prey_energy * scale_of(prey.body).mass);
                  ++hunter.eaten;
                  ++tally_.caught;
              });
}

void World::take_share(Creature &hunter, Creature &prey) {
    // The hunter takes its share of what the grazer holds; the rest stays in the grazer's body
    // and goes with it into the litter as it leaves the world (breed_and_die).
    const auto &flow = settings_.flow;
    const float limit = settings_.energy_limit * scale_of(hunter.body).mass;
    const float held = prey.energy, gain = flow.catch_share * std::max(0.f, prey.energy);
    prey.energy -= gain;
    plants_->book_body(held, prey.energy, -static_cast<double>(gain), false, level_of(prey.role));
    const float before = hunter.energy;
    hunter.energy = std::min(limit, hunter.energy + gain);
    plants_->book_body(before, hunter.energy, static_cast<double>(gain), false, level_of(hunter.role));
    // Grains likewise, up to what the hunter's body holds; the rest of its share is dung.
    const auto share = static_cast<std::int32_t>(
        std::min(static_cast<double>(flow.catch_share) * static_cast<double>(prey.grains),
                 static_cast<double>(prey.grains)));
    prey.grains -= share;
    const auto room = std::max(grains_of(flow.body_grains, scale_of(hunter.body).mass) - hunter.grains, 0);
    const auto kept = std::min(share, room);
    hunter.grains += kept;
    plants_->drop_dung(prey.position, share - kept);
}

void World::record_death(const Creature &creature, Cause cause) {
    deaths_.push_back({.id = creature.id,
                       .parent = creature.parent,
                       .generation = creature.generation,
                       .tribe = creature.tribe,
                       .role = creature.role,
                       .cause = cause,
                       .age = creature.age,
                       .eaten = creature.eaten,
                       .children = creature.children,
                       .know_how = creature.know_how});
}

void World::breed_and_die() {
    const std::size_t parents = creatures_.size();
    for (std::size_t index = 0; index < parents; ++index) {
        // A body breeds, and pays for a child, in proportion to its mass.
        const float mass = scale_of(creatures_[index].body).mass;
        // A hunter of the night has no children.
        if (caught_[index] || night_hunter(creatures_[index]) ||
            creatures_[index].energy < settings_.breed_energy * mass ||
            creatures_.size() >= static_cast<std::size_t>(settings_.population_limit))
            continue;
        // Under flow a child's body needs its grains too, which its parent must hold.
        const auto grains = plants_ ? grains_of(settings_.flow.birth_grains, mass) : 0;
        if (creatures_[index].grains < grains)
            continue;
        auto &parent = creatures_[index];
        const float before = parent.energy;
        parent.energy -= settings_.birth_energy * mass;
        if (plants_)
            plants_->book_body(before, parent.energy, 0, false, level_of(parent.role));
        ++parent.children;
        if (settings_.reward_rate > 0)
            parent.mind.reward += rewards::child;
        // The child leaves the way its parent came from, so the two part at once.
        Creature child;
        child.position = parent.position;
        child.velocity = -parent.velocity;
        child.facing = -parent.facing;
        child.energy = settings_.birth_energy * mass;
        if (plants_)
            plants_->book_body(0, child.energy, 0, false, level_of(parent.role));
        parent.grains -= grains;
        child.grains = grains;
        // How fast it changes it has from its parent, adapted first (Schwefel's order), so
        // that its brain, body and temperament change by its own rates. At factors of 1 every
        // product below is the setting itself, exactly.
        child.mutation = adapted(parent.mutation, genome_, settings_.mutation_adaptation);
        child.brain = parent.brain.mutated(mutation_, settings_.mutation_chance * child.mutation.chance,
                                           settings_.mutation_strength * child.mutation.strength);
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
        child.temperament.diligence = parent.temperament.diligence;
        if (settings_.settling && settings_.diligence_drift > 0 && child.role == Role::grazer)
            child.temperament.diligence = std::clamp(
                parent.temperament.diligence +
                    static_cast<float>(kinetra::standard_normal(trait_)) * settings_.diligence_drift,
                0.f, 1.f);
        // Its body is its parent's, its genes drifted from a stream of their own.
        child.body = drifted(parent.body, genome_, settings_.body_drift * child.mutation.strength);
        // And its temperament, drifted from the same stream after its body.
        const float diligence = child.temperament.diligence;
        child.temperament =
            drifted(parent.temperament, genome_, settings_.temperament_drift * child.mutation.strength);
        child.temperament.diligence = diligence;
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
            record_death(creatures_[index], Cause::caught);
            if (plants_)
                plants_->book_death(creatures_[index].energy, creatures_[index].grains,
                                    creatures_[index].position, level_of(creatures_[index].role));
            drop_materials(creatures_[index]);
            drop_carried(creatures_[index]);
        }
    }
    creatures_.resize(kept);
    std::erase_if(creatures_, [&](const Creature &creature) {
        const bool starved = creature.energy <= 0;
        if (!starved && creature.age < settings_.lifespan * scale_of(creature.body).lifetime)
            return false;
        ++(starved ? tally_.starved : tally_.aged);
        record_death(creature, starved ? Cause::starved : Cause::aged);
        if (plants_)
            plants_->book_death(creature.energy, creature.grains, creature.position, level_of(creature.role));
        drop_materials(creature);
        drop_carried(creature);
        return true;
    });
}

void World::grow_food() {
    // Outside a drought the sum is the one it always was, so recorded runs keep their numbers.
    const float rate =
        drought_ticks_ > 0 ? settings_.food_per_second * settings_.drought_factor : settings_.food_per_second;
    food_due_ += rate * settings_.tick_seconds;
    while (food_due_ >= 1) {
        food_due_ -= 1;
        const auto limit = static_cast<std::size_t>(settings_.food_limit);
        if (open_ && !creatures_.empty() && food_.size() >= limit) {
            // Redistribute abandoned food when it would otherwise keep new land barren. The
            // hand's food stays where the user put it (#627).
            for (std::size_t piece = 0; piece < food_.size(); ++piece)
                if (food_by_hand_[piece] == 0 && far_from_creatures(food_[piece])) {
                    food_.erase(food_.begin() + static_cast<std::ptrdiff_t>(piece));
                    food_by_hand_.erase(food_by_hand_.begin() + static_cast<std::ptrdiff_t>(piece));
                    break;
                }
        }
        if (food_.size() < limit)
            grow_piece();
    }
}

void World::rest_squares() {
    std::vector<std::pair<int, int>> near;
    near.reserve(9 * creatures_.size());
    // The squares a creature sees into: its sight, as decide() reveals it, at the default size.
    const float sight = (1 + settings_.sense.radii) * settings_.creature_radius;
    const kinetra::Vec2 reach{sight, sight};
    for (const auto &creature : creatures_) {
        const auto first = kinetra::grid_cell(creature.position - reach, OpenTerrain::tile_size),
                   last = kinetra::grid_cell(creature.position + reach, OpenTerrain::tile_size);
        for (int column = first.column; column <= last.column; ++column)
            for (int row = first.row; row <= last.row; ++row)
                near.emplace_back(column, row);
    }
    std::sort(near.begin(), near.end());
    near.erase(std::unique(near.begin(), near.end()), near.end());
    auto slept = plants_->rest(near);
    if (slept.empty())
        return;
    std::vector<std::pair<int, int>> asleep;
    asleep.reserve(slept.size());
    for (const auto square : slept)
        asleep.emplace_back(square.column, square.row);
    std::sort(asleep.begin(), asleep.end());
    // The pieces keep their order, as the food's index of places expects nothing else.
    std::size_t kept = 0;
    for (std::size_t piece = 0; piece < food_.size(); ++piece) {
        const auto square = kinetra::grid_cell(food_[piece], OpenTerrain::tile_size);
        if (food_by_hand_[piece] == 0 &&
            std::binary_search(asleep.begin(), asleep.end(), std::pair{square.column, square.row})) {
            plants_->return_fruit(food_[piece]);
            continue;
        }
        food_[kept] = food_[piece];
        food_by_hand_[kept] = food_by_hand_[piece];
        ++kept;
    }
    food_.resize(kept);
    food_by_hand_.resize(kept);
}

void World::grow_plants() {
    if (open_ && ticks_ % static_cast<std::uint64_t>(ticks_per_second(settings_)) == 0)
        rest_squares();
    if (settings_.settling)
        plants_->set_marks(plant_marks());
    plants_->set_wild_growth(drought_ticks_ > 0 ? static_cast<double>(settings_.drought_factor) : 1.0);
    for (const auto point :
         plants_->update(ticks_, [this](kinetra::Vec2 point) { return fruit_fits(point); })) {
        food_.push_back(point);
        food_by_hand_.push_back(0);
    }
}

bool World::in_gate(kinetra::Vec2 point, float margin) const {
    return rift_gate_ && rift_gate_->expanded({margin, margin}).overlaps({point, point});
}

bool World::fruit_fits(kinetra::Vec2 point) const {
    return plants_->covers(point, settings_.food_radius) && clear(point, settings_.food_radius) &&
           !in_gate(point, settings_.food_radius);
}

void World::grow_piece() {
    // A piece whose place lies in a kiln's smoke does not grow; its place is drawn all the same.
    const auto grow = [&](kinetra::Vec2 point) {
        if (smoky(point)) {
            ++tally_.smothered;
        } else {
            food_.push_back(point);
            food_by_hand_.push_back(0);
        }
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

void World::index_tick() {
    food_at_tick_.rebuild(food_);
    std::vector<kinetra::Aabb> bounds;
    bounds.reserve(rocks_.size());
    food_now_.resize(food_.size());
    food_first_.resize(food_.size());
    for (std::size_t piece = 0; piece < food_.size(); ++piece)
        food_now_[piece] = food_first_[piece] = piece;
    bounds.clear();
    for (const auto &rock : rocks_)
        bounds.push_back(point_bounds(rock.position).expanded({rock.radius, rock.radius}));
    rocks_at_tick_.rebuild(bounds);
    std::vector<kinetra::Vec2> points;
    if (std::ranges::any_of(creatures_,
                            [](const Creature &creature) { return creature.role == Role::hunter; }))
        for (const auto &creature : creatures_)
            points.push_back(creature.position);
    creatures_at_tick_.rebuild(points);
    moved_most_ = 0;
    largest_at_tick_ = largest_radius();
}

void World::tick() {
    if (ticks_ % static_cast<std::uint64_t>(settings_.decision_ticks) == 0)
        decide();
    const float dt = settings_.tick_seconds;
    index_tick();
    caught_.assign(creatures_.size(), false);
    deaths_.clear();
    for (std::size_t index = 0; index < creatures_.size(); ++index) {
        // A grazer caught earlier in this tick does nothing more.
        if (caught_[index])
            continue;
        auto &creature = creatures_[index];
        const auto before = creature.position;
        move(creature);
        if (plants_ && open_)
            cover_revealed();
        moved_most_ = std::max(moved_most_, kinetra::distance(before, creature.position));
        const auto eaten_before = creature.eaten;
        if (creature.role == Role::hunter)
            hunt(creature);
        else
            eat(creature);
        if (creature.exploring && creature.eaten != eaten_before) {
            // One lesson per decision, even if the same short move reaches several meals.
            creature.learned.learn(creature.felt, creature.action, settings_.experience_rate, creature.mind,
                                   mood_of(creature.temperament, settings_.diligence), creature.seen);
            creature.exploring = false;
        }
        if (settings_.reward_rate > 0) {
            creature.mind.reward += static_cast<float>(creature.eaten - eaten_before) * rewards::meal;
            if (lit(creature.position))
                creature.mind.reward += rewards::warmth_per_second * dt;
        }
        // A body burns by Kleiber's law at rest and at its own top speed (BodyScale).
        const auto scale = scale_of(creature.body);
        const float share = kinetra::length(creature.velocity) / (settings_.max_speed * scale.speed);
        const float call = std::max(0.f, creature.action.call);
        // By a fire a creature rests at a share of the cost.
        const float rest =
            settings_.rest_cost * scale.kleiber * (lit(creature.position) ? settings_.fire_rest_share : 1);
        const float held = creature.energy;
        // A hunter of the night pays nothing: it leaves at dawn whatever it caught.
        if (!night_hunter(creature))
            creature.energy -=
                (rest + settings_.speed_cost * scale.kleiber * share * share + settings_.call_cost * call) *
                dt;
        if (plants_)
            plants_->book_body(held, creature.energy, 0, false, level_of(creature.role));
        creature.age += dt;
    }
    if (settings_.bodies) {
        part();
        // Parting can push a body onto a square no one revealed yet: its plants must be there
        // before a death or a meal is booked on it.
        if (plants_ && open_) {
            for (const auto &creature : creatures_)
                open_->reveal_at(creature.position);
            cover_revealed();
        }
    }
    if (rift_gate_ && rift_damage() == rift_hits_to_open)
        open_rift(*rift_gate_);
    breed_and_die();
    tell_night_deaths();
    if (plants_)
        grow_plants();
    else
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
    if (drought_ticks_ > 0)
        --drought_ticks_;
    ++ticks_;
    turn_night();
}

bool World::night() const {
    const auto clock = night_clock();
    return clock && clock->night;
}

std::optional<World::NightClock> World::night_clock() const {
    if (!settings_.night.on)
        return std::nullopt;
    const double per_second = 1.0 / static_cast<double>(settings_.tick_seconds);
    const auto day = kinetra::ticks_in(settings_.night.day_seconds, per_second);
    const auto whole = day + kinetra::ticks_in(settings_.night.night_seconds, per_second);
    const auto phase = ticks_ % whole;
    NightClock clock;
    clock.night = phase >= day;
    clock.count = static_cast<int>(ticks_ / whole) + 1;
    clock.moonlit = clock.night && (static_cast<std::uint64_t>(clock.count) + seed_) % 2 == 0;
    const auto left = (clock.night ? whole : day) - phase;
    const auto second = std::max<std::uint64_t>(kinetra::ticks_in(1.0, per_second), 1);
    clock.seconds_left = static_cast<int>((left + second - 1) / second);
    return clock;
}

void World::tell_night_deaths() {
    if (!night())
        return;
    // A tribe whose last grazer a hunter caught in this tick died in the night: told once.
    for (const auto &death : deaths_) {
        if (death.cause != Cause::caught || death.role != Role::grazer)
            continue;
        const bool lives = std::ranges::any_of(creatures_, [&](const Creature &creature) {
            return creature.role == Role::grazer && creature.tribe == death.tribe;
        });
        const bool told = std::ranges::any_of(chronicle_, [&](const Event &event) {
            return event.tick == ticks_ && event.kind == EventKind::died_in_night &&
                   event.tribe == death.tribe;
        });
        if (!lives && !told)
            chronicle_.push_back({ticks_, EventKind::died_in_night, death.tribe});
    }
}

void World::turn_night() {
    if (!settings_.night.on)
        return;
    const double per_second = 1.0 / static_cast<double>(settings_.tick_seconds);
    const auto day = kinetra::ticks_in(settings_.night.day_seconds, per_second);
    const auto phase = ticks_ % (day + kinetra::ticks_in(settings_.night.night_seconds, per_second));
    if (phase == 0) {
        // Dawn: the pack leaves, as a death of its own cause, so an observer sees it go; a hunter
        // the hand released stays.
        std::erase_if(creatures_, [&](const Creature &creature) {
            if (!night_hunter(creature))
                return false;
            record_death(creature, Cause::left);
            return true;
        });
        night_first_ = night_pack_ = 0;
        return;
    }
    if (phase != day)
        return;
    // Nightfall: each living tribe is told whether a fire of its own burns; then a pack walks
    // in, each hunter on a side of the meadow it draws, within the edge.
    ++tally_.nights;
    std::vector<std::uint8_t> tribes;
    for (const auto &creature : creatures_)
        if (creature.role == Role::grazer && std::ranges::find(tribes, creature.tribe) == tribes.end())
            tribes.push_back(creature.tribe);
    std::ranges::sort(tribes);
    for (const auto tribe : tribes) {
        const bool burning = std::ranges::any_of(
            camps_, [tribe](const Camp &camp) { return camp.tribe == tribe && camp.fire; });
        chronicle_.push_back({ticks_, burning ? EventKind::night_lit : EventKind::night_dark, tribe});
    }
    // The pack: as set, or one draw for each grazer living, so it grows with the family.
    int pack = settings_.night.pack;
    if (pack == 0) {
        for (const auto &creature : creatures_) {
            if (creature.role != Role::grazer)
                continue;
            const float draw = kinetra::uniform_between(placement_, 0, 1);
            if (draw < settings_.night.pack_share)
                ++pack;
        }
        pack = std::clamp(pack, 1, settings_.night.pack_limit);
    }
    const float margin = settings_.creature_radius * night_hunter_->body.size;
    night_first_ = next_id_;
    night_pack_ = 0;
    for (int hunter = 0; hunter < pack; ++hunter) {
        if (creatures_.size() >= static_cast<std::size_t>(settings_.population_limit))
            break;
        const int side = kinetra::uniform_index(placement_, 4);
        auto strip = bounds_;
        const float edge = settings_.night.edge;
        if (side == 0)
            strip.max.x = strip.min.x + edge;
        else if (side == 1)
            strip.min.x = strip.max.x - edge;
        else if (side == 2)
            strip.max.y = strip.min.y + edge;
        else
            strip.min.y = strip.max.y - edge;
        creatures_.push_back(make_founder_creature(*night_hunter_, true, free_point(margin, strip)));
        ++night_pack_;
        ++tally_.night_hunters;
    }
}

bool World::night_hunter(const Creature &creature) const {
    return creature.role == Role::hunter && night_pack_ > 0 && creature.id >= night_first_ &&
           creature.id - night_first_ < night_pack_;
}

bool World::start_drought() {
    if (drought_ticks_ > 0)
        return false;
    drought_ticks_ =
        kinetra::ticks_in(settings_.drought_seconds, 1.0 / static_cast<double>(settings_.tick_seconds));
    ++tally_.droughts;
    return true;
}

Census census(const World &world) {
    Census count;
    count.population = world.creatures().size();
    count.food = world.food().size();
    double generations = 0, energy = 0, diligence = 0, chance = 0, strength = 0;
    std::size_t grazers = 0;
    for (const auto &creature : world.creatures()) {
        generations += creature.generation;
        energy += creature.energy;
        chance += creature.mutation.chance;
        strength += creature.mutation.strength;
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
        diligence += creature.temperament.diligence;
        count.least_diligence = grazers == 0
                                    ? creature.temperament.diligence
                                    : std::min(count.least_diligence, creature.temperament.diligence);
        count.most_diligence = std::max(count.most_diligence, creature.temperament.diligence);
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
        count.mutation_chance = static_cast<float>(chance / static_cast<double>(count.population));
        count.mutation_strength = static_cast<float>(strength / static_cast<double>(count.population));
    }
    if (grazers > 0)
        count.diligence = static_cast<float>(diligence / static_cast<double>(grazers));
    return count;
}

} // namespace evo
