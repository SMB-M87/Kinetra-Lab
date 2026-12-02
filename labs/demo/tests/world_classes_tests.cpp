// The classes that hold a part of the scene's state, and the tick's systems: their contracts
// on their own, without a scene around them. The scene's suites and characterizations cover them in use.
#include "demo/world/body_store.h"
#include "demo/world/passing_adapter.h"
#include "demo/world/player_walker.h"
#include "demo/world/population.h"
#include "demo/world/scene.h"
#include "demo/world/selection.h"
#include "demo/world/showcase.h"
#include "demo/world/showcase_runner.h"
#include "demo/world/steering_record.h"
#include "demo/world/terrain_streamer.h"
#include "demo/world/tick.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
using demo::BodyStore;
using demo::PlayerControl;
using demo::PlayerWalker;
using demo::Population;
using demo::Selection;
using demo::SteeringRecord;
using demo::TerrainStreamer;
using kinetra::Body;
using kinetra::Vec2;

/// A body at (`x`, 0), told apart by its position.
Body at(float x) {
    Body body;
    body.position = {x, 0};
    return body;
}

/// The x of every body of `store`, in id order.
std::vector<float> xs(const BodyStore &store) {
    std::vector<float> result;
    for (const auto &body : store.world().bodies())
        result.push_back(body.position.x);
    return result;
}
} // namespace

TEST_CASE("a body store holds its movers first and makes the bodies so far movers when terrain loads") {
    BodyStore store;
    CHECK(store.add(at(0)) == 0);
    store.set_player(store.add(at(1)));
    const std::vector terrain{at(10), at(11)};
    store.load_terrain(terrain);
    CHECK(store.moving_count() == 2);
    CHECK(store.player() == 1);
    CHECK(xs(store) == std::vector<float>{0, 1, 10, 11});
    CHECK(store.movers().size() == 2);
    CHECK(store.moving_body(1).position.x == 1);
    CHECK_THROWS_AS(store.moving_body(2), std::out_of_range);
    CHECK(store.body(2).position.x == 10);
}

TEST_CASE("a body store's removal keeps the order of the rest, remaps the player and drops the terrain") {
    BodyStore store;
    for (float x : {0.f, 1.f, 2.f, 3.f})
        store.add(at(x));
    store.set_player(2);
    const std::vector terrain{at(10)};
    store.load_terrain(terrain);
    store.set_gravity({0, -2});

    const auto remap = store.remove({true, false, false, true});
    CHECK(remap[1] == 0);
    CHECK(remap[2] == 1);
    CHECK(store.player() == 1);
    CHECK(store.moving_count() == 2);
    CHECK(xs(store) == std::vector<float>{1, 2});
    CHECK(store.world().gravity == Vec2{0, -2});

    // A mover added now joins the movers when the terrain loads again.
    CHECK(store.add(at(5)) == 2);
    store.load_terrain(terrain);
    CHECK(store.moving_count() == 3);
    CHECK(xs(store) == std::vector<float>{1, 2, 5, 10});
}

TEST_CASE("a body store's keep_only drops the terrain and keeps the count until terrain loads") {
    BodyStore store;
    store.add(at(0));
    store.add(at(1));
    const std::vector terrain{at(10)};
    store.load_terrain(terrain);
    const std::vector movers{at(4), at(5), at(6)};
    store.keep_only(movers);
    CHECK(xs(store) == std::vector<float>{4, 5, 6});
    CHECK(store.moving_count() == 2);
    store.load_terrain(terrain);
    CHECK(store.moving_count() == 3);
}

TEST_CASE("a body store's arrange replaces every body") {
    BodyStore store;
    store.add(at(0));
    store.load_terrain({});
    const std::vector movers{at(1), at(2), at(3)}, terrain{at(10), at(11)};
    store.arrange(movers, 2, terrain);
    CHECK(store.moving_count() == 3);
    CHECK(store.player() == 2);
    CHECK(xs(store) == std::vector<float>{1, 2, 3, 10, 11});
}

