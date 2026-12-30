#include "demo/application.h"
#include "demo/testing/scenes.h"
#include "demo/testing/smoothed_paths.h"

#include <kinetra/simulation/physics.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
using demo::Agent;
using demo::Scenario;
using demo::Showcase;
using demo::Simulation;
using demo::Turn;
using demo::testing::arena;
using demo::testing::deepest_overlap;
using demo::testing::max_penetration;
using demo::testing::mover;
using demo::testing::position;
using demo::testing::tick;
using demo::testing::wall;
using kinetra::Body;
using kinetra::Vec2;

constexpr float at_stop = 0.7f;
}

TEST_CASE("an agent that holds on arrival stays at its goal until it is commanded again") {
    auto scene = arena({{-10, 0}});
    scene.set_showcase(Showcase::shuttle({{{-10, 0}, {10, 0}}}, Turn::alone, 1000));
    const auto &agent = scene.population().agents().front();
    CHECK_FALSE(agent.holding());
    CHECK(agent.goal() == Vec2{10, 0});
    for (int t = 0; t < 120 * 8 && !agent.holding(); ++t)
        scene.update(tick, {});
    REQUIRE(agent.holding());
    CHECK(agent.wandering());
    CHECK(agent.route().empty());
    for (int t = 0; t < 120 * 5; ++t)
        scene.update(tick, {});
    CHECK(agent.holding());
    CHECK(kinetra::length(position(scene, 0) - Vec2{10, 0}) < at_stop);

    scene.command_agent(0, {0, 5});
    CHECK_FALSE(agent.holding());
    CHECK_FALSE(agent.wandering());
}

TEST_CASE("a holding agent whose leg runs out of time holds where it stands") {
    auto scene = arena({{-10, 0}});
    scene.arrange({scene.bodies().world().body(0), scene.bodies().world().body(1)}, 0,
                  {wall({0, -14.5f}, {23, 0.5f}), wall({0, 14.5f}, {23, 0.5f}), wall({-22.5f, 0}, {0.5f, 14}),
                   wall({22.5f, 0}, {0.5f, 14}), wall({0, 0}, {0.5f, 14})},
                  {{-22, -14}, {22, 14}});
    scene.set_showcase(Showcase::shuttle({{{-10, 0}, {10, 0}}}, Turn::alone, 1000));
    const auto &agent = scene.population().agents().front();
    for (int t = 0; t < 120 * 21 && !agent.holding(); ++t)
        scene.update(tick, {});
    REQUIRE(agent.holding());
    CHECK(position(scene, 0).x < 0);
    CHECK(kinetra::length(agent.goal() - position(scene, 0)) < at_stop);
}

TEST_CASE("agents that turn together wait for the last one and turn in the same tick") {
    auto scene = arena({{-5, 4}, {-10, -4}});
    scene.set_showcase(Showcase::shuttle({{{-5, 4}, {5, 4}}, {{-10, -4}, {10, -4}}}, Turn::together, 2));
    const auto agents = scene.population().agents();
    int first_held = -1, second_held = -1, turned = -1;
    for (int t = 0; t < 120 * 20 && turned < 0; ++t) {
        scene.update(tick, {});
        if (first_held < 0 && agents[0].holding())
            first_held = t;
        if (second_held < 0 && agents[1].holding())
            second_held = t;
        if (second_held >= 0 && !agents[0].holding()) {
            CHECK_FALSE(agents[1].holding());
            turned = t;
        }
    }
    REQUIRE(first_held >= 0);
    REQUIRE(second_held > first_held + 120);
    REQUIRE(turned >= 0);
    CHECK(std::abs(float(turned - second_held) * tick - 2) <= 2 * tick);
    CHECK(agents[0].goal() == Vec2{-5, 4});
    CHECK(agents[1].goal() == Vec2{-10, -4});
}

TEST_CASE("agents that turn alone each turn after their own pause") {
    auto scene = arena({{-5, 4}, {-10, -4}});
    scene.set_showcase(Showcase::shuttle({{{-5, 4}, {5, 4}}, {{-10, -4}, {10, -4}}}, Turn::alone, 1));
    const auto agents = scene.population().agents();
    std::vector<int> held(2, -1), left(2, -1);
    for (int t = 0; t < 120 * 12 && (left[0] < 0 || left[1] < 0); ++t) {
        scene.update(tick, {});
        for (std::size_t i = 0; i < 2; ++i) {
            if (held[i] < 0 && agents[i].holding())
                held[i] = t;
            if (held[i] >= 0 && left[i] < 0 && !agents[i].holding())
                left[i] = t;
        }
    }
    REQUIRE(left[0] >= 0);
    REQUIRE(left[1] >= 0);
    CHECK(left[0] < held[1]);
    for (std::size_t i = 0; i < 2; ++i)
        CHECK(std::abs(float(left[i] - held[i]) * tick - 1) <= 2 * tick);
}

