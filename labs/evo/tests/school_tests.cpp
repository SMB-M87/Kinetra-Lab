#include "demo/input/commands.h"
#include "demo/simulation.h"
#include "demo/zoom.h"
#include "evo/brain.h"
#include "evo/code.h"
#include "evo/lessons.h"
#include "evo/school/curricula.h"
#include "evo/school/demo_teacher.h"
#include "evo/school/dotio_teacher.h"
#include "evo/school/founders.h"
#include "evo/school/habitat_school.h"
#include "evo/school/i4sim_teacher.h"
#include "evo/senses.h"
#include "evo/trials.h"
#include "evo/world.h"
#include "school/encounter.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/camera.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

constexpr std::uint64_t boids_fingerprint = 3165653013831824019ull;

TEST_CASE("watching a Demo showcase gives lessons within the senses' and the action's range") {
    const auto lessons = evo::school::watch_demo({"crossing", 1, 8});
    REQUIRE(lessons.size() > 200);
    bool sensed_neighbor = false, turned = false;
    for (const auto &lesson : lessons) {
        for (std::size_t slot = 0; slot < evo::senses::count; ++slot) {
            CHECK(std::isfinite(lesson.senses[slot]));
            CHECK(std::abs(lesson.senses[slot]) <= 1.5f);
        }
        const auto direction = kinetra::Vec2{lesson.senses[evo::senses::attractor_forward],
                                             lesson.senses[evo::senses::attractor_left]};
        CHECK(kinetra::length(direction) <= 1.0001f);
        CHECK(std::abs(lesson.action.forward) <= 1);
        CHECK(std::abs(lesson.action.left) <= 1);
        for (std::size_t sector = 0; sector < evo::senses::sectors; ++sector)
            sensed_neighbor |= lesson.senses[evo::senses::neighbors + sector] > 0;
        turned |= std::abs(lesson.action.left) > 0.05f;
    }
    CHECK(sensed_neighbor);
    CHECK(turned);
}

TEST_CASE("watching the same showcase twice gives the same lessons") {
    const auto first = evo::school::watch_demo({"doorway", 3, 4}),
               second = evo::school::watch_demo({"doorway", 3, 4});
    REQUIRE(first.size() == second.size());
    REQUIRE(!first.empty());
    for (std::size_t index = 0; index < first.size(); ++index) {
        CHECK(first[index].senses == second[index].senses);
        CHECK(first[index].action.forward == second[index].action.forward);
        CHECK(first[index].action.left == second[index].action.left);
    }
}

TEST_CASE("a Demo lesson's attractor is the point the agent steers to, also in a bend (#1587)") {
    constexpr std::uint32_t seed = 1;
    constexpr int seconds = 6, lessons_per_second = 10;
    demo::Simulation scene(0, seed, demo::Scenario::maze);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = demo::initial_zoom;
    const float dt = 1.f / static_cast<float>(demo::real_time_ups);
    const auto agents = scene.population().agents();
    std::vector<kinetra::Vec2> facings(agents.size(), {1, 0}), expected;
    std::size_t bends = 0;
    for (unsigned tick = 0; tick < seconds * demo::real_time_ups; ++tick) {
        if (tick % (demo::real_time_ups / lessons_per_second) == 0)
            for (std::size_t index = 0; index < agents.size(); ++index) {
                const auto &agent = agents[index];
                if (!agent.active())
                    continue;
                const auto &body = scene.bodies().body(agent.body());
                facings[index] = evo::facing(body.velocity, scene.tuning().motion.max_speed, facings[index]);
                const auto towards = [&](kinetra::Vec2 point) {
                    return evo::to_body(kinetra::normalized(point - body.position), facings[index]);
                };
                expected.push_back(towards(scene.steering_point(agent)));
                bends += !agent.route().empty() &&
                         kinetra::dot(expected.back(), towards(agent.route().front())) < 0.8f;
            }
        scene.follow(camera);
        scene.stream(camera);
        scene.update(dt, demo::PlayerControl{});
    }
    REQUIRE(bends > 20);
    const auto lessons = evo::school::watch_demo({"maze", seed, seconds});
    REQUIRE(lessons.size() > expected.size() / 2);
    std::size_t next = 0, matched = 0;
    for (const auto &lesson : lessons) {
        const kinetra::Vec2 attractor{lesson.senses[evo::senses::attractor_forward],
                                      lesson.senses[evo::senses::attractor_left]};
        while (next < expected.size() && kinetra::distance(expected[next], attractor) > 1e-4f)
            ++next;
        if (next == expected.size())
            break;
        ++next;
        ++matched;
    }
    CHECK(matched == lessons.size());
}