TEST_CASE("the player's walk ends on input and at its goal, and refuses a point that is not finite") {
    kinetra::Navigation navigation;
    navigation.rebuild({{-10, -10}, {10, 10}}, {});
    PlayerWalker walker;
    CHECK_FALSE(walker.walking());
    REQUIRE(walker.walk_to({-5, 0}, {5, 0}, navigation));
    CHECK(walker.walking());
    CHECK(walker.goal() == Vec2{5, 0});
    CHECK_FALSE(walker.route().empty());

    // Standing still keeps the walk; any move or turn takes over.
    walker.yield_to(PlayerControl{});
    CHECK(walker.walking());
    walker.yield_to(PlayerControl{.turn_left = true});
    CHECK_FALSE(walker.walking());
    CHECK_FALSE(walker.goal());

    REQUIRE(walker.walk_to({-5, 0}, {5, 0}, navigation));
    const Vec2 target = walker.advance({-5, 0}, 0.1f, navigation);
    CHECK(target.x > -5);
    walker.arrive({4.8f, 0});
    CHECK_FALSE(walker.walking());

    REQUIRE(walker.walk_to({-5, 0}, {5, 0}, navigation));
    CHECK_FALSE(walker.walk_to({-5, 0}, {std::numeric_limits<float>::quiet_NaN(), 0}, navigation));
    CHECK_FALSE(walker.walking());
}

TEST_CASE("a selection picks an awake agent near a click and finds it again by its home") {
    BodyStore bodies;
    bodies.add(at(0));
    bodies.add(at(3));
    bodies.add(at(6));
    bodies.load_terrain({});
    // Agent 0 sleeps; agents 1 and 2 are awake.
    std::vector<demo::Agent> agents{{0, {0, 0}}, {1, {3, 0}}, {2, {6, 0}}};
    for (std::size_t i = 1; i < agents.size(); ++i)
        agents[i].update_visibility(kinetra::bounds(bodies.body(i)), bodies.body(i));

    Selection selection;
    CHECK_FALSE(selection.index(agents));
    CHECK_FALSE(selection.pick(agents, bodies, {0.5f, 0}));
    CHECK_FALSE(selection.pick(agents, bodies, {4.5f, 0}));
    CHECK_FALSE(selection.home());
    REQUIRE(selection.pick(agents, bodies, {6.5f, 0.5f}));
    CHECK(selection.home() == Vec2{6, 0});
    CHECK(selection.index(agents) == 2);
    CHECK(selection.holds(agents[2]));
    CHECK_FALSE(selection.holds(agents[1]));

    // The index tolerates a home a hair away; eviction's exact comparison does not.
    agents.erase(agents.begin() + 2);
    agents.emplace_back(2, Vec2{6.0005f, 0});
    CHECK(selection.index(agents) == 2);
    CHECK_FALSE(selection.holds(agents[2]));

    agents.pop_back();
    CHECK_FALSE(selection.index(agents));
    selection.clear();
    CHECK_FALSE(selection.home());
}

TEST_CASE("a terrain streamer loads the terrain within the retained area behind the movers") {
    TerrainStreamer streamer(42);
    const kinetra::Aabb retained{{-40, -40}, {40, 40}};
    REQUIRE(streamer.update(retained));
    CHECK_FALSE(streamer.update(retained));
    BodyStore bodies;
    bodies.add(at(0));
    streamer.load(retained, {{-10, -10}, {10, 10}}, bodies);
    REQUIRE_FALSE(streamer.loaded().empty());
    CHECK(bodies.moving_count() == 1);
    CHECK(bodies.world().bodies().size() == 1 + streamer.loaded().size());
    for (std::size_t i = 0; i < streamer.loaded().size(); ++i) {
        CHECK(retained.overlaps(kinetra::bounds(streamer.loaded()[i])));
        CHECK(bodies.body(1 + i).position == streamer.loaded()[i].position);
    }
    // Every loaded body is found near its own bounds.
    const auto near = streamer.loaded_near(kinetra::bounds(streamer.loaded()[0]));
    CHECK(std::find(near.begin(), near.end(), std::size_t{0}) != near.end());
}