TEST_CASE("a group that turns together turns without the agent a user sent away, which rejoins later") {
    auto scene = arena({{-10, 4}, {-10, 0}, {-10, -4}});
    scene.set_showcase(Showcase::shuttle({{{-10, 4}, {10, 4}}, {{-10, 0}, {10, 0}}, {{-10, -4}, {10, -4}}},
                                         Turn::together, 1));
    const auto agents = scene.population().agents();
    for (int t = 0; t < 120 * 2; ++t)
        scene.update(tick, {});
    scene.command_agent(2, {-18, -12});
    int others_left = -1, released_held = -1;
    for (int t = 0; t < 120 * 20 && (others_left < 0 || released_held < 0); ++t) {
        scene.update(tick, {});
        if (released_held < 0 && agents[2].holding())
            released_held = t;
        if (others_left < 0 && agents[0].goal() == Vec2{-10, 4})
            others_left = t;
    }
    REQUIRE(others_left >= 0);
    REQUIRE(released_held >= 0);
    CHECK(others_left < released_held);
    CHECK(agents[1].goal() == Vec2{-10, 0});
    CHECK(agents[2].goal() == Vec2{-18, -12});
    for (int t = 0; t < 120 * 20 && agents[2].goal() == Vec2{-18, -12}; ++t)
        scene.update(tick, {});
    const auto stop = scene.showcase().showcase()->stop(2);
    REQUIRE(stop);
    CHECK(agents[2].goal() == *stop);
    CHECK(stop->x == scene.showcase().showcase()->stop(0)->x);
    CHECK(stop->x == scene.showcase().showcase()->stop(1)->x);
}

TEST_CASE("after CLICK SETS GOAL a shuttle takes its agents back as they hold, and they turn in step") {
    auto scene = arena({{-10, 4}, {-10, -4}});
    scene.set_showcase(Showcase::shuttle({{{-10, 4}, {10, 4}}, {{-10, -4}, {10, -4}}}, Turn::together, 0.5f));
    const auto agents = scene.population().agents();
    scene.target_agents({0, -10});
    for (int t = 0; t < 120 * 3; ++t) {
        scene.update(tick, {});
        for (const auto &agent : agents)
            CHECK((agent.holding() || agent.goal() == Vec2{0, -10}));
    }
    for (int t = 0; t < 120 * 40 && (agents[0].goal() == Vec2{0, -10} || agents[1].goal() == Vec2{0, -10});
         ++t)
        scene.update(tick, {});
    REQUIRE(agents[0].goal() == *scene.showcase().showcase()->stop(0));
    REQUIRE(agents[1].goal() == *scene.showcase().showcase()->stop(1));
    CHECK(scene.showcase().showcase()->stop(0)->x == scene.showcase().showcase()->stop(1)->x);
}

TEST_CASE("an agent that turns alone keeps its rhythm while a user sends another away") {
    auto scene = arena({{-5, 4}, {-10, -4}});
    scene.set_showcase(Showcase::shuttle({{{-5, 4}, {5, 4}}, {{-10, -4}, {10, -4}}}, Turn::alone, 1));
    const auto agents = scene.population().agents();
    scene.command_agent(1, {-18, -12});
    int held = -1, left = -1;
    for (int t = 0; t < 120 * 10 && left < 0; ++t) {
        scene.update(tick, {});
        if (held < 0 && agents[0].holding())
            held = t;
        if (held >= 0 && !agents[0].holding())
            left = t;
    }
    REQUIRE(left >= 0);
    CHECK(std::abs(float(left - held) * tick - 1) <= 2 * tick);
    CHECK(agents[1].goal() == Vec2{-18, -12});
}

TEST_CASE("roaming agents travel to seeded points inside the area, the same ones for the same seed") {
    const auto goals = [](std::uint32_t seed) {
        auto scene = arena({{-10, 0}, {10, 0}});
        scene.set_showcase(Showcase::roam(2, {{-8, -6}, {8, 6}}, 0.5f, seed));
        std::vector<Vec2> seen;
        for (int t = 0; t < 120 * 20; ++t) {
            scene.update(tick, {});
            for (const auto &agent : scene.population().agents())
                if (!agent.holding() && (seen.empty() || !(seen.back() == agent.goal())) &&
                    std::ranges::find(seen, agent.goal()) == seen.end())
                    seen.push_back(agent.goal());
        }
        return seen;
    };
    const auto first = goals(5);
    CHECK(first.size() >= 6);
    for (const auto goal : first) {
        CHECK(goal.x >= -8.f);
        CHECK(goal.x <= 8.f);
        CHECK(goal.y >= -6.f);
        CHECK(goal.y <= 6.f);
    }
    CHECK(goals(5) == first);
    CHECK_FALSE(goals(6) == first);
}

TEST_CASE("following agents keep near their slots, and a commanded one is left alone until it holds") {
    const std::vector<Vec2> square{{-8, -6}, {8, -6}, {8, 6}, {-8, 6}};
    auto showcase =
        Showcase::follow({{square, 2, 0}}, {{0, {0, 0}}, {0, {-2, 1.5f}}, {0, {-2, -1.5f}}}, true);
    std::vector<Vec2> starts;
    for (std::size_t i = 0; i < 3; ++i)
        starts.push_back(showcase.slot_target(i));
    auto scene = arena(starts);
    scene.set_showcase(std::move(showcase));
    float error = 0;
    int samples = 0;
    for (int t = 0; t < 120 * 16; ++t) {
        scene.update(tick, {});
        if (t > 120 * 2) {
            for (std::size_t i = 0; i < 3; ++i)
                error += kinetra::length(position(scene, i) - scene.showcase().showcase()->slot_target(i));
            ++samples;
        }
    }
    CHECK(error / float(3 * samples) < 2);
    CHECK(kinetra::length(scene.showcase().showcase()->lure_position(0) - Vec2{4, 6}) < 0.05f);

    scene.command_agent(1, {-18, 10});
    const auto &agent = scene.population().agents()[1];
    for (int t = 0; t < 120 * 2; ++t)
        scene.update(tick, {});
    CHECK(agent.goal() == Vec2{-18, 10});
    for (int t = 0; t < 120 * 10 && !agent.holding(); ++t)
        scene.update(tick, {});
    REQUIRE(agent.holding());
    scene.update(tick, {});
    for (int t = 0; t < 30 && agent.goal() == Vec2{-18, 10}; ++t)
        scene.update(tick, {});
    CHECK_FALSE(agent.goal() == Vec2{-18, 10});
}

