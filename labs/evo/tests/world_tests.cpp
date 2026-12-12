#include "evo/world.h"

#include "kinetra_lab/testing/test_support.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <random>
#include <set>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
using evo::testing::bare;
using evo::testing::chaser;
using evo::testing::run;

/// A founder with random weights from `seed`: it moves, which a brain of zeros does not.
std::vector<evo::Founder> wanderers(std::uint32_t seed) {
    std::mt19937 random(seed);
    return {{evo::Brain::random(random, 0.6f), 3}};
}

std::uint64_t fingerprint(const evo::World &world) {
    kinetra_lab::testing::Fingerprint hash;
    for (const auto &creature : world.creatures()) {
        hash.add(creature.position);
        hash.add(creature.velocity);
        hash.add(creature.energy);
        hash.add(std::uint64_t{creature.id});
        for (const float gene : creature.brain.genome())
            hash.add(gene);
    }
    for (const auto piece : world.food())
        hash.add(piece);
    hash.add(world.tally().births);
    hash.add(world.tally().eaten);
    return hash.value();
}

evo::Brain straight_ahead() {
    evo::Genome genome{};
    genome[(evo::senses::count + 1) * evo::hidden_count + evo::hidden_count] = 4;
    return evo::Brain(genome);
}

} // namespace

TEST_CASE("a meadow starts with its founders, food and rocks") {
    const evo::WorldSettings settings;
    const auto founders = wanderers(1);
    const evo::World world(settings, 1, founders);
    CHECK(world.creatures().size() == 48);
    CHECK(world.food().size() == 160);
    CHECK(world.rocks().size() == 7);
    CHECK(world.ticks() == 0);
    std::set<std::uint32_t> ids;
    for (const auto &creature : world.creatures()) {
        ids.insert(creature.id);
        CHECK(creature.parent == creature.id);
        CHECK(creature.generation == 0);
        CHECK(creature.tribe == 3);
        CHECK(creature.energy == settings.birth_energy);
        // A founder is a mutated copy: no two alike.
        CHECK(creature.brain.genome() != founders[0].brain.genome());
    }
    CHECK(ids.size() == 48);
}

TEST_CASE("the same seed gives the same meadow, another seed another") {
    const auto founders = wanderers(2);
    evo::World first({}, 42, founders), second({}, 42, founders), other({}, 43, founders);
    run(first, 600);
    run(second, 600);
    run(other, 600);
    CHECK(fingerprint(first) == fingerprint(second));
    CHECK(fingerprint(first) != fingerprint(other));
    // A copy runs on as its original does.
    evo::World copy = first;
    run(first, 120);
    run(copy, 120);
    CHECK(fingerprint(first) == fingerprint(copy));
}

TEST_CASE("a seeded meadow is the recorded one on every platform") {
    const auto founders = wanderers(2);
    evo::World world({}, 42, founders);
    run(world, 900);
    CHECK(world.creatures().size() == 104);
    CHECK(fingerprint(world) == 15972140507430849483u);
    // Without bodies, the meadow recorded before creatures had them (#626).
    evo::WorldSettings ghosts;
    ghosts.bodies = false;
    evo::World passing(ghosts, 42, founders);
    run(passing, 900);
    CHECK(passing.creatures().size() == 106);
    CHECK(fingerprint(passing) == 16449226659808426467u);
    // And among patches, which draw their own places and their pieces'.
    evo::World patched(evo::with_patches({}), 42, founders);
    run(patched, 900);
    CHECK(patched.creatures().size() == 120);
    CHECK(fingerprint(patched) == 2355608470710012125u);
    // Of bodies with a heading, drag and a turn rate (#652).
    evo::WorldSettings bodies;
    bodies.movement = evo::Movement::body;
    evo::World bodied(bodies, 42, founders);
    run(bodied, 900);
    CHECK(bodied.creatures().size() == 57);
    CHECK(fingerprint(bodied) == 3139534831686092507u);
}

TEST_CASE("creatures stay between the walls and out of the rocks") {
    const auto founders = wanderers(5);
    evo::World world({}, 5, founders);
    const auto &settings = world.settings();
    for (int tick = 0; tick < 1200; ++tick) {
        world.tick();
        for (const auto &creature : world.creatures()) {
            CHECK(std::abs(creature.position.x) <= settings.half_extents.x - settings.creature_radius);
            CHECK(std::abs(creature.position.y) <= settings.half_extents.y - settings.creature_radius);
            CHECK(kinetra::length(creature.velocity) <= settings.max_speed * 1.0001f);
            for (const auto &rock : world.rocks())
                CHECK(kinetra::distance(creature.position, rock.position) >=
                      (rock.radius + settings.creature_radius) * 0.9999f);
        }
        CHECK(world.food().size() <= static_cast<std::size_t>(settings.food_limit));
    }
}

TEST_CASE("creatures in an open habitat travel beyond the starting area and find fresh resources") {
    auto settings = bare(1, 0);
    settings.habitat = evo::Habitat::open;
    settings.rest_cost = settings.speed_cost = 0;
    settings.food_at_start = settings.food_limit = 10;
    settings.food_per_second = 6;
    settings.breed_energy = 100;
    settings.energy_limit = 120;
    settings.settling = true;
    const std::vector<evo::Founder> founders{{straight_ahead(), 0}};
    evo::World world(settings, 43, founders);
    REQUIRE(world.open_terrain() != nullptr);
    CHECK(world.walls().empty());
    CHECK_FALSE(world.rift_gate().has_value());
    const auto start = world.creatures().front().position;
    run(world, 1800);
    REQUIRE(world.creatures().size() == 1);
    const auto position = world.creatures().front().position;
    CHECK_FALSE(world.bounds().overlaps({position, position}));
    CHECK(kinetra::distance(start, position) > 80);
    CHECK(world.open_terrain()->at(position) != nullptr);
    CHECK(std::ranges::any_of(world.food(), [&](auto point) {
        return !world.bounds().overlaps({point, point}) && kinetra::distance(point, position) < 70;
    }));
    CHECK(std::ranges::any_of(world.materials(), [&](const auto &piece) {
        return !world.bounds().overlaps({piece.position, piece.position});
    }));
}

TEST_CASE("open terrain is the same when surveyed in a different order") {
    const kinetra::Vec2 southwest{-141, -58}, northeast{170, 109};
    evo::OpenTerrain first(17, 1, 2, 4), second(17, 1, 2, 4);
    first.reveal({southwest, southwest});
    first.reveal({northeast, northeast});
    second.reveal({northeast, northeast});
    second.reveal({southwest, southwest});
    for (const auto point : {southwest, northeast}) {
        const auto *tile = first.at(point);
        const auto *other = second.at(point);
        REQUIRE(tile != nullptr);
        REQUIRE(other != nullptr);
        CHECK(tile->rock.radius > 0);
        CHECK(tile->rock.position == other->rock.position);
        CHECK(tile->rock.radius == other->rock.radius);
        CHECK(tile->shaded == other->shaded);
    }
}

TEST_CASE("revealing the square under a point is revealing its area and finding it there") {
    evo::OpenTerrain one(17, 1, 2, 4), other(17, 1, 2, 4);
    // Points inside, on the edges of and far beyond the squares, visited twice each.
    const std::vector<kinetra::Vec2> points{{3, 5},   {32, 0}, {-0.f, -32},   {31.999f, 63.99f},
                                            {-1, -1}, {3, 5},  {2e6f, -3e6f}, {-75, 210}};
    for (const auto point : points) {
        const auto &tile = one.reveal_at(point);
        other.reveal({point, point});
        const auto *expected = other.at(point);
        REQUIRE(expected != nullptr);
        CHECK(&tile == one.at(point));
        CHECK(tile.area.min == expected->area.min);
        CHECK(tile.rock.position == expected->rock.position);
        CHECK(one.size() == other.size());
    }
    // A copy looks its squares up in its own map, not in the one it was copied from.
    auto copy = std::make_unique<evo::OpenTerrain>(one);
    const auto &own = copy->reveal_at({3, 5});
    CHECK(&own == copy->at({3, 5}));
    CHECK(&own != one.at({3, 5}));
}

