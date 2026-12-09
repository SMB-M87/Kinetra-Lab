#include "evo/ecology.h"
#include "evo/world.h"

#include "kinetra_lab/testing/test_support.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace {
using evo::testing::run;

constexpr int ticks_per_second = 60;
constexpr std::uint64_t day = std::uint64_t{240} * ticks_per_second;

/// A founder with random weights from `seed`: it moves, which a brain of zeros does not.
std::vector<evo::Founder> wanderers(std::uint32_t seed) {
    std::mt19937 random(seed);
    return {{evo::Brain::random(random, 0.6f), 3}, {evo::Brain::random(random, 0.6f), 0, evo::Role::hunter}};
}

/// A meadow of flow at the default settings.
evo::WorldSettings flow_meadow() {
    evo::WorldSettings settings;
    settings.ecology = evo::Ecology::flow;
    return settings;
}

/// Plants over a square of `cells` by `cells` cells of ground.
evo::Plants layer(const evo::FlowSettings &flow, int cells) {
    const float half = flow.cell_size * static_cast<float>(cells) / 2;
    return {flow, {{-half, -half}, {half, half}},    ticks_per_second, 1, 0.25f,
            7,    [](kinetra::Vec2) { return true; }};
}

/// The plants' total in quanta.
std::int64_t total(const evo::Plants &plants) {
    std::int64_t sum = 0;
    for (const auto value : plants.plants().values())
        sum += value;
    return sum;
}

/// Updates `plants` from tick `first` for `seconds`, bearing nowhere.
void grow(evo::Plants &plants, std::uint64_t first, int seconds) {
    const auto nowhere = [](kinetra::Vec2) { return false; };
    for (std::uint64_t tick = first; tick < first + std::uint64_t(seconds) * ticks_per_second; ++tick)
        plants.update(tick, nowhere);
}

/// Checks that the books of `world` balance: every compartment the world keeps equals the cells,
/// food and bodies summed again, the nutrient and the energy outside bodies exactly, and the
/// bodies' energy within 1e-9 of what flowed through them.
void check_books(const evo::World &world) {
    const auto *plants = world.plants();
    REQUIRE(plants);
    std::vector<float> energies;
    for (const auto &creature : world.creatures())
        energies.push_back(creature.energy);
    const auto sums = plants->audited(world.food().size(), energies);
    const auto &kept = plants->ledger();
    REQUIRE(kept.plants == sums.plants);
    REQUIRE(kept.plant_grains == sums.plant_grains);
    REQUIRE(kept.soil == sums.soil);
    REQUIRE(kept.litter == sums.litter);
    REQUIRE(kept.litter_grains == sums.litter_grains);
    REQUIRE(kept.fruit == sums.fruit);
    REQUIRE(kept.fruit_grains == sums.fruit_grains);
    REQUIRE(sums.energy_error() == 0);
    REQUIRE(sums.grain_error() == 0);
    const double bound = 1e-9 * std::max(1.0, kept.body_flowed);
    REQUIRE(std::abs(sums.bodies - kept.bodies) <= bound);
    REQUIRE(std::abs(sums.body_residual()) <= bound);
}
} // namespace

TEST_CASE("an ecology is named pieces or flow, and pieces is the default") {
    CHECK(evo::ecology_name(evo::Ecology::pieces) == "pieces");
    CHECK(evo::ecology_name(evo::Ecology::flow) == "flow");
    CHECK(evo::ecology_named("flow") == evo::Ecology::flow);
    CHECK(evo::ecology_named("pieces") == evo::Ecology::pieces);
    CHECK_FALSE(evo::ecology_named("plants"));
    CHECK(evo::WorldSettings{}.ecology == evo::Ecology::pieces);
    const evo::World world({}, 1, wanderers(1));
    CHECK(world.plants() == nullptr);
}

TEST_CASE("a world of flow refuses patches, settling, the open habitat, odd ticks and storing") {
    const auto founders = wanderers(2);
    auto patches = evo::with_patches(flow_meadow());
    CHECK_THROWS_AS(evo::World(patches, 1, founders), std::invalid_argument);
    auto settling = flow_meadow();
    settling.settling = true;
    CHECK_THROWS_AS(evo::World(settling, 1, founders), std::invalid_argument);
    auto open = flow_meadow();
    open.habitat = evo::Habitat::open;
    CHECK_THROWS_AS(evo::World(open, 1, founders), std::invalid_argument);
    auto odd = flow_meadow();
    odd.tick_seconds = 1.f / 60.5f;
    CHECK(evo::ticks_per_second(odd) == 0);
    CHECK_THROWS_AS(evo::World(odd, 1, founders), std::invalid_argument);
    auto fine = flow_meadow();
    fine.food_energy = 1.f / 3;
    CHECK_THROWS_AS(evo::World(fine, 1, founders), std::invalid_argument);
    const evo::World world(flow_meadow(), 1, founders);
    std::ostringstream out;
    CHECK_THROWS_AS(world.store(out), std::logic_error);
}

