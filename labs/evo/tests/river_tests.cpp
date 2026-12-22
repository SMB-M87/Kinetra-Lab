#include "evo/configuration.h"
#include "evo/genes.h"
#include "evo/graduates.h"
#include "evo/ladder.h"
#include "evo/observatory.h"
#include "evo/river.h"
#include "evo/saves.h"
#include "evo/world.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

evo::World river_world(std::uint32_t seed, bool across = true) {
    auto settings = evo::river_settings();
    settings.across = across;
    return {settings, seed, evo::graduate_founders(evo::stored_schools())};
}

void run(evo::World &world, double seconds) {
    while (world.seconds() < seconds)
        world.tick();
}

std::string stored(const evo::World &world) {
    std::ostringstream out;
    world.store(out);
    return out.str();
}

bool inside(kinetra::Aabb box, kinetra::Vec2 point) {
    return point.x > box.min.x && point.x < box.max.x && point.y > box.min.y && point.y < box.max.y;
}

}

TEST_CASE("the river is three walls with a narrow and a wide ford between them") {
    const auto settings = evo::river_settings();
    const auto river = evo::river_of(settings);
    const auto walls = river.walls();
    CHECK(walls[0].max.y == doctest::Approx(river.ford_low[1]));
    CHECK(walls[1].min.y == doctest::Approx(river.ford_high[1]));
    CHECK(walls[1].max.y == doctest::Approx(river.ford_low[0]));
    CHECK(walls[2].min.y == doctest::Approx(river.ford_high[0]));
    CHECK(river.ford_center(evo::Ford::narrow).y > 0);
    CHECK(river.stone_ground.center().y == doctest::Approx(river.ford_center(evo::Ford::narrow).y));
    const float narrow = river.ford_high[0] - river.ford_low[0];
    const float wide = river.ford_high[1] - river.ford_low[1];
    CHECK(narrow == doctest::Approx(4 * settings.creature_radius));
    CHECK(wide == doctest::Approx(10 * settings.creature_radius));
    CHECK(river.far_x - river.near_x == doctest::Approx(3));
    CHECK(river.across(river.stone_ground.min));
    CHECK(river.stone_ground.max.x < settings.half_extents.x);
    CHECK(river.ford_at(river.ford_center(evo::Ford::narrow)) == evo::Ford::narrow);
    CHECK(river.ford_at(river.ford_center(evo::Ford::wide)) == evo::Ford::wide);
    CHECK_FALSE(river.ford_at(walls[1].center()).has_value());
    CHECK_FALSE(river.ford_at(river.near_bank().center()).has_value());
}

TEST_CASE("the shortest walk across goes through a ford and never beats the straight line") {
    const auto river = evo::river_of(evo::river_settings());
    const kinetra::Vec2 camp{-10, 0}, stone = river.stone_ground.center();
    const float shortest = river.shortest(camp, stone);
    CHECK(shortest >= kinetra::distance(camp, stone));
    CHECK(shortest <=
          kinetra::polyline_length(std::array{camp, river.ford_center(evo::Ford::narrow), stone}));
    CHECK(river.shortest(camp, {-5, 3}) == doctest::Approx(kinetra::distance(camp, {-5, 3})));
}

TEST_CASE("a river world names its habitat, has the river as its one obstacle and the ACROSS rung") {
    CHECK(evo::habitat_named("river") == evo::Habitat::river);
    CHECK(evo::habitat_name(evo::Habitat::river) == "river");
    const auto world = river_world(1);
    REQUIRE(world.river() != nullptr);
    CHECK(world.walls().size() == 3);
    CHECK(world.rocks().empty());
    CHECK(evo::configuration_of(world.settings()) == evo::Configuration::river);
    CHECK(evo::configuration_label(evo::Configuration::river) == "RIVER");
    CHECK(evo::rungs_of(evo::Habitat::river).back() == evo::Rung::across);
    CHECK(std::ranges::find(evo::rungs_of(evo::Habitat::meadow), evo::Rung::across) ==
          evo::rungs_of(evo::Habitat::meadow).end());
    CHECK(evo::World(evo::one_line_settings(), 1, evo::graduate_founders(evo::stored_schools())).river() ==
          nullptr);
}