TEST_CASE("an unknown showcase and a course without time are refused") {
    CHECK_THROWS_AS(evo::school::watch_demo({"no-such-showcase", 1, 5}), std::invalid_argument);
    CHECK_THROWS_AS(evo::school::watch_demo({"crossing", 1, 0}), std::invalid_argument);
    CHECK_THROWS_AS(evo::school::watch_demo({"crossing", 1, -3}), std::invalid_argument);
}

TEST_CASE("the curriculum names every scenario of Demo with agents, and each gives lessons") {
    CHECK(evo::school::demo_scenarios().size() == 11);
    for (const auto name : evo::school::demo_scenarios()) {
        CAPTURE(name);
        CHECK(!evo::school::watch_demo({std::string(name), 1, 1}).empty());
    }
    CHECK(std::ranges::find(evo::school::demo_scenarios(), "gravity") == evo::school::demo_scenarios().end());
    CHECK(evo::school::watch_demo({"gravity", 1, 5}).empty());
}

TEST_CASE("a pupil of Demo's agents imitates them, and forages better than before school") {
    const auto lessons = evo::school::watch_demo({"crossing", 1, 20});
    std::mt19937 random(1);
    for (int pupil = 0; pupil < 3; ++pupil) {
        const auto untaught = evo::Brain::random(random, 0.3f);
        auto taught = untaught;
        evo::Schooling schooling;
        schooling.steps = 30000;
        const auto report = evo::teach(taught, lessons, schooling, random);
        CHECK(report.after < report.before / 3);
        const auto before = evo::forage(untaught, evo::Habitat::meadow, 1),
                   after = evo::forage(taught, evo::Habitat::meadow, 1);
        CAPTURE(pupil);
        CHECK(after > before);
        CHECK(after > 250);
    }
}

TEST_CASE(
    "watching a Dotio game gives lessons within range, with walls, neighbors and both kinds of attractor") {
    const auto lessons = evo::school::watch_dotio({1, 30});
    REQUIRE(lessons.size() > 500);
    std::size_t drawn = 0, free = 0, walls = 0, turned = 0;
    for (const auto &lesson : lessons) {
        for (std::size_t slot = 0; slot < evo::senses::count; ++slot) {
            CHECK(std::isfinite(lesson.senses[slot]));
            CHECK(std::abs(lesson.senses[slot]) <= 2.5f);
        }
        CHECK(std::abs(lesson.action.forward) <= 1);
        CHECK(std::abs(lesson.action.left) <= 1);
        const bool attractor = lesson.senses[evo::senses::attractor_forward] != 0 ||
                               lesson.senses[evo::senses::attractor_left] != 0;
        drawn += attractor;
        free += !attractor;
        bool wall = false;
        for (std::size_t sector = 0; sector < evo::senses::sectors; ++sector)
            wall |= lesson.senses[evo::senses::obstacles + sector] > 0;
        walls += wall;
        turned += std::abs(lesson.action.left) > 0.05f;
    }
    CHECK(drawn > 0);
    CHECK(free > 0);
    CHECK(walls > lessons.size() / 2);
    CHECK(turned > 0);
}

TEST_CASE("watching the same Dotio game twice gives the same lessons, and a game without time is refused") {
    const auto first = evo::school::watch_dotio({2, 10}), second = evo::school::watch_dotio({2, 10});
    REQUIRE(first.size() == second.size());
    REQUIRE(!first.empty());
    for (std::size_t index = 0; index < first.size(); ++index) {
        CHECK(first[index].senses == second[index].senses);
        CHECK(first[index].action.forward == second[index].action.forward);
        CHECK(first[index].action.left == second[index].action.left);
    }
    CHECK_THROWS_AS(evo::school::watch_dotio({1, 0}), std::invalid_argument);
}

TEST_CASE("a pupil of Dotio's enemies imitates them") {
    const auto lessons = evo::school::watch_dotio({1, 30});
    std::mt19937 random(1);
    auto pupil = evo::Brain::random(random, 0.3f);
    evo::Schooling schooling;
    schooling.steps = 30000;
    const auto report = evo::teach(pupil, lessons, schooling, random);
    CHECK(report.after < report.before * 0.7f);
    CHECK(report.after < evo::mean_error(evo::Brain{}, lessons));
}

