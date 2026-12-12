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
using evo::testing::stored;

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
    for (const auto value : plants.blocks().front().plants.values())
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
    std::vector<std::int32_t> grains;
    for (const auto &creature : world.creatures()) {
        energies.push_back(creature.energy);
        grains.push_back(creature.grains);
        REQUIRE(creature.grains >= 0);
        REQUIRE(creature.grains <= static_cast<std::int32_t>(world.settings().flow.body_grains *
                                                             evo::scale_of(creature.body).mass));
    }
    const auto sums = plants->audited(world.food().size(), energies, grains);
    const auto &kept = plants->ledger();
    REQUIRE(kept.plants == sums.plants);
    REQUIRE(kept.plant_grains == sums.plant_grains);
    REQUIRE(kept.soil == sums.soil);
    REQUIRE(kept.litter == sums.litter);
    REQUIRE(kept.litter_grains == sums.litter_grains);
    REQUIRE(kept.fruit == sums.fruit);
    REQUIRE(kept.fruit_grains == sums.fruit_grains);
    REQUIRE(kept.body_grains == sums.body_grains);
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

TEST_CASE("a world of flow refuses patches, odd ticks and odd open cells") {
    const auto founders = wanderers(2);
    auto patches = evo::with_patches(flow_meadow());
    CHECK_THROWS_AS(evo::World(patches, 1, founders), std::invalid_argument);
    auto open = flow_meadow();
    open.habitat = evo::Habitat::open;
    open.flow.cell_size = 3;
    CHECK_THROWS_AS(evo::World(open, 1, founders), std::invalid_argument);
    open.flow.cell_size = 2;
    open.flow.erosion_rate = -1;
    CHECK_THROWS_AS(evo::World(open, 1, founders), std::invalid_argument);
    auto odd = flow_meadow();
    odd.tick_seconds = 1.f / 60.5f;
    CHECK(evo::ticks_per_second(odd) == 0);
    CHECK_THROWS_AS(evo::World(odd, 1, founders), std::invalid_argument);
    auto fine = flow_meadow();
    fine.food_energy = 1.f / 3;
    CHECK_THROWS_AS(evo::World(fine, 1, founders), std::invalid_argument);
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
    for (const auto neighbor : plants.blocks().front().plants.neighbors(middle))
        CHECK(plants.blocks().front().plants.at(neighbor) > 0);
    CHECK(plants.blocks().front().plants.at({1, 3}) == 0);
    grow(plants, day / 4 + ticks_per_second, 2);
    CHECK(plants.blocks().front().plants.at({3, 5}) > 0);
    CHECK(plants.blocks().front().plants.at({1, 3}) > 0);
    CHECK(plants.blocks().front().plants.at({0, 0}) == 0);
}

TEST_CASE("plants without grains in the soil do not grow") {
    evo::FlowSettings flow;
    flow.soil_at_start = 0;
    flow.weathering = 0;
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
        const auto cell = *plants.blocks().front().ground.cell_of(piece);
        CHECK(plants.blocks().front().ground.at(cell) == 1);
        CHECK(plants.blocks().front().fruit.at(cell) <= settings.flow.fruit_per_cell);
        for (const auto &rock : world.rocks())
            CHECK(kinetra::distance(rock.position, piece) >= rock.radius + settings.food_radius);
    }
    std::int64_t pieces = 0;
    for (const auto count : plants.blocks().front().fruit.values())
        pieces += count;
    CHECK(pieces == static_cast<std::int64_t>(world.food().size()));
    // Rocks leave cells that are not ground.
    std::int64_t barren = 0;
    for (const auto ground : plants.blocks().front().ground.values())
        barren += ground == 0;
    CHECK(barren > 0);
}

TEST_CASE("the books of a flow meadow balance every tick for ten minutes") {
    for (const std::uint32_t seed : {1u, 2u, 3u}) {
        CAPTURE(seed);
        auto settings = flow_meadow();
        settings.hunters = 4;
        evo::World world(settings, seed, wanderers(seed));
        check_books(world);
        for (int tick = 0; tick < 600 * ticks_per_second; ++tick) {
            world.tick();
            check_books(world);
        }
        CHECK(world.plants()->ledger().light > 0);
        CHECK(world.plants()->ledger().eaten > 0);
        // Bodies died into the litter, and hunters caught grazers.
        CHECK(world.plants()->ledger().returned > 0);
        CHECK(world.tally().caught > 0);
        // The hand's food is booked as fruit from outside.
        const auto arrived = world.plants()->ledger().imported;
        CHECK(world.scatter_food({0, 0}) > 0);
        CHECK(world.plants()->ledger().imported > arrived);
        world.tick();
        check_books(world);
        // So are the hand's hunters: their bodies and grains arrive from outside (#694).
        const auto bodies = world.plants()->ledger().body_imported;
        const auto grains = world.plants()->ledger().grains_arrived;
        CHECK(world.release_hunters({0, 0}, world.founders()[1]) > 0);
        CHECK(world.plants()->ledger().body_imported > bodies);
        CHECK(world.plants()->ledger().grains_arrived > grains);
        check_books(world);
        world.tick();
        check_books(world);
    }
}