TEST_CASE("a river world starts with the hearth's stones near the founder and grows stone only across") {
    for (const std::uint32_t seed : {1u, 2u}) {
        auto world = river_world(seed);
        const auto &river = *world.river();
        const auto stones = std::ranges::count_if(world.materials(), [&](const evo::Loose &piece) {
            return piece.kind == evo::Material::stone && !river.across(piece.position);
        });
        CHECK(stones == world.settings().hearth_stones);
        run(world, 60);
        for (const auto &piece : world.materials()) {
            if (piece.kind == evo::Material::wood)
                CHECK(piece.position.x < river.near_x);
        }
        const auto grown = std::ranges::count_if(world.materials(), [&](const evo::Loose &piece) {
            return piece.kind == evo::Material::stone && inside(river.stone_ground, piece.position);
        });
        CHECK(grown > 0);
    }
}

TEST_CASE("no creature stands in the river outside its fords") {
    auto world = river_world(3);
    const auto walls = world.river()->walls();
    while (world.seconds() < 120) {
        world.tick();
        for (const auto &creature : world.creatures())
            for (const auto &wall : walls)
                CHECK_FALSE(inside(wall, creature.position));
    }
}

TEST_CASE("a line brings stone across, its camp keeps a ford, and its grazers learn ACROSS at the fire") {
    auto world = river_world(1);
    run(world, 300);
    REQUIRE_FALSE(world.trips().empty());
    CHECK(std::ranges::any_of(world.chronicle(),
                              [](const evo::Event &event) { return event.kind == evo::EventKind::crossed; }));
    CHECK(std::ranges::any_of(world.camps(), [](const evo::Camp &camp) {
        return camp.ford.has_value() && (camp.shows & evo::across_know_how) != 0;
    }));
    CHECK(std::ranges::any_of(world.creatures(), [](const evo::Creature &creature) {
        return (creature.know_how & evo::across_know_how) != 0;
    }));
    CHECK(world.tally().crossings > 0);
    for (const auto &trip : world.trips()) {
        CHECK(trip.end_tick > trip.start_tick);
        CHECK(trip.shortest <= trip.walked * 1.0001f);
        CHECK(trip.path.size() <= evo::trip_path_limit);
    }
}

TEST_CASE("without ACROSS a line still crosses, but no grazer learns the ford") {
    auto world = river_world(1, false);
    run(world, 300);
    CHECK(world.tally().crossings > 0);
    CHECK(std::ranges::none_of(world.creatures(), [](const evo::Creature &creature) {
        return (creature.know_how & evo::across_know_how) != 0;
    }));
    CHECK(std::ranges::none_of(world.trips(), [](const evo::Trip &trip) { return trip.knew; }));
}

TEST_CASE("the ladder reaches ACROSS on the river map from the crossed event") {
    auto world = river_world(1);
    evo::Ladder ladder;
    while (world.seconds() < 300) {
        world.tick();
        ladder.observe(world);
    }
    CHECK(ladder.rungs().size() == evo::rung_count - 2);
    REQUIRE(ladder.reached(evo::Rung::across).has_value());
    const auto crossed = std::ranges::find_if(
        world.chronicle(), [](const evo::Event &event) { return event.kind == evo::EventKind::crossed; });
    CHECK(ladder.reached(evo::Rung::across)->tick == crossed->tick);
}

TEST_CASE("a stored river world keeps its river and its camps' fords") {
    auto world = river_world(1);
    run(world, 300);
    std::ostringstream out;
    world.store(out);
    std::istringstream in(out.str());
    const auto again = evo::World::restored(in, world.settings());
    REQUIRE(again.river() != nullptr);
    REQUIRE(again.camps().size() == world.camps().size());
    for (std::size_t index = 0; index < world.camps().size(); ++index) {
        CHECK(again.camps()[index].ford == world.camps()[index].ford);
        CHECK(again.camps()[index].ford_ticks == world.camps()[index].ford_ticks);
    }
    CHECK(again.fingerprint() == world.fingerprint());
}

TEST_CASE("a river world stored mid-life goes on tick for tick") {
    auto world = river_world(1);
    run(world, 300);
    std::istringstream in(stored(world));
    auto again = evo::World::restored(in, world.settings());
    run(world, 420);
    run(again, 420);
    CHECK(again.fingerprint() == world.fingerprint());
    CHECK(stored(again) == stored(world));
}