TEST_CASE("a whole number of ticks to the second is found without rounding") {
    evo::WorldSettings settings;
    CHECK(evo::ticks_per_second(settings) == 60);
    settings.tick_seconds = 1.f / 30;
    CHECK(evo::ticks_per_second(settings) == 30);
    settings.tick_seconds = 1;
    CHECK(evo::ticks_per_second(settings) == 1);
    settings.tick_seconds = 2;
    CHECK(evo::ticks_per_second(settings) == 0);
}

TEST_CASE("the star is dark at night, brightest at noon, and its warmth lags an eighth of a day") {
    const evo::FlowSettings flow;
    CHECK(evo::star_at(flow, 0, ticks_per_second).light == 0.f);
    CHECK(evo::star_at(flow, day / 4, ticks_per_second).light == 1.f);
    for (std::uint64_t tick = day / 2; tick < day; tick += 600)
        CHECK(evo::star_at(flow, tick, ticks_per_second).light == 0.f);
    // The warmest moment is an eighth of a day after noon.
    const auto warmest = day / 4 + day / 8;
    const auto peak = evo::star_at(flow, warmest, ticks_per_second);
    CHECK(peak.temperature == doctest::Approx(flow.mean_temperature + flow.temperature_swing));
    CHECK(peak.temperature > evo::star_at(flow, day / 4, ticks_per_second).temperature);
    CHECK(peak.temperature > evo::star_at(flow, warmest + 600, ticks_per_second).temperature);
    // The days repeat.
    CHECK(evo::star_at(flow, 1234, ticks_per_second).temperature ==
          evo::star_at(flow, 1234 + day, ticks_per_second).temperature);
}

TEST_CASE("rates about double for ten kelvin") {
    evo::FlowSettings flow;
    flow.temperature_swing = 0;
    const float base = evo::star_at(flow, 0, ticks_per_second).rate;
    CHECK(base == 1.f);
    flow.mean_temperature += 10;
    CHECK(evo::star_at(flow, 0, ticks_per_second).rate == doctest::Approx(1.97).epsilon(0.02));
}

TEST_CASE("plants grow by day and shrink at night") {
    const evo::FlowSettings flow;
    auto plants = layer(flow, 6);
    const auto morning = total(plants);
    grow(plants, 0, 120);
    const auto evening = total(plants);
    CHECK(evening > morning);
    grow(plants, day / 2, 120);
    CHECK(total(plants) < evening);
}

TEST_CASE("a warmer world grows about twice as fast") {
    evo::FlowSettings cool;
    cool.plants_at_start = 1;
    cool.temperature_swing = 0;
    auto warm = cool;
    warm.mean_temperature += 10;
    auto cool_plants = layer(cool, 4), warm_plants = layer(warm, 4);
    // A second around noon, far below the plants' capacity and with soil to spare.
    grow(cool_plants, day / 4, 1);
    grow(warm_plants, day / 4, 1);
    const double ratio =
        static_cast<double>(warm_plants.ledger().light) / static_cast<double>(cool_plants.ledger().light);
    CHECK(ratio == doctest::Approx(1.97).epsilon(0.05));
}

TEST_CASE("a single sown cell spreads to its neighbors and theirs") {
    evo::FlowSettings flow;
    flow.plants_at_start = 0;
    auto plants = layer(flow, 7);
    const kinetra::GridCell middle{3, 3};
    plants.sow(middle, 10 * evo::quanta_per_unit);
    // In its first second the middle cell spreads to its four neighbors; the cells before it
    // in row-major order spread one step a second, so in two more it reaches two rows up.
    grow(plants, day / 4, 1);
    for (const auto neighbor : plants.plants().neighbors(middle))
        CHECK(plants.plants().at(neighbor) > 0);
    CHECK(plants.plants().at({1, 3}) == 0);
    grow(plants, day / 4 + ticks_per_second, 2);
    CHECK(plants.plants().at({3, 5}) > 0);
    CHECK(plants.plants().at({1, 3}) > 0);
    CHECK(plants.plants().at({0, 0}) == 0);
}