TEST_CASE("a showcase command ends the passing plan agreed for the old goal") {
    const std::vector<Vec2> line{{-12, 0}, {12, 0}};
    auto showcase = Showcase::follow({{line, 2, 8}, {line, 2, 32}}, {{0, {10, 0}}, {1, {-10, 0}}}, false);
    auto scene = arena({{-15, 0}, {15, 0}});
    scene.set_passing(true);
    scene.set_showcase(std::move(showcase));
    std::vector<Vec2> goals{scene.population().agents()[0].goal(), scene.population().agents()[1].goal()};
    int formed = 0, stale = 0;
    for (int t = 0; t < 120 * 12; ++t) {
        scene.update(tick, {});
        const bool commanded = !(scene.population().agents()[0].goal() == goals[0]) ||
                               !(scene.population().agents()[1].goal() == goals[1]);
        goals = {scene.population().agents()[0].goal(), scene.population().agents()[1].goal()};
        const auto events = scene.passing().events();
        const bool formed_now = std::ranges::any_of(events, [](const kinetra::PassingEvent &event) {
            return event.kind == kinetra::PassingEventKind::formed;
        });
        formed += formed_now;
        stale += commanded && !scene.passing().plans().empty() && !formed_now;
    }
    CHECK(formed > 0);
    CHECK(stale == 0);
}

TEST_CASE("a scene in Terrain refuses a showcase, and a dormant agent waits for its leg") {
    Simulation terrain(1, 7);
    CHECK_THROWS_AS(terrain.set_showcase(Showcase::roam(1, {{-1, -1}, {1, 1}}, 1, 0)), std::invalid_argument);

    auto showcase = Showcase::shuttle({{{-10, 0}, {10, 0}}}, Turn::together, 0);
    std::vector<Agent> agents{Agent({}, 0, {-10, 0})};
    agents.front().hold_on_arrival();
    CHECK(showcase.update(tick, agents).empty());
    CHECK(showcase.stop(0) == Vec2{-10, 0});
    Body body = mover({-10, 0});
    agents.front().update_visibility({{-20, -20}, {20, 20}}, body);
    REQUIRE(agents.front().active());
    const auto commanded = showcase.update(tick, agents);
    REQUIRE(commanded.size() == 1);
    CHECK(showcase.stop(0) == Vec2{10, 0});
    CHECK(agents.front().goal() == Vec2{10, 0});
    CHECK_THROWS_AS(showcase.update(-tick, agents), std::invalid_argument);
}

TEST_CASE("showcase scripts reject what they cannot run") {
    CHECK_THROWS_AS(Showcase::shuttle({{{0, 0}}}, Turn::alone, 1), std::invalid_argument);
    CHECK_THROWS_AS(Showcase::shuttle({{{0, 0}, {1, 0}}}, Turn::alone, -1), std::invalid_argument);
    CHECK_THROWS_AS(Showcase::roam(1, {{1, 0}, {0, 1}}, 1, 0), std::invalid_argument);
    CHECK_THROWS_AS(Showcase::follow({{{{0, 0}}, 1, 0}}, {}, false), std::invalid_argument);
    CHECK_THROWS_AS(Showcase::follow({{{{0, 0}, {1, 0}}, 1, 0}}, {{1, {}}}, false), std::invalid_argument);
    auto scene = arena({{-10, 0}});
    CHECK_THROWS_AS(scene.set_showcase(Showcase::roam(2, {{-1, -1}, {1, 1}}, 1, 0)), std::invalid_argument);
    CHECK_FALSE(scene.showcase().showcase());
    scene.set_showcase(Showcase::roam(1, {{-1, -1}, {1, 1}}, 1, 0));
    CHECK(scene.showcase().showcase());
    const auto body = scene.population().agents().front().body();
    scene.place_agents(std::vector{body}, 7);
    CHECK_FALSE(scene.showcase().showcase());
}

std::vector<Agent> holding_agents(const std::vector<Vec2> &homes) {
    std::vector<Agent> agents;
    for (std::size_t i = 0; i < homes.size(); ++i) {
        agents.emplace_back(kinetra::BodyHandle{}, i, homes[i]);
        agents.back().update_visibility({{-50, -50}, {50, 50}}, mover(homes[i]));
        agents.back().hold_on_arrival();
    }
    return agents;
}

