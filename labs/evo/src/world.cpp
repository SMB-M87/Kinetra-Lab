#include "evo/world.h"

#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace evo {
namespace {
/// Thickness of the wall shapes outside the meadow; only their inner face is ever sensed.
constexpr float wall_thickness = 1;
/// Tries for a free point before the last draw is taken as it is.
constexpr int placement_tries = 64;
/// The mutation stream's seed is the world's plus this, so the two streams differ.
constexpr std::uint32_t mutation_stream = 0x9e3779b9u;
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

void validate(const WorldSettings &s) {
    const auto positive = [](float value) { return std::isfinite(value) && value > 0; };
    const auto share = [](float value) { return value >= 0 && value <= 1; };
    const bool sizes =
        positive(s.half_extents.x) && positive(s.half_extents.y) && positive(s.creature_radius) &&
        positive(s.rock_radius_min) && s.rock_radius_max >= s.rock_radius_min && positive(s.food_radius) &&
        positive(s.sense.radii) && positive(s.sense.hearing_radii) && positive(s.smell_ranges) &&
        std::min(s.half_extents.x, s.half_extents.y) > 2 * s.rock_radius_max + 4 * s.creature_radius;
    const bool motion = positive(s.tick_seconds) && s.decision_ticks >= 1 && positive(s.max_speed) &&
                        positive(s.max_acceleration);
    const bool counts = s.rocks >= 0 && s.food_limit >= 0 && s.food_at_start >= 0 && s.founders >= 0 &&
                        s.hunters >= 0 && s.population_limit >= 0 && s.rescue_below >= 0 &&
                        s.hunter_rescue_below >= 0;
    const bool energy = positive(s.food_energy) && positive(s.birth_energy) &&
                        s.breed_energy > s.birth_energy && s.energy_limit >= s.breed_energy &&
                        std::isfinite(s.energy_limit) && s.rest_cost >= 0 && s.speed_cost >= 0 &&
                        std::isfinite(s.rest_cost) && std::isfinite(s.speed_cost) && s.call_cost >= 0 &&
                        std::isfinite(s.call_cost) && positive(s.lifespan) && positive(s.rescue_seconds) &&
                        positive(s.prey_energy) && s.food_per_second >= 0 && std::isfinite(s.food_per_second);
    const bool mutation = share(s.mutation_chance) && s.mutation_strength >= 0 &&
                          std::isfinite(s.mutation_strength) && s.imitation_rate >= 0 &&
                          std::isfinite(s.imitation_rate);
    if (!sizes || !motion || !counts || !energy || !mutation)
        throw std::invalid_argument("Invalid world settings");
    if (s.habitat != Habitat::meadow && s.habitat != Habitat::maze)
        throw std::invalid_argument("Unknown habitat");
    if (s.habitat == Habitat::maze && std::max(s.creature_radius, s.food_radius) >=
                                          std::min(s.half_extents.x, s.half_extents.y) * maze_radius_share)
        throw std::invalid_argument("The maze needs more room for its creatures and food");
}

World::World(const WorldSettings &settings, std::uint32_t seed, std::span<const Founder> founders)
    : settings_(settings), founders_(founders.begin(), founders.end()), placement_(seed),
      mutation_(seed + mutation_stream) {
    validate(settings_);
    if (!has_founder(Role::grazer) && (settings_.founders > 0 || settings_.rescue_below > 0))
        throw std::invalid_argument("A world with creatures needs a founder");
    if (!has_founder(Role::hunter) && settings_.hunters > 0)
        throw std::invalid_argument("A world with hunters needs a hunter founder");
    const auto half = settings_.half_extents;
    if (settings_.habitat == Habitat::maze) {
        const auto scale = [half](kinetra::Vec2 point) {
            return kinetra::Vec2{half.x * point.x, half.y * point.y};
        };
        for (const auto &box : maze_layout) {
            const kinetra::Aabb bounds{scale(box.min), scale(box.max)};
            walls_.push_back(bounds);
            obstacles_.push_back(wall(bounds.min, bounds.max));
        }
    }
    // Rocks keep a creature's width from each other and from the walls, so a creature put
    // back at one surface is never inside another. A rock that finds no such place is left out.
    const int rock_count = walls_.empty() ? settings_.rocks : 0;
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
    const float t = wall_thickness;
    obstacles_.push_back(wall({-half.x - t, -half.y - t}, {-half.x, half.y + t}));
    obstacles_.push_back(wall({half.x, -half.y - t}, {half.x + t, half.y + t}));
    obstacles_.push_back(wall({-half.x - t, -half.y - t}, {half.x + t, -half.y}));
    obstacles_.push_back(wall({-half.x - t, half.y}, {half.x + t, half.y + t}));
    for (int piece = 0; piece < std::min(settings_.food_at_start, settings_.food_limit); ++piece)
        food_.push_back(free_point(settings_.food_radius));
    for (int creature = 0; creature < settings_.founders; ++creature)
        creatures_.push_back(founder_creature(settings_.mutate_founders, Role::grazer));
    for (int creature = 0; creature < settings_.hunters; ++creature)
        creatures_.push_back(founder_creature(settings_.mutate_founders, Role::hunter));
}

bool World::has_founder(Role role) const {
    return std::any_of(founders_.begin(), founders_.end(),
                       [role](const Founder &founder) { return founder.role == role; });
}

kinetra::Vec2 World::free_point(float margin) {
    const auto half = settings_.half_extents;
    kinetra::Vec2 point;
    for (int attempt = 0; attempt < placement_tries; ++attempt) {
        point = {kinetra::uniform_between(placement_, margin - half.x, half.x - margin),
                 kinetra::uniform_between(placement_, margin - half.y, half.y - margin)};
        const bool in_rock = std::any_of(rocks_.begin(), rocks_.end(), [&](const Neighbor &rock) {
            return kinetra::distance(point, rock.position) < rock.radius + margin;
        });
        const bool in_wall = std::any_of(walls_.begin(), walls_.end(), [&](kinetra::Aabb bounds) {
            return bounds.expanded({margin, margin}).overlaps({point, point});
        });
        if (!in_rock && !in_wall)
            return point;
    }
    return walls_.empty() ? point : kinetra::Vec2{};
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
    const auto &founder = *chosen;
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
    creature.role = role;
    return creature;
}

std::optional<kinetra::Vec2> World::attractor_of(const Creature &creature) const {
    std::optional<kinetra::Vec2> attractor;
    float nearest = settings_.sense.radii * settings_.creature_radius * settings_.smell_ranges;
    if (creature.role == Role::hunter) {
        for (const auto &prey : creatures_) {
            const float away = kinetra::distance(prey.position, creature.position);
            if (prey.role == Role::grazer && away < nearest) {
                nearest = away;
                attractor = prey.position;
            }
        }
        return attractor;
    }
    for (const auto &piece : food_) {
        const float away = kinetra::distance(piece, creature.position);
        if (away < nearest) {
            nearest = away;
            attractor = piece;
        }
    }
    return attractor;
}

Senses World::senses_of(const Creature &creature) const {
    // Every body within the farther of seeing and hearing; sense() tells the two apart.
    const float reach =
        std::max(settings_.sense.radii, settings_.sense.hearing_radii) * settings_.creature_radius;
    std::vector<Neighbor> near;
    for (const auto &other : creatures_)
        if (&other != &creature &&
            kinetra::distance(other.position, creature.position) < reach + 2 * settings_.creature_radius)
            near.push_back(
                {other.position, settings_.creature_radius, other.role == Role::hunter, other.action.call});
    Sensor sensor;
    sensor.position = creature.position;
    sensor.velocity = creature.velocity;
    sensor.facing = creature.facing;
    sensor.radius = settings_.creature_radius;
    sensor.max_speed = settings_.max_speed;
    sensor.hunger = std::clamp(1 - creature.energy / settings_.energy_limit, 0.f, 1.f);
    sensor.attractor = attractor_of(creature);
    return sense(sensor, near, obstacles_, settings_.sense);
}

void World::decide() {
    for (auto &creature : creatures_) {
        creature.felt = senses_of(creature);
        creature.action = creature.learned.decide(creature.felt);
    }
    if (settings_.imitation_rate > 0)
        imitate();
}

void World::imitate() {
    const float sight = (settings_.sense.radii + 2) * settings_.creature_radius;
    for (auto &pupil : creatures_) {
        const Creature *model = nullptr;
        for (const auto &other : creatures_)
            if (&other != &pupil && other.role == pupil.role &&
                other.energy > (model ? model->energy : pupil.energy) &&
                kinetra::distance(other.position, pupil.position) < sight)
                model = &other;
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

void World::move(Creature &creature) const {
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
    for (const auto &rock : rocks_) {
        const auto offset = creature.position - rock.position;
        const float away = kinetra::length(offset), least = rock.radius + radius;
        if (away >= least)
            continue;
        const auto normal = away > 0 ? offset / away : kinetra::Vec2{1, 0};
        creature.position = rock.position + normal * least;
        const float inward = kinetra::dot(creature.velocity, normal);
        if (inward < 0)
            creature.velocity -= normal * inward;
    }
    const auto limit = settings_.half_extents - kinetra::Vec2{radius, radius};
    if (creature.position.x < -limit.x || creature.position.x > limit.x) {
        creature.position.x = std::clamp(creature.position.x, -limit.x, limit.x);
        creature.velocity.x = 0;
    }
    if (creature.position.y < -limit.y || creature.position.y > limit.y) {
        creature.position.y = std::clamp(creature.position.y, -limit.y, limit.y);
        creature.velocity.y = 0;
    }
    creature.facing = facing(creature.velocity, settings_.max_speed, creature.facing);
}

void World::eat(Creature &creature) {
    const float touch = settings_.creature_radius + settings_.food_radius;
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
            kinetra::distance(prey.position, hunter.position) >= touch)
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
        ++tally_.births;
        creatures_.push_back(child);
    }
    // The caught leave first, in place and in order; children, appended last, are never
    // among them.
    std::size_t kept = 0;
    for (std::size_t index = 0; index < creatures_.size(); ++index)
        if (index >= parents || !caught_[index]) {
            if (kept != index)
                creatures_[kept] = creatures_[index];
            ++kept;
        }
    creatures_.resize(kept);
    std::erase_if(creatures_, [&](const Creature &creature) {
        if (creature.energy <= 0) {
            ++tally_.starved;
            return true;
        }
        if (creature.age >= settings_.lifespan) {
            ++tally_.aged;
            return true;
        }
        return false;
    });
}

void World::grow_food() {
    food_due_ += settings_.food_per_second * settings_.tick_seconds;
    while (food_due_ >= 1) {
        food_due_ -= 1;
        if (food_.size() < static_cast<std::size_t>(settings_.food_limit))
            food_.push_back(free_point(settings_.food_radius));
    }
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
        if (creature.role == Role::hunter)
            hunt(creature);
        else
            eat(creature);
        const float share = kinetra::length(creature.velocity) / settings_.max_speed;
        const float call = std::max(0.f, creature.action.call);
        creature.energy -=
            (settings_.rest_cost + settings_.speed_cost * share * share + settings_.call_cost * call) * dt;
        creature.age += dt;
    }
    breed_and_die();
    grow_food();
    rescue();
    ++ticks_;
}

Census census(const World &world) {
    Census count;
    count.population = world.creatures().size();
    count.food = world.food().size();
    double generations = 0, energy = 0;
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
        if (count.tribes.size() <= creature.tribe)
            count.tribes.resize(std::size_t{creature.tribe} + 1);
        ++count.tribes[creature.tribe];
    }
    if (count.population > 0) {
        count.mean_generation = static_cast<float>(generations / static_cast<double>(count.population));
        count.mean_energy = static_cast<float>(energy / static_cast<double>(count.population));
    }
    return count;
}

} // namespace evo