TEST_CASE("a terrain streamer's arrange rejects an invalid area before it changes anything") {
    TerrainStreamer streamer(1);
    const std::vector walls{at(3), at(4)};
    streamer.arrange(walls, {{-10, -10}, {10, 10}});
    REQUIRE(streamer.loaded().size() == 2);
    CHECK_THROWS(streamer.arrange({at(5)}, {{1, 1}, {-1, -1}}));
    CHECK(streamer.loaded().size() == 2);
    CHECK(streamer.loaded()[1].position.x == 4);
    CHECK(streamer.loaded_near({{2.5f, -0.5f}, {3.5f, 0.5f}}).size() >= 1);
}

TEST_CASE("a steering record keeps one tick's forces and aids and forgets them on a renumbering") {
    SteeringRecord record;
    record.begin_tick(3, 1);
    CHECK_FALSE(record.records_forces());
    CHECK_FALSE(record.aided(0));
    CHECK(record.forces(0) == nullptr);
    CHECK(record.aids(0) == nullptr);

    record.record_forces(true);
    record.record_aids(demo::AidedBodies::selected);
    record.begin_tick(3, 1);
    CHECK_FALSE(record.aided(0));
    REQUIRE(record.aided(1));
    record.start_aids(1).range = 2;
    kinetra::SteerForces forces;
    forces.seek = {1, 0};
    record.set_forces(2, forces);
    record.count_limited();
    record.count_limited();
    REQUIRE(record.aids(1) != nullptr);
    CHECK(record.aids(1)->range == 2);
    REQUIRE(record.forces(2) != nullptr);
    CHECK(record.forces(2)->seek == Vec2{1, 0});
    CHECK(record.forces(1) == nullptr);
    CHECK(record.forces(3) == nullptr);
    CHECK(record.avoidance_limited() == 2);

    // A new tick starts empty; every body is aided under AidedBodies::all.
    record.record_aids(demo::AidedBodies::all);
    record.begin_tick(4, std::nullopt);
    CHECK(record.aids(1) == nullptr);
    CHECK(record.forces(2) == nullptr);
    CHECK(record.avoidance_limited() == 0);
    CHECK(record.aided(3));

    record.set_forces(0, kinetra::SteerForces{});
    record.start_aids(0);
    record.forget();
    CHECK(record.forces(0) == nullptr);
    CHECK(record.aids(0) == nullptr);

    // Switching recording off drops what was recorded.
    record.begin_tick(1, std::nullopt);
    record.set_forces(0, kinetra::SteerForces{});
    record.start_aids(0);
    record.record_forces(false);
    record.record_aids(demo::AidedBodies::none);
    CHECK(record.forces(0) == nullptr);
    CHECK(record.aids(0) == nullptr);
    CHECK_FALSE(record.aided(0));
}