TEST_CASE("showcase legs count the time held, give a held agent back and skip a dormant one") {
    auto agents = holding_agents({{0, 0}, {5, 0}});
    demo::ShowcaseLegs legs(2, 0.5f);
    REQUIRE(legs.size() == 2);
    legs.release(1);
    legs.begin(0.25f, agents);
    CHECK(legs.held(0) == 0.75f);
    CHECK_FALSE(legs.released(1));

    legs.send(0, agents[0], [] { return Vec2{3, 3}; });
    CHECK(agents[0].goal() == Vec2{3, 3});
    CHECK(legs.held(0) == 0);
    REQUIRE(legs.commanded().size() == 1);
    CHECK(legs.commanded()[0] == 0);
    legs.begin(0.25f, agents);
    CHECK(legs.commanded().empty());
    CHECK(legs.held(0) == 0);
    CHECK(legs.held(1) == 1);

    std::vector<Agent> dormant{Agent({}, 0, {0, 0})};
    demo::ShowcaseLegs one(1, 2);
    bool asked = false;
    one.send(0, dormant[0], [&] {
        asked = true;
        return Vec2{1, 1};
    });
    CHECK_FALSE(asked);
    CHECK(one.commanded().empty());
    CHECK(one.held(0) == 2);
    CHECK_THROWS_AS(one.held(1), std::out_of_range);
    CHECK_THROWS_AS(one.release(1), std::out_of_range);
}

TEST_CASE("a shuttle script turns its owned agents together, or each one alone after the pause") {
    const std::vector<std::vector<Vec2>> stops{{{-5, 4}, {5, 4}}, {{-5, -4}, {5, -4}}};
    auto agents = holding_agents({{-5, 4}, {-5, -4}});

    demo::ShuttleScript together(stops, Turn::together, 1);
    demo::ShowcaseLegs legs(2, together.pause());
    CHECK(together.agent_count() == 2);
    CHECK(together.stop(1) == Vec2{-5, -4});
    legs.begin(0, agents);
    legs.release(1);
    together.update(0, agents, legs);
    REQUIRE(legs.commanded().size() == 1);
    CHECK(together.stop(0) == Vec2{5, 4});
    CHECK(agents[0].goal() == Vec2{5, 4});
    CHECK(together.stop(1) == Vec2{-5, -4});
    CHECK_THROWS_AS(together.stop(2), std::out_of_range);

    agents = holding_agents({{-5, 4}, {-5, -4}});
    demo::ShuttleScript alone(stops, Turn::alone, 1);
    demo::ShowcaseLegs own(2, 0);
    own.begin(1, agents);
    own.send(1, agents[1], [] { return Vec2{5, -4}; });
    own.begin(0, agents);
    alone.update(0, agents, own);
    REQUIRE(own.commanded().size() == 1);
    CHECK(own.commanded()[0] == 0);
    CHECK(alone.stop(0) == Vec2{5, 4});
    CHECK(alone.stop(1) == Vec2{-5, -4});

    CHECK_THROWS_AS(demo::ShuttleScript({{{0, 0}, {1, 0}}}, Turn::alone, -1), std::invalid_argument);
    CHECK_THROWS_AS(demo::ShuttleScript({{{0, 0}}}, Turn::alone, 1), std::invalid_argument);
}

TEST_CASE("a roam script draws its points from its seed, and a copy draws the same ones") {
    const kinetra::Aabb area{{-8, -6}, {8, 6}};
    auto agents = holding_agents({{0, 0}, {1, 0}});
    demo::RoamScript script(2, area, 0.5f, 5);
    CHECK(script.agent_count() == 2);
    auto copy = script;
    auto copy_agents = agents;
    demo::ShowcaseLegs legs(2, script.pause()), copy_legs(2, copy.pause());
    legs.begin(0, agents);
    script.update(0, agents, legs);
    copy_legs.begin(0, copy_agents);
    copy.update(0, copy_agents, copy_legs);
    REQUIRE(legs.commanded().size() == 2);
    for (std::size_t i = 0; i < 2; ++i) {
        CHECK(agents[i].goal() == copy_agents[i].goal());
        CHECK(agents[i].goal().x >= area.min.x);
        CHECK(agents[i].goal().x <= area.max.x);
        CHECK(agents[i].goal().y >= area.min.y);
        CHECK(agents[i].goal().y <= area.max.y);
    }
    CHECK_FALSE(agents[0].goal() == agents[1].goal());
    CHECK_THROWS_AS(demo::RoamScript(1, {{1, 0}, {0, 1}}, 1, 0), std::invalid_argument);
}

TEST_CASE("a follow script moves its lures and sends the owned agents to their slots every quarter second") {
    const std::vector<Vec2> line{{0, 0}, {10, 0}};
    demo::FollowScript script({{line, 2, 1}}, {{0, {0, 1}}, {0, {0, -1}}}, false);
    CHECK(script.agent_count() == 2);
    CHECK(script.lure_position(0) == Vec2{1, 0});
    CHECK(script.slot_target(0) == Vec2{2, 1});
    auto agents = holding_agents({{1, 1}, {1, -1}});
    demo::ShowcaseLegs legs(2, 0);
    legs.release(1);
    agents[1].retarget({9, 9});
    legs.begin(0, agents);
    script.update(0, agents, legs);
    REQUIRE(legs.commanded().size() == 1);
    CHECK(agents[0].goal() == Vec2{2, 1});
    CHECK(agents[1].goal() == Vec2{9, 9});
    legs.begin(0.125f, agents);
    script.update(0.125f, agents, legs);
    CHECK(legs.commanded().empty());
    CHECK(script.lure_position(0) == Vec2{1.25f, 0});
    legs.begin(0.125f, agents);
    script.update(0.125f, agents, legs);
    CHECK(legs.commanded().size() == 1);
    CHECK_THROWS_AS(script.lure_position(1), std::out_of_range);
    CHECK_THROWS_AS(script.slot_target(2), std::out_of_range);
}