TEST_CASE("camera exploration leaves open-world movement and rock collisions unchanged") {
    auto settings = bare(8, 0);
    settings.habitat = evo::Habitat::open;
    settings.rocks = 1;
    settings.rest_cost = settings.speed_cost = 0;
    const std::vector<evo::Founder> founders{{straight_ahead(), 0}};
    evo::World observed(settings, 43, founders), headless(settings, 43, founders);
    observed.explore({{-190, -190}, {190, 190}});
    for (int tick = 0; tick < 720; ++tick) {
        observed.tick();
        headless.tick();
        for (const auto &creature : headless.creatures()) {
            const auto *tile = headless.open_terrain()->at(creature.position);
            REQUIRE(tile != nullptr);
            CHECK(kinetra::distance(creature.position, tile->rock.position) >=
                  (tile->rock.radius + settings.creature_radius) * 0.9999f);
        }
    }
    CHECK(fingerprint(observed) == fingerprint(headless));
}

TEST_CASE("the maze keeps creatures and food on free floor and its walls enter the senses") {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::maze;
    const auto founders = wanderers(5);
    evo::World world(settings, 5, founders), replay(settings, 5, founders);
    REQUIRE(world.walls().size() == 4);
    CHECK(world.rocks().empty());
    const auto on_free_floor = [&](kinetra::Vec2 point, float radius) {
        // A sweep may leave contact within the rounding guard.
        const float margin = radius - 0.0001f;
        return std::ranges::none_of(world.walls(), [&](kinetra::Aabb bounds) {
            return bounds.expanded({margin, margin}).overlaps({point, point});
        });
    };
    bool sensed_interior = false;
    for (const auto &creature : world.creatures()) {
        CHECK(on_free_floor(creature.position, settings.creature_radius));
        const auto at = creature.position;
        const float reach = (1 + settings.sense.radii) * settings.creature_radius;
        if (std::abs(at.x) + reach >= settings.half_extents.x ||
            std::abs(at.y) + reach >= settings.half_extents.y)
            continue;
        const auto felt = world.senses_of(creature);
        sensed_interior |= std::ranges::any_of(felt.begin() + evo::senses::obstacles, felt.end(),
                                               [](float value) { return value > 0; });
    }
    CHECK(sensed_interior);
    for (int tick = 0; tick < 600; ++tick) {
        for (const auto &creature : world.creatures())
            CHECK(on_free_floor(creature.position, settings.creature_radius));
        for (const auto piece : world.food())
            CHECK(on_free_floor(piece, settings.food_radius));
        world.tick();
        replay.tick();
    }
    CHECK(fingerprint(world) == fingerprint(replay));
}

TEST_CASE("food in patches grows inside them, and a patch that has grown its pieces sprouts elsewhere") {
    evo::WorldSettings settings;
    settings.founders = 0;
    settings.rescue_below = 0;
    settings.food_patches = 2;
    settings.patch_radius = 2;
    settings.patch_pieces = 20;
    settings.food_at_start = 10;
    settings.food_per_second = 10;
    settings.food_limit = 1000;
    evo::World world(settings, 3, {}), replay(settings, 3, {});
    REQUIRE(world.patches().size() == 2);
    // The second patch starts half a life on, and the food at the start is grown in turn.
    CHECK(world.patches()[0].grown == 5);
    CHECK(world.patches()[1].grown == 15);
    CHECK(world.food().size() == 10);
    const auto inside = [&](kinetra::Vec2 piece, std::span<const evo::Patch> patches) {
        return std::ranges::any_of(patches, [&](const evo::Patch &patch) {
            return kinetra::distance(piece, patch.center) <= settings.patch_radius - settings.food_radius;
        });
    };
    for (const auto piece : world.food())
        CHECK(inside(piece, world.patches()));
    const auto clear = [&](const evo::Patch &patch) {
        const auto reach =
            world.settings().half_extents - kinetra::Vec2{settings.patch_radius, settings.patch_radius};
        const bool between_walls = std::abs(patch.center.x) <= reach.x && std::abs(patch.center.y) <= reach.y;
        return between_walls && std::ranges::none_of(world.rocks(), [&](const evo::Neighbor &rock) {
                   return kinetra::distance(patch.center, rock.position) <
                          rock.radius + settings.patch_radius;
               });
    };
    int moves = 0;
    for (int tick = 0; tick < 60 * 12; ++tick) {
        const std::vector<evo::Patch> before(world.patches().begin(), world.patches().end());
        const auto pieces = world.food().size();
        world.tick();
        replay.tick();
        // Nothing eats here: a new piece is the last one, grown where a patch stood.
        REQUIRE(world.food().size() <= pieces + 1);
        if (world.food().size() > pieces)
            CHECK(inside(world.food().back(), before));
        for (std::size_t patch = 0; patch < before.size(); ++patch) {
            const auto &now = world.patches()[patch];
            CHECK(now.grown < settings.patch_pieces);
            CHECK(clear(now));
            if (now.center != before[patch].center) {
                // It moved because it had grown its last piece, and starts again from none.
                CHECK(before[patch].grown == settings.patch_pieces - 1);
                CHECK(now.grown == 0);
                ++moves;
            }
        }
    }
    // 130 pieces in turn, 65 and 75 with where the patches began: each grew its twentieth
    // piece three times.
    CHECK(world.food().size() == 130);
    CHECK(moves == 6);
    // The pieces of a wilted patch stay, so not every piece lies in a patch of now.
    CHECK(std::ranges::any_of(world.food(),
                              [&](kinetra::Vec2 piece) { return !inside(piece, world.patches()); }));
    CHECK(fingerprint(world) == fingerprint(replay));
    CHECK(evo::World({}, 3, wanderers(3)).patches().empty());
}

TEST_CASE("patches in a maze keep their food off its walls") {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::maze;
    settings.founders = 0;
    settings.rescue_below = 0;
    settings.food_patches = 3;
    settings.patch_pieces = 12;
    settings.food_limit = 2000;
    evo::World world(settings, 8, {});
    for (int tick = 0; tick < 60 * 20; ++tick)
        world.tick();
    CHECK(world.food().size() == 160 + 14 * 20);
    for (const auto piece : world.food())
        CHECK(std::ranges::none_of(world.walls(), [&](kinetra::Aabb bounds) {
            return bounds.expanded({settings.food_radius, settings.food_radius}).overlaps({piece, piece});
        }));
}

TEST_CASE("the patch regime changes where food grows and how far a creature smells and hears") {
    const evo::WorldSettings plain;
    const auto regime = evo::with_patches(plain);
    CHECK(regime.food_patches == 3);
    // A creature smells food as far as it sees, and hears across most of the meadow.
    CHECK(regime.smell_ranges == 1);
    CHECK(regime.sense.hearing_radii * regime.creature_radius > regime.half_extents.x);
    CHECK(regime.sense.radii == plain.sense.radii);
    CHECK(regime.food_per_second == plain.food_per_second);
    CHECK(regime.food_limit == plain.food_limit);
    for (const auto habitat : {evo::Habitat::meadow, evo::Habitat::maze, evo::Habitat::rift}) {
        auto settings = regime;
        settings.habitat = habitat;
        CHECK_NOTHROW(evo::validate(settings));
    }
}

TEST_CASE("a long maze step stops at an interior wall and slides along it") {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::maze;
    settings.founders = 1;
    settings.mutate_founders = false;
    settings.food_at_start = 0;
    settings.food_per_second = 0;
    settings.rescue_below = 0;
    settings.tick_seconds = 10;
    // The forward output bias alone sends the creature toward the center where it faces.
    const std::vector<evo::Founder> founders{{straight_ahead(), 0}};
    evo::World world(settings, 7, founders);
    const auto start = world.creatures()[0].position;
    const auto barrier = world.walls().front();
    CAPTURE(start.x);
    CAPTURE(start.y);
    REQUIRE(start.x < barrier.min.x - settings.creature_radius);
    REQUIRE(start.y < barrier.max.y);
    world.tick();
    REQUIRE(world.creatures().size() == 1);
    const auto &moved = world.creatures()[0];
    CHECK(moved.position.x == doctest::Approx(barrier.min.x - settings.creature_radius));
    CHECK(moved.velocity.x == 0);
    CHECK(moved.position.y != start.y);
    CHECK(moved.velocity.y != 0);
}

