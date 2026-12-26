#include "demo/application.h"
#include "demo/debug/choices.h"
#include "demo/testing/scenes.h"
#include "demo/world/scene_layout.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
constexpr double tick = demo::testing::frame_seconds;
}

TEST_CASE("the catalog lists thirteen scenarios in launcher order with their CLI names") {
    const std::vector<std::string> names{"terrain",  "gravity", "maze",       "doorway", "corridor",
                                         "crossing", "circle",  "bottleneck", "chaos",   "fleet",
                                         "swarm",    "rally",   "rush-hour"};
    const auto labels = demo::scenario_labels();
    REQUIRE(labels.size() == names.size());
    for (std::size_t index = 0; index < names.size(); ++index) {
        const auto scenario = demo::scenario_at(index);
        CHECK(static_cast<std::size_t>(scenario) == index);
        CHECK(demo::parse_scenario(names[index]) == scenario);
        CHECK(demo::scenario_label(scenario) == labels[index]);
        std::string upper = names[index];
        std::ranges::transform(upper, upper.begin(),
                               [](unsigned char c) { return c == '-' ? ' ' : char(std::toupper(c)); });
        CHECK(labels[index] == upper);
    }
    CHECK(
        demo::scenario_choices() ==
        "terrain|gravity|maze|doorway|corridor|crossing|circle|bottleneck|chaos|fleet|swarm|rally|rush-hour");
    CHECK_THROWS_AS(demo::scenario_at(names.size()), std::out_of_range);
    CHECK_THROWS_AS(demo::parse_scenario("MAZE"), std::invalid_argument);
}

TEST_CASE("each built-in layout builds its scene's bodies: frame, walls, player, props and agents") {
    const std::vector<std::pair<demo::Scenario, std::pair<std::size_t, std::size_t>>> scenes{
        {demo::Scenario::gravity, {0, 0}},     {demo::Scenario::maze, {43, 6}},
        {demo::Scenario::doorway, {2, 6}},     {demo::Scenario::corridor, {2, 12}},
        {demo::Scenario::crossing, {4, 12}},   {demo::Scenario::circle, {0, 16}},
        {demo::Scenario::bottleneck, {2, 16}}, {demo::Scenario::chaos, {5, 40}},
        {demo::Scenario::fleet, {2, 12}},      {demo::Scenario::swarm, {1, 30}},
        {demo::Scenario::rally, {6, 40}},      {demo::Scenario::rush_hour, {4, 0}}};
    for (const auto &[scenario, counts] : scenes) {
        CAPTURE(demo::scenario_label(scenario));
        const auto layout = demo::builtin_layout(scenario);
        CHECK(layout.walls.size() == counts.first);
        CHECK(layout.homes.size() == counts.second);
        CHECK(layout.props == (scenario == demo::Scenario::gravity));
        const bool scripted = scenario != demo::Scenario::gravity && scenario != demo::Scenario::rush_hour;
        CHECK(layout.script.has_value() == scripted);
        CHECK(layout.rules.empty() == (scenario != demo::Scenario::rush_hour));
        const demo::Simulation scene(48, 42, scenario);
        const auto &world = scene.bodies().world();
        const auto walls = scene.streamer().handles();
        REQUIRE(walls.size() == 4 + layout.walls.size() + (layout.props ? 2 : 0));
        for (std::size_t index = 0; index < layout.walls.size(); ++index) {
            const auto &wall = layout.walls[index];
            const auto &body = world.body(walls[4 + index]);
            CHECK(body.motion == kinetra::Motion::fixed);
            CHECK(body.position.x == wall.center.x);
            CHECK(body.position.y == wall.center.y);
            if (wall.shape == demo::Wall::Shape::box) {
                CHECK(body.shape == kinetra::Shape::box);
                CHECK(body.half_extents.x == wall.half_size.x);
                CHECK(body.half_extents.y == wall.half_size.y);
            } else {
                CHECK(body.shape == kinetra::Shape::circle);
                CHECK(body.radius == wall.radius);
            }
        }
        CHECK(scene.bodies().moving_count() == 1 + (layout.props ? 6 : 0) + layout.homes.size());
        const auto &player = world.body(scene.bodies().player());
        CHECK(player.position.x == layout.player.x);
        CHECK(player.position.y == layout.player.y);
        const auto agents = scene.population().agents();
        REQUIRE(agents.size() == layout.homes.size());
        for (std::size_t index = 0; index < agents.size(); ++index) {
            CHECK(agents[index].home().x == layout.homes[index].x);
            CHECK(agents[index].home().y == layout.homes[index].y);
            CHECK(world.body(agents[index].body()).radius == layout.radius);
        }
        CHECK(scene.showcase().showcase().has_value() == layout.script.has_value());
    }
    CHECK_THROWS_AS(demo::builtin_layout(demo::Scenario::terrain), std::invalid_argument);
    const auto rally = demo::builtin_layout(demo::Scenario::rally);
    CHECK_THROWS_AS(demo::build_showcase(*rally.script, rally.homes.size() - 1, 1), std::invalid_argument);
    const auto swarm = demo::builtin_layout(demo::Scenario::swarm);
    CHECK_THROWS_AS(demo::build_showcase(*swarm.script, swarm.homes.size() + 1, 1), std::invalid_argument);
}