TEST_CASE(
    "a follow script with slot assignment gives agents the nearest slots and swaps only for a clear gain") {
    const std::vector<Vec2> line{{0, 0}, {10, 0}};
    demo::FollowScript script({{line, 2, 1}}, {{0, {0, 1}}, {0, {0, -1}}}, false);
    auto agents = holding_agents({{1, -1}, {1, 1}});
    demo::ShowcaseLegs legs(2, 0);
    std::vector<Vec2> positions{{1, -1}, {1, 1}};
    const auto update = [&](float dt, bool track) {
        legs.begin(dt, agents);
        script.update(dt, agents, legs, {.assign = true, .track = track, .positions = positions});
    };
    update(0, true);
    CHECK(script.slot_of(0) == 1);
    CHECK(script.slot_of(1) == 0);
    CHECK(legs.commanded().empty());
    CHECK(script.slot_position(0) == Vec2{1, -1});
    CHECK(script.slot_target(0) == Vec2{2, -1});
    CHECK(script.tracking_velocity(0, {1, -1}, 5) == Vec2{2, 0});
    CHECK(script.tracking_velocity(0, {0.5f, -1}, 5) ==
          Vec2{2 + 0.5f * demo::FollowScript::tracking_gain, 0});
    CHECK(script.tracking_velocity(0, {-50, -1}, 5) == Vec2{5, 0});
    positions = {{1.5f, 0.02f}, {1.5f, -0.02f}};
    update(0.25f, true);
    CHECK(script.slot_of(0) == 1);
    positions = {{1.5f, 0.5f}, {1.5f, -0.5f}};
    update(0.25f, true);
    CHECK(script.slot_of(0) == 0);
    CHECK(script.slot_of(1) == 1);
    positions = {{2, -1}, {2, 1}};
    update(0.25f, false);
    CHECK(script.slot_of(0) == 1);
    REQUIRE(legs.commanded().size() == 2);
    CHECK(agents[0].goal() == script.slot_target(0));
    CHECK(agents[0].goal().y == -1);
    positions = {{2, -1}};
    CHECK_THROWS_AS(update(0.25f, true), std::invalid_argument);
    positions = {{2, -1}, {NAN, 1}};
    CHECK_THROWS_AS(update(0.25f, true), std::invalid_argument);
}

TEST_CASE("slot assignment keeps each agent among its own lure's slots") {
    const std::vector<Vec2> line{{0, 0}, {10, 0}};
    const std::vector<Vec2> high{{0, 20}, {10, 20}};
    demo::FollowScript script({{line, 1, 1}, {high, 1, 1}},
                              {{0, {0, 1}}, {0, {0, -1}}, {1, {0, 1}}, {1, {0, -1}}}, false);
    const std::vector<Vec2> positions{{1, 21}, {1, 19}, {1, 19}, {1, 21}};
    auto agents = holding_agents(positions);
    demo::ShowcaseLegs legs(4, 0);
    legs.begin(0, agents);
    script.update(0, agents, legs, {.assign = true, .track = true, .positions = positions});
    CHECK(script.slot_of(0) == 0);
    CHECK(script.slot_of(1) == 1);
    CHECK(script.slot_of(2) == 3);
    CHECK(script.slot_of(3) == 2);
}

TEST_CASE("a showcase gives a slot's velocity only to the awake, holding agents its tracking script owns") {
    const std::vector<Vec2> line{{0, 0}, {10, 0}};
    auto showcase = Showcase::follow({{line, 2, 1}}, {{0, {0, 1}}, {0, {0, -1}}, {0, {-1, 0}}}, false);
    auto agents = holding_agents({{1, 1}, {1, -1}, {0, 0}});
    const std::vector<Vec2> positions{{1, 1}, {1, -1}, {0, 0}};
    CHECK_FALSE(showcase.tracking_velocity(0, agents[0], positions[0], 5));
    showcase.release(1);
    agents[1].retarget({9, 9});
    showcase.update(0, agents, {.assign = true, .track = true, .positions = positions});
    CHECK(showcase.tracking_velocity(0, agents[0], positions[0], 5) == Vec2{2, 0});
    CHECK_FALSE(showcase.tracking_velocity(1, agents[1], positions[1], 5));
    CHECK(showcase.slot_position(2) == Vec2{0, 0});
    CHECK_THROWS_AS(showcase.tracking_velocity(3, agents[0], positions[0], 5), std::out_of_range);
    showcase.update(0.25f, agents, {.assign = true, .track = false, .positions = positions});
    CHECK_FALSE(showcase.tracking_velocity(0, agents[0], positions[0], 5));
    const auto shuttle = Showcase::shuttle({{{-5, 4}, {5, 4}}}, Turn::alone, 1);
    CHECK_FALSE(shuttle.tracking_velocity(0, agents[0], positions[0], 5));
    CHECK_THROWS_AS(shuttle.slot_position(0), std::out_of_range);
}