TEST_CASE("pressing against the rift gate counts as one impact") {
    auto settings = bare(1, 0);
    settings.habitat = evo::Habitat::rift;
    settings.rest_cost = settings.speed_cost = 0;
    const std::vector<evo::Founder> founders{{straight_ahead(), 0}};
    evo::World world(settings, 43, founders);
    run(world, 900);
    REQUIRE(world.rift_gate());
    CHECK(world.rift_hits() == 1);
    CHECK(world.bounds().max.x == settings.half_extents.x);
    REQUIRE(world.creatures().size() == 1);
    CHECK(world.creatures().front().position.x == world.bounds().max.x - settings.creature_radius);
}

TEST_CASE("enough separate impacts open a passage into a second biome with food") {
    auto settings = bare(96, 0);
    settings.habitat = evo::Habitat::rift;
    settings.food_at_start = settings.food_limit = 16;
    settings.population_limit = settings.founders;
    settings.rest_cost = settings.speed_cost = 0;
    const std::vector<evo::Founder> founders{{straight_ahead(), 0}};
    evo::World world(settings, 7, founders);
    REQUIRE(world.rift_gate());
    const auto gate = *world.rift_gate();
    for (int tick = 0; tick < 1200 && world.rift_gate(); ++tick) {
        CHECK(world.bounds().max.x == gate.min.x);
        world.tick();
    }
    REQUIRE(world.beyond_rift());
    CHECK_FALSE(world.rift_gate());
    CHECK(world.rift_hits() == evo::rift_hits_to_open);
    CHECK(world.bounds().max.x > gate.max.x);
    REQUIRE(world.walls().size() == 2);
    CHECK(world.walls()[0].max.y == gate.min.y);
    CHECK(world.walls()[1].min.y == gate.max.y);
    CHECK(std::ranges::any_of(world.food(), [&](auto piece) { return piece.x > gate.max.x; }));
    CHECK(world.food().size() <= static_cast<std::size_t>(settings.food_limit));

    run(world, 480);
    CHECK(std::ranges::any_of(world.creatures(), [&](const auto &creature) {
        return creature.position.x > gate.max.x + settings.creature_radius;
    }));
    for (const auto &creature : world.creatures()) {
        CHECK(creature.position.x <= world.bounds().max.x - settings.creature_radius);
        const float margin = settings.creature_radius - 0.0001f;
        for (const auto wall : world.walls())
            CHECK_FALSE(wall.expanded({margin, margin}).overlaps({creature.position, creature.position}));
    }
}

TEST_CASE("exploration learns from a meal and keeps the birth genome") {
    auto settings = bare(12, 0);
    settings.population_limit = settings.founders;
    settings.experience_rate = .1f;
    const std::vector<evo::Founder> founders{{chaser(), 0}};
    evo::World hungry(settings, 7, founders);
    settings.food_at_start = 100;
    evo::World fed(settings, 7, founders);
    run(hungry, 480);
    run(fed, 480);
    REQUIRE(hungry.creatures().size() == 12);
    REQUIRE(fed.creatures().size() == 12);
    CHECK(fed.tally().eaten > 0);
    CHECK(std::ranges::any_of(fed.creatures(), [](const auto &c) {
        return c.eaten > 0 && c.learned.genome() != c.brain.genome();
    }));
    for (const auto &creature : hungry.creatures())
        CHECK(creature.learned.genome() == founders[0].brain.genome());
    for (const auto &creature : fed.creatures())
        CHECK(creature.brain.genome() == founders[0].brain.genome());
}

TEST_CASE("wedge feedback favors the useful site across seeds") {
    constexpr int opportunities = 64;
    for (unsigned seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        std::mt19937 exploring(seed), learning(seed);
        evo::WedgeMemory baseline, learned;
        int choices_without = 0, choices_with = 0;
        for (int attempt = 0; attempt < opportunities; ++attempt) {
            const auto guessed = baseline.choose(exploring);
            choices_without += guessed == evo::WedgeSite::gate ? 1 : 0;
            const auto tried = learned.choose(learning);
            const bool made_progress = tried == evo::WedgeSite::gate;
            choices_with += made_progress ? 1 : 0;
            learned.observe(tried, made_progress, .1f);
        }
        CHECK(choices_without > 0);
        CHECK(choices_without < opportunities);
        CHECK(choices_with > choices_without);
        CHECK(choices_with < opportunities);
    }
}

TEST_CASE("grazers gather stones, make wedges and open the rift by using them") {
    auto settings = bare(12, 0);
    settings.habitat = evo::Habitat::rift;
    settings.tools = true;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 40;
    const std::vector<evo::Founder> founders{{chaser(), 0}};
    evo::World world(settings, 7, founders);
    const auto starting_stones = world.stones().size();
    REQUIRE(starting_stones > 0);
    REQUIRE(world.work_sites());

    bool saw_useless_placement = false;
    for (int tick = 0; tick < 1800 && world.rift_gate(); ++tick) {
        const auto tally = world.tally();
        const auto damage = world.rift_damage();
        const auto impacts = world.rift_hits();
        world.tick();
        if (world.tally().wedges_used > tally.wedges_used &&
            world.tally().useful_wedges == tally.useful_wedges) {
            CHECK(world.rift_damage() == damage + world.rift_hits() - impacts);
            CHECK(std::ranges::any_of(world.creatures(), [&](const auto &creature) {
                return creature.crafting.materials == evo::Materials::wedge &&
                       creature.crafting.ready_at > world.seconds();
            }));
            saw_useless_placement = true;
        }
    }
    REQUIRE(world.beyond_rift());
    CHECK_FALSE(world.work_sites());
    CHECK(saw_useless_placement);
    CHECK(world.tally().useful_wedges > 0);
    CHECK(world.tally().wedges_crafted >= world.tally().useful_wedges);
    CHECK(world.tally().stones_collected >= 2 * world.tally().wedges_crafted);
    CHECK(world.rift_damage() == evo::rift_hits_to_open);
    CHECK(world.rift_hits() < evo::rift_hits_to_open);

    run(world, 2400);
    CHECK(world.creatures().empty());
    CHECK(world.stones().size() == starting_stones);
}

TEST_CASE("every creature is accounted for: founders and births less the dead") {
    // Founders that head for food, so that some breed.
    const std::vector<evo::Founder> founders{{chaser(), 3}};
    evo::WorldSettings settings;
    settings.lifespan = 12;
    evo::World world(settings, 8, founders);
    std::set<std::uint32_t> seen;
    for (int tick = 0; tick < 1800; ++tick) {
        world.tick();
        const auto &tally = world.tally();
        CHECK(world.creatures().size() ==
              48 + tally.births + tally.rescued - tally.starved - tally.aged - tally.caught);
        CHECK(world.creatures().size() <= static_cast<std::size_t>(settings.population_limit));
    }
    CHECK(world.tally().births > 0);
    CHECK(world.tally().aged > 0);
    std::set<std::uint32_t> ids;
    for (const auto &creature : world.creatures()) {
        ids.insert(creature.id);
        CHECK(creature.age < settings.lifespan);
        CHECK(creature.energy > 0);
        CHECK(creature.energy <= settings.energy_limit);
    }
    CHECK(ids.size() == world.creatures().size());
    const auto count = evo::census(world);
    CHECK(count.population == world.creatures().size());
    CHECK(count.max_generation > 0);
    CHECK(count.mean_generation <= static_cast<float>(count.max_generation));
}

TEST_CASE("a creature that does nothing starves when its energy is used up") {
    evo::WorldSettings settings;
    settings.founders = 5;
    settings.food_at_start = 0;
    settings.food_per_second = 0;
    settings.mutation_chance = 0;
    settings.rescue_below = 0;
    settings.rest_cost = 0.5f;
    const std::vector<evo::Founder> founders{{evo::Brain{}, 0}};
    evo::World world(settings, 1, founders);
    // Two units of energy at half a unit per second last four seconds: 240 ticks.
    run(world, 236);
    CHECK(world.creatures().size() == 5);
    for (const auto &creature : world.creatures())
        CHECK(creature.velocity == kinetra::Vec2{});
    run(world, 8);
    CHECK(world.creatures().empty());
    CHECK(world.tally().starved == 5);
}

