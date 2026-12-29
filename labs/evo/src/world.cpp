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
#include <iterator>
#include <limits>
#include <span>
#include <stdexcept>
#include <tuple>

namespace evo {
namespace {
constexpr float wall_thickness = 1;
constexpr int placement_tries = 64;
constexpr std::uint32_t mutation_stream = 0x9e3779b9u;
constexpr std::uint32_t exploration_stream = 0x45564f58u;
constexpr std::uint32_t tool_stream = 0x544f4f4cu;
constexpr std::uint32_t discovery_stream = 0x46495245u;
constexpr std::uint32_t trait_stream = 0x574f524bu;
constexpr float exploration_size = .30f;
constexpr std::array<kinetra::Aabb, 4> maze_layout{{
    {{-.70f, -1}, {-.62f, .35f}},
    {{-.26f, -.35f}, {-.18f, 1}},
    {{.18f, -1}, {.26f, .35f}},
    {{.62f, -.35f}, {.70f, 1}},
}};
constexpr float maze_radius_share = .125f;
constexpr float gate_height_share = .60f;
constexpr int rift_food_share = 4;
constexpr int night_sides_tried = 8;
constexpr float maze_patch_width_share = .15f, maze_patch_height_share = .325f;
constexpr int regime_patches = 3;
constexpr float regime_smell_ranges = 1, regime_hearing_radii = 80;

constexpr int part_passes = 4;

kinetra::Aabb point_bounds(kinetra::Vec2 point) {
    return {point, point};
}

constexpr std::size_t gone = std::numeric_limits<std::size_t>::max();

kinetra::Aabb shape_bounds(const kinetra::ConvexShape &shape) {
    kinetra::Aabb box{shape.points[0], shape.points[0]};
    for (std::size_t point = 1; point < shape.count; ++point) {
        box.min = {std::min(box.min.x, shape.points[point].x), std::min(box.min.y, shape.points[point].y)};
        box.max = {std::max(box.max.x, shape.points[point].x), std::max(box.max.y, shape.points[point].y)};
    }
    return box.expanded({shape.radius, shape.radius});
}

float widened(float reach) {
    return reach * 1.001f + 0.001f;
}

float sense_within(const WorldSettings &settings, float largest) {
    const float reach = std::max(settings.sense.radii, settings.sense.hearing_radii) * largest;
    return reach + 2 * largest;
}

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
}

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
    case Habitat::river:
        return "river";
    case Habitat::regions:
        return "regions";
    }
    throw std::invalid_argument("Unknown habitat");
}