TEST_CASE("Under the guarantee Swarm's agents start apart and every other showcase starts as before") {
    demo::GeometrySettings guaranteed;
    guaranteed.guaranteed_avoidance = true;
    const float clearance = demo::MotionTuning{}.clearance;
    for (std::size_t index = 0; index < demo::scenario_labels().size(); ++index) {
        const auto scenario = demo::scenario_at(index);
        if (scenario == demo::Scenario::terrain)
            continue;
        CAPTURE(demo::scenario_label(scenario));
        const auto off = demo::builtin_layout(scenario);
        const auto on = demo::builtin_layout(scenario, guaranteed);
        CHECK(on.walls == off.walls);
        CHECK(on.radius == off.radius);
        CHECK((on.homes == off.homes) == (scenario != demo::Scenario::swarm));
        const demo::Simulation scene(0, 42, scenario, 1, guaranteed);
        CHECK(scene.tuning().motion.geometry.guaranteed_avoidance);
        const auto agents = scene.population().agents();
        REQUIRE(agents.size() == on.homes.size());
        for (std::size_t i = 0; i < agents.size(); ++i) {
            const auto &body = scene.bodies().body(agents[i].body());
            CHECK(body.position == on.homes[i]);
            const auto extent = kinetra::bounds(body);
            const auto &area = demo::Simulation::scenario_area;
            CHECK((extent.min.x > area.min.x && extent.min.y > area.min.y));
            CHECK((extent.max.x < area.max.x && extent.max.y < area.max.y));
            for (std::size_t j = 0; j < i; ++j)
                CHECK(kinetra::distance(on.homes[i], on.homes[j]) >= 2 * on.radius + clearance);
        }
    }
}

TEST_CASE("Under the guarantee Swarm follows the same slots from a start clear of its wall and player") {
    demo::GeometrySettings free, guaranteed;
    free.guaranteed_avoidance = false;
    guaranteed.guaranteed_avoidance = true;
    const auto off = demo::builtin_layout(demo::Scenario::swarm, free);
    const auto on = demo::builtin_layout(demo::Scenario::swarm, guaranteed);
    CHECK(on.player == off.player);
    REQUIRE(on.homes.size() == off.homes.size());
    REQUIRE((on.script && off.script));
    const auto followed = demo::build_showcase(*on.script, on.homes.size(), 1);
    for (std::size_t i = 0; i < on.homes.size(); ++i) {
        CAPTURE(i);
        CHECK(followed.slot_target(i) == off.homes[i]);
    }
    const demo::Simulation scene(0, 42, demo::Scenario::swarm, 1, guaranteed);
    const auto &world = scene.bodies().world();
    for (const auto &agent : scene.population().agents()) {
        const auto &body = scene.bodies().body(agent.body());
        CHECK_FALSE(kinetra::collide(body, world.body(scene.bodies().player())));
        for (const auto wall : scene.streamer().handles())
            CHECK_FALSE(kinetra::collide(body, world.body(wall)));
    }
}