TEST_CASE("a parent pays for its child, which is one generation on and of its tribe") {
    evo::WorldSettings settings;
    settings.rescue_below = 0;
    const std::vector<evo::Founder> founders{{chaser(), 3}};
    evo::World world(settings, 6, founders);
    evo::World before = world;
    while (world.tally().births == 0 && world.ticks() < 3000) {
        before = world;
        world.tick();
    }
    REQUIRE(world.tally().births > 0);
    // The newest creature is the child; its parent is found by its number.
    const auto &child = world.creatures().back();
    const evo::Creature *parent = nullptr, *parent_before = nullptr;
    for (const auto &creature : world.creatures())
        if (creature.id == child.parent)
            parent = &creature;
    for (const auto &creature : before.creatures())
        if (creature.id == child.parent)
            parent_before = &creature;
    REQUIRE(parent != nullptr);
    REQUIRE(parent_before != nullptr);
    CHECK(child.id > parent->id);
    CHECK(child.generation == parent->generation + 1);
    CHECK(child.tribe == parent->tribe);
    CHECK(child.energy == settings.birth_energy);
    CHECK(child.age == 0);
    CHECK(child.position == parent->position);
    CHECK(child.velocity == -parent->velocity);
    CHECK(child.brain.genome() != parent->brain.genome());
    CHECK(parent->children == parent_before->children + 1);
    // The parent held enough to breed and paid the child's energy.
    CHECK(parent->energy >= settings.breed_energy - settings.birth_energy);
    CHECK(parent->energy < parent_before->energy + settings.food_energy * 3 - settings.birth_energy + 0.001f);
    CHECK(parent->energy < settings.breed_energy);
}

TEST_CASE("an emptied meadow is rescued by founders, and not when rescue is off") {
    evo::WorldSettings settings;
    settings.founders = 0;
    settings.rescue_below = 4;
    settings.rescue_seconds = 0.5f;
    const auto founders = wanderers(4);
    evo::World world(settings, 4, founders);
    CHECK(world.creatures().empty());
    run(world, 60 * 3);
    CHECK(world.tally().rescued >= 4);
    CHECK(world.creatures().size() >= 4);
    settings.rescue_below = 0;
    evo::World empty(settings, 4, {});
    run(empty, 120);
    CHECK(empty.creatures().empty());
}

TEST_CASE("a hunter catches the grazer it smells, gains its energy, and the grazer dies") {
    const std::vector<evo::Founder> founders{{evo::Brain{}, 0}, {chaser(), 1, evo::Role::hunter}};
    evo::World world(bare(1, 1), 3, founders);
    REQUIRE(world.creatures().size() == 2);
    const auto &grazer = world.creatures()[0], &hunter = world.creatures()[1];
    CHECK(grazer.role == evo::Role::grazer);
    CHECK(hunter.role == evo::Role::hunter);
    CHECK(hunter.tribe == 1);
    // A hunter smells grazers, not food; a grazer smells food, and there is none.
    REQUIRE(world.attractor_of(hunter) == grazer.position);
    CHECK(!world.attractor_of(grazer));
    const float hunter_energy = hunter.energy;
    // On its way, the grazer feels the hunter come near in its hunter senses.
    bool felt = false;
    for (int tick = 0; tick < 60 * 20 && world.tally().caught == 0; ++tick) {
        const auto senses = world.senses_of(world.creatures()[0]);
        felt |= std::any_of(senses.begin() + evo::senses::hunters, senses.end(),
                            [](float value) { return value > 0; });
        world.tick();
    }
    CHECK(felt);
    REQUIRE(world.tally().caught == 1);
    REQUIRE(world.creatures().size() == 1);
    const auto &fed = world.creatures()[0];
    CHECK(fed.role == evo::Role::hunter);
    CHECK(fed.eaten == 1);
    CHECK(fed.energy > hunter_energy);
    CHECK(fed.energy <= hunter_energy + world.settings().prey_energy);
    CHECK(world.tally().starved == 0);
    CHECK(world.tally().eaten == 0);
}

TEST_CASE("a meadow with hunters keeps every line in its role and accounts for the caught") {
    std::mt19937 random(6);
    const auto grazer = evo::Brain::random(random, 0.6f);
    const std::vector<evo::Founder> founders{{grazer, 3}, {chaser(), 7, evo::Role::hunter}};
    evo::WorldSettings settings;
    settings.hunters = 10;
    evo::World world(settings, 6, founders), replay(settings, 6, founders);
    CHECK(evo::census(world).hunters == 10);
    for (int tick = 0; tick < 1800; ++tick) {
        world.tick();
        replay.tick();
        const auto &tally = world.tally();
        CHECK(world.creatures().size() ==
              58 + tally.births + tally.rescued - tally.starved - tally.aged - tally.caught);
    }
    CHECK(world.tally().caught > 0);
    CHECK(fingerprint(world) == fingerprint(replay));
    std::size_t hunters = 0;
    for (const auto &creature : world.creatures()) {
        CHECK((creature.role == evo::Role::hunter) == (creature.tribe == 7));
        hunters += creature.role == evo::Role::hunter ? 1 : 0;
    }
    const auto count = evo::census(world);
    CHECK(count.hunters == hunters);
    CHECK(count.tribes.size() == 4);
    CHECK(count.tribes[3] + hunters == world.creatures().size());
}

TEST_CASE("a creature that calls pays for it, and the census counts it") {
    evo::Genome loud{};
    // The call's bias alone: it calls at 4 / (1 + 4) = 0.8 and stands still.
    loud[evo::gene_count - 1] = 4;
    const std::vector<evo::Founder> founders{{evo::Brain(loud), 0}, {evo::Brain{}, 0}};
    evo::World world(bare(2, 0), 4, founders);
    run(world, 60);
    REQUIRE(world.creatures().size() == 2);
    const auto &caller = world.creatures()[0], &silent = world.creatures()[1];
    CHECK(caller.action.call == doctest::Approx(0.8f));
    CHECK(silent.action.call == 0);
    CHECK_FALSE(caller.heard_from.has_value());
    const auto &settings = world.settings();
    const float hearing_distance = (settings.sense.hearing_radii + 2) * settings.creature_radius;
    REQUIRE(kinetra::distance(caller.position, silent.position) >= hearing_distance);
    CHECK_FALSE(silent.heard_from.has_value());
    CHECK(evo::census(world).calling == 1);
    // One second of calling at 0.8 costs 0.8 of call_cost more than silence.
    CHECK(silent.energy - caller.energy == doctest::Approx(0.8f * world.settings().call_cost).epsilon(0.01));
}

TEST_CASE("a deaf creature hears no call and a mute one makes none") {
    evo::Genome loud{};
    // The call's bias alone, as above: it calls at 0.8 and stands still.
    loud[evo::gene_count - 1] = 4;
    using evo::Handicap;
    const std::vector<evo::Founder> founders{{evo::Brain(loud), 0},
                                             {evo::Brain(loud), 0, evo::Role::grazer, Handicap::mute},
                                             {evo::Brain{}, 0, evo::Role::grazer, Handicap::deaf},
                                             {evo::Brain{}, 0}};
    auto settings = bare(4, 0);
    // Every creature of this small meadow is within hearing of every other.
    settings.sense.hearing_radii = 100;
    evo::World world(settings, 4, founders);
    run(world, 60);
    REQUIRE(world.creatures().size() == 4);
    const auto &caller = world.creatures()[0], &mute = world.creatures()[1], &deaf = world.creatures()[2],
               &listener = world.creatures()[3];
    CHECK(caller.action.call == doctest::Approx(0.8f));
    CHECK(mute.action.call == 0);
    CHECK(evo::census(world).calling == 1);
    // The mute one pays as the silent listener does, and hears the caller as it does.
    CHECK(mute.energy == listener.energy);
    CHECK(caller.energy < listener.energy);
    CHECK(listener.felt[evo::senses::heard_loud] > 0);
    CHECK(mute.felt[evo::senses::heard_loud] > 0);
    CHECK(listener.heard_from == caller.id);
    CHECK(mute.heard_from == caller.id);
    CHECK_FALSE(deaf.heard_from.has_value());
    for (const auto &felt : {deaf.felt, world.senses_of(deaf)}) {
        CHECK(felt[evo::senses::heard_forward] == 0);
        CHECK(felt[evo::senses::heard_left] == 0);
        CHECK(felt[evo::senses::heard_loud] == 0);
    }
}