TEST_CASE("a holding agent moves its hold point to a tracked slot, any other agent keeps its goal") {
    auto agents = holding_agents({{1, 1}});
    agents[0].hold_at({3, 4});
    CHECK(agents[0].goal() == Vec2{3, 4});
    agents[0].hold_at({NAN, 4});
    CHECK(agents[0].goal() == Vec2{3, 4});
    agents[0].retarget({9, 9});
    agents[0].hold_at({5, 5});
    CHECK(agents[0].goal() == Vec2{9, 9});
}

TEST_CASE("Swarm with slot assignment holds its slots by velocity, closer than its legs do" *
          doctest::test_suite("long")) {
    const auto slot_error = [](bool assign) {
        Simulation scene(0, 42, Scenario::swarm);
        scene.tuning().paths.slot_assignment = assign;
        const auto &showcase = *scene.showcase().showcase();
        float error = 0, deepest = 0;
        int samples = 0;
        for (int t = 0; t < 120 * 15; ++t) {
            scene.update(tick, {});
            deepest = std::max(deepest, deepest_overlap(scene));
            if (t < 120 * 5)
                continue;
            for (std::size_t i = 0; i < scene.population().agents().size(); ++i) {
                error += kinetra::length(position(scene, i) - showcase.slot_position(i));
                ++samples;
            }
        }
        CHECK(deepest < max_penetration);
        if (assign)
            for (std::size_t i = 0; i < scene.population().agents().size(); ++i) {
                CHECK(scene.population().agents()[i].holding());
                CHECK(scene.population().agents()[i].goal() == showcase.slot_position(i));
            }
        return error / float(samples);
    };
    const float legs = slot_error(false), tracked = slot_error(true);
    CHECK(tracked < 0.7f * legs);
}

TEST_CASE(
    "a follow script leaves only an agent that tracks its slot or was released without a command (#247)") {
    const std::vector<Vec2> line{{0, 0}, {10, 0}};
    const std::vector<Vec2> places{{1, 2}, {1, 0}, {1, -2}};
    const auto commanded = [&](bool assign, bool track) {
        demo::FollowScript script({{line, 2, 1}}, {{0, {0, 2}}, {0, {0, 0}}, {0, {0, -2}}}, false);
        auto agents = holding_agents(places);
        agents[1].retarget({9, 9});
        agents[2].retarget({9, 9});
        demo::ShowcaseLegs legs(3, 0);
        legs.release(2);
        legs.begin(0, agents);
        script.update(0, agents, legs, {.assign = assign, .track = track, .positions = places});
        CHECK(agents[1].goal() == script.slot_target(1));
        CHECK(agents[2].goal() == Vec2{9, 9});
        return std::vector<std::size_t>(legs.commanded().begin(), legs.commanded().end());
    };
    CHECK(commanded(false, false) == std::vector<std::size_t>{0, 1});
    CHECK(commanded(false, true) == std::vector<std::size_t>{0, 1});
    CHECK(commanded(true, false) == std::vector<std::size_t>{0, 1});
    CHECK(commanded(true, true) == std::vector<std::size_t>{1});
}

TEST_CASE("agents that walk to assigned slots turn to each other's when the assignment swaps them (#247)") {
    demo::FollowScript script({{{{0, 0}, {10, 0}}, 2, 1}}, {{0, {0, 1}}, {0, {0, -1}}}, false);
    const std::vector<Vec2> kept{{0, 1}, {0, -1}}, crossed{{0, -1}, {0, 1}};
    auto agents = holding_agents(kept);
    for (auto &agent : agents)
        agent.retarget({9, 9});
    demo::ShowcaseLegs legs(2, 0);
    const auto goals = [&](float dt, std::span<const Vec2> positions) {
        legs.begin(dt, agents);
        script.update(dt, agents, legs, {.assign = true, .track = true, .positions = positions});
        return std::pair{agents[0].goal(), agents[1].goal()};
    };
    CHECK(goals(0, kept) == std::pair{Vec2{2, 1}, Vec2{2, -1}});
    CHECK(goals(0.25f, crossed) == std::pair{Vec2{2.5f, -1}, Vec2{2.5f, 1}});
    CHECK(goals(0.25f, kept) == std::pair{Vec2{3, 1}, Vec2{3, -1}});
}

TEST_CASE("a follow script commands four times per second at every tick rate") {
    const std::vector<Vec2> line{{0, 0}, {10, 0}};
    const auto command_ticks = [&](int ticks_per_second) {
        demo::FollowScript script({{line, 2, 1}}, {{0, {0, 1}}}, false);
        auto agents = holding_agents({{1, 1}});
        demo::ShowcaseLegs legs(1, 0);
        const float dt = float(1.0 / ticks_per_second);
        std::vector<int> ticks;
        legs.begin(0, agents);
        script.update(0, agents, legs);
        REQUIRE(legs.commanded().size() == 1);
        for (int step = 1; step <= 60 * ticks_per_second; ++step) {
            legs.begin(dt, agents);
            script.update(dt, agents, legs);
            if (!legs.commanded().empty())
                ticks.push_back(step);
        }
        return ticks;
    };
    const auto reference = command_ticks(120);
    REQUIRE(reference.size() == 240);
    CHECK(reference.front() == 30);
    for (const auto rate : {60, 240, 480}) {
        CAPTURE(rate);
        const auto ticks = command_ticks(rate);
        CHECK(ticks.size() == 240);
        CHECK(ticks.back() == 60 * rate);
    }
}