std::optional<Habitat> habitat_named(std::string_view name) {
    for (const auto habitat : all_habitats)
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

WorldRules own_rules(const WorldSettings &settings) {
    WorldRules own{.mutation_chance = settings.mutation_chance};
    if (settings.night.pack > 0)
        own.night_hunters = settings.night.pack;
    return own;
}

int ticks_per_second(const WorldSettings &settings) {
    const float per_second = 1 / settings.tick_seconds;
    if (!(per_second >= 1 && per_second < 1e6f))
        return 0;
    const int below = static_cast<int>(per_second);
    for (const int ticks : {below, below + 1})
        if (1 / static_cast<float>(ticks) == settings.tick_seconds)
            return ticks;
    return 0;
}

namespace {
kinetra::Aabb start_box(const WorldSettings &settings) {
    const auto half = settings.half_extents;
    if (settings.habitat != Habitat::regions)
        return {-half, half};
    const auto center = region_place(settings.start).start;
    return {center - half, center + half};
}

void validate_regions(const WorldSettings &s) {
    if (std::ranges::find(all_regions, s.start) == all_regions.end())
        throw std::invalid_argument("Unknown start");
    if (s.start != Region::meadow && s.habitat != Habitat::regions)
        throw std::invalid_argument("--start requires --habitat regions");
    if (s.habitat != Habitat::regions)
        return;
    if (2 * s.creature_radius * size_range[1] >= region_wall_reach)
        throw std::invalid_argument("The large world's walls stop creatures of a smaller radius only");
    if (s.ecology == Ecology::flow)
        throw std::invalid_argument("--habitat regions grows its food in pieces: leave --ecology flow out");
}

void validate_flow(const WorldSettings &s) {
    if (s.food_patches > 0)
        throw std::invalid_argument("--ecology flow grows its food on plants: leave --patches out");
    const auto &f = s.flow;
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

std::int32_t grains_of(float per_mass, float mass) {
    constexpr double most = 1e9;
    return static_cast<std::int32_t>(
        std::min(static_cast<double>(per_mass) * static_cast<double>(mass), most));
}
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
                        positive(s.max_acceleration) && std::isfinite(s.turn_time) && s.turn_time >= 0 &&
                        positive(s.turn_rate);
    const bool counts = s.rocks >= 0 && s.food_limit >= 0 && s.food_at_start >= 0 && s.founders >= 0 &&
                        s.hunters >= 0 && s.population_limit >= 0 && s.rescue_below >= 0 &&
                        s.hunter_rescue_below >= 0 && s.hand_pieces >= 0 && s.hand_stones >= 0 &&
                        s.hand_wood >= 0 && s.hand_hunters >= 0;
    const bool energy =
        positive(s.food_energy) && positive(s.birth_energy) && s.breed_energy > s.birth_energy &&
        s.energy_limit >= s.breed_energy && std::isfinite(s.energy_limit) && s.rest_cost >= 0 &&
        s.speed_cost >= 0 && std::isfinite(s.rest_cost) && std::isfinite(s.speed_cost) && s.call_cost >= 0 &&
        std::isfinite(s.call_cost) && positive(s.lifespan) && positive(s.rescue_seconds) &&
        positive(s.prey_energy) && s.food_per_second >= 0 && std::isfinite(s.food_per_second) &&
        positive(s.drought_seconds) && share(s.drought_factor) && positive(s.flood_radius) &&
        positive(s.flood_seconds) && positive(s.flood_wash);
    const bool mutation = share(s.mutation_chance) && s.mutation_strength >= 0 &&
                          std::isfinite(s.mutation_strength) && s.imitation_rate >= 0 &&
                          std::isfinite(s.imitation_rate) && share(s.experience_rate) && s.reward_rate >= 0 &&
                          std::isfinite(s.reward_rate);
    if (!sizes || !motion || !counts || !energy || !mutation || s.food_patches < 0)
        throw std::invalid_argument("Invalid world settings");
    if (std::ranges::find(all_habitats, s.habitat) == all_habitats.end())
        throw std::invalid_argument("Unknown habitat");
    if (s.habitat == Habitat::river)
        river_of(s);
    validate_regions(s);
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
    if (s.ground.mode != GroundMode::off) {
        validate(s.ground);
        if (s.ecology == Ecology::flow)
            throw std::invalid_argument("--ecology flow has a soil of its own: leave --ground out");
        if (ticks_per_second(s) == 0)
            throw std::invalid_argument("The ground needs a whole number of ticks in a second");
    }
    if (s.climate.seasons) {
        validate(s.climate);
        if (s.ecology == Ecology::flow)
            throw std::invalid_argument("--ecology flow has a day of its own: leave --seasons out");
        if (ticks_per_second(s) == 0)
            throw std::invalid_argument("The seasons need a whole number of ticks in a second");
    }
    if (s.carcasses.on) {
        validate(s.carcasses);
        if (s.ecology == Ecology::flow)
            throw std::invalid_argument(
                "--ecology flow returns the dead to its own soil: leave --carcasses out");
        if (ticks_per_second(s) == 0)
            throw std::invalid_argument("The carcasses need a whole number of ticks in a second");
    }
    if (s.growth.on) {
        validate(s.growth);
        if (s.ecology == Ecology::flow)
            throw std::invalid_argument("--ecology flow knows no youth: leave --growth out");
    }
    if (s.bonds.two_parents && !s.bonds.on)
        throw std::invalid_argument("Two parents choose each other by their bonds: bonds must be on");
    if (s.bonds.acts.any() && !s.bonds.on)
        throw std::invalid_argument("What creatures do for each other needs their bonds: bonds must be on");
    if (s.bonds.on) {
        validate(s.bonds);
        if (ticks_per_second(s) == 0)
            throw std::invalid_argument("The bonds need a whole number of ticks in a second");
    }
    if (s.roads.mode != RoadMode::off) {
        validate(s.roads);
        if (s.ecology == Ecology::flow)
            throw std::invalid_argument("--ecology flow is stored without roads: leave --roads out");
        if (ticks_per_second(s) == 0)
            throw std::invalid_argument("The roads need a whole number of ticks in a second");
    }
    if (s.stores.on) {
        validate(s.stores);
        if (s.ecology == Ecology::flow)
            throw std::invalid_argument("--ecology flow is stored without stores: leave --stores out");
        if (s.stores.wood < s.pile_limit || s.stores.cost_wood + s.pile_limit / 2 > s.pile_limit)
            throw std::invalid_argument("A store holds no less than a camp, which can pay for it");
    }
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

float youth_of(const Creature &creature, const WorldSettings &settings) {
    const float youth = settings.growth.youth * settings.lifespan;
    const bool born = creature.parent != 0 && creature.parent != creature.id;
    if (!born || creature.age >= youth * std::max(1.f, creature.body.size))
        return 1;
    return std::min(1.f, creature.age / (youth * lifetime_of(creature.body)));
}

float grown_up(const Creature &creature, const WorldSettings &settings) {
    return settings.growth.on ? youth_of(creature, settings) : 1;
}

BodyScale scale_of(const Creature &creature, const WorldSettings &settings) {
    auto scale = scale_of(creature.body);
    if (settings.growth.on)
        if (const float up = grown_up(creature, settings); up < 1)
            scale = young(scale, settings.growth, up);
    return scale;
}

float most_energy(const Creature &creature, const WorldSettings &settings) {
    const auto scale = scale_of(creature, settings);
    return settings.energy_limit * scale.mass * scale.grown;
}

float split_energy(const Creature &creature, const WorldSettings &settings) {
    const float enough = settings.breed_energy * scale_of(creature.body).mass;
    return settings.bonds.two_parents && creature.role == Role::grazer
               ? std::max(enough, full_share * most_energy(creature, settings))
               : enough;
}

float newborn_energy(const Creature &creature, const WorldSettings &settings) {
    return settings.birth_energy * scale_of(creature.body).mass;
}

float flesh_of(const Creature &creature, const WorldSettings &settings) {
    const auto scale = scale_of(creature, settings);
    return settings.prey_energy * scale.mass * scale.grown * scale.grown;
}

World::World(const WorldSettings &settings, std::uint32_t seed, std::span<const Founder> founders)
    : settings_(settings), rules_(own_rules(settings)), seed_(seed),
      founders_(founders.begin(), founders.end()), bounds_(start_box(settings)), placement_(seed),
      mutation_(seed + mutation_stream), exploration_(seed + exploration_stream),
      tool_choice_(seed + tool_stream), discovery_(seed + discovery_stream), trait_(seed + trait_stream),
      genome_(seed + genome_stream), mating_(seed + mating_stream) {
    validate(settings_);
    for (auto &founder : founders_) {
        founder.brain = kind_of_world(founder.brain);
        founder.preferences = preferences_held(founder);
    }
    if (settings_.night.on) {
        night_hunter_ = stored_open_world_hunter();
        night_hunter_->brain = kind_of_world(night_hunter_->brain);
    }
    if (!has_founder(Role::grazer) && (settings_.founders > 0 || settings_.rescue_below > 0))
        throw std::invalid_argument("A world with creatures needs a founder");
    if (!has_founder(Role::hunter) && settings_.hunters > 0)
        throw std::invalid_argument("A world with hunters needs a hunter founder");
    const auto half = settings_.half_extents;
    if (endless(settings_.habitat)) {
        open_.emplace(seed, 2 * settings_.creature_radius,
                      settings_.rocks > 0 ? settings_.rock_radius_min : 0.f,
                      settings_.rocks > 0 ? settings_.rock_radius_max : 0.f, has_regions());
        explore(bounds_);
    }
    if (has_regions()) {
        river_ = region_river();
        rift_gate_ = region_rift_gate();
        reached_[static_cast<std::size_t>(settings_.start)] = true;
    }
    if (settings_.habitat == Habitat::maze) {
        const auto scale = [half](kinetra::Vec2 point) {
            return kinetra::Vec2{half.x * point.x, half.y * point.y};
        };
        for (const auto &box : maze_layout)
            add_wall({scale(box.min), scale(box.max)});
    }
    if (settings_.habitat == Habitat::river) {
        river_ = river_of(settings_);
        for (const auto &box : river_->walls())
            add_wall(box);
    }
    if (settings_.habitat == Habitat::rift) {
        const float gate_half = half.y * gate_height_share;
        rift_gate_ = kinetra::Aabb{{half.x, -gate_half}, {half.x + wall_thickness, gate_half}};
    }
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
    for (int patch = 0; patch < settings_.food_patches; ++patch) {
        const auto grown = std::int64_t{patch} * settings_.patch_pieces / settings_.food_patches;
        patches_.push_back({free_point(settings_.patch_radius), static_cast<int>(grown)});
    }
    if (settings_.ecology == Ecology::flow && open_) {
        plants_.emplace(settings_.flow, OpenTerrain::tile_size, ticks_per_second(settings_),
                        settings_.food_energy, settings_.food_radius, seed + plants_stream);
        cover_revealed(true);
    } else if (settings_.ecology == Ecology::flow) {
        auto box = bounds_;
        if (rift_gate_)
            box.max.x += settings_.half_extents.x;
        plants_.emplace(settings_.flow, box, ticks_per_second(settings_), settings_.food_energy,
                        settings_.food_radius, seed + plants_stream,
                        [this](kinetra::Vec2 center) { return clear(center, 0) && !in_gate(center, 0); });
    }
    if (settings_.ground.mode != GroundMode::off)
        ground_.emplace(settings_.ground, settings_.food_per_second, half, seed, has_regions());
    if (settings_.roads.mode != RoadMode::off)
        roads_.emplace(settings_.roads);
    if (settings_.climate.seasons)
        climate_.emplace(settings_.climate, ticks_per_second(settings_));
    if (settings_.carcasses.on)
        carcasses_.emplace(settings_.carcasses, ticks_per_second(settings_));
    if (plants_) {
        const auto fits = [this](kinetra::Vec2 point) { return fruit_fits(point); };
        for (int piece = 0; piece < settings_.food_at_start; ++piece)
            if (const auto point = plants_->bear_anywhere(fits))
                lay_food(*point, FoodSource::grown);
    } else {
        for (int piece = 0; piece < std::min(settings_.food_at_start, settings_.food_limit); ++piece)
            grow_piece(std::nullopt);
    }
    for (int creature = 0; creature < settings_.founders; ++creature)
        creatures_.push_back(founder_creature(settings_.mutate_founders, Role::grazer));
    for (int creature = 0; creature < settings_.hunters; ++creature)
        creatures_.push_back(founder_creature(settings_.mutate_founders, Role::hunter));
    if (river_ && settings_.settling)
        lay_hearth_stones();
    if (settings_.tools)
        set_up_crafting();
}

World::World(const WorldSettings &settings, Restored)
    : settings_(settings), rules_(own_rules(settings)), bounds_(start_box(settings)) {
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

std::array<kinetra::Aabb, 4> World::boundary_walls() const {
    const auto [low, high] = bounds_;
    const float t = wall_thickness;
    return {{{{low.x - t, low.y - t}, {low.x, high.y + t}},
             {{high.x, low.y - t}, {high.x + t, high.y + t}},
             {{low.x - t, low.y - t}, {high.x + t, low.y}},
             {{low.x - t, high.y}, {high.x + t, high.y + t}}}};
}

void World::add_boundary_obstacles() {
    for (const auto &bounds : boundary_walls())
        obstacles_.push_back(wall(bounds.min, bounds.max));
}

void World::open_region_rift(kinetra::Aabb gate) {
    const auto rift = region_place(Region::rift).area;
    const kinetra::Vec2 wall{gate.max.x - gate.min.x, gate.max.x - gate.min.x};
    beyond_rift_ = rift.expanded(-wall);
    rift_gate_.reset();
    const auto limit = static_cast<std::size_t>(settings_.food_limit);
    const auto store = std::min(static_cast<std::size_t>(rift_store), limit);
    food_.resize(std::min(food_.size(), limit - store));
    food_sources_.resize(food_.size());
    for (std::size_t piece = 0; piece < store; ++piece)
        lay_food(free_point(settings_.food_radius, *beyond_rift_), FoodSource::steady);
}

void World::open_rift(kinetra::Aabb gate) {
    ways_out_.clear();
    if (has_regions()) {
        open_region_rift(gate);
        return;
    }
    rift_gate_.reset();
    work_sites_.reset();
    constexpr std::size_t boundary_sides = 4;
    obstacles_.resize(obstacles_.size() - boundary_sides);
    add_wall({{gate.min.x, bounds_.min.y}, {gate.max.x, gate.min.y}});
    add_wall({{gate.min.x, gate.max.y}, {gate.max.x, bounds_.max.y}});
    bounds_.max.x += settings_.half_extents.x;
    add_boundary_obstacles();
    beyond_rift_ = kinetra::Aabb{{gate.max.x, bounds_.min.y}, bounds_.max};

    if (plants_)
        return;
    const auto limit = static_cast<std::size_t>(settings_.food_limit);
    const auto cache = std::min(static_cast<std::size_t>(settings_.food_at_start / rift_food_share), limit);
    food_.resize(std::min(food_.size(), limit - cache));
    food_sources_.resize(food_.size());
    for (std::size_t piece = 0; piece < cache; ++piece)
        lay_food(free_point(settings_.food_radius, *beyond_rift_), FoodSource::steady);
}

std::optional<kinetra::Aabb> World::hand_square(kinetra::Vec2 center, float radius, float margin) const {
    if (!std::isfinite(center.x) || !std::isfinite(center.y) || flooded(center))
        return std::nullopt;
    kinetra::Aabb square{center - kinetra::Vec2{radius, radius}, center + kinetra::Vec2{radius, radius}};
    if (!open_) {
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

void World::set_rules(const WorldRules &rules) {
    check_rules(rules, own_rules(settings_));
    rules_ = rules;
}

bool World::hand_reaches(kinetra::Vec2 point) const {
    return hand_square(point, settings_.hand_radius, settings_.food_radius).has_value();
}

void World::lay_food(kinetra::Vec2 point, FoodSource source) {
    food_.push_back(point);
    food_sources_.push_back(source);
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
        lay_food(*point, FoodSource::hand);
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
    static_cast<void>(kind_of_world(founder.brain));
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
        creatures_.push_back(
            make_founder_creature(founder, true, point, has_regions() ? center : kinetra::Vec2{}));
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
    return free_point(margin, region, placement_);
}

kinetra::Vec2 World::free_point(float margin, kinetra::Aabb region, std::mt19937 &random) {
    kinetra::Vec2 point;
    for (int attempt = 0; attempt < placement_tries; ++attempt) {
        point = {kinetra::uniform_between(random, region.min.x + margin, region.max.x - margin),
                 kinetra::uniform_between(random, region.min.y + margin, region.max.y - margin)};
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
    const auto ground = [this](kinetra::Vec2 center) { return off_rocks(center, 0); };
    for (const auto square : open_->revealed())
        plants_->add_square(square, ground, at_start);
}

World::ResourceBox World::resource_box(std::mt19937 &random) {
    if (!open_ || creatures_.empty())
        return {bounds_};
    const auto index = kinetra::uniform_index(random, static_cast<int>(creatures_.size()));
    return {box_round(creatures_[static_cast<std::size_t>(index)].position), true};
}

kinetra::Aabb World::box_round(kinetra::Vec2 center) const {
    return {center - settings_.half_extents, center + settings_.half_extents};
}

std::vector<kinetra::Vec2> World::homes() const {
    std::vector<kinetra::Vec2> found{bounds_.center()};
    for (const auto &camp : camps_)
        if (camp.hearth)
            found.push_back(camp.center);
    return found;
}

kinetra::Aabb World::first_ground() const {
    auto ground = bounds_;
    if (has_regions() && settings_.start == Region::meadow)
        ground.max.x = std::min(ground.max.x, region_river().near_x);
    return ground;
}

World::ResourceBox World::region_resource_box(float home_share, std::mt19937 &random) {
    if (!settings_.settling)
        return resource_box(random);
    if (on_first_ground())
        return {first_ground()};
    auto lived_in = homes();
    std::erase_if(lived_in, [this](kinetra::Vec2 home) {
        const auto box = box_round(home);
        return std::ranges::none_of(creatures_, [&](const Creature &creature) {
            return creature.role == Role::grazer && box.overlaps({creature.position, creature.position});
        });
    });
    const bool at_home = kinetra::uniform_unit(random) < home_share;
    if (!at_home || lived_in.empty())
        return resource_box(random);
    const auto index = kinetra::uniform_index(random, static_cast<int>(lived_in.size()));
    return {box_round(lived_in[static_cast<std::size_t>(index)])};
}

World::ResourcePoint World::resource_point(float margin, std::mt19937 &random) {
    constexpr float food_home_share = 0.7f;
    const auto box = has_regions() ? region_resource_box(food_home_share, random) : resource_box(random);
    return {free_point(margin, box.area, random), box.round_creature};
}

bool World::far_from_creatures(kinetra::Vec2 point) const {
    constexpr float resource_reach = 2 * OpenTerrain::tile_size;
    return std::none_of(creatures_.begin(), creatures_.end(), [&](const Creature &creature) {
        return kinetra::distance(point, creature.position) < resource_reach;
    });
}

Creature World::founder_creature(bool mutate, Role role) {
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

Creature World::make_founder_creature(const Founder &founder, bool mutate, std::optional<kinetra::Vec2> at,
                                      kinetra::Vec2 toward) {
    Creature creature;
    creature.position = at ? *at : free_point(settings_.creature_radius * founder.body.size, first_ground());
    if (!at && has_regions())
        toward = region_place(settings_.start).start;
    const auto inward = kinetra::normalized(-(creature.position - toward));
    creature.facing = inward == kinetra::Vec2{} ? kinetra::Vec2{1, 0} : inward;
    creature.energy = settings_.birth_energy * scale_of(founder.body).mass;
    if (plants_) {
        plants_->book_body(0, creature.energy, static_cast<double>(creature.energy), true,
                           level_of(founder.role));
        creature.grains = grains_of(settings_.flow.birth_grains, scale_of(founder.body).mass);
        plants_->import_grains(creature.grains);
    }
    const auto brain = kind_of_world(founder.brain);
    creature.brain = mutate ? brain.mutated(mutation_, rules_.mutation_chance * founder.mutation.chance,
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
    creature.preferences = preferences_held(founder);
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

std::optional<kinetra::Vec2> World::goal_of(const Creature &creature) const {
    const auto errand = errand_near(creature, nullptr);
    return errand ? std::optional(errand->at) : std::nullopt;
}

std::optional<kinetra::Vec2> World::attractor_of(const Creature &creature) const {
    return attractor_near(creature, nullptr);
}

std::optional<kinetra::Vec2> World::attractor_near(const Creature &creature, Places *places) const {
    const auto errand = errand_near(creature, places);
    if (places)
        places->heads_home = errand && errand->heads_home;
    if (!errand)
        return std::nullopt;
    if (roads_ && errand->to_camp && settings_.roads.mode == RoadMode::on) {
        Roads::Blocked under_water;
        if (flood_ && !flooded(errand->at))
            under_water = [this](kinetra::Vec2 from, kinetra::Vec2 to) { return water_between(from, to); };
        return roads_->aim(
            creature.position, errand->at,
            [this](kinetra::Vec2 from, kinetra::Vec2 to) { return blocked(from, to); }, under_water);
    }
    return errand->at;
}

std::optional<World::Errand> World::errand_near(const Creature &creature, Places *places) const {
    const float smell = settings_.sense.radii * radius_of(creature) * settings_.smell_ranges;
    if (const auto work = work_target(creature, smell))
        return Errand{*work};
    if (const auto errand = settle_target(creature, settings_.sense.radii * settings_.creature_radius);
        errand && !walled_off(creature.position, errand->at))
        return errand;
    if (const auto partner = way_to_partner(creature))
        return Errand{*partner};
    const bool hunter = creature.role == Role::hunter;
    std::optional<Errand> attractor;
    float nearest = smell;
    const auto consider = [&](std::size_t index) {
        const auto point = hunter ? creatures_[index].position : food_[index];
        const float away = kinetra::distance(point, creature.position);
        if (away < nearest && (!hunter || (creatures_[index].role == Role::grazer && !sheltered(point))) &&
            !walled_off(creature.position, point) && (hunter || !flooded(point))) {
            nearest = away;
            attractor = Errand{point};
        }
    };
    const std::size_t count = hunter ? creatures_.size() : food_.size();
    if (!places) {
        std::vector<std::size_t> all;
        each_near(static_cast<const kinetra::PointIndex *>(nullptr), all, count, creature.position, smell,
                  consider);
        return attractor;
    }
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
    const float within = sense_within(settings_, places ? places->largest : largest_radius());
    std::vector<Neighbor> own_near;
    auto &near = places ? places->near : own_near;
    near.clear();
    const auto &acts = settings_.bonds.acts;
    const auto consider = [&](std::size_t index) {
        const auto &other = creatures_[index];
        if (&other != &creature && kinetra::distance(other.position, creature.position) < within)
            near.push_back({other.position, radius_of(other), other.role == Role::hunter, other.action.call,
                            other.id, other.velocity, other.tribe == creature.tribe,
                            acts.calls && other.action.call > 0 && close_to(creature, other)});
    };
    if (places) {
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
    const auto scale = scale_of(creature, settings_);
    sensor.radius = radius_of(creature);
    sensor.max_speed = settings_.max_speed * scale.speed * pace_of(creature);
    if (settings_.roads.mode == RoadMode::on)
        sensor.max_speed = std::max(sensor.max_speed, kinetra::length(creature.velocity));
    sensor.hunger = std::clamp(1 - creature.energy / most_energy(creature, settings_), 0.f, 1.f);
    sensor.attractor = attractor_near(creature, places);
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
            for (const auto &box : tile.walls())
                if (box.overlaps(area))
                    next_obstacle() = wall(box.min, box.max);
        });
        if (rift_gate_ && rift_gate_->overlaps(area))
            next_obstacle() = wall(rift_gate_->min, rift_gate_->max);
    }
    bool local = open_.has_value();
    if (!open_ && places) {
        const float beyond = (1 + settings_.sense.radii) * radius_of(creature);
        each_near(&places->obstacles, places->found, obstacles_.size(), creature.position, beyond,
                  [&](std::size_t index) { next_obstacle() = obstacles_[index]; });
        local = true;
    }
    if (flood_) {
        if (!local)
            for (const auto &obstacle : obstacles_)
                next_obstacle() = obstacle;
        next_obstacle() = round_shape(flood_->center, flood_->radius);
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

void World::explore_around() {
    const auto near = [this](kinetra::Vec2 center, float reach) {
        open_->explore(kinetra::Aabb{center, center}.expanded({reach, reach}));
        if (plants_)
            cover_revealed();
    };
    const float build = settings_.fire_glow;
    for (const auto &creature : creatures_) {
        const float sight = (1 + settings_.sense.radii) * radius_of(creature);
        near(creature.position, settings_.settling ? std::max(sight, build) : sight);
    }
    for (const auto &camp : camps_)
        near(camp.center, build);
}

void World::decide() {
    if (open_)
        explore_around();
    if (has_regions())
        see_regions();
    if (work_sites_)
        for (auto &creature : creatures_)
            work(creature);
    if (settings_.settling) {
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
    const bool minds = settings_.brain_kind == BrainKind::mind;
    const bool rewarded = settings_.reward_rate > 0;
    if (rewarded)
        earlier_minds_.assign(creatures_.size(), {});
    for (std::size_t index = 0; index < creatures_.size(); ++index) {
        auto &creature = creatures_[index];
        if (rewarded)
            earlier_minds_[index] = creature.mind;
        creature.on_road = roads_ && roads_->carries(creature.position);
        creature.felt =
            senses_near(creature, &creature.heard_from, &places_, minds ? &creature.seen : nullptr);
        creature.wears_road = roads_ && places_.heads_home && !in_camp(creature.position);
        creature.action = creature.learned.decide(
            creature.felt, creature.mind, mood_of(creature.temperament, settings_.diligence), creature.seen);
        creature.action.call = call_of(creature, creature.action.call);
    }
    carried_counted_ = false;
    if (settings_.imitation_rate > 0)
        imitate();
    if (settings_.experience_rate > 0)
        for (auto &creature : creatures_) {
            creature.exploring = kinetra::uniform_unit(exploration_) < creature.temperament.curiosity;
            if (!creature.exploring)
                continue;
            creature.action.forward = std::clamp(
                creature.action.forward + kinetra::uniform_signed_unit(exploration_) * exploration_size, -1.f,
                1.f);
            creature.action.left = std::clamp(
                creature.action.left + kinetra::uniform_signed_unit(exploration_) * exploration_size, -1.f,
                1.f);
        }
    if (rewarded)
        for (std::size_t index = 0; index < creatures_.size(); ++index) {
            auto &creature = creatures_[index];
            creature.learned.reinforce(earlier_minds_[index], creature.mind, creature.action,
                                       settings_.reward_rate);
        }
}

float World::radius_of(const Creature &creature) const {
    return body_radius(creature, settings_);
}

float World::largest_radius() const {
    float largest = settings_.creature_radius;
    for (const auto &creature : creatures_)
        largest = std::max(largest, settings_.creature_radius * creature.body.size);
    return largest;
}

void World::index_places() {
    std::vector<kinetra::Vec2> points;
    points.reserve(creatures_.size());
    for (const auto &creature : creatures_)
        points.push_back(creature.position);
    places_.creatures.rebuild(points);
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

void World::see_regions() {
    const float sight = settings_.sense.radii * settings_.creature_radius;
    for (const auto region : all_regions) {
        auto &reached = reached_[static_cast<std::size_t>(region)];
        if (reached)
            continue;
        const auto first = std::ranges::find_if(creatures_, [&](const Creature &creature) {
            return creature.role == Role::grazer && region_in_sight(region, creature.position, sight);
        });
        if (first == creatures_.end())
            continue;
        reached = true;
        chronicle_.push_back(
            {.tick = ticks_, .kind = EventKind::reached, .tribe = first->tribe, .region = region});
    }
}

std::span<const kinetra::Aabb> World::walls_at(kinetra::Vec2 position) {
    return has_regions() ? open_->reveal_at(position).walls() : std::span<const kinetra::Aabb>(walls_);
}

kinetra::Vec2 World::clear_wall_step(std::span<const kinetra::Aabb> walls, kinetra::Vec2 position,
                                     kinetra::Vec2 step, float radius) const {
    const auto stop = [&](const kinetra::Aabb &bounds) {
        step = kinetra::clear_box_move(position, bounds.center(), step,
                                       bounds.half_extents() + kinetra::Vec2{radius, radius}, 0);
    };
    for (const auto &bounds : walls)
        stop(bounds);
    if (rift_gate_ && has_regions())
        stop(*rift_gate_);
    return step;
}

kinetra::Vec2 World::slide(Creature &creature, std::span<const kinetra::Aabb> walls, kinetra::Vec2 step,
                           float radius) const {
    const auto across = clear_wall_step(walls, creature.position, {step.x, 0}, radius);
    creature.position += across;
    const auto along = clear_wall_step(walls, creature.position, {0, step.y}, radius);
    creature.position += along;
    return {across.x, along.y};
}

std::span<const kinetra::Aabb> World::walls_and_edges() {
    walls_and_edges_ = walls_;
    std::ranges::copy(boundary_walls(), std::back_inserter(walls_and_edges_));
    return walls_and_edges_;
}

void World::grow_out_of_walls(Creature &creature, std::span<const kinetra::Aabb> walls, float radius) const {
    const kinetra::Vec2 extent{radius, radius};
    const auto grow_out = [&](const kinetra::Aabb &bounds) {
        if (!bounds.expanded(extent).overlaps({creature.position, creature.position}))
            return;
        const auto contact =
            kinetra::collide(kinetra::box_body(creature.position, extent, kinetra::Motion::dynamic),
                             kinetra::box_body(bounds));
        if (!contact)
            return;
        slide(creature, walls, contact->normal * -contact->penetration, radius);
    };
    for (const auto &bounds : walls)
        grow_out(bounds);
    if (rift_gate_ && has_regions())
        grow_out(*rift_gate_);
}

void World::touch_region_gate(Creature &creature, float wanted, float radius) {
    const auto &gate = *rift_gate_;
    const float gap = creature.position.x - gate.max.x - radius;
    if (gap > radius)
        creature.at_rift_gate = false;
    if (creature.at_rift_gate || gap < -radius || gap + wanted >= 0 || (settings_.growth.on && wanted >= 0) ||
        creature.position.y < gate.min.y + radius || creature.position.y > gate.max.y - radius ||
        rift_damage() >= rift_hits_to_open)
        return;
    ++rift_hits_;
    creature.at_rift_gate = true;
}

void World::move(Creature &creature, float pace) {
    const float dt = settings_.tick_seconds;
    const auto scale = scale_of(creature, settings_);
    if (settings_.movement == Movement::body) {
        move_body(creature, scale, pace);
        return;
    }
    const auto push = to_world(
        {creature.action.forward * scale.forward, creature.action.left * scale.sideways}, creature.facing);
    creature.velocity = kinetra::limited(creature.velocity + push * (settings_.max_acceleration * pace * dt),
                                         settings_.max_speed * scale.speed * pace);
    travel(creature, creature.velocity * dt, wash_step());
}

void World::move_body(Creature &creature, const BodyScale &scale, float pace) {
    const float dt = settings_.tick_seconds;
    const float push = settings_.max_acceleration * scale.forward * pace,
                top_speed = settings_.max_speed * scale.speed * pace;
    const float drag = settings_.max_acceleration / settings_.max_speed;
    const float speed = kinetra::length(creature.velocity);
    const kinetra::HeadingLimits limits{.forward_drag = drag * scale.forward_drag,
                                        .side_drag = drag * scale.side_drag,
                                        .turn_time = settings_.turn_time * scale.turn_time,
                                        .turn_rate =
                                            settings_.turn_rate * scale.turn_rate / (1 + speed / top_speed)};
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
    travel(creature, creature.velocity * dt, wash_step());
}

void World::part() {
    Parting parting;
    parting.touch = 2 * largest_radius();
    parting.listed = parting.touch > 1 ? parting_listed * parting.touch : parting_listed;
    parted_.set_cell(parting.touch > 1 ? touch_cell * parting.touch : touch_cell);
    auto &bounds = parting.bounds;
    bounds.reserve(creatures_.size());
    for (const auto &creature : creatures_)
        bounds.push_back(creature.position);
    parted_.rebuild(bounds);
    parting.active.resize(creatures_.size());
    parting.touched.resize(creatures_.size());
    for (std::size_t index = 0; index < creatures_.size(); ++index)
        parting.active[index] = !caught_[index];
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
    if (second == first || caught_[second] || (parting.active[second] && second < first))
        return;
    auto &one = creatures_[first], &other = creatures_[second];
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
    each_near(&parted_, found_at_tick_, creatures_.size(), creatures_[first].position,
              parting.touch + 2 * parting.pushed,
              [&](std::size_t second) { part_pair(parting, first, second); });
}

bool World::part_lists_hold(const Parting &parting) const {
    return widened(widened(parting.touch + 2 * parting.pushed) + parting.pushed) <= parting.listed;
}

void World::part_pass(Parting &parting) {
    std::size_t next = 0;
    for (const auto first : crowded_at_tick_) {
        if (!part_lists_hold(parting))
            break;
        next = first + 1;
        if (!parting.active[first])
            continue;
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

void World::travel(Creature &creature, kinetra::Vec2 step, float wash) {
    if (flood_)
        travel_by_water(creature, step, wash);
    else
        walk(creature, step);
}

void World::walk(Creature &creature, kinetra::Vec2 step) {
    const float radius = radius_of(creature);
    const auto face_the_way = [&] {
        if (settings_.movement == Movement::glide)
            creature.facing =
                facing(creature.velocity, settings_.max_speed * scale_of(creature, settings_).speed,
                       creature.facing);
    };
    auto walls = walls_at(creature.position);
    const bool grows_by_walls = settings_.growth.on && !walls.empty();
    if (grows_by_walls) {
        if (!open_)
            walls = walls_and_edges();
        grow_out_of_walls(creature, walls, radius);
    }
    const auto place = [&](kinetra::Vec2 position) {
        if (grows_by_walls)
            slide(creature, walls, position - creature.position, radius);
        else
            creature.position = position;
    };
    if (rift_gate_ && has_regions())
        touch_region_gate(creature, step.x, radius);
    if (walls.empty()) {
        creature.position += step;
    } else {
        const auto moved = slide(creature, walls, step, radius);
        if (moved.x != step.x)
            creature.velocity.x = 0;
        if (moved.y != step.y)
            creature.velocity.y = 0;
    }
    const auto stop_at_rock = [&](const Neighbor &rock) {
        const auto offset = creature.position - rock.position;
        const float away = kinetra::length(offset), least = rock.radius + radius;
        if (away >= least)
            return;
        const auto normal = away > 0 ? offset / away : kinetra::Vec2{1, 0};
        place(rock.position + normal * least);
        const float inward = kinetra::dot(creature.velocity, normal);
        if (inward < 0)
            creature.velocity -= normal * inward;
    };
    if (open_) {
        if (const auto &tile = open_->reveal_at(creature.position); tile.rock.radius > 0)
            stop_at_rock(tile.rock);
        face_the_way();
        return;
    }
    bool rock_near = false;
    each_near(&rocks_at_tick_, found_at_tick_, rocks_.size(), creature.position, radius,
              [&](std::size_t) { rock_near = true; });
    if (rock_near)
        for (const auto &rock : rocks_)
            stop_at_rock(rock);
    const auto inset = kinetra::Vec2{radius, radius};
    const auto low = bounds_.min + inset, high = bounds_.max - inset;
    if (rift_gate_) {
        if (creature.position.x < high.x - radius)
            creature.at_rift_gate = false;
        if (creature.position.x > high.x && !creature.at_rift_gate && (!settings_.growth.on || step.x > 0) &&
            creature.position.y >= rift_gate_->min.y + radius &&
            creature.position.y <= rift_gate_->max.y - radius && rift_damage() < rift_hits_to_open) {
            ++rift_hits_;
            creature.at_rift_gate = true;
        }
    }
    if (creature.position.x < low.x || creature.position.x > high.x) {
        place({std::clamp(creature.position.x, low.x, high.x), creature.position.y});
        creature.velocity.x = 0;
    }
    if (creature.position.y < low.y || creature.position.y > high.y) {
        place({creature.position.x, std::clamp(creature.position.y, low.y, high.y)});
        creature.velocity.y = 0;
    }
    face_the_way();
}

void World::eat(Creature &creature) {
    const float touch = radius_of(creature) + settings_.food_radius;
    const float limit = most_energy(creature, settings_);
    if (creature.energy >= limit)
        return;
    std::vector<std::size_t> touching;
    each_near(&food_at_tick_, found_at_tick_, food_.size(), creature.position, touch, [&](std::size_t first) {
        const auto piece = food_now_[first];
        if (piece != gone && kinetra::distance(food_[piece], creature.position) < touch &&
            !flooded(food_[piece]))
            touching.push_back(piece);
    });
    std::ranges::sort(touching, std::greater{});
    while (!touching.empty() && creature.energy < limit) {
        const auto piece = touching.back();
        touching.pop_back();
        const float before = creature.energy;
        creature.energy = std::min(limit, creature.energy + settings_.food_energy);
        if (plants_) {
            const auto room = std::max(
                grains_of(settings_.flow.body_grains, scale_of(creature.body).mass) - creature.grains, 0);
            const auto kept = std::min(plants_->fruit_grains(), room);
            creature.grains += kept;
            plants_->eat_fruit(food_[piece], kept);
            plants_->book_body(before, creature.energy, static_cast<double>(settings_.food_energy), false,
                               level_of(creature.role));
        }
        if (ground_ && food_sources_[piece] != FoodSource::hand)
            ground_->graze(food_[piece], food_sources_[piece] == FoodSource::grown ? rules_.food_share : 1.f);
        ++creature.eaten;
        creature.ate = settings_.bonds.on;
        ++tally_.eaten;
        const auto last = food_.size() - 1;
        food_now_[food_first_[piece]] = gone;
        if (piece != last) {
            food_[piece] = food_.back();
            food_sources_[piece] = food_sources_.back();
            food_first_[piece] = food_first_[last];
            food_now_[food_first_[piece]] = piece;
            if (const auto moved = std::ranges::find(touching, last); moved != touching.end()) {
                touching.erase(moved);
                touching.push_back(piece);
            }
        }
        food_.pop_back();
        food_sources_.pop_back();
        food_first_.pop_back();
    }
}

void World::hunt(Creature &hunter) {
    const float radius = radius_of(hunter);
    const float limit = most_energy(hunter, settings_);
    each_near(&creatures_at_tick_, found_at_tick_, creatures_.size(), hunter.position,
              radius + largest_at_tick_ + moved_most_, [&](std::size_t index) {
                  const auto &prey = creatures_[index];
                  if (hunter.energy >= limit || prey.role != Role::grazer || caught_[index] ||
                      kinetra::distance(prey.position, hunter.position) >= radius + radius_of(prey) ||
                      sheltered(prey.position))
                      return;
                  caught_[index] = true;
                  const float before = hunter.energy;
                  if (plants_)
                      take_share(hunter, creatures_[index]);
                  else
                      hunter.energy = std::min(limit, hunter.energy + flesh_of(prey, settings_));
                  swallowed_[index] = hunter.energy - before;
                  ++hunter.eaten;
                  ++tally_.caught;
              });
}

void World::take_share(Creature &hunter, Creature &prey) {
    const auto &flow = settings_.flow;
    const float limit = most_energy(hunter, settings_);
    const float held = prey.energy, gain = flow.catch_share * std::max(0.f, prey.energy);
    prey.energy -= gain;
    plants_->book_body(held, prey.energy, -static_cast<double>(gain), false, level_of(prey.role));
    const float before = hunter.energy;
    hunter.energy = std::min(limit, hunter.energy + gain);
    plants_->book_body(before, hunter.energy, static_cast<double>(gain), false, level_of(hunter.role));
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
                       .position = creature.position,
                       .facing = creature.facing,
                       .body = creature.body,
                       .grown = grown_size(settings_.growth, youth_of(creature, settings_)),
                       .age = creature.age,
                       .eaten = creature.eaten,
                       .children = creature.children,
                       .know_how = creature.know_how});
}

void World::lay_carcass(const Creature &creature, Cause cause, float swallowed) {
    if (!carcasses_)
        return;
    const float energy =
        std::max(0.f, flesh_of(creature, settings_) - swallowed) + std::max(0.f, creature.energy);
    carcasses_->lay({.id = creature.id,
                     .tribe = creature.tribe,
                     .role = creature.role,
                     .cause = cause,
                     .position = creature.position,
                     .facing = creature.facing,
                     .body = creature.body,
                     .grown = scale_of(creature, settings_).grown,
                     .shown = grown_size(settings_.growth, youth_of(creature, settings_)),
                     .tick = ticks_,
                     .laid = energy,
                     .left = energy});
}

void World::feed_on_carcasses() {
    std::vector<bool> fed(creatures_.size(), false);
    const auto lying = carcasses_->lying();
    for (std::size_t body = 0; body < lying.size(); ++body) {
        const auto &carcass = lying[body];
        if (carcass.tick == ticks_ || flooded(carcass.position))
            continue;
        const float width = settings_.creature_radius * carcass.body.size * carcass.grown;
        for (std::size_t index = 0; index < creatures_.size() && carcass.left > 0; ++index) {
            auto &eater = creatures_[index];
            if (fed[index] || night_hunter(eater) ||
                kinetra::distance(eater.position, carcass.position) >= radius_of(eater) + width)
                continue;
            const float limit = most_energy(eater, settings_);
            const float enough = eater.role == Role::hunter
                                     ? limit
                                     : std::min(limit, settings_.birth_energy * scale_of(eater.body).mass);
            if (eater.energy >= enough)
                continue;
            const float eaten =
                carcasses_->eat(body, std::min(settings_.food_energy, limit - eater.energy), eater.role);
            eater.energy = std::min(limit, eater.energy + eaten);
            eater.ate = settings_.bonds.on && eater.role == Role::grazer;
            fed[index] = true;
        }
    }
}

void World::decay_carcasses() {
    for (const auto &[position, energy] : carcasses_->decay(ticks_))
        if (ground_)
            ground_->enrich(position, ground_->meal(rules_.food_share) * settings_.carcasses.fertility *
                                          energy / settings_.food_energy);
}

bool World::fed(const Creature &creature) const {
    const float mass = scale_of(creature.body).mass;
    return creature.energy >= settings_.breed_energy * mass &&
           creature.grains >= (plants_ ? grains_of(settings_.flow.birth_grains, mass) : 0);
}

Preferences World::preferences_held(const Founder &founder) const {
    return settings_.bonds.two_parents && founder.role == Role::grazer ? founder.preferences : Preferences{};
}

void World::breed_and_die() {
    const std::size_t parents = creatures_.size();
    for (std::size_t index = 0; index < parents; ++index) {
        if (caught_[index] || night_hunter(creatures_[index]) || !fed(creatures_[index]) ||
            creatures_.size() >= static_cast<std::size_t>(settings_.population_limit))
            continue;
        auto &ready = creatures_[index];
        auto *chosen = mate_of(ready);
        if (!chosen && ready.energy < split_energy(ready, settings_))
            continue;
        const bool chosen_carries = chosen && kinetra::uniform_unit(mating_) < 0.5f;
        auto &parent = chosen_carries ? *chosen : ready;
        auto *mate = chosen_carries ? &ready : chosen;
        Creature child;
        const auto pay = [&](Creature &payer, bool carries) {
            const float mass = scale_of(payer.body).mass;
            const auto whole = plants_ ? grains_of(settings_.flow.birth_grains, mass) : 0;
            const float energy = settings_.birth_energy * mass / (mate ? 2.f : 1.f);
            const auto grains = !mate ? whole : carries ? whole - whole / 2 : whole / 2;
            const float before = payer.energy;
            payer.energy -= energy;
            if (plants_)
                plants_->book_body(before, payer.energy, 0, false, level_of(payer.role));
            ++payer.children;
            if (settings_.reward_rate > 0)
                payer.mind.reward += rewards::child;
            payer.grains -= grains;
            child.energy += energy;
            child.grains += grains;
        };
        pay(parent, true);
        if (mate)
            pay(*mate, false);
        child.position = parent.position;
        child.velocity = -parent.velocity;
        child.facing = -parent.facing;
        if (plants_)
            plants_->book_body(0, child.energy, 0, false, level_of(parent.role));
        LineGenes genes{parent.body, parent.temperament, parent.mutation, parent.preferences};
        auto brain = parent.brain;
        if (mate) {
            brain = parent.brain.crossed(mate->brain, mating_);
            genes =
                crossed(genes, {mate->body, mate->temperament, mate->mutation, mate->preferences}, mating_);
            child.second_parent = mate->id;
        }
        child.mutation = adapted(genes.mutation, genome_, settings_.mutation_adaptation);
        child.brain = brain.mutated(mutation_, rules_.mutation_chance * child.mutation.chance,
                                    settings_.mutation_strength * child.mutation.strength);
        child.learned = child.brain;
        child.id = next_id_++;
        child.parent = parent.id;
        child.generation = std::max(parent.generation, mate ? mate->generation : 0) + 1;
        child.carried_generation = parent.carried_generation + 1;
        child.tribe = parent.tribe;
        child.role = parent.role;
        child.handicap = parent.handicap;
        child.know_how = parent.know_how;
        child.temperament.diligence = genes.temperament.diligence;
        if (settings_.settling && settings_.diligence_drift > 0 && child.role == Role::grazer)
            child.temperament.diligence = std::clamp(
                genes.temperament.diligence +
                    static_cast<float>(kinetra::standard_normal(trait_)) * settings_.diligence_drift,
                0.f, 1.f);
        child.body = drifted(genes.body, genome_, settings_.body_drift * child.mutation.strength);
        const float diligence = child.temperament.diligence;
        child.temperament =
            drifted(genes.temperament, genome_, settings_.temperament_drift * child.mutation.strength);
        child.temperament.diligence = diligence;
        child.preferences = genes.preferences;
        if (settings_.bonds.two_parents && child.role == Role::grazer)
            child.preferences = drifted(genes.preferences, mating_,
                                        settings_.bonds.preference_drift * child.mutation.strength);
        ++tally_.births;
        creatures_.push_back(child);
    }
    std::size_t kept = 0;
    for (std::size_t index = 0; index < creatures_.size(); ++index) {
        if (index >= parents || !caught_[index]) {
            if (kept != index)
                creatures_[kept] = creatures_[index];
            ++kept;
        } else {
            record_death(creatures_[index], Cause::caught);
            lay_carcass(creatures_[index], Cause::caught, swallowed_[index]);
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
        lay_carcass(creature, starved ? Cause::starved : Cause::aged);
        if (plants_)
            plants_->book_death(creature.energy, creature.grains, creature.position, level_of(creature.role));
        drop_materials(creature);
        drop_carried(creature);
        return true;
    });
}

void World::grow_food() {
    const float own = settings_.food_per_second * rules_.food_share;
    const float rate = drought_ticks_ > 0 ? own * settings_.drought_factor : own;
    const auto season = climate_ ? std::optional(food_season()) : std::nullopt;
    food_due_ += (season ? rate * season->most : rate) * settings_.tick_seconds;
    while (food_due_ >= 1) {
        food_due_ -= 1;
        if (season || make_room())
            grow_piece(season);
    }
}

World::FoodSeason World::food_season() const {
    constexpr double leanest = 0.01;
    if (!open_ || creatures_.empty() || !patches_.empty() || on_first_ground())
        return {1, climate_->richest()};
    double sum = 0;
    for (const auto &creature : creatures_)
        sum += static_cast<double>(climate_->season(ticks_, creature.position));
    const auto mean = static_cast<float>(std::max(leanest, sum / static_cast<double>(creatures_.size())));
    return {mean, climate_->richest() / std::min(1.f, mean)};
}

bool World::make_room() {
    const auto limit = static_cast<std::size_t>(settings_.food_limit);
    if (open_ && !creatures_.empty() && food_.size() >= limit) {
        for (std::size_t piece = 0; piece < food_.size(); ++piece)
            if (food_sources_[piece] != FoodSource::hand && far_from_creatures(food_[piece])) {
                food_.erase(food_.begin() + static_cast<std::ptrdiff_t>(piece));
                food_sources_.erase(food_sources_.begin() + static_cast<std::ptrdiff_t>(piece));
                break;
            }
    }
    return food_.size() < limit;
}

std::optional<float> World::season(kinetra::Vec2 point) const {
    return climate_ ? std::optional(climate_->season(ticks_, point)) : std::nullopt;
}

void World::rest_squares() {
    std::vector<std::pair<int, int>> near;
    near.reserve(9 * creatures_.size());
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
    std::size_t kept = 0;
    for (std::size_t piece = 0; piece < food_.size(); ++piece) {
        const auto square = kinetra::grid_cell(food_[piece], OpenTerrain::tile_size);
        if (food_sources_[piece] != FoodSource::hand &&
            std::binary_search(asleep.begin(), asleep.end(), std::pair{square.column, square.row})) {
            plants_->return_fruit(food_[piece]);
            continue;
        }
        food_[kept] = food_[piece];
        food_sources_[kept] = food_sources_[piece];
        ++kept;
    }
    food_.resize(kept);
    food_sources_.resize(kept);
}

void World::grow_plants() {
    if (open_ && ticks_ % static_cast<std::uint64_t>(ticks_per_second(settings_)) == 0)
        rest_squares();
    if (settings_.settling || flood_)
        plants_->set_marks(plant_marks());
    plants_->set_wild_growth(static_cast<double>(rules_.food_share) *
                             (drought_ticks_ > 0 ? static_cast<double>(settings_.drought_factor) : 1.0));
    for (const auto point :
         plants_->update(ticks_, [this](kinetra::Vec2 point) { return fruit_fits(point); }))
        lay_food(point, FoodSource::grown);
}

bool World::in_gate(kinetra::Vec2 point, float margin) const {
    return rift_gate_ && rift_gate_->expanded({margin, margin}).overlaps({point, point});
}

bool World::fruit_fits(kinetra::Vec2 point) const {
    return plants_->covers(point, settings_.food_radius) && clear(point, settings_.food_radius) &&
           !in_gate(point, settings_.food_radius);
}

void World::grow_piece(const std::optional<FoodSeason> &season) {
    const bool chosen = settings_.ground.mode == GroundMode::on;
    const auto falls_at = [&](const ResourcePoint &point) {
        if (!season)
            return true;
        const float draw = kinetra::uniform_unit(placement_);
        const float usual = point.round_creature ? season->round_creatures : 1;
        return draw * season->most * usual < climate_->season(ticks_, point.at) && make_room();
    };
    const auto grow = [&](auto draw_place, std::optional<kinetra::Vec2> center) {
        std::array<kinetra::Vec2, ground_choices> places;
        std::array<bool, ground_choices> round_creature{};
        std::size_t drawn = 0;
        for (std::size_t attempt = 0; attempt < (chosen ? ground_choices : 1); ++attempt) {
            const ResourcePoint place = draw_place(attempt == 0 ? placement_ : ground_->random());
            if (has_regions() && !clear(place.at, settings_.food_radius))
                continue;
            places[drawn] = place.at;
            round_creature[drawn++] = place.round_creature;
        }
        if (drawn == 0)
            return center && falls_at({*center});
        const auto choice =
            chosen ? ground_->choose(std::span(places).first(drawn)) : std::optional<std::size_t>{0};
        const auto point = places[choice.value_or(0)];
        if (flooded(point) || !falls_at({point, round_creature[choice.value_or(0)]}))
            return false;
        if (!choice)
            ground_->refuse();
        else if (smoky(point))
            ++tally_.smothered;
        else
            lay_food(point, FoodSource::grown);
        return true;
    };
    if (patches_.empty()) {
        grow([this](std::mt19937 &random) { return resource_point(settings_.food_radius, random); },
             std::nullopt);
        return;
    }
    auto &patch = patches_[next_patch_];
    next_patch_ = (next_patch_ + 1) % patches_.size();
    if (flooded(patch.center))
        return;
    const auto in_patch = [&](std::mt19937 &random) { return ResourcePoint{patch_point(patch, random)}; };
    if (grow(in_patch, patch.center) && ++patch.grown >= settings_.patch_pieces)
        patch = {resource_point(settings_.patch_radius, placement_).at};
}

kinetra::Vec2 World::patch_point(const Patch &patch, std::mt19937 &random) {
    return disc_point(patch.center, settings_.patch_radius, random);
}

kinetra::Vec2 World::disc_point(kinetra::Vec2 center, float radius, std::mt19937 &random) {
    const kinetra::Vec2 reach{radius, radius};
    const kinetra::Aabb square{center - reach, center + reach};
    auto point = center;
    for (int attempt = 0; attempt < placement_tries; ++attempt) {
        point = free_point(settings_.food_radius, square, random);
        if (kinetra::distance(point, center) <= radius - settings_.food_radius)
            break;
    }
    return point;
}

void World::rescue() {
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

void World::Decide::run(World &world) const {
    if (world.ticks_ % static_cast<std::uint64_t>(world.settings_.decision_ticks) == 0)
        world.decide();
}

void World::PrepareTick::run(World &world) const {
    world.index_tick();
    world.caught_.assign(world.creatures_.size(), false);
    world.swallowed_.assign(world.creatures_.size(), 0.f);
    world.deaths_.clear();
    world.camps_left_.clear();
}

void World::MoveAndEat::run(World &world) const {
    for (std::size_t index = 0; index < world.creatures_.size(); ++index)
        if (!world.caught_[index])
            world.live(world.creatures_[index]);
}

void World::live(Creature &creature) {
    const float dt = settings_.tick_seconds;
    const auto before = creature.position;
    const float pace = pace_of(creature);
    move(creature, pace);
    if (creature.wears_road)
        roads_->wear(before, creature.position, creature.cart ? settings_.roads.cart_weight : 1.f);
    if (river_ && settings_.settling && creature.role == Role::grazer)
        wayfare(creature);
    if (plants_ && open_)
        cover_revealed();
    moved_most_ = std::max(moved_most_, kinetra::distance(before, creature.position));
    const auto eaten_before = creature.eaten;
    if (creature.role == Role::hunter)
        hunt(creature);
    else
        eat(creature);
    if (creature.exploring && creature.eaten != eaten_before) {
        creature.learned.learn(creature.felt, creature.action, settings_.experience_rate, creature.mind,
                               mood_of(creature.temperament, settings_.diligence), creature.seen);
        creature.exploring = false;
    }
    if (settings_.reward_rate > 0) {
        creature.mind.reward += static_cast<float>(creature.eaten - eaten_before) * rewards::meal;
        if (lit(creature.position))
            creature.mind.reward += rewards::warmth_per_second * dt;
    }
    const auto scale = scale_of(creature, settings_);
    const float driven = kinetra::length(creature.velocity) / (settings_.max_speed * scale.speed * pace);
    const float share = roads_ && settings_.roads.mode == RoadMode::on ? std::min(driven, 1.f) : driven;
    const float call = std::max(0.f, creature.action.call);
    const float rest =
        settings_.rest_cost * scale.kleiber * (lit(creature.position) ? settings_.fire_rest_share : 1);
    const float held = creature.energy;
    if (!night_hunter(creature))
        creature.energy -=
            (rest + settings_.speed_cost * scale.kleiber * share * share + settings_.call_cost * call) * dt;
    if (plants_)
        plants_->book_body(held, creature.energy, 0, false, level_of(creature.role));
    creature.age += dt;
}

void World::PartBodies::run(World &world) const {
    if (!world.settings_.bodies)
        return;
    world.part();
    if (world.plants_ && world.open_) {
        for (const auto &creature : world.creatures_)
            world.open_->reveal_at(creature.position);
        world.cover_revealed();
    }
}

void World::OpenRift::run(World &world) const {
    if (world.rift_gate_ && world.rift_damage() == rift_hits_to_open)
        world.open_rift(*world.rift_gate_);
}

void World::BreedAndDie::run(World &world) const {
    world.breed_and_die();
    world.tell_night_deaths();
}

void World::GetToKnow::run(World &world) const {
    if (world.settings_.bonds.on &&
        (world.ticks_ + 1) % static_cast<std::uint64_t>(ticks_per_second(world.settings_)) == 0) {
        world.meet();
        if (world.settings_.bonds.acts.shares)
            world.share();
    }
}

void World::GrowFood::run(World &world) const {
    if (world.plants_)
        world.grow_plants();
    else
        world.grow_food();
}

void World::WorkCamps::run(World &world) const {
    if (!world.settings_.settling)
        return;
    world.burn_fires();
    world.smelt();
    world.run_engines();
    world.ripen_fields();
    world.leave_camps();
}

void World::DecayCarcasses::run(World &world) const {
    if (!world.carcasses_)
        return;
    if ((world.ticks_ + 1) % static_cast<std::uint64_t>(ticks_per_second(world.settings_)) == 0)
        world.feed_on_carcasses();
    world.decay_carcasses();
}

void World::WearGround::run(World &world) const {
    if (!world.ground_ && !world.roads_)
        return;
    if ((world.ticks_ + 1) % static_cast<std::uint64_t>(ticks_per_second(world.settings_)) != 0)
        return;
    if (world.ground_)
        world.wear_ground();
    if (world.roads_)
        world.roads_->fade();
}

void World::GrowMaterials::run(World &world) const {
    if (world.settings_.settling)
        world.grow_materials();
}

void World::Rescue::run(World &world) const {
    world.rescue();
}

void World::CountDrought::run(World &world) const {
    if (world.drought_ticks_ > 0)
        --world.drought_ticks_;
}

void World::AdvanceClock::run(World &world) const {
    ++world.ticks_;
}

void World::TurnNight::run(World &world) const {
    world.turn_night();
}

void World::tick() {
    tick_.run(*this);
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

kinetra::Aabb World::prey_box() {
    const auto grazes = [](const Creature &creature) { return creature.role == Role::grazer; };
    const auto grazers = std::ranges::count_if(creatures_, grazes);
    if (grazers == 0)
        return bounds_;
    auto turn = kinetra::uniform_index(placement_, static_cast<int>(grazers));
    const auto prey = std::ranges::find_if(
        creatures_, [&](const Creature &creature) { return grazes(creature) && turn-- == 0; });
    return {prey->position - settings_.half_extents, prey->position + settings_.half_extents};
}

std::optional<kinetra::Vec2> World::night_point(float margin, kinetra::Aabb around) {
    const int tries = has_regions() ? night_sides_tried : 1;
    for (int attempt = 0; attempt < tries; ++attempt) {
        const int side = kinetra::uniform_index(placement_, 4);
        auto strip = around;
        const float edge = settings_.night.edge;
        if (side == 0)
            strip.max.x = strip.min.x + edge;
        else if (side == 1)
            strip.min.x = strip.max.x - edge;
        else if (side == 2)
            strip.max.y = strip.min.y + edge;
        else
            strip.min.y = strip.max.y - edge;
        const auto point = free_point(margin, strip);
        if (!has_regions() || clear(point, margin))
            return point;
    }
    return std::nullopt;
}

void World::turn_night() {
    if (!settings_.night.on)
        return;
    const double per_second = 1.0 / static_cast<double>(settings_.tick_seconds);
    const auto day = kinetra::ticks_in(settings_.night.day_seconds, per_second);
    const auto phase = ticks_ % (day + kinetra::ticks_in(settings_.night.night_seconds, per_second));
    if (phase == 0 || (phase <= day && night_pack_ > 0)) {
        std::erase_if(creatures_, [&](const Creature &creature) {
            if (!night_hunter(creature))
                return false;
            record_death(creature, Cause::left);
            return true;
        });
        night_first_ = night_pack_ = 0;
    }
    if (phase == 0 || phase != day)
        return;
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
    int pack = rules_.night_hunters.value_or(0);
    if (!rules_.night_hunters) {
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
    const auto around = has_regions() ? prey_box() : bounds_;
    night_first_ = next_id_;
    night_pack_ = 0;
    for (int hunter = 0; hunter < pack; ++hunter) {
        if (creatures_.size() >= static_cast<std::size_t>(settings_.population_limit))
            break;
        const auto point = night_point(margin, around);
        if (!point)
            continue;
        creatures_.push_back(make_founder_creature(*night_hunter_, true, point,
                                                   has_regions() ? around.center() : kinetra::Vec2{}));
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

Census census(const World &world, Counted counted) {
    Census count;
    count.food = world.food().size();
    double generations = 0, energy = 0, diligence = 0, chance = 0, strength = 0;
    std::size_t grazers = 0;
    for (const auto &creature : world.creatures()) {
        if (counted == Counted::residents && world.night_hunter(creature))
            continue;
        ++count.population;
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
        count.stores += static_cast<std::size_t>(camp.store.has_value());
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

}