TEST_CASE("a river world stored while a grazer brings stone back across goes on tick for tick") {
    const auto stone = static_cast<std::size_t>(evo::Material::stone);
    auto world = river_world(1);
    const auto across_with_stone = [&] {
        return std::ranges::any_of(world.creatures(), [&](const evo::Creature &creature) {
            return creature.role == evo::Role::grazer && world.river()->across(creature.position) &&
                   creature.carried[stone] > 0;
        });
    };
    while (world.seconds() < 600 && !across_with_stone())
        world.tick();
    REQUIRE(across_with_stone());
    std::istringstream in(stored(world));
    auto again = evo::World::restored(in, world.settings());
    const double until = world.seconds() + 60;
    run(world, until);
    run(again, until);
    CHECK(again.fingerprint() == world.fingerprint());
    CHECK(stored(again) == stored(world));
}

TEST_CASE("the same seed walks the same trips across the river") {
    auto first = river_world(2);
    auto second = river_world(2);
    run(first, 300);
    run(second, 300);
    REQUIRE_FALSE(first.trips().empty());
    REQUIRE(first.trips().size() == second.trips().size());
    for (std::size_t index = 0; index < first.trips().size(); ++index) {
        const auto &one = first.trips()[index];
        const auto &other = second.trips()[index];
        CHECK(one.id == other.id);
        CHECK(one.start_tick == other.start_tick);
        CHECK(one.end_tick == other.end_tick);
        CHECK(one.walked == other.walked);
        CHECK(one.ford == other.ford);
        CHECK(one.path.size() == other.path.size());
    }
}

TEST_CASE("a trip that keeps its path walks from the near bank to the stone it picked up across") {
    for (const std::uint32_t seed : {1u, 2u, 3u, 4u}) {
        auto world = river_world(seed);
        run(world, 600);
        const auto &river = *world.river();
        for (const auto &trip : world.trips()) {
            if (trip.path.empty())
                continue;
            CAPTURE(seed);
            CAPTURE(trip.generation);
            CHECK(trip.path.size() >= 2);
            CHECK(trip.path.size() <= evo::trip_path_limit);
            CHECK_FALSE(river.across(trip.path.front()));
            CHECK(river.across(trip.path.back()));
        }
    }
}

TEST_CASE("every camp of a river world lies on the near bank") {
    std::size_t camps = 0;
    for (const std::uint32_t seed : {1u, 2u, 3u, 4u}) {
        auto world = river_world(seed);
        run(world, 600);
        CAPTURE(seed);
        camps += world.camps().size();
        for (const auto &camp : world.camps())
            CHECK_FALSE(world.river()->across(camp.center));
    }
    CHECK(camps > 0);
}

TEST_CASE("a meadow too small for two fords and a far bank refuses the river") {
    auto settings = evo::river_settings();
    settings.half_extents = {12, 6};
    CHECK_THROWS_AS(evo::river_of(settings), std::invalid_argument);
    settings.half_extents = {32, 20};
    CHECK_NOTHROW(evo::river_of(settings));
}

TEST_CASE("a straight line through the wide ford is the shortest walk, and a walk is as long both ways") {
    const auto river = evo::river_of(evo::river_settings());
    const auto wide = river.ford_center(evo::Ford::wide);
    const kinetra::Vec2 near{river.near_x - 6, wide.y}, far{river.far_x + 6, wide.y};
    CHECK(river.shortest(near, far) == doctest::Approx(kinetra::distance(near, far)).epsilon(1e-3));
    const kinetra::Vec2 below{river.near_x - 6, 0}, beyond{river.far_x + 6, 0};
    CHECK(river.shortest(below, beyond) > kinetra::distance(below, beyond) + 1);
    const std::vector<std::pair<kinetra::Vec2, kinetra::Vec2>> pairs{
        {near, river.stone_ground.center()}, {below, far}, {{-20, 15}, {25, -18}}};
    for (const auto &[from, to] : pairs)
        CHECK(river.shortest(from, to) == doctest::Approx(river.shortest(to, from)));
}