TEST_CASE("a line keeps its handicap through births and rescues") {
    for (const auto handicap : {evo::Handicap::deaf, evo::Handicap::mute}) {
        auto founders = wanderers(6);
        founders[0].handicap = handicap;
        evo::WorldSettings settings;
        // A meadow that starts this small is below its rescue at once, so founders walk in too.
        settings.founders = 4;
        settings.rescue_below = 12;
        evo::World world(settings, 6, founders);
        run(world, 60 * 20);
        CHECK(world.tally().births > 0);
        CHECK(world.tally().rescued > 0);
        const bool deaf = handicap == evo::Handicap::deaf;
        // Random brains call, so a deaf line has callers; a mute line has none to hear.
        CHECK((evo::census(world).calling > 0) == deaf);
        for (const auto &creature : world.creatures()) {
            CHECK(creature.handicap == handicap);
            CHECK(creature.felt[evo::senses::heard_loud] == 0);
        }
    }
}

TEST_CASE("hunters are rescued apart from grazers") {
    auto settings = bare(0, 1);
    settings.hunter_rescue_below = 3;
    settings.rescue_seconds = 0.5f;
    const std::vector<evo::Founder> founders{{chaser(), 2, evo::Role::hunter}};
    evo::World world(settings, 9, founders);
    run(world, 60 * 2);
    CHECK(world.tally().rescued == 2);
    CHECK(evo::census(world).hunters == 3);
    CHECK(evo::census(world).tribes.empty());
}

TEST_CASE("invalid settings and a meadow without founders are refused") {
    const auto founders = wanderers(1);
    const auto refused = [&](auto change) {
        evo::WorldSettings settings;
        change(settings);
        CHECK_THROWS_AS(evo::World(settings, 1, founders), std::invalid_argument);
    };
    refused([](evo::WorldSettings &s) { s.tick_seconds = 0; });
    refused([](evo::WorldSettings &s) { s.decision_ticks = 0; });
    refused([](evo::WorldSettings &s) { s.half_extents = {2, 2}; });
    refused([](evo::WorldSettings &s) { s.breed_energy = s.birth_energy; });
    refused([](evo::WorldSettings &s) { s.energy_limit = 1; });
    refused([](evo::WorldSettings &s) { s.mutation_chance = 1.5f; });
    refused([](evo::WorldSettings &s) { s.experience_rate = -0.1f; });
    refused([](evo::WorldSettings &s) { s.founders = -1; });
    refused([](evo::WorldSettings &s) { s.max_speed = std::numeric_limits<float>::infinity(); });
    refused([](evo::WorldSettings &s) {
        s.habitat = evo::Habitat::maze;
        s.food_radius = s.half_extents.y;
    });
    refused([](evo::WorldSettings &s) {
        s.habitat = evo::Habitat::rift;
        s.food_radius = s.half_extents.x;
    });
    CHECK_THROWS_AS(evo::World({}, 1, {}), std::invalid_argument);
    refused([](evo::WorldSettings &s) { s.prey_energy = 0; });
    refused([](evo::WorldSettings &s) { s.hunter_rescue_below = -1; });
    // Hunters need a hunter founder, and grazers a grazer founder.
    refused([](evo::WorldSettings &s) { s.hunters = 1; });
    const std::vector<evo::Founder> hunter_only{{chaser(), 0, evo::Role::hunter}};
    CHECK_THROWS_AS(evo::World({}, 1, hunter_only), std::invalid_argument);
    // Patches: a count of zero or more, a piece to grow, a radius beyond a piece's and room.
    refused([](evo::WorldSettings &s) { s.food_patches = -1; });
    const auto refused_patch = [&](auto change) {
        refused([&](evo::WorldSettings &s) {
            s.food_patches = 2;
            change(s);
        });
    };
    refused_patch([](evo::WorldSettings &s) { s.patch_pieces = 0; });
    refused_patch([](evo::WorldSettings &s) { s.patch_radius = s.food_radius; });
    refused_patch([](evo::WorldSettings &s) { s.patch_radius = std::numeric_limits<float>::quiet_NaN(); });
    refused_patch([](evo::WorldSettings &s) { s.patch_radius = s.half_extents.y / 2; });
    refused_patch([](evo::WorldSettings &s) {
        // Wider than a maze's narrowest lane, which is 9.6 units across.
        s.habitat = evo::Habitat::maze;
        s.patch_radius = 5;
    });
    // Without patches their other settings are not read.
    evo::WorldSettings unused;
    unused.patch_pieces = 0;
    CHECK_NOTHROW(evo::validate(unused));
}

TEST_CASE("imitating a better fed neighbor spreads foraging, and is not inherited") {
    // Thirty random brains that neither breed, die nor pay to live, for two minutes: how much
    // they eat with imitation and without.
    const auto eaten = [](std::uint32_t seed, float rate) {
        std::mt19937 random(seed);
        std::vector<evo::Founder> founders;
        for (int founder = 0; founder < 30; ++founder)
            founders.push_back({evo::Brain::random(random, 0.3f), 0});
        evo::WorldSettings settings;
        settings.founders = 30;
        settings.mutate_founders = false;
        settings.breed_energy = settings.energy_limit = 1e6f;
        settings.rest_cost = settings.speed_cost = settings.call_cost = 0;
        settings.lifespan = 1e6f;
        settings.rescue_below = 0;
        settings.food_per_second = 7;
        settings.imitation_rate = rate;
        evo::World world(settings, seed, founders);
        run(world, 60 * 120);
        // Imitation changes the brain a creature decides with, never the one it was born with.
        std::size_t changed = 0;
        for (std::size_t index = 0; index < world.creatures().size(); ++index) {
            CHECK(world.creatures()[index].brain.genome() == founders[index].brain.genome());
            if (world.creatures()[index].learned.genome() != founders[index].brain.genome())
                ++changed;
        }
        const bool as_expected = rate > 0 ? changed >= 25 : changed == 0;
        CHECK(as_expected);
        return world.tally().eaten;
    };
    // Measured with seeds 1 to 6 on 2026-12-09, with bodies: 484 to 631 pieces without, 592
    // to 874 with rates of 0.01 to 0.3, every seed more with imitation.
    for (std::uint32_t seed = 1; seed <= 3; ++seed) {
        CAPTURE(seed);
        CHECK(eaten(seed, 0.03f) > eaten(seed, 0) * 5 / 4);
    }
}

TEST_CASE("a habitat's name is the word the program and the lab's files use, and reads back") {
    CHECK(evo::habitat_name(evo::Habitat::meadow) == "meadow");
    CHECK(evo::habitat_name(evo::Habitat::maze) == "maze");
    CHECK(evo::habitat_name(evo::Habitat::rift) == "rift");
    CHECK(evo::habitat_name(evo::Habitat::open) == "open");
    for (const auto habitat :
         {evo::Habitat::meadow, evo::Habitat::maze, evo::Habitat::rift, evo::Habitat::open})
        CHECK(evo::habitat_named(evo::habitat_name(habitat)) == habitat);
    CHECK_FALSE(evo::habitat_named("desert"));
    CHECK_FALSE(evo::habitat_named("Maze"));
    CHECK_FALSE(evo::habitat_named(""));
    CHECK_THROWS_AS(evo::habitat_name(static_cast<evo::Habitat>(99)), std::invalid_argument);
}

TEST_CASE("a hand scatters food around a point, on free ground, and the tally says the world was touched") {
    evo::WorldSettings settings;
    evo::World world(settings, 2, wanderers(2));
    const auto before = world.food().size();
    CHECK(world.tally().scattered == 0);
    const auto placed = world.scatter_food({0, 0});
    CHECK(placed > 0);
    CHECK(placed <= settings.hand_pieces);
    CHECK(world.food().size() == before + static_cast<std::size_t>(placed));
    CHECK(world.tally().scattered == static_cast<std::uint64_t>(placed));
    for (std::size_t piece = before; piece < world.food().size(); ++piece)
        CHECK(kinetra::distance(world.food()[piece], {0, 0}) <= settings.hand_radius);
    // Outside a walled meadow there is no ground, and a point that is no point is ignored.
    CHECK(world.scatter_food({500, 500}) == 0);
    CHECK(world.scatter_food({std::numeric_limits<float>::quiet_NaN(), 0}) == 0);
    CHECK(world.tally().scattered == static_cast<std::uint64_t>(placed));
}

namespace {
/// A hunter founder of a random brain, as the hand's HUNTERS takes one.
evo::Founder hand_hunter(std::uint32_t seed) {
    std::mt19937 random(seed + 100);
    return {evo::Brain::random(random, 0.6f), 1, evo::Role::hunter};
}

std::size_t hunters_in(const evo::World &world) {
    return static_cast<std::size_t>(
        std::ranges::count(world.creatures(), evo::Role::hunter, &evo::Creature::role));
}
} // namespace