TEST_CASE("a showcase answers for its script only: stops of a shuttle, lures and slots of a follow") {
    const auto shuttle = Showcase::shuttle({{{-5, 4}, {5, 4}}}, Turn::alone, 1);
    CHECK(shuttle.stop(0) == Vec2{-5, 4});
    CHECK_THROWS_AS(shuttle.stop(1), std::out_of_range);
    CHECK_THROWS_AS(shuttle.lure_position(0), std::out_of_range);
    CHECK_THROWS_AS(shuttle.slot_target(0), std::out_of_range);
    const auto roam = Showcase::roam(2, {{-1, -1}, {1, 1}}, 1, 0);
    CHECK(roam.agent_count() == 2);
    CHECK_FALSE(roam.stop(1).has_value());
    CHECK_THROWS_AS(roam.stop(2), std::out_of_range);
    const auto follow = Showcase::follow({{{{0, 0}, {10, 0}}, 2, 1}}, {{0, {0, 1}}}, false);
    CHECK_FALSE(follow.stop(0).has_value());
    CHECK(follow.lure_position(0) == Vec2{1, 0});
    CHECK(follow.slot_target(0) == Vec2{2, 1});
}

TEST_CASE("a showcase lists what its showcase layer draws: a shuttle's stops, a follow's lure loops") {
    const auto shuttle = Showcase::shuttle({{{-5, 4}, {5, 4}, {0, -2}}, {{1, 1}, {2, 2}}}, Turn::alone, 1);
    REQUIRE(shuttle.stops(0).size() == 3);
    CHECK(shuttle.stops(0)[2] == Vec2{0, -2});
    CHECK(shuttle.stops(1).size() == 2);
    CHECK_THROWS_AS(shuttle.stops(2), std::out_of_range);
    CHECK(shuttle.lure_count() == 0);
    CHECK_THROWS_AS(shuttle.lure_loop(0), std::out_of_range);
    const auto roam = Showcase::roam(1, {{-1, -1}, {1, 1}}, 1, 0);
    CHECK(roam.stops(0).empty());
    CHECK(roam.lure_count() == 0);
    const auto follow = Showcase::follow({{{{0, 0}, {10, 0}, {10, 5}}, 2, 1}}, {{0, {0, 1}}}, false);
    CHECK(follow.stops(0).empty());
    REQUIRE(follow.lure_count() == 1);
    REQUIRE(follow.lure_loop(0).size() == 3);
    CHECK(follow.lure_loop(0)[1] == Vec2{10, 0});
    CHECK_THROWS_AS(follow.lure_loop(1), std::out_of_range);
}

TEST_CASE("every showcase scenario repeats without contact" * doctest::test_suite("long")) {
    struct Expectation {
        Scenario scenario;
        std::size_t agents;
        int legs;
        float slot_distance{};
    };
    for (const auto [scenario, agents, legs, slot_distance] :
         {Expectation{Scenario::maze, 6, 2}, Expectation{Scenario::doorway, 6, 3},
          Expectation{Scenario::corridor, 12, 2}, Expectation{Scenario::crossing, 12, 2},
          Expectation{Scenario::circle, 16, 3}, Expectation{Scenario::bottleneck, 16, 2},
          Expectation{Scenario::chaos, 40, 3}, Expectation{Scenario::fleet, 12, 1, 2},
          Expectation{Scenario::swarm, 30, 1, 3}}) {
        CAPTURE(demo::scenario_label(scenario));
        Simulation scene(0, 42, scenario);
        REQUIRE(scene.population().agents().size() == agents);
        REQUIRE(scene.showcase().showcase());
        std::vector<int> holds(agents);
        std::vector<bool> holding(agents);
        float deepest = 0, farthest_from_stop = 0, from_slots = 0;
        int slot_samples = 0;
        bool active = true;
        for (int t = 0; t < 120 * 40; ++t) {
            scene.update(tick, {});
            for (std::size_t i = 0; i < agents; ++i) {
                const auto &agent = scene.population().agents()[i];
                active = active && agent.active();
                if (agent.holding() && !holding[i]) {
                    ++holds[i];
                    if (const auto stop = scene.showcase().showcase()->stop(i))
                        farthest_from_stop =
                            std::max(farthest_from_stop, kinetra::length(position(scene, i) - *stop));
                }
                holding[i] = agent.holding();
                if (slot_distance > 0 && t >= 120 * 5) {
                    from_slots +=
                        kinetra::length(position(scene, i) - scene.showcase().showcase()->slot_target(i));
                    ++slot_samples;
                }
            }
            deepest = std::max(deepest, deepest_overlap(scene));
        }
        CHECK(active);
        CHECK(*std::ranges::min_element(holds) >= legs);
        CHECK(farthest_from_stop < at_stop);
        CHECK(deepest <= max_penetration);
        if (slot_distance > 0) {
            CHECK(from_slots / float(slot_samples) < slot_distance);
        }
    }
}