TEST_CASE("plants without grains in the soil do not grow") {
    evo::FlowSettings flow;
    flow.soil_at_start = 0;
    flow.decay_rate = 0;
    auto plants = layer(flow, 4);
    const auto start = total(plants);
    grow(plants, 0, 120);
    CHECK(plants.ledger().light == 0);
    CHECK(total(plants) < start);
}

TEST_CASE("fruit grows only on ground, at most fruit_per_cell on a cell") {
    auto settings = flow_meadow();
    settings.founders = 0;
    settings.hunters = 0;
    settings.rescue_below = settings.hunter_rescue_below = 0;
    settings.food_at_start = 0;
    evo::World world(settings, 3, {});
    REQUIRE(world.food().empty());
    run(world, 60 * ticks_per_second);
    const auto &plants = *world.plants();
    REQUIRE(world.food().size() > 100);
    for (const auto piece : world.food()) {
        const auto cell = *plants.ground().cell_of(piece);
        CHECK(plants.ground().at(cell) == 1);
        CHECK(plants.fruit().at(cell) <= settings.flow.fruit_per_cell);
        for (const auto &rock : world.rocks())
            CHECK(kinetra::distance(rock.position, piece) >= rock.radius + settings.food_radius);
    }
    std::int64_t pieces = 0;
    for (const auto count : plants.fruit().values())
        pieces += count;
    CHECK(pieces == static_cast<std::int64_t>(world.food().size()));
    // Rocks leave cells that are not ground.
    std::int64_t barren = 0;
    for (const auto ground : plants.ground().values())
        barren += ground == 0;
    CHECK(barren > 0);
}

TEST_CASE("the books of a flow meadow balance every tick for ten minutes") {
    for (const std::uint32_t seed : {1u, 2u, 3u}) {
        CAPTURE(seed);
        auto settings = flow_meadow();
        // Seed 3 with hunters, whose catches are booked as imports.
        settings.hunters = seed == 3 ? 4 : 0;
        evo::World world(settings, seed, wanderers(seed));
        check_books(world);
        for (int tick = 0; tick < 600 * ticks_per_second; ++tick) {
            world.tick();
            check_books(world);
        }
        CHECK(world.plants()->ledger().light > 0);
        CHECK(world.plants()->ledger().eaten > 0);
        // The hand's food is booked as fruit from outside.
        const auto arrived = world.plants()->ledger().imported;
        CHECK(world.scatter_food({0, 0}) > 0);
        CHECK(world.plants()->ledger().imported > arrived);
        world.tick();
        check_books(world);
    }
}

TEST_CASE("the books of a flow maze and rift balance, and the rift's fruit waits behind its gate") {
    for (const auto habitat : {evo::Habitat::maze, evo::Habitat::rift}) {
        CAPTURE(evo::habitat_name(habitat));
        auto settings = flow_meadow();
        settings.habitat = habitat;
        evo::World world(settings, 5, wanderers(5));
        for (int tick = 0; tick < 60 * ticks_per_second; ++tick) {
            world.tick();
            check_books(world);
        }
        if (const auto gate = world.rift_gate())
            for (const auto piece : world.food())
                CHECK_FALSE(
                    gate->expanded({settings.food_radius, settings.food_radius}).overlaps({piece, piece}));
    }
}

TEST_CASE("a flow meadow is deterministic and its fingerprint is recorded") {
    const auto founders = wanderers(4);
    evo::World first(flow_meadow(), 4, founders), second(flow_meadow(), 4, founders);
    run(first, 60 * ticks_per_second);
    run(second, 60 * ticks_per_second);
    kinetra_lab::testing::Fingerprint hash;
    for (const auto &creature : first.creatures()) {
        hash.add(creature.position);
        hash.add(creature.velocity);
        hash.add(creature.energy);
        hash.add(std::uint64_t{creature.id});
    }
    for (const auto piece : first.food())
        hash.add(piece);
    const auto &ledger = first.plants()->ledger();
    for (const auto value : {ledger.light, ledger.plants, ledger.fruit, ledger.litter, ledger.heat,
                             ledger.eaten, ledger.soil, ledger.plant_grains, ledger.litter_grains})
        hash.add(static_cast<std::uint64_t>(value));
    hash.add(first.tally().births);
    hash.add(first.tally().eaten);
    CHECK(first.food().size() == second.food().size());
    CHECK(ledger.light == second.plants()->ledger().light);
    CHECK(hash.value() == 15154705132499844276u);
}