TEST_CASE("A simulation takes the geometry settings it is given in every scenario") {
    demo::GeometrySettings chosen;
    chosen.exact_predicates = true;
    chosen.rotational_sweep = true;
    chosen.guaranteed_avoidance = true;
    chosen.guarantee_mutation = kinetra::GuaranteeMutation::drop_hard_constraint;
    for (std::size_t index = 0; index < demo::scenario_labels().size(); ++index) {
        const auto scenario = demo::scenario_at(index);
        CAPTURE(demo::scenario_label(scenario));
        const demo::Simulation given(4, 42, scenario, 1, chosen);
        const auto &geometry = given.tuning().motion.geometry;
        CHECK(geometry.exact_predicates);
        CHECK(geometry.rotational_sweep);
        CHECK(geometry.guaranteed_avoidance);
        CHECK(geometry.guarantee_mutation == kinetra::GuaranteeMutation::drop_hard_constraint);
    }
}

TEST_CASE("Gravity drops the authored bodies with Debug Mode off") {
    demo::Application application(48, 42, demo::Scenario::gravity);
    demo::DebugChoices choices;
    const auto &scene = application.simulation();
    REQUIRE(scene.bodies().moving_count() == 7);
    CHECK(scene.population().agents().empty());
    const float start_y = scene.bodies().world().body(1).position.y;
    kinetra::Camera2D camera;
    for (int frame = 0; frame < 60; ++frame) {
        demo::FrameCommands commands;
        choices.apply(commands, false, false, 0);
        application.advance(tick, commands, camera);
    }
    CHECK(scene.bodies().world().gravity.y < 0);
    CHECK(scene.bodies().world().body(1).position.y < start_y - 0.5f);
    CHECK(scene.streamer().terrain().chunks().empty());
}

TEST_CASE("Maze keeps its walls and route through resize and Ghost movement") {
    demo::Simulation scene(48, 42, demo::Scenario::maze);
    const kinetra::Vec2 goal{16, 8};
    REQUIRE(scene.walk_to(goal));
    CHECK(scene.walker().route().size() >= 4);
    REQUIRE(scene.walker().goal());
    CHECK(kinetra::length(*scene.walker().goal() - goal) < 1);
    const auto bodies = scene.bodies().world().bodies().size();
    std::vector<kinetra::Aabb> walls;
    for (const auto wall : scene.streamer().handles())
        walls.push_back(kinetra::bounds(scene.bodies().world().body(wall)));
    const auto check_walls = [&] {
        REQUIRE(scene.bodies().world().bodies().size() == bodies);
        REQUIRE(scene.streamer().handles().size() == walls.size());
        for (std::size_t index = 0; index < walls.size(); ++index) {
            const auto wall = kinetra::bounds(scene.bodies().world().body(scene.streamer().handles()[index]));
            CHECK(kinetra::length(wall.min - walls[index].min) == 0);
            CHECK(kinetra::length(wall.max - walls[index].max) == 0);
        }
    };

    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    scene.stream(camera);
    for (int frame = 0; frame < 30; ++frame)
        scene.update(static_cast<float>(tick), {});
    REQUIRE(scene.walker().goal());

    camera.viewport = {480, 280};
    scene.stream(camera);
    check_walls();
    REQUIRE(scene.walker().goal());
    CHECK(kinetra::length(*scene.walker().goal() - goal) < 1);
    REQUIRE(scene.walk_to(goal));
    CHECK(scene.walker().route().size() >= 4);

    scene.set_following(false);
    camera.position = {100, 100};
    scene.stream(camera);
    CHECK_FALSE(scene.teleport(camera.position));
    check_walls();
    CHECK(scene.streamer().preview().chunks().empty());
    CHECK(scene.streamer().terrain().chunks().empty());

    for (int frame = 0; frame < 120 * 45 && scene.walker().goal(); ++frame)
        scene.update(static_cast<float>(tick), {});
    CHECK(kinetra::length(scene.bodies().world().body(scene.bodies().player()).position - goal) < 1);
}