TEST_CASE("Fleet and Swarm with assigned slots hold them for good and travel with them (#247)" *
          doctest::test_suite("long")) {
    for (const auto &[scenario, slot_distance] :
         {std::pair{Scenario::fleet, 2.f}, std::pair{Scenario::swarm, 3.f}}) {
        CAPTURE(demo::scenario_label(scenario));
        Simulation scene(0, 42, scenario);
        scene.tuning().paths = demo::testing::smoothed_paths;
        const auto agents = scene.population().agents();
        const auto &showcase = *scene.showcase().showcase();
        std::vector<float> travelled(agents.size());
        float deepest = 0, from_slots = 0;
        int samples = 0, held = 0;
        for (int t = 0; t < 120 * 40; ++t) {
            scene.update(tick, {});
            deepest = std::max(deepest, deepest_overlap(scene));
            if (t < 120 * 5)
                continue;
            for (std::size_t i = 0; i < agents.size(); ++i) {
                from_slots += kinetra::length(position(scene, i) - showcase.slot_target(i));
                travelled[i] += kinetra::length(scene.bodies().body(agents[i].body()).velocity) * tick;
                held += agents[i].holding();
                ++samples;
            }
        }
        CHECK(held == samples);
        CHECK(from_slots / float(samples) < slot_distance);
        CHECK(*std::ranges::min_element(travelled) > 50);
        CHECK(deepest <= max_penetration);
    }
}

TEST_CASE(
    "Fleet as it starts holds its slots more than a tenth closer than on legs, without contact (#247)") {
    struct Played {
        float slot_error{}, deepest{};
        int fewest_holds{};
    };
    const auto played = [](std::optional<bool> assign) {
        Simulation scene(0, 42, Scenario::fleet);
        if (assign)
            scene.tuning().paths.slot_assignment = *assign;
        const auto agents = scene.population().agents();
        const auto &showcase = *scene.showcase().showcase();
        std::vector<int> holds(agents.size());
        std::vector<bool> holding(agents.size());
        Played result;
        int samples = 0;
        for (int t = 0; t < 120 * 20; ++t) {
            scene.update(tick, {});
            result.deepest = std::max(result.deepest, deepest_overlap(scene));
            for (std::size_t i = 0; i < agents.size(); ++i) {
                holds[i] += agents[i].holding() && !holding[i];
                holding[i] = agents[i].holding();
                if (t < 120 * 5)
                    continue;
                result.slot_error += kinetra::length(position(scene, i) - showcase.slot_position(i));
                ++samples;
            }
        }
        result.slot_error /= float(samples);
        result.fewest_holds = *std::ranges::min_element(holds);
        return result;
    };
    const auto usual = played(std::nullopt), legs = played(false);
    CHECK(usual.slot_error < 0.9f * legs.slot_error);
    CHECK(usual.fewest_holds == 1);
    CHECK(legs.fewest_holds >= 2);
    CHECK(usual.deepest <= max_penetration);
    CHECK(legs.deepest <= max_penetration);
}

TEST_CASE("an agent of Fleet that is sent away walks there, and then takes a slot again (#247)") {
    for (const bool assign : {true, false}) {
        CAPTURE(assign);
        Simulation scene(0, 42, Scenario::fleet);
        scene.tuning().paths.slot_assignment = assign;
        const auto &agent = scene.population().agents()[0];
        const auto &showcase = *scene.showcase().showcase();
        for (int t = 0; t < 120 * 5; ++t)
            scene.update(tick, {});
        const Vec2 away = scene.bodies().world().body(scene.bodies().player()).position + Vec2{1.5f, 0};
        scene.command_agent(0, away);
        int walked = 0;
        for (; walked < 120 * 20 && !agent.holding(); ++walked) {
            REQUIRE(agent.goal() == away);
            scene.update(tick, {});
        }
        REQUIRE(agent.holding());
        CHECK(walked > 0);
        CHECK(kinetra::length(position(scene, 0) - away) < at_stop);
        float nearest = 100;
        for (int t = 0; t < 120 * 20; ++t) {
            scene.update(tick, {});
            nearest = std::min(nearest, kinetra::length(position(scene, 0) - showcase.slot_position(0)));
        }
        CHECK(nearest < 0.5f);
    }
}

TEST_CASE("Fleet and Swarm under legacy steering keep no farther from their slots by default (#247)" *
          doctest::test_suite("long")) {
    for (const auto scenario : {Scenario::fleet, Scenario::swarm}) {
        CAPTURE(demo::scenario_label(scenario));
        const auto slot_error = [&](std::optional<bool> assign) {
            Simulation scene(0, 42, scenario);
            scene.set_reciprocal_avoidance(false);
            if (assign)
                scene.tuning().paths.slot_assignment = *assign;
            const auto &showcase = *scene.showcase().showcase();
            float error = 0, deepest = 0;
            for (int t = 0; t < 120 * 40; ++t) {
                scene.update(tick, {});
                deepest = std::max(deepest, deepest_overlap(scene));
                if (t >= 120 * 5)
                    for (std::size_t i = 0; i < scene.population().agents().size(); ++i)
                        error += kinetra::length(position(scene, i) - showcase.slot_position(i));
            }
            CHECK(deepest <= max_penetration);
            return error;
        };
        CHECK(slot_error(std::nullopt) < slot_error(false));
    }
}