TEST_CASE("an observatory of a river world writes one line per trip with what ford.py reads") {
    const auto directory = std::filesystem::temp_directory_path() / "kinetra_evo_river_trips";
    std::filesystem::remove_all(directory);
    auto world = river_world(1);
    constexpr std::array<std::string_view, 1> tribes{"river"};
    {
        evo::saves::ObservationFolder folder(directory);
        evo::Observatory observatory(folder, world, tribes);
        while (world.seconds() < 300) {
            world.tick();
            observatory.observe(world);
        }
        observatory.close(world);
    }
    REQUIRE_FALSE(world.trips().empty());
    std::ifstream file(directory / "trips.jsonl", std::ios::binary);
    REQUIRE(file);
    std::vector<std::string> lines;
    for (std::string line; std::getline(file, line);)
        lines.push_back(line);
    file.close();
    REQUIRE(lines.size() == world.trips().size());
    for (std::size_t index = 0; index < lines.size(); ++index) {
        const auto &line = lines[index];
        for (const std::string_view key :
             {"\"generation\":", "\"start_tick\":", "\"end_tick\":", "\"walked\":", "\"shortest\":"})
            CHECK(line.find(key) != std::string::npos);
        const bool narrow = world.trips()[index].ford == evo::Ford::narrow;
        CHECK(line.find(narrow ? "\"ford\":\"narrow\"" : "\"ford\":\"wide\"") != std::string::npos);
        CHECK(line.find("\"knew\":") != std::string::npos);
        CHECK(line.find("\"turns\":") != std::string::npos);
        for (const std::string_view key :
             {"\"set_out_tick\":", "\"set_out_walked\":", "\"set_out_shortest\":"})
            CHECK((line.find(key) != std::string::npos) == world.trips()[index].set_out.has_value());
        CHECK((line.find("\"path\":") != std::string::npos) == !world.trips()[index].path.empty());
    }
    std::filesystem::remove_all(directory);
}

namespace {

evo::Creature at_share_of_breeding(evo::Creature creature, float share) {
    creature.energy = evo::river_settings().breed_energy * evo::scale_of(creature.body).mass * share;
    creature.temperament.diligence = 1;
    return creature;
}

bool empty_handed(const evo::Creature &creature) {
    return std::ranges::all_of(creature.carried, [](auto count) { return count == 0; });
}

bool at_a_ford_end(const evo::River &river, std::optional<kinetra::Vec2> target) {
    return target && std::ranges::any_of(std::array{evo::Ford::narrow, evo::Ford::wide}, [&](evo::Ford ford) {
               return *target == river.ford_beyond(ford, false) || *target == river.ford_beyond(ford, true);
           });
}

}

TEST_CASE("a hungry grazer bringing stone back across still takes its ford home") {
    auto world = river_world(1);
    const auto &river = *world.river();
    std::optional<evo::Creature> bearer;
    while (world.seconds() < 600 && !bearer) {
        world.tick();
        for (const auto &creature : world.creatures())
            if (creature.role == evo::Role::grazer && river.across(creature.position) &&
                !empty_handed(creature) &&
                at_a_ford_end(river, world.attractor_of(at_share_of_breeding(creature, 1))))
                bearer = creature;
    }
    REQUIRE(bearer.has_value());
    CHECK(at_a_ford_end(river, world.attractor_of(at_share_of_breeding(*bearer, 0.1f))));
    CHECK(world.attractor_of(at_share_of_breeding(*bearer, 0.1f)) ==
          world.attractor_of(at_share_of_breeding(*bearer, 1)));
}

TEST_CASE("an empty-handed grazer who knows ACROSS seeks the stone ground on the far bank only when fed") {
    auto world = river_world(1);
    const auto &river = *world.river();
    const auto stone_ground = river.stone_ground.center();
    std::optional<evo::Creature> seeker;
    while (world.seconds() < 600 && !seeker) {
        world.tick();
        for (const auto &creature : world.creatures())
            if (creature.role == evo::Role::grazer && river.across(creature.position) &&
                empty_handed(creature) && (creature.know_how & evo::across_know_how) != 0 &&
                world.attractor_of(at_share_of_breeding(creature, 1)) == stone_ground)
                seeker = creature;
    }
    REQUIRE(seeker.has_value());
    CHECK(world.attractor_of(at_share_of_breeding(*seeker, 0.5f)) == stone_ground);
    CHECK(world.attractor_of(at_share_of_breeding(*seeker, 0.45f)) != stone_ground);
}

namespace {

struct Knower {
    evo::World world;
    evo::Creature creature;
    evo::Camp camp;

    bool goes_from(kinetra::Vec2 place, float share) const {
        auto placed = at_share_of_breeding(creature, share);
        placed.position = place;
        const auto entry = world.river()->ford_beyond(*camp.ford, false);
        const auto exit = world.river()->ford_beyond(*camp.ford, true);
        const auto target = world.attractor_of(placed);
        return target && (*target == entry || *target == exit);
    }
    kinetra::Vec2 along_the_way(float share) const {
        return kinetra::lerp(camp.center, world.river()->ford_beyond(*camp.ford, false), share);
    }
    kinetra::Vec2 beside_the_way(float share, float away) const {
        const auto way = world.river()->ford_beyond(*camp.ford, false) - camp.center;
        return along_the_way(share) + kinetra::Vec2{-way.y, way.x} * (away / kinetra::length(way));
    }
};

Knower knower_of_a_quiet_way() {
    auto world = river_world(1);
    while (world.seconds() < 600) {
        world.tick();
        for (const auto &creature : world.creatures()) {
            if (creature.role != evo::Role::grazer || !empty_handed(creature) ||
                (creature.know_how & evo::across_know_how) == 0)
                continue;
            for (const auto &camp : world.camps()) {
                if (!camp.ford)
                    continue;
                Knower found{world, creature, camp};
                if (found.goes_from(camp.center, 1) && found.goes_from(found.along_the_way(0.5f), 1))
                    return found;
            }
        }
    }
    throw std::runtime_error("No grazer of seed 1 knows a way free of nearer work");
}

}