TEST_CASE("Doorway starts opposing agents, brings them back and applies both avoidance modes") {
    demo::Application application(0, 42, demo::Scenario::doorway);
    const auto &scene = application.simulation();
    REQUIRE(scene.population().agents().size() == 6);
    for (const auto &agent : scene.population().agents()) {
        CHECK(agent.active());
        CHECK(agent.goal().x * agent.home().x < 0);
        CHECK(agent.goal().y == agent.home().y);
    }
    const auto id = scene.population().agents().front().body();
    const auto start = scene.bodies().world().body(id).position;
    kinetra::Camera2D camera;
    for (int frame = 0; frame < 120; ++frame)
        application.advance(tick, {}, camera);
    CHECK(scene.reciprocal_avoidance());
    CHECK(scene.bodies().world().body(id).position.x > start.x + 1);
    const auto crossed = [&] {
        return std::ranges::any_of(scene.population().agents(), [&](const demo::Agent &agent) {
            return agent.home().x < 0 && scene.bodies().world().body(agent.body()).position.x > 1;
        });
    };
    for (int frame = 0; frame < 1200 && !crossed(); ++frame)
        application.advance(tick, {}, camera);
    CHECK(crossed());
    const auto home = [&] {
        return std::ranges::all_of(scene.population().agents(), [&](const demo::Agent &agent) {
            return agent.holding() &&
                   kinetra::length(scene.bodies().world().body(agent.body()).position - agent.home()) < 0.7f;
        });
    };
    for (int frame = 0; frame < 120 * 20 && !home(); ++frame)
        application.advance(tick, {}, camera);
    CHECK(home());

    demo::FrameCommands commands;
    commands.reciprocal_avoidance = false;
    application.advance(tick, commands, camera);
    CHECK_FALSE(scene.reciprocal_avoidance());
}

TEST_CASE("Rush Hour's doors, stops and entrances leave room for a crowd (#911)") {
    const auto layout = demo::builtin_layout(demo::Scenario::rush_hour);
    const auto doors = demo::scene_doors(layout);
    REQUIRE(doors.size() == 1);
    const auto &door = doors.front().body;
    constexpr float passable_everywhere = 2.8f;
    CHECK(2 * std::max(door.half_extents.x, door.half_extents.y) >= passable_everywhere);
    auto across = layout.walls;
    std::ranges::sort(across, {}, [](const demo::Wall &wall) { return wall.center.x; });
    int gaps = 0;
    for (std::size_t i = 1; i < across.size(); ++i) {
        const float gap =
            across[i].center.x - across[i].half_size.x - (across[i - 1].center.x + across[i - 1].half_size.x);
        if (gap > 0.01f) {
            ++gaps;
            CHECK(gap >= passable_everywhere);
        }
    }
    CHECK(gaps == 1);
    std::size_t groups = 0;
    for (const auto &rule : layout.rules) {
        if (rule.open)
            continue;
        ++groups;
        CHECK(rule.enter.leave);
        for (const auto stop : rule.enter.stops)
            CHECK(kinetra::distance(stop, door.position) >= 1.2f);
        for (const auto &wall : demo::scene_walls(layout))
            CHECK_FALSE(rule.enter.area.overlaps(kinetra::bounds(wall)));
    }
    CHECK(groups == 2);
}