TEST_CASE("i4sim teaches movers to steer near walls and neighbors") {
    using evo::school::I4simShowcase;
    const auto lessons = evo::school::watch_i4sim(I4simShowcase::junction_crossing, 1, 12);
    const auto replay = evo::school::watch_i4sim(I4simShowcase::junction_crossing, 1, 12);
    REQUIRE(lessons.size() > 100);
    REQUIRE(lessons.size() == replay.size());
    CHECK(lessons[1].senses[evo::senses::attractor_left] < -0.5f);
    bool sensed_wall = false, sensed_neighbor = false, turned = false;
    for (std::size_t index = 0; index < lessons.size(); ++index) {
        const auto &lesson = lessons[index];
        CHECK(lesson.senses == replay[index].senses);
        CHECK(lesson.action.forward == replay[index].action.forward);
        CHECK(lesson.action.left == replay[index].action.left);
        for (const auto value : lesson.senses) {
            CHECK(std::isfinite(value));
            CHECK(std::abs(value) <= 1.01f);
        }
        CHECK(std::abs(lesson.action.forward) <= 1);
        CHECK(std::abs(lesson.action.left) <= 1);
        for (std::size_t sector = 0; sector < evo::senses::sectors; ++sector) {
            sensed_wall |= lesson.senses[evo::senses::obstacles + sector] > 0;
            sensed_neighbor |= lesson.senses[evo::senses::neighbors + sector] > 0;
        }
        turned |= std::abs(lesson.action.left) > 0.01f;
    }
    CHECK(sensed_wall);
    CHECK(sensed_neighbor);
    CHECK(turned);
    CHECK_THROWS_AS(evo::school::watch_i4sim(I4simShowcase::junction_crossing, 1, 0), std::invalid_argument);
}

TEST_CASE("i4sim keeps lessons from movers waiting for a turn in the corridor") {
    const auto lessons = evo::school::watch_i4sim(evo::school::I4simShowcase::corridor_passing, 1, 12);
    CHECK(std::ranges::any_of(lessons, [](const evo::Lesson &lesson) {
        return lesson.senses[evo::senses::attractor_forward] != 0 && lesson.senses[evo::senses::speed] == 0 &&
               lesson.action.forward == 0 && lesson.action.left == 0;
    }));
}

TEST_CASE("i4sim's h-crossing shows movers that reach their corner at every speed a cell can draw") {
    constexpr std::size_t movers = 4, lessons_per_second = 10;
    const double seconds = evo::school::i4sim_cell_seconds("showcase/h-crossing.json", 2);
    const auto lessons_without_an_arrival = movers * lessons_per_second * static_cast<std::size_t>(seconds);
    for (const float speed : evo::school::variation_factors) {
        CAPTURE(speed);
        const auto lessons = evo::school::watch_i4sim({"showcase/h-crossing.json", 1, seconds, speed});
        CHECK(!lessons.empty());
        CHECK_MESSAGE(lessons.size() < lessons_without_an_arrival, "No mover ever stood in its corner");
    }
}

TEST_CASE("a cell of i4sim's h-crossing lasts 12 seconds and one of every other scene 10") {
    using namespace evo::school;
    std::size_t place = 0, longer = 0;
    for (const auto blueprints : {i4sim_showcases(), i4sim_floors()})
        for (const auto blueprint : blueprints) {
            CAPTURE(blueprint);
            const bool h_crossing = blueprint == "showcase/h-crossing.json";
            longer += h_crossing;
            for (std::size_t count = 2; count <= most_cells; ++count)
                for (const auto &cell : i4sim_cells(blueprint, place, 1, count))
                    CHECK(cell.seconds == (h_crossing ? 12 : 10));
            CHECK(i4sim_cells(blueprint, place, 1, 1)[0].seconds == 20);
            ++place;
        }
    CHECK(place == 11);
    CHECK(longer == 1);
}

TEST_CASE("a pupil of i4sim's movers reduces its error on an unseen showcase") {
    using evo::school::I4simShowcase;
    evo::Lessons lessons;
    for (const auto showcase : {I4simShowcase::junction_crossing, I4simShowcase::corridor_passing,
                                I4simShowcase::predictive_passing}) {
        const auto watched = evo::school::watch_i4sim(showcase, 1, 20);
        lessons.insert(lessons.end(), watched.begin(), watched.end());
    }
    const auto held_out = evo::school::watch_i4sim(evo::school::I4simShowcase::h_crossing, 1, 12);
    REQUIRE(lessons.size() > 400);
    REQUIRE(held_out.size() > 100);
    std::mt19937 random(1);
    auto pupil = evo::Brain::random(random, 0.3f);
    const float before = evo::mean_error(pupil, held_out);
    evo::teach(pupil, lessons, {}, random);
    const float after = evo::mean_error(pupil, held_out);
    CHECK(after < before * 0.75f);
    CHECK(evo::mean_error(pupil, lessons) < evo::mean_error(evo::Brain{}, lessons) * 0.9f);
}