TEST_CASE("a hand releases a pack of hunters around a point, on free ground, counted (#694)") {
    evo::WorldSettings settings;
    evo::World world(settings, 2, wanderers(2));
    const auto before = world.creatures().size();
    CHECK(world.pack_size({0, 0}, hand_hunter(2)) == settings.hand_hunters);
    CHECK(world.release_hunters({0, 0}, hand_hunter(2)) == settings.hand_hunters);
    REQUIRE(world.creatures().size() == before + 3);
    for (std::size_t index = before; index < world.creatures().size(); ++index) {
        const auto &hunter = world.creatures()[index];
        CHECK(hunter.role == evo::Role::hunter);
        CHECK(hunter.tribe == 1);
        CHECK(kinetra::distance(hunter.position, {0, 0}) <= settings.hand_radius);
        CHECK(hunter.energy == settings.birth_energy);
    }
    CHECK(world.tally().hand_hunters == 3);
    CHECK(world.tally().rescued == 0);
    CHECK(world.tally().touched());
    // The founder stays the hand's: the world's founders are as given.
    CHECK(world.founders().size() == 1);
    // Outside a walled meadow there is no ground, and a point that is no point is ignored.
    CHECK(world.pack_size({500, 500}, hand_hunter(2)) == 0);
    CHECK(world.release_hunters({500, 500}, hand_hunter(2)) == 0);
    CHECK(world.release_hunters({std::numeric_limits<float>::quiet_NaN(), 0}, hand_hunter(2)) == 0);
    CHECK(world.tally().hand_hunters == 3);
    // Only a hunter founder makes a pack.
    CHECK_THROWS_AS(world.release_hunters({0, 0}, wanderers(2).front()), std::invalid_argument);
    // The same touches give the same world.
    evo::World again(settings, 2, wanderers(2));
    REQUIRE(again.release_hunters({0, 0}, hand_hunter(2)) == 3);
    for (int tick = 0; tick < 300; ++tick) {
        world.tick();
        again.tick();
    }
    CHECK(fingerprint(world) == fingerprint(again));

    // A larger body keeps further from the bounds: just outside the walled meadow, where a body
    // of size 1 still reaches the ground, the preview's count and the click agree on none.
    auto large = hand_hunter(2);
    large.body.size = 1.5f;
    const float edge = world.bounds().max.x;
    const kinetra::Vec2 beyond{edge + settings.hand_radius - 1.2f * settings.creature_radius, 0};
    CHECK(world.pack_size(beyond, hand_hunter(2)) == settings.hand_hunters);
    CHECK(world.pack_size(beyond, large) == 0);
    CHECK(world.release_hunters(beyond, large) == 0);

    // The population limit leaves room for fewer.
    evo::WorldSettings crowded;
    crowded.population_limit = crowded.founders + 1;
    evo::World full(crowded, 2, wanderers(2));
    REQUIRE(full.creatures().size() == static_cast<std::size_t>(crowded.founders));
    CHECK(full.pack_size({0, 0}, hand_hunter(2)) == 1);
    CHECK(full.release_hunters({0, 0}, hand_hunter(2)) == 1);
    CHECK(full.pack_size({0, 0}, hand_hunter(2)) == 0);
    CHECK(full.release_hunters({0, 0}, hand_hunter(2)) == 0);
}

TEST_CASE("a pack of the hand dies out by itself: no hunter rescue brings more (#694)") {
    evo::WorldSettings settings;
    settings.lifespan = 5;
    REQUIRE(settings.hunter_rescue_below > 0);
    evo::World world(settings, 3, wanderers(3));
    REQUIRE(world.release_hunters({0, 0}, hand_hunter(3)) == 3);
    REQUIRE(hunters_in(world) == 3);
    int ticks = 0;
    while (hunters_in(world) > 0 && ticks < 60 * 10) {
        world.tick();
        ++ticks;
    }
    REQUIRE(hunters_in(world) == 0);
    for (int tick = 0; tick < 60 * 30; ++tick) {
        world.tick();
        REQUIRE(hunters_in(world) == 0);
    }
    CHECK(world.tally().hand_hunters == 3);
}

TEST_CASE("a scatter goes above the food limit, keeps off the maze's walls, and reaches open land") {
    evo::WorldSettings full;
    full.food_at_start = full.food_limit;
    evo::World meadow(full, 3, wanderers(3));
    REQUIRE(meadow.food().size() == static_cast<std::size_t>(full.food_limit));
    CHECK(meadow.scatter_food({5, 5}) > 0);
    CHECK(meadow.food().size() > static_cast<std::size_t>(full.food_limit));

    evo::WorldSettings maze;
    maze.habitat = evo::Habitat::maze;
    evo::World walled(maze, 3, wanderers(3));
    const auto before = walled.food().size();
    walled.scatter_food({0, 0});
    for (std::size_t piece = before; piece < walled.food().size(); ++piece)
        for (const auto &wall : walled.walls())
            CHECK_FALSE(wall.expanded({maze.food_radius, maze.food_radius})
                            .overlaps({walled.food()[piece], walled.food()[piece]}));

    evo::WorldSettings open;
    open.habitat = evo::Habitat::open;
    evo::World far(open, 3, wanderers(3));
    CHECK(far.scatter_food({400, -300}) > 0);
    REQUIRE(far.open_terrain());
    CHECK(far.open_terrain()->at({400, -300}) != nullptr);
}

TEST_CASE("the same touches give the same world, and a touched world goes on another way") {
    evo::WorldSettings settings;
    evo::World touched(settings, 4, wanderers(4)), again(settings, 4, wanderers(4)),
        untouched(settings, 4, wanderers(4));
    run(touched, 120);
    run(again, 120);
    run(untouched, 120);
    touched.scatter_food({3, -2});
    again.scatter_food({3, -2});
    run(touched, 600);
    run(again, 600);
    run(untouched, 600);
    CHECK(fingerprint(touched) == fingerprint(again));
    CHECK(fingerprint(touched) != fingerprint(untouched));
}

namespace {

/// The deepest overlap of two living creatures of `world`, in world units; zero for none.
float deepest_overlap(const evo::World &world) {
    const float touch = 2 * world.settings().creature_radius;
    float deepest = 0;
    const auto &creatures = world.creatures();
    for (std::size_t first = 0; first < creatures.size(); ++first)
        for (std::size_t second = first + 1; second < creatures.size(); ++second)
            deepest = std::max(
                deepest, touch - kinetra::distance(creatures[first].position, creatures[second].position));
    return deepest;
}

/// A meadow where `count` chasers neither breed, die nor pay to live, and food falls on its
/// middle at every tick, so they all press toward one point.
evo::World pressed(int count, bool bodies, std::uint32_t seed) {
    auto settings = bare(count, 0);
    settings.breed_energy = settings.energy_limit = 1e6f;
    settings.rest_cost = settings.speed_cost = settings.call_cost = 0;
    settings.lifespan = 1e6f;
    settings.hand_pieces = 1;
    settings.hand_radius = 0.05f;
    settings.bodies = bodies;
    const std::vector<evo::Founder> founders{{chaser(), 0}};
    return evo::World(settings, seed, founders);
}

} // namespace

TEST_CASE("creatures have bodies: pressed toward one point they keep apart, without bodies they pile up") {
    // Overlap allowed after a tick's pushes, a tenth of a body's width: a push takes 60 % of a
    // pair's depth, as Kinetra's contacts do, and a creature in a crowd is pressed from several
    // sides at once. Measured on 2026-12-09: at most 0.002 for two, 0.058 for a hundred.
    constexpr float tolerance = 0.1f;
    for (const int count : {2, 100}) {
        CAPTURE(count);
        auto world = pressed(count, true, 3);
        auto ghosts = pressed(count, false, 3);
        float deepest = 0;
        for (int tick = 0; tick < 60 * 20; ++tick) {
            world.scatter_food({0, 0});
            ghosts.scatter_food({0, 0});
            world.tick();
            ghosts.tick();
            if (tick > 60)
                deepest = std::max(deepest, deepest_overlap(world));
        }
        CHECK(deepest <= tolerance);
        // Without bodies they stand on the food, through each other.
        CHECK(deepest_overlap(ghosts) > 4 * tolerance);
        if (count == 100) {
            // A hundred bodies cover a disc of more than five units around the food; without
            // bodies they stand within about a unit of it.
            float farthest = 0, farthest_ghost = 0;
            for (const auto &creature : world.creatures())
                farthest = std::max(farthest, kinetra::length(creature.position));
            for (const auto &creature : ghosts.creatures())
                farthest_ghost = std::max(farthest_ghost, kinetra::length(creature.position));
            CHECK(farthest > 4);
            CHECK(farthest_ghost < 1.5f);
        }
    }
}