TEST_CASE("the tick's systems hold the sleeping agents still through physics and steer the awake ones") {
    // Body 0 is the player, body 1 a sleeping agent that falls under gravity unless it is
    // held, body 2 an awake agent.
    BodyStore bodies;
    for (float x : {-6.f, 0.f, 6.f}) {
        Body body = at(x);
        body.motion = kinetra::Motion::controlled;
        body.radius = 0.4f;
        body.friction = 0;
        bodies.add(body);
    }
    bodies.body(1).motion = kinetra::Motion::dynamic;
    bodies.body(1).velocity = {0, -1};
    bodies.set_player(0);
    bodies.set_gravity({0, -9.81f});
    bodies.load_terrain({});
    TerrainStreamer terrain(1);
    terrain.arrange({}, {{-20, -20}, {20, 20}});
    std::vector<demo::Agent> agents{{1, {0, 0}, 3}, {2, {6, 0}, 3}};
    agents[1].update_visibility(kinetra::bounds(bodies.body(2)), bodies.body(2));
    REQUIRE_FALSE(agents[0].active());
    REQUIRE(agents[1].active());
    PlayerWalker walker;
    SteeringRecord record;
    demo::PassingAdapter passing;
    record.record_forces(true);
    record.begin_tick(bodies.moving_count(), std::nullopt);
    const demo::Tuning tuning;
    const PlayerControl control{.direction = {1, 0}};
    demo::TickContext tick{.dt = 1.f / 120,
                           .control = control,
                           .tuning = tuning,
                           .reciprocal_avoidance = true,
                           .bodies = bodies,
                           .terrain = terrain,
                           .agents = agents,
                           .walker = walker,
                           .record = record,
                           .passing = passing};
    const Body asleep = bodies.body(1);

    demo::PrepareTick{}.run(tick);
    REQUIRE(tick.snapshot.bodies.size() == 3);
    CHECK(tick.snapshot.bodies[1].motion == kinetra::Motion::fixed);
    CHECK(tick.snapshot.bodies[1].velocity == Vec2{});
    CHECK(tick.snapshot.cooperative == std::vector<bool>{false, false, true});
    CHECK(tick.snapshot.largest_speed >= tuning.motion.max_speed);

    demo::NavigateAgents{}.run(tick);
    CHECK(tick.targets.size() == 2);
    REQUIRE(tick.sleeping.size() == 1);
    CHECK(tick.sleeping[0].first == 1);
    CHECK(bodies.body(1).motion == kinetra::Motion::fixed);

    demo::SteerAgents{}.run(tick);
    demo::SteerPlayer{}.run(tick);
    CHECK(record.forces(2) != nullptr);
    CHECK(record.forces(1) == nullptr);
    // The player follows its input: no route, so nothing is recorded for it.
    CHECK(record.forces(0) == nullptr);
    CHECK(bodies.body(0).acceleration.x > 0);

    demo::StepWorld{}.run(tick);
    CHECK(bodies.body(1).position == asleep.position);
    CHECK(bodies.body(1).velocity == asleep.velocity);
    CHECK(bodies.body(1).motion == kinetra::Motion::dynamic);
    CHECK(bodies.body(0).velocity.x > 0);
}