TEST_CASE("every showcase and factory floor of i4sim gives lessons within range") {
    using evo::school::I4simCourse;
    std::vector<std::string_view> blueprints(evo::school::i4sim_showcases().begin(),
                                             evo::school::i4sim_showcases().end());
    CHECK(blueprints.size() == 6);
    CHECK(evo::school::i4sim_floors().size() == 5);
    blueprints.insert(blueprints.end(), evo::school::i4sim_floors().begin(),
                      evo::school::i4sim_floors().end());
    for (const auto blueprint : blueprints) {
        CAPTURE(blueprint);
        const auto lessons = evo::school::watch_i4sim(I4simCourse{std::string(blueprint), 1, 4});
        CHECK(!lessons.empty());
        for (const auto &lesson : lessons) {
            CHECK(std::abs(lesson.action.forward) <= 1);
            CHECK(std::abs(lesson.action.left) <= 1);
        }
    }
    CHECK_THROWS_AS(evo::school::watch_i4sim(I4simCourse{"3840x2400.json", 1, 0}), std::invalid_argument);
    CHECK_THROWS_AS(evo::school::watch_i4sim(I4simCourse{"no-such-floor.json", 1, 4}), std::runtime_error);
}

TEST_CASE("i4sim's restarting scene is built again once its movers stand, as its session does") {
    const auto once = evo::school::watch_i4sim({"showcase/corridor-recovery.json", 1, 20}),
               twice = evo::school::watch_i4sim({"showcase/corridor-recovery.json", 1, 40});
    REQUIRE(!once.empty());
    CHECK(twice.size() > once.size() * 3 / 2);
}

TEST_CASE("the school watches Dotio at every difficulty") {
    using evo::school::DotioDifficulty;
    const auto easy = evo::school::watch_dotio({1, 20, DotioDifficulty::easy}),
               medium = evo::school::watch_dotio({1, 20}),
               hard = evo::school::watch_dotio({1, 20, DotioDifficulty::hard});
    CHECK(!easy.empty());
    CHECK(easy.size() < medium.size());
    CHECK(easy.size() < hard.size());
    const auto same = [](const evo::Lessons &first, const evo::Lessons &second) {
        return first.size() == second.size() &&
               std::ranges::equal(first, second, [](const evo::Lesson &one, const evo::Lesson &other) {
                   return one.senses == other.senses;
               });
    };
    CHECK_FALSE(same(medium, hard));
}

namespace {
bool same_lessons(std::span<const evo::Lesson> first, std::span<const evo::Lesson> second) {
    return std::ranges::equal(first, second, [](const evo::Lesson &one, const evo::Lesson &other) {
        return one.senses == other.senses && one.action.forward == other.action.forward &&
               one.action.left == other.action.left && one.objects == other.objects;
    });
}
}

TEST_CASE(
    "a subject's cells are the lab's own scene first, then variations drawn from a stream of their own") {
    using namespace evo::school;
    CHECK(default_cells == 1);
    const auto alone = demo_cells("terrain", 0, 7, 1);
    REQUIRE(alone.size() == 1);
    CHECK(alone[0].seconds == demo_seconds);
    const auto cells = demo_cells("terrain", 0, 7, 3);
    REQUIRE(cells.size() == 3);
    CHECK(cells[0].scenario == "terrain");
    CHECK(cells[0].seed == 7);
    CHECK(cells[0].seconds == demo_seconds / 2);
    CHECK(cells[2].seconds == demo_seconds / 2);
    CHECK(cells[0].speed == 1);
    CHECK(cells[0].separation == 1);
    CHECK(cells[0].horizon == 1);
    CHECK(cells[0].agents == 0);
    for (std::size_t index = 1; index < cells.size(); ++index) {
        const auto &cell = cells[index];
        CHECK(cell.seed != 7);
        for (const float drawn : {cell.speed, cell.separation, cell.horizon})
            CHECK(std::ranges::find(variation_factors, drawn) != variation_factors.end());
        CHECK(std::ranges::find(terrain_agents, cell.agents) != terrain_agents.end());
    }
    const auto seeds = [](const std::vector<DemoCourse> &drawn) {
        std::vector<std::uint32_t> result;
        for (const auto &cell : drawn)
            result.push_back(cell.seed);
        return result;
    };
    CHECK(seeds(demo_cells("terrain", 0, 7, 3)) == seeds(cells));
    const auto more = seeds(demo_cells("terrain", 0, 7, 5));
    CHECK(std::vector(more.begin(), more.begin() + 3) == seeds(cells));
    CHECK(seeds(demo_cells("terrain", 0, 8, 3))[1] != seeds(cells)[1]);
    CHECK(seeds(demo_cells("terrain", 1, 7, 3))[1] != seeds(cells)[1]);
    for (const auto &cell : demo_cells("crossing", 5, 7, 3))
        CHECK(cell.agents == 0);
    CHECK_THROWS_AS(demo_cells("crossing", 5, 7, 0), std::invalid_argument);
    CHECK_THROWS_AS(demo_cells("crossing", 5, 7, most_cells + 1), std::invalid_argument);

    const auto games = dotio_cells(DotioDifficulty::hard, 7, 3);
    REQUIRE(games.size() == 3);
    CHECK(games[0].seed == 7);
    CHECK(games[0].speed == 1);
    CHECK(games[0].enemies == 1);
    CHECK(games[1].difficulty == DotioDifficulty::hard);
    CHECK(games[1].seed == dotio_cells(DotioDifficulty::hard, 7, 3)[1].seed);
    CHECK(games[1].seed != dotio_cells(DotioDifficulty::easy, 7, 3)[1].seed);

    const auto floors = i4sim_cells("3840x2400.json", 8, 7, 3);
    REQUIRE(floors.size() == 3);
    CHECK(floors[0].seed == 7);
    CHECK(floors[0].speed == 1);
    CHECK(floors[2].blueprint == "3840x2400.json");
    CHECK(std::ranges::find(variation_factors, static_cast<float>(floors[2].speed)) !=
          variation_factors.end());
}