TEST_CASE("grazers who know ACROSS set out for their ford in a world that runs by itself") {
    std::size_t set_out = 0;
    for (std::uint32_t seed = 1; seed <= 4 && set_out < 4; ++seed) {
        auto world = river_world(seed);
        run(world, 600);
        for (const auto &trip : world.trips()) {
            if (!trip.set_out)
                continue;
            ++set_out;
            CHECK(trip.knew);
            CHECK(trip.set_out->tick >= trip.start_tick);
            CHECK(trip.set_out->tick <= trip.end_tick);
            CHECK(trip.set_out->walked <= trip.walked);
            CHECK(trip.set_out->shortest <= (trip.walked - trip.set_out->walked) * 1.0001f);
        }
    }
    CHECK(set_out >= 4);
}

TEST_CASE("without ACROSS no trip sets out for a ford") {
    auto world = river_world(1, false);
    run(world, 600);
    REQUIRE_FALSE(world.trips().empty());
    for (const auto &trip : world.trips()) {
        CHECK_FALSE(trip.set_out.has_value());
        CHECK(trip.turns == 0);
    }
}

TEST_CASE("a grazer leaves its camp for the ford before it is full enough to have a child") {
    const auto knower = knower_of_a_quiet_way();
    CHECK(knower.goes_from(knower.camp.center, 0.99f));
    CHECK(knower.goes_from(knower.camp.center, 0.81f));
    CHECK_FALSE(knower.goes_from(knower.camp.center, 0.79f));
    CHECK_FALSE(knower.goes_from(knower.camp.center, 0.1f));
}

TEST_CASE("a grazer on its way to the ford keeps going on less than it left with, but not when hungry") {
    const auto knower = knower_of_a_quiet_way();
    const auto halfway = knower.along_the_way(0.5f);
    CHECK(knower.goes_from(halfway, 0.79f));
    CHECK(knower.goes_from(halfway, 0.49f));
    CHECK_FALSE(knower.goes_from(halfway, 0.47f));
    CHECK_FALSE(knower.goes_from(halfway, 0.1f));
}

TEST_CASE("a grazer away from the way between its camp and its ford is not drawn to the ford") {
    const auto knower = knower_of_a_quiet_way();
    const float reach = knower.world.settings().camp_radius;
    CHECK(knower.goes_from(knower.beside_the_way(0.5f, 0.9f * reach), 0.9f));
    CHECK_FALSE(knower.goes_from(knower.beside_the_way(0.5f, 1.1f * reach), 0.9f));
    CHECK_FALSE(knower.goes_from(knower.beside_the_way(0.5f, -1.1f * reach), 0.9f));
}

TEST_CASE("the energy a grazer needs to leave for the ford grows with its body's mass") {
    auto knower = knower_of_a_quiet_way();
    const float own_mass = evo::scale_of(knower.creature.body).mass;
    knower.creature.body.size = evo::size_range[1];
    const float heavy_mass = evo::scale_of(knower.creature.body).mass;
    REQUIRE(heavy_mass > own_mass * 1.25f);
    CHECK(knower.goes_from(knower.camp.center, 0.85f));
    CHECK_FALSE(knower.goes_from(knower.camp.center, 0.85f * own_mass / heavy_mass));
}

TEST_CASE("a hungry grazer who knows ACROSS seeks what one who does not know it seeks") {
    const auto knower = knower_of_a_quiet_way();
    auto unknowing = knower.creature;
    unknowing.know_how &= static_cast<std::uint8_t>(~evo::across_know_how);
    for (const float share : {0.47f, 0.3f, 0.1f})
        CHECK(knower.world.attractor_of(at_share_of_breeding(knower.creature, share)) ==
              knower.world.attractor_of(at_share_of_breeding(unknowing, share)));
}