TEST_CASE("passing plans lanes for two agents commanded head-on, and ends the plan on a cancel or "
          "when it is turned off") {
    // Body 0 is the player, bodies 1 and 2 two awake agents that travel toward each other.
    BodyStore bodies;
    for (const Vec2 position : {Vec2{0, -10}, Vec2{-5, 0}, Vec2{5, 0}}) {
        Body body;
        body.motion = kinetra::Motion::controlled;
        body.shape = kinetra::Shape::circle;
        body.position = position;
        body.radius = 0.32f;
        body.friction = 0;
        bodies.add(body);
    }
    bodies.set_player(0);
    bodies.load_terrain({});
    TerrainStreamer terrain(1);
    terrain.arrange({}, {{-20, -20}, {20, 20}});
    std::vector<demo::Agent> agents{{1, {-5, 0}, 3}, {2, {5, 0}, 3}};
    for (auto &agent : agents) {
        const auto &body = bodies.body(agent.body_id());
        agent.update_visibility(kinetra::bounds(body), body);
    }
    agents[0].retarget({8, 0});
    agents[1].retarget({-8, 0});
    PlayerWalker walker;
    SteeringRecord record;
    const demo::Tuning tuning;
    const PlayerControl control;
    demo::PassingAdapter passing;
    // Runs one tick with `passing` in its place, and returns the targets that the agents'
    // navigation set, before passing.
    const auto tick_once = [&] {
        record.begin_tick(bodies.moving_count(), std::nullopt);
        demo::TickContext tick{.dt = 1.f / 120,
                               .control = control,
                               .tuning = tuning,
                               .reciprocal_avoidance = true,
                               .bodies = bodies,
                               .terrain = terrain,
                               .agents = agents,
                               .walker = walker,
                               .record = record,
                               .passing = passing};
        demo::PrepareTick{}.run(tick);
        demo::NavigateAgents{}.run(tick);
        const auto navigated = tick.targets;
        passing.clear_events();
        passing.run(tick);
        const auto passed = tick.targets;
        demo::SteerAgents{}.run(tick);
        demo::StepWorld{}.run(tick);
        return std::pair{navigated, passed};
    };

    CHECK_FALSE(passing.on());
    for (int i = 0; i < 30; ++i) {
        const auto [navigated, passed] = tick_once();
        CHECK(passed == navigated);
    }
    CHECK(passing.plans().empty());
    CHECK(passing.events().empty());

    passing.set(true, agents);
    bool formed = false, replaced = false;
    for (int i = 0; i < 240 && !formed; ++i) {
        const auto [navigated, passed] = tick_once();
        for (const auto &event : passing.events())
            formed = formed || event.kind == kinetra::PassingEventKind::formed;
        replaced = passed != navigated;
    }
    REQUIRE(formed);
    REQUIRE(passing.plans().size() == 1);
    const auto plan = passing.plans().front();
    // Mover indices are body ids.
    CHECK(std::min(plan.movers[0], plan.movers[1]) == 1);
    CHECK(std::max(plan.movers[0], plan.movers[1]) == 2);
    CHECK(replaced);
    passing.clear_events();
    CHECK(passing.events().empty());

    // A new goal for one agent ends the plan; both agents plan their routes again, and no
    // event is recorded.
    for (int i = 0; i < 10; ++i)
        tick_once();
    REQUIRE(passing.plans().size() == 1);
    passing.clear_events();
    passing.cancel(1, agents);
    CHECK(passing.plans().empty());
    CHECK(passing.events().empty());
    CHECK(agents[0].replan_in() == 0);
    CHECK(agents[1].replan_in() == 0);

    // Turned off, passing ends its plans and steps no more.
    for (int i = 0; i < 240 && passing.plans().empty(); ++i)
        tick_once();
    REQUIRE(passing.plans().size() == 1);
    passing.set(false, agents);
    CHECK_FALSE(passing.on());
    CHECK(passing.plans().empty());
    const auto [navigated, passed] = tick_once();
    CHECK(passed == navigated);
    CHECK(passing.events().empty());
}