TEST_CASE("a subject's first cell teaches the start of what the lab's own scene taught before the matrix") {
    using namespace evo::school;
    const auto before = watch_demo({"crossing", 3, demo_seconds});
    CHECK(same_lessons(watch_demo(demo_cells("crossing", 5, 3, 1)[0]), before));
    const auto first = watch_demo(demo_cells("crossing", 5, 3, 3)[0]);
    REQUIRE(!first.empty());
    REQUIRE(first.size() < before.size());
    CHECK(same_lessons(first, std::span(before).first(first.size())));

    const auto factory = watch_i4sim({"showcase/junction-crossing.json", 3, i4sim_seconds});
    CHECK(same_lessons(watch_i4sim(i4sim_cells("showcase/junction-crossing.json", 3, 3, 1)[0]), factory));
    const auto opening = watch_i4sim(i4sim_cells("showcase/junction-crossing.json", 3, 3, 3)[0]);
    REQUIRE(!opening.empty());
    REQUIRE(opening.size() < factory.size());
    CHECK(same_lessons(opening, std::span(factory).first(opening.size())));
}

TEST_CASE(
    "a variation of a lab's scene teaches otherwise, within range, and a factor out of range is refused") {
    using namespace evo::school;
    const auto in_range = [](const evo::Lessons &lessons) {
        return !lessons.empty() && std::ranges::all_of(lessons, [](const evo::Lesson &lesson) {
            return std::abs(lesson.action.forward) <= 1 && std::abs(lesson.action.left) <= 1 &&
                   std::ranges::all_of(lesson.senses, [](float value) { return std::isfinite(value); });
        });
    };
    DemoCourse demo{"crossing", 1, 6};
    const auto own = watch_demo(demo);
    demo.speed = 1.25f;
    demo.separation = 0.75f;
    const auto faster = watch_demo(demo);
    CHECK(in_range(faster));
    CHECK_FALSE(same_lessons(own, faster));
    demo.horizon = 0;
    CHECK_THROWS_AS(watch_demo(demo), std::invalid_argument);
    DemoCourse terrain{"terrain", 1, 1};
    const auto own_agents = watch_demo(terrain);
    terrain.agents = 48;
    CHECK_FALSE(same_lessons(own_agents, watch_demo(terrain)));

    I4simCourse factory{"showcase/junction-crossing.json", 1, 6};
    const auto movers = watch_i4sim(factory);
    factory.speed = 0.75;
    const auto slower = watch_i4sim(factory);
    CHECK(in_range(slower));
    CHECK_FALSE(same_lessons(movers, slower));
    factory.speed = -1;
    CHECK_THROWS_AS(watch_i4sim(factory), std::invalid_argument);

    DotioCourse game{1, 10};
    const auto enemies = watch_dotio(game);
    game.speed = 1.25f;
    game.enemies = 1.25f;
    const auto livelier = watch_dotio(game);
    CHECK(in_range(livelier));
    CHECK_FALSE(same_lessons(enemies, livelier));
    game.enemies = std::numeric_limits<float>::infinity();
    CHECK_THROWS_AS(watch_dotio(game), std::invalid_argument);
}

namespace {
evo::Lessons uniform_lessons(std::size_t count, float forward) {
    evo::Lessons lessons(count);
    for (std::size_t index = 0; index < count; ++index) {
        lessons[index].senses[evo::senses::attractor_forward] = static_cast<float>(index % 7) / 7.f;
        lessons[index].action = {forward, 0};
    }
    return lessons;
}
}