TEST_CASE("the books of a settling open world of flow balance every tick for ten minutes") {
    std::uint64_t sleeps = 0, wakes = 0;
    for (const std::uint32_t seed : {1u, 2u, 3u}) {
        CAPTURE(seed);
        auto settings = flow_meadow();
        settings.habitat = evo::Habitat::open;
        settings.settling = true;
        settings.hunters = 4;
        evo::World world(settings, seed, wanderers(seed));
        check_books(world);
        for (int tick = 0; tick < 600 * ticks_per_second; ++tick) {
            world.tick();
            check_books(world);
        }
        const auto &ledger = world.plants()->ledger();
        CHECK(ledger.explored > 0);
        CHECK(ledger.grains_explored > 0);
        CHECK(ledger.weathered > 0);
        CHECK(ledger.returned > 0);
        CHECK(world.tally().caught > 0);
        CHECK(world.plants()->blocks().size() == world.open_terrain()->size());
        sleeps += world.plants()->sleeps();
        wakes += world.plants()->wakes();
    }
    // Squares fell asleep and woke again on the way, and the books held through both.
    CHECK(sleeps > 0);
    CHECK(wakes > 0);
}

TEST_CASE("an open world's squares sleep with no creature near, return their fruit, and wake as they stood") {
    auto settings = flow_meadow();
    settings.habitat = evo::Habitat::open;
    settings.founders = 0;
    settings.hunters = 0;
    settings.rescue_below = settings.hunter_rescue_below = 0;
    evo::World world(settings, 3, wanderers(3));
    REQUIRE(!world.food().empty());
    CHECK(world.scatter_food({0, 0}) > 0);
    const auto by_hand = world.food().size() - static_cast<std::size_t>(settings.food_at_start);
    world.tick();
    check_books(world);
    // Every square fell asleep at once, and only the hand's food still lies.
    const auto &plants = *world.plants();
    CHECK(plants.sleeps() == plants.blocks().size());
    CHECK(world.food().size() == by_hand);
    const auto ledger = plants.ledger();
    run(world, 30 * ticks_per_second);
    check_books(world);
    CHECK(plants.ledger().light == ledger.light);
    CHECK(plants.ledger().plants == ledger.plants);
    CHECK(plants.ledger().soil == ledger.soil);
}

TEST_CASE("a sleeping block keeps its state and wakes to grow on from it") {
    evo::FlowSettings flow;
    evo::Plants plants(flow, 32, ticks_per_second, 1, 0.25f, 9);
    plants.add_square({0, 0}, [](kinetra::Vec2) { return true; }, true);
    plants.add_square({0, 1}, [](kinetra::Vec2) { return true; }, false);
    CHECK(plants.ledger().explored > 0);
    CHECK(plants.ledger().grains_explored > 0);
    CHECK(plants.ledger().energy_error() == 0);
    CHECK(plants.ledger().grain_error() == 0);
    CHECK(plants.rest({{0, 0}}).size() == 1);
    CHECK(plants.blocks()[0].awake);
    CHECK_FALSE(plants.blocks()[1].awake);
    const auto asleep = plants.blocks()[1].plants.values()[0];
    grow(plants, 0, 30);
    CHECK(plants.blocks()[1].plants.values()[0] == asleep);
    CHECK(plants.blocks()[0].plants.values()[0] != asleep);
    CHECK(plants.rest({{0, 0}, {1, 0}}).empty());
    CHECK(plants.wakes() == 1);
    grow(plants, std::uint64_t{30} * ticks_per_second, 30);
    CHECK(plants.blocks()[1].plants.values()[0] != asleep);
}