TEST_CASE(
    "Rush Hour lets everyone through by both ways, never fills up, and its door keeps its seconds (#911)" *
    doctest::test_suite("long")) {
    struct Run {
        bool reciprocal;
        int rate, seconds, openings;
    };
    for (const auto &[reciprocal, rate, seconds, openings] :
         {Run{true, 120, 180, 7}, Run{false, 120, 180, 7}, Run{true, 60, 360, 15}}) {
        CAPTURE(reciprocal);
        CAPTURE(rate);
        demo::Simulation scene(0, 42, demo::Scenario::rush_hour);
        scene.set_reciprocal_avoidance(reciprocal);
        const float standing_in = 2 * scene.bodies().world().contact_settings.penetration_slop;
        std::map<std::pair<std::uint32_t, std::uint32_t>, int> since;
        std::size_t most = 0;
        int longest = 0, opened = 0, through_door = 0, through_gap = 0;
        int off_schedule = 0, held = 0, longest_held = 0;
        bool open = false;
        for (int at = 0; at < rate * seconds; ++at) {
            const auto &door = scene.rules().doors().front();
            const bool occupied =
                std::ranges::any_of(scene.bodies().movers(), [&](kinetra::BodyHandle mover) {
                    return !demo::clear_of(door.body, scene.bodies().body(mover), standing_in);
                });
            scene.update(1 / float(rate), {});
            opened += door.open && !open;
            open = door.open;
            const bool due = at >= 12 * rate && (at - 12 * rate) % (24 * rate) < 12 * rate;
            held = open && !due ? held + 1 : 0;
            longest_held = std::max(longest_held, held);
            off_schedule += open != due && !(open && occupied);
            std::map<std::pair<std::uint32_t, std::uint32_t>, int> inside;
            for (const auto &traveller : scene.rules().travellers()) {
                const auto key = std::pair{traveller.body.slot, traveller.body.generation};
                const auto known = since.find(key);
                inside[key] = known == since.end() ? at : known->second;
                longest = std::max(longest, at - inside[key]);
                const auto place = scene.bodies().body(traveller.body).position;
                if (std::abs(place.y) < 0.3f)
                    ++(place.x < -4 ? through_door : through_gap);
            }
            most = std::max(most, inside.size());
            since = std::move(inside);
        }
        CHECK(opened == openings);
        CHECK(off_schedule == 0);
        CHECK(longest_held < rate * 5);
        CHECK(through_door > 0);
        CHECK(through_gap > 0);
        CHECK(most <= 60);
        CHECK(longest < rate * 40);
    }
}

TEST_CASE("Rush Hour's groups enter whole on their seconds, cross the wall and leave at their stop (#911)") {
    demo::Simulation scene(0, 42, demo::Scenario::rush_hour);
    constexpr int rate = 120;
    struct Seen {
        std::size_t rule;
        kinetra::Vec2 from, last;
    };
    std::map<std::pair<std::uint32_t, std::uint32_t>, Seen> inside;
    std::vector<std::pair<int, std::size_t>> entered;
    int left = 0;
    for (int at = 0; at < 20 * rate; ++at) {
        scene.update(1 / float(rate), {});
        std::map<std::pair<std::uint32_t, std::uint32_t>, Seen> now;
        for (const auto &traveller : scene.rules().travellers()) {
            const auto key = std::pair{traveller.body.slot, traveller.body.generation};
            const kinetra::Vec2 place = scene.bodies().body(traveller.body).position;
            const auto known = inside.find(key);
            if (known == inside.end())
                entered.emplace_back(at, traveller.rule);
            now[key] = {traveller.rule, known == inside.end() ? place : known->second.from, place};
        }
        for (const auto &[key, seen] : inside)
            if (!now.contains(key)) {
                ++left;
                CHECK(seen.from.y * seen.last.y < 0);
                CHECK(kinetra::distance(seen.last, scene.rules().rules()[seen.rule].enter.stops.back()) < 3);
            }
        inside = std::move(now);
    }
    std::vector<std::pair<int, std::size_t>> timetable;
    for (int second = 0; second < 20; ++second) {
        if (second >= 4 && (second - 4) % 7 == 0)
            timetable.insert(timetable.end(), 6, {second * rate, 0});
        if (second >= 2 && (second - 2) % 7 == 0)
            timetable.insert(timetable.end(), 10, {second * rate, 1});
    }
    std::ranges::sort(entered);
    std::ranges::sort(timetable);
    CHECK(entered == timetable);
    CHECK(left > 10);
}