namespace {
std::size_t only_encounters_added(const evo::Lessons &off, const evo::Lessons &on) {
    REQUIRE(on.size() == off.size());
    std::size_t carried = 0;
    for (std::size_t index = 0; index < on.size(); ++index) {
        CHECK(on[index].senses == off[index].senses);
        CHECK(on[index].action.forward == off[index].action.forward);
        CHECK(on[index].action.left == off[index].action.left);
        CHECK(on[index].objects == off[index].objects);
        CHECK_FALSE(off[index].encounter);
        if (const auto slot = on[index].encounter) {
            REQUIRE(*slot < evo::objects::slots);
            const auto &object = on[index].objects[*slot];
            CHECK(object[evo::objects::kin] + object[evo::objects::stranger] + object[evo::objects::hunter] ==
                  1);
            ++carried;
        }
    }
    return carried;
}
}

TEST_CASE("the debug layers give a lesson the slot of the neighbor its teacher steered around, and "
          "change nothing else (#633)") {
    evo::school::DemoCourse demo{"crossing", 1, 10};
    const auto demo_off = evo::school::watch_demo(demo);
    demo.encounters = true;
    CHECK(only_encounters_added(demo_off, evo::school::watch_demo(demo)) > 0);
    evo::school::I4simCourse i4sim{"showcase/junction-crossing.json", 1, 10};
    const auto i4sim_off = evo::school::watch_i4sim(i4sim);
    i4sim.encounters = true;
    CHECK(only_encounters_added(i4sim_off, evo::school::watch_i4sim(i4sim)) > 0);
}

TEST_CASE("an encounter is the slot of the neighbor that sense() put among the objects, and no other") {
    evo::Sensor sensor;
    sensor.position = {2, 1};
    sensor.facing = kinetra::normalized(kinetra::Vec2{1, 1});
    sensor.attractor = kinetra::Vec2{6, 1};
    const std::vector<evo::Neighbor> neighbors{{{4, 3}, 0.5f, false, 0, std::nullopt, {}, true},
                                               {{0, 2}, 0.4f, false, 0, std::nullopt, {}, false},
                                               {{2, -1}, 0.5f, true, 0, std::nullopt, {}, false},
                                               {{40, 40}, 0.5f, false, 0, std::nullopt, {}, true}};
    evo::Objects objects;
    evo::sense(sensor, neighbors, {}, {}, nullptr, &objects);
    for (std::size_t index = 0; index < 3; ++index) {
        const auto slot = evo::school::encounter_slot(objects, sensor, {}, neighbors[index].position,
                                                      neighbors[index].radius);
        REQUIRE(slot);
        const auto expected = index == 0   ? evo::objects::kin
                              : index == 1 ? evo::objects::stranger
                                           : evo::objects::hunter;
        CHECK(objects[*slot][expected] == 1);
    }
    CHECK_FALSE(evo::school::encounter_slot(objects, sensor, {}, neighbors[3].position, 0.5f));
    CHECK_FALSE(evo::school::encounter_slot(objects, sensor, {}, {3, -2}, 0.5f));
    CHECK_FALSE(evo::school::encounter_slot(objects, sensor, {}, *sensor.attractor, 0));
}

TEST_CASE("watching flocks gives lessons within range, of boids that sense their kin and turn (#633)") {
    const auto lessons = evo::school::watch_boids({7, 10});
    REQUIRE(lessons.size() > 4000);
    bool sensed_kin = false, near_wall = false, turned = false;
    for (const auto &lesson : lessons) {
        for (const float sensed : lesson.senses) {
            CHECK(std::isfinite(sensed));
            CHECK(std::abs(sensed) <= 1.5f);
        }
        CHECK(lesson.senses[evo::senses::attractor_forward] == 0);
        CHECK(lesson.senses[evo::senses::attractor_left] == 0);
        CHECK(std::abs(lesson.action.forward) <= 1);
        CHECK(std::abs(lesson.action.left) <= 1);
        for (const auto &object : lesson.objects)
            CHECK((object[evo::objects::kin] == 1 || !evo::filled(object)));
        sensed_kin |= evo::filled(lesson.objects[0]);
        for (std::size_t sector = 0; sector < evo::senses::sectors; ++sector)
            near_wall |= lesson.senses[evo::senses::obstacles + sector] > 0;
        turned |= std::abs(lesson.action.left) > 0.05f;
    }
    CHECK(sensed_kin);
    CHECK(near_wall);
    CHECK(turned);
}