TEST_CASE("a showcase runner clears the passing events, sends the agents on and ends the passing plans "
          "of the agents it sends") {
    // Body 0 is the player, bodies 1 and 2 two awake agents commanded head-on, with passing on.
    BodyStore bodies;
    for (const Vec2 position : {Vec2{0, -10}, Vec2{-5, 0}, Vec2{5, 0}}) {
        Body body;
        body.motion = kinetra::Motion::controlled;
        body.shape = kinetra::Shape::circle;
        body.position = position;
        body.radius = 0.32f;
        body.friction = 0;
        bodies.add(body);
    }
    bodies.set_player(0);
    bodies.load_terrain({});
    TerrainStreamer terrain(1);
    terrain.arrange({}, {{-20, -20}, {20, 20}});
    std::vector<demo::Agent> agents{{1, {-5, 0}, 3}, {2, {5, 0}, 3}};
    for (auto &agent : agents) {
        const auto &body = bodies.body(agent.body_id());
        agent.update_visibility(kinetra::bounds(body), body);
    }
    agents[0].retarget({8, 0});
    agents[1].retarget({-8, 0});
    PlayerWalker walker;
    SteeringRecord record;
    const demo::Tuning tuning;
    const PlayerControl control;
    demo::PassingAdapter passing;
    passing.set(true, agents);
    demo::ShowcaseRunner runner;
    const auto context = [&] {
        return demo::TickContext{.dt = 1.f / 120,
                                 .control = control,
                                 .tuning = tuning,
                                 .reciprocal_avoidance = true,
                                 .bodies = bodies,
                                 .terrain = terrain,
                                 .agents = agents,
                                 .walker = walker,
                                 .record = record,
                                 .passing = passing};
    };
    // Runs one tick with the runner first, as the scene's pipeline does.
    const auto tick_once = [&] {
        record.begin_tick(bodies.moving_count(), std::nullopt);
        auto tick = context();
        runner.run(tick);
        demo::PrepareTick{}.run(tick);
        demo::NavigateAgents{}.run(tick);
        passing.run(tick);
        demo::SteerAgents{}.run(tick);
        demo::StepWorld{}.run(tick);
    };

    // Without a script the runner only clears the last tick's passing events, and a release
    // does nothing.
    CHECK_FALSE(runner.showcase().has_value());
    CHECK_NOTHROW(runner.release(7));
    bool formed = false;
    for (int i = 0; i < 240 && !formed; ++i) {
        tick_once();
        for (const auto &event : passing.events())
            formed = formed || event.kind == kinetra::PassingEventKind::formed;
    }
    REQUIRE(formed);
    REQUIRE(passing.plans().size() == 1);
    auto tick = context();
    runner.run(tick);
    CHECK(passing.events().empty());
    CHECK(passing.plans().size() == 1);

    // A script for another number of agents changes nothing.
    const auto script = [](std::size_t agent_count) {
        // Two lures that stand still at (-5, 6) and (5, 6); agent i follows lure i.
        std::vector<demo::Lure> lures{{{{-5, 6}, {5, 6}}, 0, 0}, {{{5, 6}, {-5, 6}}, 0, 0}};
        std::vector<demo::Slot> slots;
        for (std::size_t i = 0; i < agent_count; ++i)
            slots.push_back({i, {}});
        return demo::Showcase::follow(std::move(lures), std::move(slots), false);
    };
    CHECK_THROWS_AS(runner.start(script(1), agents, passing), std::invalid_argument);
    CHECK_FALSE(runner.showcase().has_value());
    CHECK(passing.plans().size() == 1);

    // Started, the script sends both agents to their lures at once: their plan ends without
    // an event and both plan their routes again.
    runner.start(script(2), agents, passing);
    REQUIRE(runner.showcase().has_value());
    CHECK(agents[0].goal() == Vec2{-5, 6});
    CHECK(agents[1].goal() == Vec2{5, 6});
    CHECK(passing.plans().empty());
    CHECK(passing.events().empty());
    CHECK(agents[0].replan_in() == 0);
    CHECK(agents[1].replan_in() == 0);
    CHECK_THROWS_AS(runner.release(2), std::out_of_range);

    // The script sends its agents again every quarter second as the ticks advance it, except
    // one released to a user's command.
    runner.release(0);
    agents[0].retarget({0, -5});
    agents[1].retarget({0, 5});
    for (int i = 0; i < 40; ++i)
        tick_once();
    CHECK(agents[0].goal() == Vec2{0, -5});
    CHECK(agents[1].goal() == Vec2{5, 6});

    // Stopped, it sends nobody; the agents keep their goals.
    runner.stop();
    CHECK_FALSE(runner.showcase().has_value());
    agents[1].retarget({0, 5});
    for (int i = 0; i < 40; ++i)
        tick_once();
    CHECK(agents[1].goal() == Vec2{0, 5});
}

TEST_CASE("a population spawns once per chunk, behind the movers, and again in a chunk it forgot") {
    // One mover far away and one terrain body behind it.
    BodyStore bodies;
    bodies.set_player(bodies.add(at(500)));
    bodies.load_terrain(std::vector{at(1000)});
    demo::Terrain terrain(5);
    terrain.update({{0, 0}, {64, 64}});
    Population population;
    const kinetra::Aabb chunk{{1, 1}, {31, 31}};

    // The first spawn drops the terrain, so the new bodies follow the mover.
    REQUIRE(population.populate_chunks(chunk, terrain, bodies, false));
    const auto first = population.agents().size();
    REQUIRE(first > 0);
    CHECK(first <= 12);
    CHECK(population.populated() == std::set<demo::Terrain::Coordinate>{{0, 0}});
    CHECK(bodies.world().bodies().size() == 1 + first);
    for (std::size_t i = 0; i < first; ++i) {
        const auto &agent = population.agents()[i];
        CHECK(agent.body_id() == 1 + i);
        CHECK_FALSE(agent.active());
        const auto position = bodies.body(agent.body_id()).position;
        CHECK(agent.home() == position);
        CHECK((position.x >= 2 && position.x <= 30 && position.y >= 2 && position.y <= 30));
    }

    // A populated chunk spawns nothing again while it stays resident.
    CHECK_FALSE(population.populate_chunks(chunk, terrain, bodies, true));
    CHECK(population.agents().size() == first);
    // Forgotten once it left the retained area, it spawns again.
    population.forget_chunks({{40, 40}, {60, 60}});
    CHECK(population.populated().empty());
    CHECK(population.populate_chunks(chunk, terrain, bodies, true));
    CHECK(population.agents().size() > first);
}