TEST_CASE("a body's genes drift from a stream of their own, as recorded (#650)") {
    const auto founders = wanderers(2);
    evo::WorldSettings drifting;
    drifting.body_drift = 0.1f;
    evo::World world(drifting, 42, founders);
    run(world, 900);
    // Size and elongation act, so the meadow is no longer the one without drift; it is the
    // one recorded with it, on every platform.
    CHECK(world.creatures().size() == 118);
    CHECK(fingerprint(world) == 9420238336750586537u);
    kinetra_lab::testing::Fingerprint bodies;
    std::size_t changed = 0;
    for (const auto &creature : world.creatures()) {
        const auto &body = creature.body;
        CHECK(evo::genes_from(evo::genes_of(body))->body == body);
        changed += body != evo::Body{} ? 1u : 0u;
        for (const float gene : evo::genes_of(body))
            bodies.add(gene);
    }
    // Founders keep their founder's body; every child drifted.
    CHECK(changed > 50);
    CHECK(bodies.value() == 11037385966456319259u);
}

TEST_CASE("without body drift every creature has its founder's body (#650)") {
    const evo::Body striped{.hue = 0.25f, .pattern = 0.5f};
    auto founders = wanderers(2);
    founders[0].body = striped;
    evo::World world({}, 42, founders);
    run(world, 900);
    REQUIRE(world.tally().births > 0);
    for (const auto &creature : world.creatures())
        CHECK(creature.body == striped);
}

TEST_CASE("the genes beside the brain read back in one list, and a gene out of its range is refused (#650)") {
    const evo::Body body{.size = 1.5f, .elongation = 2, .hue = 0.125f, .pattern = 0.5f};
    evo::Temperament temperament{
        .diligence = 0.9f, .boldness = 0.75f, .curiosity = 0.5f, .sociability = 1.5f};
    // Today's temperament adds no genes, so the list is the body's four as before.
    CHECK(evo::genes_of(body).size() == evo::body_gene_count);
    CHECK(evo::genes_of(body, {.diligence = 0.2f}).size() == evo::body_gene_count);
    const auto genes = evo::genes_of(body, temperament);
    REQUIRE(genes.size() == evo::body_gene_count + 3);
    const auto read = evo::genes_from(genes);
    REQUIRE(read);
    CHECK(read->body == body);
    // Diligence is not a gene of the line.
    temperament.diligence = 0;
    CHECK(read->temperament == temperament);
    // Fewer genes keep their defaults: a list of step 2 reads with today's temperament.
    CHECK(evo::genes_from(std::span(genes).first(evo::body_gene_count))->temperament == evo::Temperament{});
    CHECK(evo::genes_from(std::span(genes).first(5))->temperament.boldness == 0.75f);
    CHECK(evo::genes_from(std::span(genes).first(5))->temperament.curiosity == 0.25f);
    auto longer = evo::genes_of(body, temperament, {.chance = 2});
    longer.push_back(1);
    CHECK_FALSE(evo::genes_from(longer));
    for (const auto &[index, value] : std::vector<std::pair<std::size_t, float>>{
             {4, 0.49f}, {4, 1.51f}, {5, -0.01f}, {5, 1.01f}, {6, 0.49f}, {6, 2.01f}}) {
        CAPTURE(index);
        CAPTURE(value);
        auto wrong = genes;
        wrong[index] = value;
        CHECK_FALSE(evo::genes_from(wrong));
    }
}

TEST_CASE("a line's mutation factors follow its temperament in the list, which keeps its place (#650)") {
    const evo::Mutation mutation{.chance = 0.5f, .strength = 2};
    // Factors of 1 add no genes; others write the temperament too, at its defaults.
    CHECK(evo::genes_of({}, {}, {}).size() == evo::body_gene_count);
    const auto genes = evo::genes_of({}, {}, mutation);
    REQUIRE(genes.size() == evo::line_gene_count);
    const auto read = evo::genes_from(genes);
    REQUIRE(read);
    CHECK(read->mutation == mutation);
    CHECK(read->temperament == evo::Temperament{});
    CHECK(read->body == evo::Body{});
    // A list of step 3 reads with factors of 1.
    CHECK(evo::genes_from(std::span(genes).first(evo::line_gene_count - 2))->mutation == evo::Mutation{});
    for (const auto &[index, value] : std::vector<std::pair<std::size_t, float>>{
             {7, 0.124f}, {7, 8.01f}, {8, 0.f}, {8, 9.f}, {8, std::numeric_limits<float>::quiet_NaN()}}) {
        CAPTURE(index);
        CAPTURE(value);
        auto wrong = genes;
        wrong[index] = value;
        CHECK_FALSE(evo::genes_from(wrong));
    }
    for (const float bound : evo::mutation_range) {
        auto edge = genes;
        edge[7] = edge[8] = bound;
        CHECK(evo::genes_from(edge));
    }
}

TEST_CASE("mutation factors adapt by log-normal steps within their range, and without adaptation draw "
          "nothing (#650)") {
    std::mt19937 random(11);
    const auto before = random;
    const evo::Mutation parent{.chance = 2, .strength = 0.5f};
    CHECK(evo::adapted(parent, random, 0) == parent);
    CHECK(random == before);
    // A long line of descent with nothing selected: a random walk in the logarithm, which
    // reaches both bounds and never leaves the range.
    evo::Mutation line;
    bool lowest = false, highest = false;
    constexpr int generations = 20000;
    for (int generation = 0; generation < generations; ++generation) {
        const auto child = evo::adapted(line, random, 0.2f);
        for (const float factor : {child.chance, child.strength}) {
            REQUIRE(factor >= evo::mutation_range[0]);
            REQUIRE(factor <= evo::mutation_range[1]);
            lowest |= factor == evo::mutation_range[0];
            highest |= factor == evo::mutation_range[1];
        }
        line = child;
    }
    CHECK(lowest);
    CHECK(highest);
    // One step from 1, many times: its logarithm has mean 0 and standard deviation 0.2.
    double sum = 0, squares = 0;
    constexpr int steps = 20000;
    for (int step = 0; step < steps; ++step) {
        const double value = std::log(static_cast<double>(evo::adapted({}, random, 0.2f).strength));
        sum += value;
        squares += value * value;
    }
    CHECK(sum / steps == doctest::Approx(0).epsilon(0.01).scale(1));
    CHECK(std::sqrt(squares / steps) == doctest::Approx(0.2).epsilon(0.03));
}

TEST_CASE("a line's children mutate by its own rates (#650)") {
    // Two lines of one brain and one body: one changes 32 times as fast as the other, in
    // chance and in strength. Without adaptation every child keeps its line's factors.
    std::vector<evo::Founder> lines{{chaser(), 0}, {chaser(), 1}};
    lines[0].mutation = {.chance = 4, .strength = 4};
    lines[1].mutation = {.chance = 0.125f, .strength = 0.125f};
    evo::WorldSettings settings;
    settings.body_drift = 0.05f;
    evo::World world(settings, 9, lines);
    run(world, 1800);
    std::array<double, 2> brain_change{}, hue_change{};
    std::array<std::size_t, 2> children{};
    for (const auto &creature : world.creatures()) {
        if (creature.generation == 0)
            continue;
        CHECK(creature.mutation == lines[creature.tribe].mutation);
        const auto &given = lines[creature.tribe].brain.genome();
        for (std::size_t gene = 0; gene < given.size(); ++gene)
            brain_change[creature.tribe] += std::abs(creature.brain.genome()[gene] - given[gene]);
        const float hue = std::min(creature.body.hue, 1 - creature.body.hue);
        hue_change[creature.tribe] += hue;
        ++children[creature.tribe];
    }
    REQUIRE(children[0] > 10);
    REQUIRE(children[1] > 10);
    const auto mean = [&](const std::array<double, 2> &sums, std::size_t tribe) {
        return sums[tribe] / static_cast<double>(children[tribe]);
    };
    // A brain changes by chance times strength per gene and generation, a hue by strength.
    CHECK(mean(brain_change, 0) > 100 * mean(brain_change, 1));
    CHECK(mean(hue_change, 0) > 10 * mean(hue_change, 1));
}