TEST_CASE("the same flocks give the same lessons, recorded on every platform, and other seeds others") {
    const auto first = evo::school::watch_boids({3, 6}), second = evo::school::watch_boids({3, 6});
    REQUIRE(first.size() == second.size());
    std::uint64_t fingerprint = 14695981039346656037ull;
    const auto mix = [&](float value) {
        fingerprint = (fingerprint ^ std::bit_cast<std::uint32_t>(value)) * 1099511628211ull;
    };
    for (std::size_t index = 0; index < first.size(); ++index) {
        CHECK(first[index].senses == second[index].senses);
        CHECK(first[index].objects == second[index].objects);
        for (const float sensed : first[index].senses)
            mix(sensed);
        mix(first[index].action.forward);
        mix(first[index].action.left);
    }
    MESSAGE("boids fingerprint " << fingerprint << " of " << first.size() << " lessons");
    CHECK(fingerprint == boids_fingerprint);
    const auto other = evo::school::watch_boids({4, 6});
    CHECK((other.size() != first.size() || other[0].senses != first[0].senses));
    CHECK_THROWS_AS(evo::school::watch_boids({1, 0}), std::invalid_argument);
    CHECK_THROWS_AS(evo::school::watch_boids({1, 5, 0, 16}), std::invalid_argument);
    CHECK_THROWS_AS(evo::school::watch_boids({1, 5, 2, 200}), std::invalid_argument);
}

TEST_CASE("a curriculum draws its subjects by weight, not by their number of lessons") {
    const evo::Subject ahead{"ahead", uniform_lessons(10, 0.8f), 1},
        back{"back", uniform_lessons(1000, -0.8f), 0};
    evo::Schooling schooling;
    schooling.steps = 3000;
    const auto taught = [&](const evo::Curriculum &curriculum) {
        std::mt19937 random(5);
        auto brain = evo::Brain::random(random, 0.3f);
        evo::teach(brain, curriculum, schooling, random);
        return brain;
    };
    const auto alone = taught({ahead}), beside = taught({ahead, back});
    CHECK(alone.genome() == beside.genome());
    CHECK(evo::mean_error(alone, ahead.lessons) < 0.05f);
    auto even = back;
    even.weight = 1;
    const auto split = taught({ahead, even});
    const auto toward = split.think(ahead.lessons[0].senses).action.forward;
    CHECK(std::abs(toward) < 0.4f);

    std::mt19937 random(9);
    const auto brain = evo::Brain::random(random, 0.3f);
    auto heavy = even;
    heavy.weight = 3;
    const float expected =
        (evo::mean_error(brain, ahead.lessons) + 3 * evo::mean_error(brain, heavy.lessons)) / 4;
    CHECK(evo::mean_error(brain, evo::Curriculum{ahead, heavy}) == doctest::Approx(expected));
    CHECK(evo::lesson_count({ahead, heavy}) == 1010);

    auto untouched = brain;
    const auto report = evo::teach(untouched, evo::Curriculum{back, {"empty", {}, 2}}, schooling, random);
    CHECK(untouched.genome() == brain.genome());
    CHECK(report.before == 0);
    auto negative = ahead;
    negative.weight = -1;
    CHECK_THROWS_AS(evo::teach(untouched, evo::Curriculum{negative}, schooling, random),
                    std::invalid_argument);
}

TEST_CASE("a census counts the living per tribe") {
    std::mt19937 random(3);
    const std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.5f), 0},
                                             {evo::Brain::random(random, 0.5f), 1}};
    const evo::World world({}, 1, founders);
    const auto count = evo::census(world);
    REQUIRE(count.tribes.size() == 2);
    CHECK(count.tribes[0] == 24);
    CHECK(count.tribes[1] == 24);
}

TEST_CASE("founders without school are one random brain per seed, and hunters change no grazer founder") {
    using evo::school::HunterSchool;
    using evo::school::Schools;
    const auto grazers = evo::school::grazer_founders(5, Schools::none);
    REQUIRE(grazers.size() == 1);
    CHECK(grazers[0].tribe == 0);
    CHECK(grazers[0].role == evo::Role::grazer);
    CHECK(grazers[0].brain.genome() == evo::school::grazer_founders(5, Schools::none)[0].brain.genome());
    CHECK(grazers[0].brain.genome() != evo::school::grazer_founders(6, Schools::none)[0].brain.genome());

    const auto hunted = evo::school::founders(5, Schools::none, HunterSchool::random);
    REQUIRE(hunted.size() == 2);
    CHECK(hunted[0].brain.genome() == grazers[0].brain.genome());
    CHECK(hunted[1].role == evo::Role::hunter);
    CHECK(hunted[1].tribe == 0);
    CHECK(hunted[1].brain.genome() != grazers[0].brain.genome());
    CHECK(hunted[1].brain.genome() == evo::school::hunter_founder(5, HunterSchool::random).brain.genome());
    CHECK(evo::school::founders(5, Schools::none, std::nullopt).size() == 1);
}