TEST_CASE("a population starts around the player's start and marks its chunks populated") {
    BodyStore bodies;
    Population population;
    population.populate_initial(3, 7, bodies);
    CHECK(population.agents().size() == 3);
    CHECK(bodies.world().bodies().size() == 3);
    CHECK(population.populated().size() == 12);
    for (const auto &agent : population.agents())
        CHECK(kinetra::distance(agent.home(), {0, -18}) >= 3);

    Population empty;
    empty.populate_initial(0, 7, bodies);
    CHECK(empty.agents().empty());
    CHECK(empty.populated().empty());
}

TEST_CASE("a population places, commands and evicts its agents") {
    // Body 0 is the player, bodies 1 to 3 movers for agents.
    BodyStore bodies;
    for (const float x : {0.f, 2.f, 4.f, 6.f})
        bodies.add(at(x));
    bodies.set_player(0);
    bodies.load_terrain({});
    demo::PassingAdapter passing;
    demo::ShowcaseRunner showcase;
    Population population;

    // A placement on the player, on terrain or twice on one body changes nothing.
    const std::vector<std::size_t> on_player{1, 0}, beyond{1, 4}, twice{1, 1}, placed{1, 2, 3};
    for (const auto &ids : {on_player, beyond, twice})
        CHECK_THROWS_AS(population.place(ids, 3, bodies, passing), std::invalid_argument);
    CHECK(population.agents().empty());
    population.place(placed, 3, bodies, passing);
    REQUIRE(population.agents().size() == 3);
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(population.agents()[i].body_id() == placed[i]);
        CHECK(population.agents()[i].home() == bodies.body(placed[i]).position);
        CHECK(population.agents()[i].active());
    }

    // An awake agent takes a command, a dormant one ignores it.
    population.wake({{1, -1}, {3, 1}}, bodies);
    CHECK(population.agents()[0].active());
    CHECK_FALSE(population.agents()[1].active());
    const Vec2 dormant_goal = population.agents()[1].goal();
    population.command_all({10, 10}, passing, showcase);
    CHECK(population.agents()[0].goal() == Vec2{10, 10});
    CHECK_FALSE(population.agents()[0].wandering());
    CHECK(population.agents()[1].goal() == dormant_goal);
    CHECK_THROWS_AS(population.command(3, {0, 0}, passing, showcase), std::out_of_range);

    // Evicting body 2 drops its agent and the selection that held it, and remaps the rest.
    Selection selection;
    REQUIRE(selection.pick(population.agents(), bodies, {4, 0}) == false); // asleep
    population.wake({{-10, -10}, {10, 10}}, bodies);
    REQUIRE(selection.pick(population.agents(), bodies, {4, 0}));
    const std::vector<bool> discard{false, false, true, false};
    const auto remap = bodies.remove(discard);
    population.evict(discard, remap, selection);
    REQUIRE(population.agents().size() == 2);
    CHECK(population.agents()[0].body_id() == 1);
    CHECK(population.agents()[1].body_id() == 2);
    CHECK(population.agents()[1].home() == Vec2{6, 0});
    CHECK_FALSE(selection.home().has_value());
}