TEST_CASE("without mutation adaptation every creature has its founder's factors (#650)") {
    auto founders = wanderers(2);
    founders[0].mutation = {.chance = 0.5f, .strength = 3};
    evo::World world({}, 42, founders);
    run(world, 900);
    REQUIRE(world.tally().births > 0);
    for (const auto &creature : world.creatures())
        CHECK(creature.mutation == founders[0].mutation);
}

TEST_CASE("mutation factors adapt at birth, before a body's and temperament's draws, as recorded (#650)") {
    const auto founders = wanderers(2);
    evo::WorldSettings adapting;
    adapting.mutation_adaptation = evo::evolved_mutation_adaptation;
    evo::World world(adapting, 42, founders);
    run(world, 900);
    // Recorded with adaptation on, held on every platform: the meadow and the factors.
    CHECK(world.creatures().size() == 101);
    CHECK(fingerprint(world) == 7048460367099910354u);
    kinetra_lab::testing::Fingerprint factors;
    std::size_t changed = 0;
    for (const auto &creature : world.creatures()) {
        changed += evo::usual(creature.mutation) ? 0u : 1u;
        CHECK(creature.mutation.chance >= evo::mutation_range[0]);
        CHECK(creature.mutation.strength <= evo::mutation_range[1]);
        factors.add(creature.mutation.chance);
        factors.add(creature.mutation.strength);
    }
    CHECK(changed > 50);
    CHECK(factors.value() == 12776084173819407660u);
    CHECK(evo::census(world).mutation_chance != 1);
}

TEST_CASE("a temperament drifts within its ranges, and with no drift draws nothing (#650)") {
    const evo::Temperament parent{
        .diligence = 0.4f, .boldness = 1.4f, .curiosity = 0.9f, .sociability = 0.6f};
    std::mt19937 random(7);
    const auto before = random;
    CHECK(evo::drifted(parent, random, 0) == parent);
    CHECK(random == before);
    bool moved = false;
    for (int child = 0; child < 200; ++child) {
        const auto drifted = evo::drifted(parent, random, 0.5f);
        CHECK(drifted.diligence == parent.diligence);
        CHECK(drifted.boldness >= evo::boldness_range[0]);
        CHECK(drifted.boldness <= evo::boldness_range[1]);
        CHECK(drifted.curiosity >= 0);
        CHECK(drifted.curiosity <= 1);
        CHECK(drifted.sociability >= evo::sociability_range[0]);
        CHECK(drifted.sociability <= evo::sociability_range[1]);
        moved |= drifted.boldness != parent.boldness && drifted.curiosity != parent.curiosity &&
                 drifted.sociability != parent.sociability;
    }
    CHECK(moved);
}

TEST_CASE("a temperament's genes drift after the body's, as recorded (#650)") {
    const auto founders = wanderers(2);
    evo::WorldSettings drifting;
    drifting.temperament_drift = 0.1f;
    drifting.experience_rate = evo::experience_learning_rate;
    evo::World world(drifting, 42, founders);
    run(world, 900);
    // Curiosity acts in experience mode, so the meadow is the one recorded with drift, on
    // every platform.
    CHECK(world.creatures().size() == 111);
    CHECK(fingerprint(world) == 9216600500558168296u);
    kinetra_lab::testing::Fingerprint temperaments;
    std::size_t changed = 0;
    for (const auto &creature : world.creatures()) {
        CHECK(creature.body == evo::Body{});
        changed += evo::usual(creature.temperament) ? 0u : 1u;
        for (const float gene : evo::genes_of(creature.body, creature.temperament))
            temperaments.add(gene);
    }
    CHECK(changed > 50);
    CHECK(temperaments.value() == 10345076108152745641u);
}

TEST_CASE("without temperament drift every creature has its founder's temperament (#650)") {
    auto founders = wanderers(2);
    founders[0].temperament = {.boldness = 0.75f, .curiosity = 0.5f, .sociability = 1.5f};
    evo::World world({}, 42, founders);
    run(world, 900);
    REQUIRE(world.tally().births > 0);
    for (const auto &creature : world.creatures()) {
        CHECK(creature.temperament.boldness == founders[0].temperament.boldness);
        CHECK(creature.temperament.curiosity == founders[0].temperament.curiosity);
        CHECK(creature.temperament.sociability == founders[0].temperament.sociability);
    }
}

TEST_CASE("a curious grazer tries moves beside its brain's more often than an incurious one (#650)") {
    // The same brain in the same meadow, in experience mode; only curiosity differs.
    const auto explored = [](float curiosity) {
        auto settings = evo::testing::bare(8, 0);
        settings.experience_rate = evo::experience_learning_rate;
        settings.population_limit = 8;
        settings.rest_cost = settings.speed_cost = 0;
        evo::Founder founder{evo::testing::chaser()};
        founder.temperament.curiosity = curiosity;
        evo::World world(settings, 3, std::span(&founder, 1));
        std::size_t exploring = 0, decisions = 0;
        for (int tick = 0; tick < 600; ++tick) {
            world.tick();
            if (world.ticks() % static_cast<std::uint64_t>(settings.decision_ticks) != 0)
                continue;
            for (const auto &creature : world.creatures()) {
                exploring += creature.exploring ? 1u : 0u;
                ++decisions;
            }
        }
        REQUIRE(decisions > 500);
        return static_cast<double>(exploring) / static_cast<double>(decisions);
    };
    const double incurious = explored(0.05f), usual = explored(0.25f), curious = explored(0.75f);
    CHECK(incurious == doctest::Approx(0.05).epsilon(0.6));
    CHECK(usual == doctest::Approx(0.25).epsilon(0.2));
    CHECK(curious == doctest::Approx(0.75).epsilon(0.1));
    CHECK(explored(0) == 0);
}

TEST_CASE("a drought halves the growth of food for its minute, one at a time, and then ends (#694)") {
    evo::WorldSettings settings;
    settings.founders = 0;
    settings.hunters = 0;
    settings.food_at_start = 0;
    settings.food_limit = 100'000;
    settings.rescue_below = 0;
    settings.hunter_rescue_below = 0;
    evo::World dry(settings, 3, wanderers(3)), wet(settings, 3, wanderers(3));
    REQUIRE(dry.food().empty());
    REQUIRE(dry.start_drought());
    CHECK(dry.drought_ticks() == 60 * 60);
    CHECK(dry.drought_left() == doctest::Approx(60));
    CHECK(dry.tally().droughts == 1);
    CHECK(dry.tally().touched());
    // One drought at a time: a second start changes nothing.
    CHECK_FALSE(dry.start_drought());
    CHECK(dry.tally().droughts == 1);
    const auto minute = [](evo::World &world) {
        const auto before = world.food().size();
        for (int tick = 0; tick < 60 * 60; ++tick)
            world.tick();
        return static_cast<double>(world.food().size() - before);
    };
    const double wet_first = minute(wet), dry_first = minute(dry);
    REQUIRE(wet_first == doctest::Approx(14 * 60).epsilon(0.01));
    CHECK(dry_first / wet_first == doctest::Approx(0.5).epsilon(0.01));
    // Over after its minute: the food grows as before, and another drought can start.
    CHECK(dry.drought_ticks() == 0);
    CHECK(minute(dry) == doctest::Approx(minute(wet)).epsilon(0.01));
    CHECK(dry.start_drought());
    CHECK(dry.tally().droughts == 2);

    // A drought lasts some time and slows the growth at most to nothing; one far too long for a
    // run never ends, without an overflow (kinetra::ticks_in).
    auto wrong = settings;
    wrong.drought_factor = 1.5f;
    CHECK_THROWS_AS(evo::validate(wrong), std::invalid_argument);
    for (const float seconds : {0.f, -1.f}) {
        wrong = settings;
        wrong.drought_seconds = seconds;
        CHECK_THROWS_AS(evo::validate(wrong), std::invalid_argument);
    }
    auto endless = settings;
    endless.drought_seconds = 1e30f;
    evo::World long_dry(endless, 3, wanderers(3));
    REQUIRE(long_dry.start_drought());
    CHECK(long_dry.drought_ticks() == std::numeric_limits<std::uint64_t>::max());
}