TEST_CASE("a founder that went to school is the pupil its school's recipe gives, and is reported") {
    using evo::school::HunterSchool;
    using evo::school::Schools;
    const std::uint32_t seed = 4;
    std::vector<evo::school::Graduation> reported;
    std::vector<std::string> schools;
    const auto report = [&](const evo::school::Graduation &pupil) {
        reported.push_back(pupil);
        schools.emplace_back(pupil.school);
    };
    const auto grazers = evo::school::grazer_founders(seed, Schools::i4sim, report);
    const auto hunter = evo::school::hunter_founder(seed, HunterSchool::i4sim, report);
    REQUIRE(grazers.size() == 1);
    CHECK(grazers[0].tribe == evo::school::i4sim_tribe);
    CHECK(grazers[0].role == evo::Role::grazer);
    CHECK(hunter.tribe == evo::school::i4sim_tribe);
    CHECK(hunter.role == evo::Role::hunter);

    evo::Curriculum curriculum;
    for (const auto blueprints : {evo::school::i4sim_showcases(), evo::school::i4sim_floors()})
        for (const auto blueprint : blueprints)
            curriculum.push_back(
                {std::string(blueprint),
                 evo::school::watch_i4sim({std::string(blueprint), seed, evo::school::i4sim_seconds})});
    std::mt19937 random(seed);
    auto by_hand = evo::Brain::random(random, evo::Schooling{}.initial_scale);
    const auto taught = evo::teach(by_hand, curriculum, {}, random);
    CHECK(grazers[0].brain.genome() == by_hand.genome());
    const auto one_cell = evo::school::grazer_founders(seed, Schools::i4sim, {}, evo::BrainKind::reflex, {1});
    REQUIRE(one_cell.size() == 1);
    CHECK(evo::encode(one_cell[0].brain, evo::Role::grazer) ==
          evo::encode(grazers[0].brain, evo::Role::grazer));
    CHECK(hunter.brain.genome() != by_hand.genome());
    const auto layered =
        evo::school::grazer_founders(seed, Schools::i4sim, {}, evo::BrainKind::reflex, {1, true});
    REQUIRE(layered.size() == 1);
    CHECK(evo::encode(layered[0].brain, evo::Role::grazer) ==
          evo::encode(grazers[0].brain, evo::Role::grazer));

    REQUIRE(reported.size() == 2);
    CHECK(schools == std::vector<std::string>{"i4sim", "i4sim"});
    CHECK_FALSE(reported[0].hunter);
    CHECK(reported[1].hunter);
    CHECK(reported[0].lessons == evo::lesson_count(curriculum));
    CHECK(reported[0].report.before == taught.before);
    CHECK(reported[0].report.after == taught.after);
    CHECK(reported[0].report.after < reported[0].report.before);
}

TEST_CASE(
    "a habitat's school holds a class per seed, from that seed's founders, and reports each as it ends") {
    const evo::Course course{evo::Habitat::maze, 30, 10, 10};
    std::vector<std::uint32_t> seeds;
    std::size_t graduated = 0;
    const auto record =
        evo::school::hold_school(course, 6, 2, evo::school::Schools::none,
                                 [&](std::uint32_t seed, const std::optional<evo::Graduate> &graduate) {
                                     seeds.push_back(seed);
                                     graduated += graduate.has_value();
                                 });
    CHECK(seeds == std::vector<std::uint32_t>{6, 7});
    CHECK(record.course.habitat == evo::Habitat::maze);
    CHECK(record.course.class_seconds == 30);
    REQUIRE(record.graduates.size() == 2);
    CHECK(graduated == 2);
    CHECK(record.graduates[0].seed == 6);
    CHECK(record.graduates[1].seed == 7);
    for (const auto &graduate : record.graduates) {
        CHECK(graduate.tribe == 0);
        CHECK(graduate.won + graduate.level + graduate.lost == evo::exam_duels);
    }
    const auto founders = evo::school::grazer_founders(7, evo::school::Schools::none);
    const auto alone = evo::hold_class(course, 7, founders);
    REQUIRE(alone);
    CHECK(alone->brain.genome() == record.graduates[1].brain.genome());
    CHECK(alone->eaten == record.graduates[1].eaten);

    CHECK_THROWS_WITH_AS(evo::school::hold_school(course, 1, 0, evo::school::Schools::none),
                         "A school needs at least one class", std::invalid_argument);
}