TEST_CASE("returned fruit goes into its cell's plants up to their capacity, the rest into the litter") {
    evo::FlowSettings flow;
    flow.plants_at_start = flow.plant_capacity;
    evo::Plants plants(flow, 32, ticks_per_second, 1, 0.25f, 9);
    plants.add_square({0, 0}, [](kinetra::Vec2) { return true; }, true);
    const kinetra::Vec2 point{1, 1};
    plants.import_fruit(point);
    const auto before = plants.ledger();
    plants.return_fruit(point);
    const auto &after = plants.ledger();
    CHECK(after.plants == before.plants);
    CHECK(after.litter == before.litter + plants.fruit_quanta());
    CHECK(after.soil == before.soil + plants.fruit_grains());
    CHECK(after.energy_error() == 0);
    CHECK(after.grain_error() == 0);
    CHECK_THROWS_AS(plants.return_fruit({100, 100}), std::logic_error);
}

TEST_CASE("the books of a flow maze and rift balance, and the rift's fruit waits behind its gate") {
    for (const auto habitat : {evo::Habitat::maze, evo::Habitat::rift}) {
        CAPTURE(evo::habitat_name(habitat));
        auto settings = flow_meadow();
        settings.habitat = habitat;
        settings.hunters = 4;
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
    CHECK(hash.value() == 8832890574540451369u);
}

TEST_CASE("a settling open world of flow is deterministic and its fingerprint is recorded") {
    auto settings = flow_meadow();
    settings.habitat = evo::Habitat::open;
    settings.settling = true;
    settings.hunters = 4;
    const auto founders = wanderers(6);
    evo::World first(settings, 6, founders), second(settings, 6, founders);
    run(first, 120 * ticks_per_second);
    run(second, 120 * ticks_per_second);
    kinetra_lab::testing::Fingerprint hash;
    for (const auto &creature : first.creatures()) {
        hash.add(creature.position);
        hash.add(creature.energy);
        hash.add(std::uint64_t{creature.id});
        hash.add(static_cast<std::uint64_t>(creature.grains));
    }
    for (const auto piece : first.food())
        hash.add(piece);
    const auto &ledger = first.plants()->ledger();
    for (const auto value :
         {ledger.light, ledger.plants, ledger.fruit, ledger.litter, ledger.heat, ledger.eaten,
          ledger.explored, ledger.soil, ledger.lost_grains, ledger.weathered})
        hash.add(static_cast<std::uint64_t>(value));
    hash.add(first.plants()->sleeps());
    hash.add(static_cast<std::uint64_t>(first.plants()->blocks().size()));
    hash.add(static_cast<std::uint64_t>(first.camps().size()));
    hash.add(first.tally().births);
    CHECK(first.food().size() == second.food().size());
    CHECK(ledger.light == second.plants()->ledger().light);
    CHECK(hash.value() == 16203415060486592962u);
}

TEST_CASE("a death puts the body's energy and grains into the litter of its cell") {
    evo::FlowSettings flow;
    flow.plants_at_start = 0;
    auto plants = layer(flow, 4);
    const kinetra::Vec2 point{1.5f, -0.5f};
    const auto cell = *plants.blocks().front().litter.cell_of(point);
    const auto before = plants.ledger();
    // A founder arrives from outside the books with its energy and grains.
    plants.book_body(0, 2.5f, 2.5, true);
    plants.import_grains(9);
    plants.book_death(2.5f, 9, point);
    // A starved body returns its grains and no energy.
    plants.book_body(0, 0.25f, 0.25, true);
    plants.import_grains(3);
    plants.book_body(0.25f, -0.25f, 0, false);
    plants.book_death(-0.25f, 3, point);
    const auto &after = plants.ledger();
    CHECK(plants.blocks().front().litter.at(cell) == 5 * evo::quanta_per_unit / 2);
    CHECK(plants.blocks().front().litter_grains.at(cell) == 12);
    CHECK(after.returned - before.returned == 5 * evo::quanta_per_unit / 2);
    CHECK(after.body_grains == 0);
    CHECK(after.energy_error() == 0);
    CHECK(after.grain_error() == 0);
    CHECK(after.bodies == 0.0);
    CHECK(after.body_residual() == 0.0);
}

TEST_CASE("a meal's grains beyond what the body keeps drop as dung into the soil") {
    const evo::FlowSettings flow;
    auto plants = layer(flow, 2);
    const kinetra::Vec2 point{0.5f, 0.5f};
    const auto cell = *plants.blocks().front().soil.cell_of(point);
    const auto soil = plants.blocks().front().soil.at(cell);
    REQUIRE(plants.fruit_grains() == 4);
    plants.import_fruit(point);
    CHECK_THROWS_AS(plants.eat_fruit(point, 5), std::invalid_argument);
    plants.eat_fruit(point, 1);
    CHECK(plants.blocks().front().soil.at(cell) == soil + 3);
    CHECK(plants.ledger().body_grains == 1);
    CHECK(plants.ledger().fruit_grains == 0);
    CHECK(plants.ledger().grain_error() == 0);
    plants.drop_dung(point, 1);
    CHECK(plants.blocks().front().soil.at(cell) == soil + 4);
    CHECK(plants.ledger().grain_error() == 0);
    CHECK_THROWS_AS(plants.drop_dung(point, -1), std::invalid_argument);
    CHECK_THROWS_AS(plants.import_grains(-1), std::invalid_argument);
}

TEST_CASE("a cell with a death's litter grows more within a minute than its twin without") {
    evo::FlowSettings flow;
    // A poor soil, so that the grains the litter gives it are what grows.
    flow.soil_at_start = 1;
    flow.plants_at_start = 4;
    auto fed = layer(flow, 1), twin = layer(flow, 1);
    fed.book_body(0, 3, 3, true);
    fed.import_grains(12);
    fed.book_death(3, 12, {0, 0});
    grow(fed, 0, 60);
    grow(twin, 0, 60);
    CHECK(total(fed) > total(twin));
    CHECK(fed.blocks().front().soil.values()[0] + fed.blocks().front().plant_grains.values()[0] >
          twin.blocks().front().soil.values()[0] + twin.blocks().front().plant_grains.values()[0]);
}

TEST_CASE("food at the start is borne on a cell where a point fits, past cells where none does") {
    const evo::FlowSettings flow;
    auto plants = layer(flow, 2);
    // Only the cell of positive x and y has room for a piece.
    const auto fits = [](kinetra::Vec2 point) { return point.x > 0 && point.y > 0; };
    const auto point = plants.bear_anywhere(fits);
    REQUIRE(point);
    CHECK(fits(*point));
    // That cell now holds its one piece, so no cell can bear another.
    CHECK_FALSE(plants.bear_anywhere(fits));
}

TEST_CASE("founders bring grains, and a birth waits for the grains of its child") {
    auto settings = flow_meadow();
    // A piece of fruit carries one grain, so grains, not energy, limit a second birth.
    settings.flow.grains_per_unit = 1;
    settings.flow.body_grains = settings.flow.birth_grains = 8;
    evo::World world(settings, 2, wanderers(2));
    const auto &ledger = world.plants()->ledger();
    CHECK(ledger.grains_arrived > 0);
    CHECK(ledger.body_grains == ledger.grains_arrived);
    bool waited = false;
    for (int tick = 0; tick < 120 * ticks_per_second; ++tick) {
        world.tick();
        for (const auto &creature : world.creatures()) {
            const float mass = evo::scale_of(creature.body).mass;
            if (creature.energy >= settings.breed_energy * mass) {
                // Below the population limit, only a lack of grains keeps it from breeding.
                CHECK(creature.grains < static_cast<std::int32_t>(settings.flow.birth_grains * mass));
                waited = true;
            }
        }
    }
    CHECK(waited);
    CHECK(world.tally().births > 0);
    check_books(world);
}

TEST_CASE("a caught grazer passes its share to the hunter and the rest to the litter") {
    auto settings = evo::testing::bare(1, 1);
    settings.ecology = evo::Ecology::flow;
    // A small box, in which the hunter, steering to what it smells, soon catches the standing grazer.
    settings.rock_radius_min = settings.rock_radius_max = 0.1f;
    settings.half_extents = {2.5f, 2.5f};
    const std::vector<evo::Founder> founders{{evo::testing::steady(0, 0), 0},
                                             {evo::testing::chaser(), 0, evo::Role::hunter}};
    evo::World world(settings, 1, founders);
    REQUIRE(world.creatures().size() == 2);
    const auto &ledger = world.plants()->ledger();
    CHECK(ledger.grains_arrived == 16);
    float prey = 0;
    for (int tick = 0; tick < 60 * ticks_per_second && world.tally().caught == 0; ++tick) {
        prey = world.creatures()[0].energy;
        world.tick();
        check_books(world);
    }
    REQUIRE(world.tally().caught == 1);
    REQUIRE(world.creatures().size() == 1);
    const auto &hunter = world.creatures()[0];
    CHECK(hunter.role == evo::Role::hunter);
    // A quarter of the grazer's eight grains; the other six lie in the litter.
    CHECK(hunter.grains == 8 + 2);
    CHECK(ledger.body_grains == 10);
    CHECK(ledger.returned > 0);
    // A quarter of its energy fed the hunter; three quarters went to the litter.
    const double returned = static_cast<double>(ledger.returned) / static_cast<double>(evo::quanta_per_unit);
    CHECK(returned == doctest::Approx(0.75 * static_cast<double>(prey)).epsilon(0.01));
}

TEST_CASE("a world of pieces holds no grains in its bodies") {
    evo::WorldSettings settings;
    settings.hunters = 4;
    evo::World world(settings, 3, wanderers(3));
    run(world, 30 * ticks_per_second);
    REQUIRE(world.tally().births > 0);
    for (const auto &creature : world.creatures())
        CHECK(creature.grains == 0);
}

TEST_CASE("sowing puts its quanta into the plants of the field's cells of ground") {
    evo::FlowSettings flow;
    auto plants = layer(flow, 8);
    const auto before = plants.ledger();
    const auto quanta = evo::quanta_per_unit / 2 + 3;
    CHECK(plants.sow_field({0, 0}, 2, quanta) == quanta);
    const auto &after = plants.ledger();
    CHECK(after.sown == before.sown + quanta);
    CHECK(after.plants == before.plants + quanta);
    CHECK(total(plants) == after.plants);
    CHECK(after.energy_error() == 0);
    // Only the cells whose centers lie in the field gained.
    const auto &cells = plants.blocks().front().plants;
    const auto start = cells.at({0, 0});
    for (std::size_t index = 0; index < cells.size(); ++index) {
        const auto center = cells.center(cells.cell(index));
        CHECK((cells.values()[index] > start) == (kinetra::distance(center, {0, 0}) <= 2));
    }
    CHECK_THROWS_AS(plants.sow_field({0, 0}, 2, -1), std::invalid_argument);
    // A field on rock sows nothing.
    const float half = flow.cell_size * 2;
    evo::Plants rock(flow, {{-half, -half}, {half, half}}, ticks_per_second, 1, 0.25f, 7,
                     [](kinetra::Vec2) { return false; });
    CHECK(rock.sow_field({0, 0}, 2, quanta) == 0);
    CHECK(rock.ledger().sown == 0);
}

TEST_CASE("a sown field's cells grow twice as fast, and with an engine four times") {
    evo::FlowSettings flow;
    flow.plants_at_start = 1;
    flow.weathering = 0;
    const auto grown = [&](std::uint8_t bits) {
        auto plants = layer(flow, 1);
        plants.set_marks({{{0, 0}, 1, bits}});
        // One second at noon, a quarter of the day in.
        grow(plants, std::uint64_t{60} * ticks_per_second, 1);
        return static_cast<double>(plants.ledger().light);
    };
    const double wild = grown(0);
    REQUIRE(wild > 0);
    CHECK(grown(evo::PlantMark::field) == wild);
    CHECK(grown(evo::PlantMark::field | evo::PlantMark::sown) / wild == doctest::Approx(2).epsilon(0.001));
    CHECK(grown(evo::PlantMark::field | evo::PlantMark::sown | evo::PlantMark::engine) / wild ==
          doctest::Approx(4).epsilon(0.001));
}

TEST_CASE("a drought scales the wild plants' growth and leaves a sown field's as it was (#694)") {
    evo::FlowSettings flow;
    flow.plants_at_start = 1;
    flow.weathering = 0;
    const auto grown = [&](std::uint8_t bits, double factor) {
        auto plants = layer(flow, 1);
        plants.set_marks({{{0, 0}, 1, bits}});
        plants.set_wild_growth(factor);
        // One second at noon, a quarter of the day in.
        grow(plants, std::uint64_t{60} * ticks_per_second, 1);
        return static_cast<double>(plants.ledger().light);
    };
    const double wild = grown(0, 1);
    REQUIRE(wild > 0);
    CHECK(grown(0, 0.5) / wild == doctest::Approx(0.5).epsilon(0.001));
    CHECK(grown(evo::PlantMark::field, 0.5) / wild == doctest::Approx(0.5).epsilon(0.001));
    const auto sown = evo::PlantMark::field | evo::PlantMark::sown;
    CHECK(grown(sown, 0.5) == grown(sown, 1));
    auto plants = layer(flow, 1);
    CHECK_THROWS_AS(plants.set_wild_growth(-0.1), std::invalid_argument);
    CHECK_THROWS_AS(plants.set_wild_growth(1.1), std::invalid_argument);
}

TEST_CASE("a drought in a flow meadow slows the plants' growth for its minute, and the books balance") {
    const auto settings = flow_meadow();
    evo::World dry(settings, 2, wanderers(2)), wet(settings, 2, wanderers(2));
    REQUIRE(dry.start_drought());
    const auto grown = [](evo::World &world, int seconds) {
        const auto before = world.plants()->ledger().light;
        for (int tick = 0; tick < seconds * ticks_per_second; ++tick) {
            world.tick();
            check_books(world);
        }
        return static_cast<double>(world.plants()->ledger().light - before);
    };
    // In the first second every cell grows once from the same plants: half as much.
    const double wet_first = grown(wet, 1), dry_first = grown(dry, 1);
    REQUIRE(wet_first > 0);
    CHECK(dry_first / wet_first == doctest::Approx(0.5).epsilon(0.02));
    // Over the minute thinner plants are less crowded and make up part of it (logistic growth).
    const double wet_rest = grown(wet, 59), dry_rest = grown(dry, 59);
    CHECK(dry_rest / wet_rest < 0.9);
    CHECK(dry.drought_ticks() == 0);
    // After it the plants grow at their full rate again, and more while they fill up.
    const double wet_after = grown(wet, 60), dry_after = grown(dry, 60);
    CHECK(dry_after / wet_after > 0.95);
}

TEST_CASE("smoke stops fruit except on a field, and takes soil grains to the lost") {
    evo::FlowSettings flow;
    flow.fruit_rate = 1;
    flow.weathering = 0;
    const auto anywhere = [](kinetra::Vec2) { return true; };
    const auto borne = [&](std::uint8_t bits) {
        auto plants = layer(flow, 2);
        plants.set_marks({{{0, 0}, 4, bits}});
        std::size_t fruit = 0;
        for (std::uint64_t tick = 0; tick < std::uint64_t{20} * ticks_per_second; ++tick)
            fruit += plants.update(tick, anywhere).size();
        CHECK(plants.ledger().grain_error() == 0);
        CHECK(plants.ledger().energy_error() == 0);
        return std::pair{fruit, plants.ledger().lost_grains};
    };
    const auto [smoked, lost] = borne(evo::PlantMark::smoke);
    CHECK(smoked == 0);
    CHECK(lost == 4 * 20 * flow.smoke_loss);
    CHECK(borne(evo::PlantMark::smoke | evo::PlantMark::field).first > 0);
    CHECK(borne(0).first > 0);
    CHECK(borne(0).second == 0);
    // Clearing the marks lifts the smoke.
    auto plants = layer(flow, 2);
    plants.set_marks({{{0, 0}, 4, evo::PlantMark::smoke}});
    plants.set_marks({});
    for (const auto marks : plants.blocks().front().marks.values())
        CHECK(marks == 0);
}

TEST_CASE("bare soil erodes to the lost, covered soil does not, and rock weathers into every cell") {
    evo::FlowSettings flow;
    flow.weathering = 0;
    flow.plants_at_start = 0;
    auto bare = layer(flow, 2);
    grow(bare, 0, 10);
    CHECK(bare.ledger().lost_grains > 0);
    CHECK(bare.ledger().grain_error() == 0);
    flow.plants_at_start = 14;
    auto covered = layer(flow, 2);
    grow(covered, 0, 10);
    CHECK(covered.ledger().lost_grains == 0);

    flow.weathering = 0.25f;
    auto weathered = layer(flow, 2);
    grow(weathered, 0, 100);
    CHECK(weathered.ledger().weathered == 4 * 25);
    CHECK(weathered.ledger().grain_error() == 0);
}

namespace {
/// The settling open world of flow with hunters that the books' test runs.
evo::WorldSettings flow_open() {
    auto settings = flow_meadow();
    settings.habitat = evo::Habitat::open;
    settings.settling = true;
    settings.hunters = 4;
    return settings;
}

/// `text` with the first line that starts with `key` and a space replaced by `edit` of it.
template <class Edit> std::string with_line(const std::string &text, const std::string &key, Edit edit) {
    std::istringstream in(text);
    std::string out, line;
    bool done = false;
    while (std::getline(in, line)) {
        if (!done && line.starts_with(key + " ")) {
            line = edit(line);
            done = true;
        }
        out += line + "\n";
    }
    REQUIRE(done);
    return out;
}

/// The words of `line`, and the line they make.
std::vector<std::string> words_of(const std::string &line) {
    std::istringstream in(line);
    std::vector<std::string> words;
    for (std::string word; in >> word;)
        words.push_back(word);
    return words;
}
std::string line_of(const std::vector<std::string> &words) {
    std::string line;
    for (const auto &word : words)
        line += (line.empty() ? "" : " ") + word;
    return line;
}

/// The message with which restoring `text` under `rules` is refused, or empty.
std::string refusal(const std::string &text, const evo::WorldSettings &rules) {
    std::istringstream in(text);
    try {
        (void)evo::World::restored(in, rules);
    } catch (const std::runtime_error &error) {
        return error.what();
    }
    return {};
}
} // namespace

TEST_CASE("a flow meadow stored mid-life goes on tick for tick as it would have, and stores the same bytes") {
    auto settings = flow_meadow();
    settings.hunters = 4;
    evo::World world(settings, 4, wanderers(4));
    // Past second 100, when the first grain weathers from the rock.
    run(world, 130 * ticks_per_second);
    REQUIRE(world.plants()->ledger().weathered > 0);
    REQUIRE(world.plants()->ledger().returned > 0);
    const auto text = stored(world);
    CHECK(text.starts_with("evo-world 8\n"));
    std::istringstream in(text);
    const auto restored = evo::World::restored(in, settings);
    CHECK(restored.settings().ecology == evo::Ecology::flow);
    CHECK(restored.plants()->star().light == world.plants()->star().light);
    check_books(restored);
    evo::testing::restore_and_compare(world, settings, 60, [](bool same) { REQUIRE(same); });
    check_books(world);
}

TEST_CASE("a flow world the hand gave stone is stored as version 9 and goes on as it would have (#694)") {
    const auto settings = flow_open();
    evo::World world(settings, 1, wanderers(1));
    for (int tick = 0; tick < 300 * ticks_per_second && world.camps().empty(); ++tick)
        world.tick();
    REQUIRE_FALSE(world.camps().empty());
    REQUIRE(world.give_stone(world.camps().front().center));
    const auto text = stored(world);
    CHECK(text.starts_with("evo-world 9\n"));
    CHECK(text.find("\nkinds glide flow\n") != std::string::npos);
    CHECK(text.find("\nhand stones 4\n") != std::string::npos);
    std::istringstream in(text);
    const auto restored = evo::World::restored(in, settings);
    CHECK(restored.settings().ecology == evo::Ecology::flow);
    CHECK(restored.tally().hand_stones == 4);
    check_books(restored);
    evo::testing::restore_and_compare(world, settings, 30, [](bool same) { REQUIRE(same); });
    check_books(world);
}

TEST_CASE("a settling open world of flow stored mid-life with sleeping squares goes on as it would have") {
    const auto settings = flow_open();
    evo::World world(settings, 1, wanderers(1));
    run(world, 130 * ticks_per_second);
    const auto &blocks = world.plants()->blocks();
    REQUIRE(std::ranges::any_of(blocks, [](const evo::PlantBlock &block) { return !block.awake; }));
    REQUIRE(std::ranges::any_of(blocks, [](const evo::PlantBlock &block) { return block.awake; }));
    REQUIRE(world.plants()->sleeps() > 0);
    evo::testing::restore_and_compare(world, settings, 60, [](bool same) { REQUIRE(same); });
    check_books(world);
}

TEST_CASE("a stored flow world is refused with the reason when it is damaged") {
    const auto rules = flow_meadow();
    evo::World world(rules, 5, wanderers(5));
    run(world, 20 * ticks_per_second);
    const auto text = stored(world);
    REQUIRE(refusal(text, rules).empty());
    const auto refused = [&](const std::string &damaged, const std::string &reason) {
        const auto why = refusal(damaged, rules);
        CAPTURE(why);
        CHECK(why.find(reason) != std::string::npos);
    };
    const auto changed = [](std::size_t at, std::int64_t by) {
        return [at, by](const std::string &line) {
            auto words = words_of(line);
            words.at(at) = std::to_string(std::stoll(words.at(at)) + by);
            return line_of(words);
        };
    };
    SUBCASE("a version this program does not know") {
        refused(with_line(text, "evo-world", [](const std::string &) { return std::string("evo-world 10"); }),
                "reads versions 2 to 9");
    }
    SUBCASE("kinds that are not a movement and flow") {
        refused(
            with_line(text, "kinds", [](const std::string &) { return std::string("kinds glide pieces"); }),
            "is not a movement and the ecology flow");
    }
    SUBCASE("a ledger that does not balance") {
        // The light the plants took is the second number of the ledger.
        refused(with_line(text, "ledger", changed(2, 1)), "does not balance");
    }
    SUBCASE("cells that do not hold what the ledger says") {
        refused(with_line(text, "pl", changed(1, 1)), "do not hold what its ledger says");
    }
    SUBCASE("a grid of too few cells") {
        refused(with_line(text, "fr",
                          [](const std::string &line) {
                              auto words = words_of(line);
                              words.pop_back();
                              return line_of(words);
                          }),
                "fewer cells than its block");
    }
    SUBCASE("a grid of too many cells") {
        refused(with_line(text, "gr", [](const std::string &line) { return line + " 1"; }),
                "more cells than its block");
    }
    SUBCASE("a negative amount in a cell") {
        refused(with_line(text, "so",
                          [](const std::string &line) {
                              auto words = words_of(line);
                              words.at(1) = "-1";
                              return line_of(words);
                          }),
                "is not a cell's amount");
    }
    SUBCASE("a cell that is neither ground nor rock") {
        refused(with_line(text, "gr",
                          [](const std::string &line) {
                              auto words = words_of(line);
                              const auto star = words.at(1).find('*');
                              words.at(1) = "2" + (star == std::string::npos ? "" : words.at(1).substr(star));
                              return line_of(words);
                          }),
                "neither ground nor rock");
    }
    SUBCASE("a missing plants' stream") {
        const auto last = text.rfind("stream ");
        const auto end = text.find('\n', last);
        refused(text.substr(0, last) + text.substr(end + 1), "random stream is missing");
    }
}

TEST_CASE("an open world of flow is refused when its blocks are not its revealed squares") {
    const auto rules = flow_open();
    evo::World world(rules, 2, wanderers(2));
    run(world, 5 * ticks_per_second);
    const auto text = stored(world);
    REQUIRE(refusal(text, rules).empty());
    const auto moved = with_line(text, "b", [](const std::string &line) {
        auto words = words_of(line);
        words.at(2) = "999999";
        return line_of(words);
    });
    CHECK(refusal(moved, rules).find("not revealed") != std::string::npos);
    const auto fewer = with_line(text, "plants", [](const std::string &line) {
        auto words = words_of(line);
        words.at(1) = std::to_string(std::stoul(words.at(1)) - 1);
        return line_of(words);
    });
    CHECK_FALSE(refusal(fewer, rules).empty());
}

TEST_CASE("a world of pieces is stored as before, without kinds, grains or plants") {
    evo::World world({}, 4, wanderers(4));
    run(world, 10 * ticks_per_second);
    const auto text = stored(world);
    CHECK(text.starts_with("evo-world 2\n"));
    CHECK(text.find("\nkinds ") == std::string::npos);
    CHECK(text.find("\nplants ") == std::string::npos);
    std::istringstream in(text);
    CHECK(evo::World::restored(in, flow_meadow()).settings().ecology == evo::Ecology::pieces);
}

TEST_CASE("the flows between two ledgers are what moved, and the efficiency of each level") {
    evo::Ledger before, after;
    const auto units = [](double amount) { return static_cast<std::int64_t>(amount * evo::quanta_per_unit); };
    before.light = units(10);
    after.light = units(110);
    after.heat = units(7);
    after.respired = units(5);
    after.died = units(3);
    after.intake = {2, 0.25};
    after.level_heat = {1.5, 0.125};
    after.level_returned = {units(0.5), units(0.25)};
    after.sown = units(1);
    after.weathered = 4;
    after.lost_grains = 2;
    const auto flows = evo::flows_between(before, after);
    CHECK(flows.light == 100);
    CHECK(flows.respired == 5);
    CHECK(flows.decayed == 2);
    CHECK(flows.died == 3);
    CHECK(flows.intake[0] == 2);
    CHECK(flows.intake[1] == 0.25);
    CHECK(flows.heat[1] == 0.125);
    CHECK(flows.returned[0] == 0.5);
    CHECK(flows.sown == 1);
    CHECK(flows.weathered == 4);
    CHECK(flows.lost == 2);
    CHECK(flows.grazer_efficiency() == 0.02);
    CHECK(flows.hunter_efficiency() == 0.125);
    const auto none = evo::flows_between(after, after);
    CHECK_FALSE(none.grazer_efficiency());
    CHECK_FALSE(none.hunter_efficiency());
}

TEST_CASE("the ledger's levels add up to its totals in a flow meadow with hunters") {
    auto settings = flow_meadow();
    settings.hunters = 4;
    evo::World world(settings, 2, wanderers(2));
    run(world, 300 * ticks_per_second);
    const auto &ledger = world.plants()->ledger();
    REQUIRE(world.tally().caught > 0);
    const double unit = static_cast<double>(evo::quanta_per_unit);
    // Grazers took in the fruit they ate; hunters what they caught.
    CHECK(ledger.intake[0] == doctest::Approx(static_cast<double>(ledger.eaten) / unit).epsilon(1e-12));
    CHECK(ledger.intake[1] > 0);
    CHECK(ledger.level_returned[0] + ledger.level_returned[1] == ledger.returned);
    CHECK(ledger.level_heat[0] + ledger.level_heat[1] == doctest::Approx(ledger.body_heat).epsilon(1e-12));
    CHECK(ledger.respired > 0);
    CHECK(ledger.respired < ledger.heat);
    CHECK(ledger.died > 0);
}
