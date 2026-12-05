// The classes that hold a part of the scene's state, and the tick's systems: their contracts
// on their own, without a scene around them. The scene's suites and characterizations cover them in use.
#include "demo/input/commands.h"
#include "demo/simulation.h"
#include "demo/world/body_store.h"
#include "demo/world/flow_fields.h"
#include "demo/world/motion_aids.h"
#include "demo/world/passing_adapter.h"
#include "demo/world/player_walker.h"
#include "demo/world/population.h"
#include "demo/world/selection.h"
#include "demo/world/showcase.h"
#include "demo/world/showcase_runner.h"
#include "demo/world/terrain_streamer.h"
#include "demo/world/tick.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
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

/// The x of every body of `store`, in the world's order.
std::vector<float> xs(const BodyStore &store) {
    std::vector<float> result;
    for (const auto &body : store.world().bodies())
        result.push_back(body.position.x);
    return result;
}

/// The x of every mover of `store`, in mover order.
std::vector<float> mover_xs(const BodyStore &store) {
    std::vector<float> result;
    for (const auto mover : store.movers())
        result.push_back(store.body(mover).position.x);
    return result;
}
} // namespace

TEST_CASE("a body store names its movers and its terrain by handles and keeps the movers' order") {
    BodyStore store;
    const auto first = store.add_mover(at(0));
    const auto player = store.add_mover(at(1));
    store.set_player(player);
    const auto wall = store.insert_terrain(at(10));
    const auto later = store.add_mover(at(2));
    CHECK(store.moving_count() == 3);
    CHECK(store.player() == player);
    CHECK(xs(store) == std::vector<float>{0, 1, 10, 2});
    CHECK(mover_xs(store) == std::vector<float>{0, 1, 2});
    CHECK(store.mover_index(first) == 0);
    CHECK(store.mover_index(later) == 2);
    CHECK(store.moves(later));
    CHECK_FALSE(store.moves(wall));
    CHECK_FALSE(store.moves(kinetra::BodyHandle{}));
    CHECK(store.moving_body(player).position.x == 1);
    CHECK_THROWS_AS(store.moving_body(wall), std::out_of_range);
    CHECK_THROWS_AS(store.mover_index(wall), std::out_of_range);
    CHECK(store.body(wall).position.x == 10);
    CHECK_THROWS_AS(store.set_player(wall), std::invalid_argument);
    CHECK_THROWS_AS(store.remove_terrain(first), std::invalid_argument);
    CHECK(store.player() == player);
}

TEST_CASE("a body store evicts movers by swap-remove and keeps every other handle and the movers' order") {
    BodyStore store;
    std::vector<kinetra::BodyHandle> movers;
    for (float x : {0.f, 1.f, 2.f, 3.f})
        movers.push_back(store.add_mover(at(x)));
    store.set_player(movers[2]);
    const auto wall = store.insert_terrain(at(10));
    store.set_gravity({0, -2});

    store.evict(std::vector{movers[0], movers[3]});
    CHECK(store.moving_count() == 2);
    CHECK(mover_xs(store) == std::vector<float>{1, 2});
    CHECK(store.mover_index(movers[1]) == 0);
    CHECK(store.mover_index(movers[2]) == 1);
    CHECK(store.player() == movers[2]);
    CHECK_FALSE(store.world().contains(movers[0]));
    CHECK_FALSE(store.world().contains(movers[3]));
    CHECK(store.body(wall).position.x == 10);
    // Removing mover 0 moved the world's last body, the wall, into its index; mover 3 was then
    // the last body and left without moving another.
    CHECK(xs(store) == std::vector<float>{10, 1, 2});
    CHECK(store.world().gravity == Vec2{0, -2});

    // The player, terrain, a body evicted before and a repeat are refused before anything
    // changes.
    CHECK_THROWS_AS(store.evict(std::vector{movers[2]}), std::invalid_argument);
    CHECK_THROWS_AS(store.evict(std::vector{wall}), std::invalid_argument);
    CHECK_THROWS_AS(store.evict(std::vector{movers[0]}), std::invalid_argument);
    CHECK_THROWS_AS(store.evict(std::vector{movers[1], movers[1]}), std::invalid_argument);
    CHECK(xs(store) == std::vector<float>{10, 1, 2});

    // A new mover comes after the others, and terrain leaves by swap-remove too.
    const auto added = store.add_mover(at(5));
    CHECK(store.mover_index(added) == 2);
    store.remove_terrain(wall);
    CHECK(xs(store) == std::vector<float>{5, 1, 2});
    CHECK(mover_xs(store) == std::vector<float>{1, 2, 5});
}

TEST_CASE("a body store's arrange replaces every body, and every earlier handle names none") {
    BodyStore store;
    const auto old = store.add_mover(at(0));
    store.insert_terrain(at(9));
    const std::vector movers{at(1), at(2), at(3)};
    CHECK_THROWS_AS(store.arrange(movers, 3), std::invalid_argument);
    CHECK(xs(store) == std::vector<float>{0, 9});
    store.arrange(movers, 2);
    CHECK(store.moving_count() == 3);
    CHECK(store.player() == store.movers()[2]);
    CHECK(xs(store) == std::vector<float>{1, 2, 3});
    CHECK_FALSE(store.world().contains(old));
}

TEST_CASE("a trip's planner smooths its route as the path settings ask, clear of obstacles (#247)") {
    // A wall between the start and the goal: the route bends around it.
    const kinetra::Aabb area{{-10, -10}, {10, 10}};
    kinetra::Navigation navigation;
    navigation.rebuild(area, {kinetra::box_body({0, -2}, {1, 6}, kinetra::Motion::fixed)});
    const kinetra::CorridorGrid grid{area.min - Vec2{0.5f, 0.5f}, {1, 1}};
    const Vec2 from{-6, 0}, to{6, 0};
    const auto route = navigation.path(from, to);
    REQUIRE(route.size() > 1);
    int fallbacks = 0;
    // Off: Navigation::path(), bit for bit, whatever the corridor and motion.
    const auto off =
        demo::route_planning(navigation, grid, demo::PathSettings{}, demo::MotionTuning{}, 1, &fallbacks);
    CHECK(demo::route_planner(off)(from, to) == route);
    CHECK(demo::route_planner(navigation)(from, to) == route);
    // Every method ends where the route ends, and every segment from the start is clear or one
    // of the route's own.
    for (const auto method : {kinetra::PathSmoothing::shortcut, kinetra::PathSmoothing::funnel,
                              kinetra::PathSmoothing::catmull_rom, kinetra::PathSmoothing::funnel_catmull_rom,
                              kinetra::PathSmoothing::chaikin, kinetra::PathSmoothing::fillet}) {
        CAPTURE(int(method));
        const auto planning = demo::route_planning(navigation, grid, demo::PathSettings{.smoothing = method},
                                                   demo::MotionTuning{}, 1, &fallbacks);
        const auto smoothed = demo::route_planner(planning)(from, to);
        REQUIRE_FALSE(smoothed.empty());
        CHECK(smoothed.back() == route.back());
        Vec2 previous = from;
        for (const Vec2 point : smoothed) {
            CHECK(navigation.clear(previous, point));
            previous = point;
        }
    }
    CHECK(fallbacks >= 0);
    // A start inside the wall's clearance envelope departs outward as planned: smoothing
    // starts where the departure ends.
    const Vec2 pressed{-1.5f, 0};
    REQUIRE_FALSE(navigation.clear(pressed, pressed));
    const auto departing = navigation.path(pressed, to);
    REQUIRE(departing.size() > 1);
    const auto smooth = demo::route_planning(
        navigation, grid, demo::PathSettings{.smoothing = kinetra::PathSmoothing::funnel_catmull_rom},
        demo::MotionTuning{}, 1, &fallbacks);
    const auto from_departure = demo::route_planner(smooth)(pressed, to);
    REQUIRE(from_departure.size() > 1);
    CHECK(from_departure.front() == departing.front());
    CHECK(from_departure.back() == departing.back());
    // The player's walk plans and follows by the planning: pure pursuit heads along the route.
    PlayerWalker walker;
    const auto pursuit = demo::route_planning(
        navigation, grid,
        demo::PathSettings{.smoothing = kinetra::PathSmoothing::funnel_catmull_rom, .pursuit = true},
        demo::MotionTuning{}, 1, &fallbacks);
    REQUIRE(walker.walk_to(from, to, pursuit));
    CHECK(walker.route().back() == route.back());
    const Vec2 target = walker.advance(from, 0.1f, pursuit);
    CHECK(kinetra::length(target - from) <= 2.0001f);
}

TEST_CASE("flow fields group goals around anchors, march from every goal and last while their crowd arrives "
          "(#247)") {
    const kinetra::Aabb area{{-10, -10}, {10, 10}};
    kinetra::Navigation navigation;
    navigation.rebuild(area, {kinetra::box_body({0, -2}, {1, 6}, kinetra::Motion::fixed)});
    const kinetra::CorridorGrid grid{area.min - Vec2{0.5f, 0.5f}, {1, 1}};
    demo::FlowFields fields;
    std::vector<std::optional<demo::FlowGuide>> guides;
    // Two travellers bound for goals within the radius of the first, the anchor, share a field;
    // a third, within the radius of the second but not of the anchor, is no member (anchors,
    // not chains), and alone it gets none.
    const std::vector<demo::FlowTraveller> travellers{
        {{-6, 0}, {6, 0}}, {{-6, 2}, {7, 1}}, {{-6, -2}, {8.5f, 2.5f}}};
    CHECK(fields.update(navigation, grid, area, 1, travellers, 2, 2, guides) == 1);
    CHECK(fields.size() == 1);
    REQUIRE(guides.size() == 3);
    REQUIRE(guides[0]);
    REQUIRE(guides[1]);
    CHECK_FALSE(guides[2]);
    CHECK(guides[0]->field == guides[1]->field);
    CHECK(guides[0]->anchor == Vec2{6, 0});
    // The field ends the radius beyond the group's goal farthest from the anchor.
    CHECK(guides[0]->reach == doctest::Approx(2 + std::sqrt(2.f)));
    CHECK(guides[0]->reached({6, 3}));
    CHECK_FALSE(guides[0]->reached({-6, 0}));
    // It leads round the wall: from the left the descent heads away from the straight line.
    const Vec2 direction = guides[0]->direction({-3, 0});
    CHECK(kinetra::length(direction) == doctest::Approx(1));
    CHECK(std::abs(direction.y) > 0.1f);
    // Near one of its sources an agent is at the bottom of the field.
    CHECK(guides[0]->bottom({7.2f, 1.1f}));
    CHECK_FALSE(guides[0]->bottom({3, 1}));
    // One traveller arrived: the field stays, not built again, while its crowd lasts.
    const std::vector<demo::FlowTraveller> one_left{{{-4, 2}, {7, 1}}};
    CHECK(fields.update(navigation, grid, area, 1, one_left, 2, 2, guides) == 0);
    CHECK(fields.size() == 1);
    REQUIRE(guides[0]);
    // None left: it goes. A new navigation builds anew.
    CHECK(fields.update(navigation, grid, area, 1, {}, 2, 2, guides) == 0);
    CHECK(fields.size() == 0);
    CHECK(fields.update(navigation, grid, area, 1, travellers, 2, 2, guides) == 1);
    CHECK(fields.update(navigation, grid, area, 2, travellers, 2, 2, guides) == 1);
    // A radius of zero shares a field among equal goals alone, as the design's D7 says.
    demo::FlowFields exact;
    CHECK(exact.update(navigation, grid, area, 1, travellers, 2, 0, guides) == 0);
    const std::vector<demo::FlowTraveller> same{{{-6, 0}, {6, 0}}, {{-6, 2}, {6, 0}}};
    CHECK(exact.update(navigation, grid, area, 1, same, 2, 0, guides) == 1);
    // A field needs at least two travellers and a radius of zero or more.
    CHECK_THROWS_AS(exact.update(navigation, grid, area, 1, same, 1, 0, guides), std::invalid_argument);
    CHECK_THROWS_AS(exact.update(navigation, grid, area, 1, same, 2, -1, guides), std::invalid_argument);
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
    for (float x : {0.f, 3.f, 6.f})
        bodies.add_mover(at(x));
    const auto movers = bodies.movers();
    // Agent 0 sleeps; agents 1 and 2 are awake.
    std::vector<demo::Agent> agents{{movers[0], 0, {0, 0}}, {movers[1], 1, {3, 0}}, {movers[2], 2, {6, 0}}};
    for (std::size_t i = 1; i < agents.size(); ++i)
        agents[i].update_visibility(kinetra::bounds(bodies.body(movers[i])), bodies.body(movers[i]));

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
    agents.emplace_back(movers[2], 2, Vec2{6.0005f, 0});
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
    bodies.add_mover(at(0));
    streamer.load(retained, {{-10, -10}, {10, 10}}, bodies);
    REQUIRE_FALSE(streamer.loaded().empty());
    REQUIRE(streamer.handles().size() == streamer.loaded().size());
    CHECK(bodies.moving_count() == 1);
    CHECK(bodies.world().bodies().size() == 1 + streamer.loaded().size());
    for (std::size_t i = 0; i < streamer.loaded().size(); ++i) {
        CHECK(retained.overlaps(kinetra::bounds(streamer.loaded()[i])));
        // A first load inserts in loaded order, behind the movers.
        CHECK(bodies.world().handle(1 + i) == streamer.handles()[i]);
        CHECK(bodies.body(streamer.handles()[i]).position == streamer.loaded()[i].position);
    }
    // Every loaded body is found near its own bounds.
    const auto near = streamer.loaded_near(kinetra::bounds(streamer.loaded()[0]));
    CHECK(std::find(near.begin(), near.end(), std::size_t{0}) != near.end());
}

TEST_CASE("a terrain streamer keeps the handles of the bodies it loads again and swaps the rest") {
    TerrainStreamer streamer(42);
    BodyStore bodies;
    const auto mover = bodies.add_mover(at(0));
    const kinetra::Aabb first{{-40, -40}, {40, 40}}, second{{0, -40}, {80, 40}};
    const kinetra::Aabb view{{-10, -10}, {10, 10}};
    REQUIRE(streamer.update(first));
    streamer.load(first, view, bodies);
    const std::vector before(streamer.loaded().begin(), streamer.loaded().end());
    const std::vector before_handles(streamer.handles().begin(), streamer.handles().end());
    REQUIRE(streamer.update(second));
    streamer.load(second, view, bodies);

    // Every loaded body is in the world under its handle; a body loaded before as well keeps
    // its handle, and a body no longer loaded left the world.
    REQUIRE(streamer.handles().size() == streamer.loaded().size());
    CHECK(bodies.world().bodies().size() == 1 + streamer.loaded().size());
    std::size_t kept = 0;
    for (std::size_t i = 0; i < streamer.loaded().size(); ++i) {
        const auto &body = streamer.loaded()[i];
        CHECK(bodies.body(streamer.handles()[i]).position == body.position);
        CHECK_FALSE(bodies.moves(streamer.handles()[i]));
        for (std::size_t j = 0; j < before.size(); ++j)
            if (before[j].position == body.position) {
                CHECK(streamer.handles()[i] == before_handles[j]);
                ++kept;
            }
    }
    CHECK(kept > 0);
    CHECK(kept < before.size());
    for (std::size_t j = 0; j < before.size(); ++j)
        if (!second.overlaps(kinetra::bounds(before[j])))
            CHECK_FALSE(bodies.world().contains(before_handles[j]));
    CHECK(bodies.body(mover).position.x == 0);
}

TEST_CASE("a terrain streamer's arrange rejects an invalid area before it changes anything") {
    TerrainStreamer streamer(1);
    BodyStore bodies;
    const std::vector walls{at(3), at(4)};
    streamer.arrange(walls, {{-10, -10}, {10, 10}});
    REQUIRE(streamer.loaded().size() == 2);
    // The obstacles enter the world at place(), in their order.
    CHECK(streamer.handles()[0] == kinetra::BodyHandle{});
    streamer.place(bodies);
    CHECK(xs(bodies) == std::vector<float>{3, 4});
    const auto placed = streamer.handles()[1];
    CHECK_THROWS(streamer.arrange({at(5)}, {{1, 1}, {-1, -1}}));
    CHECK(streamer.loaded().size() == 2);
    CHECK(streamer.loaded()[1].position.x == 4);
    CHECK(streamer.handles()[1] == placed);
    CHECK(streamer.loaded_near({{2.5f, -0.5f}, {3.5f, 0.5f}}).size() >= 1);
    // A new arrangement removes the obstacles placed before at the next place().
    streamer.arrange({at(5)}, {{-10, -10}, {10, 10}});
    streamer.place(bodies);
    CHECK(xs(bodies) == std::vector<float>{5});
}

TEST_CASE("a tick counts the agents its avoidance limits, and a replay of its kept inputs records another "
          "choice as the tick would have, moving nothing") {
    // Movers 0 and 1 the player and an awake agent that walk at each other, so that steering
    // sees a neighbor, and mover 2 a second awake agent beside them.
    const auto build = [](BodyStore &bodies, std::vector<demo::Agent> &agents) {
        for (const Vec2 position : {Vec2{0, -1}, Vec2{0, 1}, Vec2{1.5f, 0}}) {
            Body body;
            body.motion = kinetra::Motion::controlled;
            body.shape = kinetra::Shape::circle;
            body.position = position;
            body.radius = 0.4f;
            body.friction = 0;
            bodies.add_mover(body);
        }
        const auto movers = bodies.movers();
        bodies.set_player(movers[0]);
        bodies.body(movers[1]).velocity = {0, -2};
        agents = {{movers[1], 1, {0, 1}, 3}, {movers[2], 2, {1.5f, 0}, 3}};
        for (auto &agent : agents) {
            const auto &body = bodies.body(agent.body());
            agent.update_visibility(kinetra::bounds(body), body);
        }
        agents[0].retarget({0, -6});
        agents[1].retarget({-4, 0});
    };
    // Two equal worlds: one ticks recording nothing and keeps its inputs, the other ticks
    // recording every body's forces and aids.
    BodyStore kept_bodies, recorded_bodies;
    std::vector<demo::Agent> kept_agents, recorded_agents;
    build(kept_bodies, kept_agents);
    build(recorded_bodies, recorded_agents);
    TerrainStreamer terrain(1);
    terrain.arrange({}, {{-20, -20}, {20, 20}});
    PlayerWalker kept_walker, recorded_walker;
    demo::PassingAdapter kept_passing, recorded_passing;
    SteeringRecord kept, recorded;
    recorded.record_forces(true);
    recorded.record_aids(kinetra::AidedBodies::all);
    const demo::Tuning tuning;
    const PlayerControl control;
    const auto context = [&](BodyStore &bodies, std::vector<demo::Agent> &agents, PlayerWalker &walker,
                             SteeringRecord &record, demo::PassingAdapter &passing) {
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
    auto kept_tick = context(kept_bodies, kept_agents, kept_walker, kept, kept_passing);
    auto recorded_tick =
        context(recorded_bodies, recorded_agents, recorded_walker, recorded, recorded_passing);
    // The player walks to a goal, so that it steers too.
    REQUIRE(
        kept_walker.walk_to(kept_bodies.body(kept_bodies.player()).position, {0, 6}, terrain.navigation()));
    REQUIRE(recorded_walker.walk_to(recorded_bodies.body(recorded_bodies.player()).position, {0, 6},
                                    terrain.navigation()));
    kept.begin(kept_bodies.movers(), kinetra::DiagnosticInputs::kept);
    recorded.begin(recorded_bodies.movers(), kinetra::DiagnosticInputs::dropped);
    for (auto *tick : {&kept_tick, &recorded_tick}) {
        demo::PrepareTick{}.run(*tick);
        demo::NavigateAgents{}.run(*tick);
        demo::SteerAgents{}.run(*tick);
        demo::SteerPlayer{}.run(*tick);
    }
    REQUIRE(kept_tick.steered.size() == 3);
    // The counter is the tick's, the same under any choice; only awake agents count.
    CHECK(kept_tick.avoidance_limited == recorded_tick.avoidance_limited);
    CHECK(kept_tick.avoidance_limited <= kept_agents.size());
    CHECK(kept.current());
    CHECK(kept.aids(kept_bodies.movers()[1]) == nullptr);

    // Another choice needs a refill; the replay steers again and records what the tick that
    // recorded everything recorded, bit for bit.
    std::vector<Vec2> accelerations;
    for (const auto mover : kept_bodies.movers())
        accelerations.push_back(kept_bodies.body(mover).acceleration);
    const auto limited = kept_tick.avoidance_limited;
    kept.record_forces(true);
    kept.record_aids(kinetra::AidedBodies::all);
    REQUIRE(kept.needs_refill());
    kinetra::RefillDiagnostics<demo::ReplaySteering> refill;
    refill.run(kept_tick);
    CHECK(refill.refilled());
    CHECK(kept.current());
    for (std::size_t i = 0; i < 3; ++i) {
        const auto body = kept_bodies.movers()[i];
        const auto other = recorded_bodies.movers()[i];
        REQUIRE(kept.forces(body) != nullptr);
        REQUIRE(recorded.forces(other) != nullptr);
        CHECK(kept.forces(body)->acceleration == recorded.forces(other)->acceleration);
        CHECK(kept.forces(body)->seek == recorded.forces(other)->seek);
        CHECK(kept.forces(body)->avoidance == recorded.forces(other)->avoidance);
        REQUIRE(kept.aids(body) != nullptr);
        REQUIRE(recorded.aids(other) != nullptr);
        CHECK(kept.aids(body)->wanted == recorded.aids(other)->wanted);
        CHECK(kept.aids(body)->sensed.size() == recorded.aids(other)->sensed.size());
        CHECK(kept.aids(body)->encounter.has_value() == recorded.aids(other)->encounter.has_value());
        // Nothing moves, and the counter stays the tick's.
        CHECK(kept_bodies.body(body).acceleration == accelerations[i]);
    }
    CHECK(kept_tick.avoidance_limited == limited);
    // A frame whose choice did not change refills nothing.
    refill.run(kept_tick);
    CHECK_FALSE(refill.refilled());
}

TEST_CASE("the tick's systems hold the sleeping agents still through physics and steer the awake ones") {
    // Mover 0 is the player, mover 1 a sleeping agent that falls under gravity unless it is
    // held, mover 2 an awake agent.
    BodyStore bodies;
    for (float x : {-6.f, 0.f, 6.f}) {
        Body body = at(x);
        body.motion = kinetra::Motion::controlled;
        body.radius = 0.4f;
        body.friction = 0;
        bodies.add_mover(body);
    }
    const auto movers = bodies.movers();
    bodies.body(movers[1]).motion = kinetra::Motion::dynamic;
    bodies.body(movers[1]).velocity = {0, -1};
    bodies.body(movers[1]).angular_velocity = 0.5f;
    bodies.set_player(movers[0]);
    bodies.set_gravity({0, -9.81f});
    TerrainStreamer terrain(1);
    terrain.arrange({}, {{-20, -20}, {20, 20}});
    std::vector<demo::Agent> agents{{movers[1], 1, {0, 0}, 3}, {movers[2], 2, {6, 0}, 3}};
    agents[1].update_visibility(kinetra::bounds(bodies.body(movers[2])), bodies.body(movers[2]));
    REQUIRE_FALSE(agents[0].active());
    REQUIRE(agents[1].active());
    PlayerWalker walker;
    SteeringRecord record;
    demo::PassingAdapter passing;
    record.record_forces(true);
    record.begin(bodies.movers(), kinetra::DiagnosticInputs::dropped);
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
    const Body asleep = bodies.body(movers[1]);

    demo::PrepareTick{}.run(tick);
    REQUIRE(tick.snapshot.bodies.size() == 3);
    CHECK(tick.snapshot.bodies[1].motion == kinetra::Motion::fixed);
    CHECK(tick.snapshot.bodies[1].velocity == Vec2{});
    CHECK(tick.snapshot.cooperative == std::vector<bool>{false, false, true});
    CHECK(tick.snapshot.largest_speed >= tuning.motion.max_speed);

    demo::NavigateAgents{}.run(tick);
    CHECK(tick.targets.size() == 2);
    // The sleeping agent's body sleeps in the world, the awake one's does not; the world, not
    // the tick, keeps the sleeper still, so its body itself is left as it is.
    CHECK(bodies.world().asleep(movers[1]));
    CHECK_FALSE(bodies.world().asleep(movers[2]));
    CHECK_FALSE(bodies.world().asleep(movers[0]));
    CHECK(bodies.body(movers[1]).motion == kinetra::Motion::dynamic);

    demo::SteerAgents{}.run(tick);
    demo::SteerPlayer{}.run(tick);
    CHECK(record.forces(movers[2]) != nullptr);
    CHECK(record.forces(movers[1]) == nullptr);
    // The player follows its input: no route, so nothing is recorded for it.
    CHECK(record.forces(movers[0]) == nullptr);
    CHECK(bodies.body(movers[0]).acceleration.x > 0);

    demo::StepWorld{}.run(tick);
    const Body &held = bodies.body(movers[1]);
    CHECK(held.position == asleep.position);
    CHECK(held.velocity == asleep.velocity);
    CHECK(held.acceleration == asleep.acceleration);
    CHECK(held.angle == asleep.angle);
    CHECK(held.angular_velocity == asleep.angular_velocity);
    CHECK(held.motion == kinetra::Motion::dynamic);
    CHECK(bodies.body(movers[0]).velocity.x > 0);

    // Woken, the agent's body is awake in the world at the next tick and goes on from the
    // state it fell asleep with: it moves on down and gravity speeds it up.
    agents[0].update_visibility(kinetra::bounds(bodies.body(movers[1])), bodies.body(movers[1]));
    REQUIRE(agents[0].active());
    demo::NavigateAgents{}.run(tick);
    CHECK_FALSE(bodies.world().asleep(movers[1]));
    bodies.body(movers[1]).acceleration = {};
    demo::StepWorld{}.run(tick);
    CHECK(bodies.body(movers[1]).position.y < asleep.position.y);
    CHECK(bodies.body(movers[1]).velocity.y < asleep.velocity.y);

    // Asleep again, it stays where it is.
    agents[0].update_visibility({{100, 100}, {101, 101}}, bodies.body(movers[1]));
    REQUIRE_FALSE(agents[0].active());
    demo::NavigateAgents{}.run(tick);
    CHECK(bodies.world().asleep(movers[1]));
    const Body again = bodies.body(movers[1]);
    demo::StepWorld{}.run(tick);
    CHECK(bodies.body(movers[1]).position == again.position);
    CHECK(bodies.body(movers[1]).velocity == again.velocity);
}

TEST_CASE("passing plans lanes for two agents commanded head-on, and ends the plan on a cancel or "
          "when it is turned off") {
    // Mover 0 is the player, movers 1 and 2 two awake agents that travel toward each other.
    BodyStore bodies;
    for (const Vec2 position : {Vec2{0, -10}, Vec2{-5, 0}, Vec2{5, 0}}) {
        Body body;
        body.motion = kinetra::Motion::controlled;
        body.shape = kinetra::Shape::circle;
        body.position = position;
        body.radius = 0.32f;
        body.friction = 0;
        bodies.add_mover(body);
    }
    const auto movers = bodies.movers();
    bodies.set_player(movers[0]);
    TerrainStreamer terrain(1);
    terrain.arrange({}, {{-20, -20}, {20, 20}});
    std::vector<demo::Agent> agents{{movers[1], 1, {-5, 0}, 3}, {movers[2], 2, {5, 0}, 3}};
    for (auto &agent : agents) {
        const auto &body = bodies.body(agent.body());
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
        record.begin(bodies.movers(), kinetra::DiagnosticInputs::dropped);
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
    // Mover indices are indices into the store's movers.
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
    passing.cancel(movers[1], agents);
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
    // Mover 0 is the player, movers 1 and 2 two awake agents commanded head-on, with passing on.
    BodyStore bodies;
    for (const Vec2 position : {Vec2{0, -10}, Vec2{-5, 0}, Vec2{5, 0}}) {
        Body body;
        body.motion = kinetra::Motion::controlled;
        body.shape = kinetra::Shape::circle;
        body.position = position;
        body.radius = 0.32f;
        body.friction = 0;
        bodies.add_mover(body);
    }
    const auto movers = bodies.movers();
    bodies.set_player(movers[0]);
    TerrainStreamer terrain(1);
    terrain.arrange({}, {{-20, -20}, {20, 20}});
    std::vector<demo::Agent> agents{{movers[1], 1, {-5, 0}, 3}, {movers[2], 2, {5, 0}, 3}};
    for (auto &agent : agents) {
        const auto &body = bodies.body(agent.body());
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
        record.begin(bodies.movers(), kinetra::DiagnosticInputs::dropped);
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
    // One mover far away and one terrain body.
    BodyStore bodies;
    bodies.set_player(bodies.add_mover(at(500)));
    const auto wall = bodies.insert_terrain(at(1000));
    demo::Terrain terrain(5);
    terrain.update({{0, 0}, {64, 64}});
    Population population;
    const kinetra::Aabb chunk{{1, 1}, {31, 31}};

    // The new bodies follow the movers among the movers, and the terrain stays.
    REQUIRE(population.populate_chunks(chunk, terrain, bodies));
    const auto first = population.agents().size();
    REQUIRE(first > 0);
    CHECK(first <= 12);
    CHECK(population.populated() == std::set<demo::Terrain::Coordinate>{{0, 0}});
    CHECK(bodies.world().bodies().size() == 2 + first);
    CHECK(bodies.world().contains(wall));
    for (std::size_t i = 0; i < first; ++i) {
        const auto &agent = population.agents()[i];
        CHECK(bodies.mover_index(agent.body()) == 1 + i);
        CHECK_FALSE(agent.active());
        const auto position = bodies.body(agent.body()).position;
        CHECK(agent.home() == position);
        CHECK((position.x >= 2 && position.x <= 30 && position.y >= 2 && position.y <= 30));
    }

    // A populated chunk spawns nothing again while it stays resident.
    CHECK_FALSE(population.populate_chunks(chunk, terrain, bodies));
    CHECK(population.agents().size() == first);
    // Forgotten once it left the retained area, it spawns again.
    population.forget_chunks({{40, 40}, {60, 60}});
    CHECK(population.populated().empty());
    CHECK(population.populate_chunks(chunk, terrain, bodies));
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
    // Mover 0 is the player, movers 1 to 3 bodies for agents, and one terrain body.
    BodyStore bodies;
    for (const float x : {0.f, 2.f, 4.f, 6.f})
        bodies.add_mover(at(x));
    const std::vector movers(bodies.movers().begin(), bodies.movers().end());
    bodies.set_player(movers[0]);
    const auto wall = bodies.insert_terrain(at(9));
    demo::PassingAdapter passing;
    demo::ShowcaseRunner showcase;
    Population population;

    // A placement on the player, on terrain or twice on one body changes nothing.
    const std::vector on_player{movers[1], movers[0]}, on_terrain{movers[1], wall},
        twice{movers[1], movers[1]}, placed{movers[1], movers[2], movers[3]};
    for (const auto &ids : {on_player, on_terrain, twice})
        CHECK_THROWS_AS(population.place(ids, 3, bodies, passing), std::invalid_argument);
    CHECK(population.agents().empty());
    population.place(placed, 3, bodies, passing);
    REQUIRE(population.agents().size() == 3);
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(population.agents()[i].body() == placed[i]);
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

    // Evicting mover 2 drops its agent and the selection that held it; the others keep their
    // bodies, without a remap.
    Selection selection;
    REQUIRE(selection.pick(population.agents(), bodies, {4, 0}) == false); // asleep
    population.wake({{-10, -10}, {10, 10}}, bodies);
    REQUIRE(selection.pick(population.agents(), bodies, {4, 0}));
    bodies.evict(std::vector{movers[2]});
    population.evict(bodies, selection);
    REQUIRE(population.agents().size() == 2);
    CHECK(population.agents()[0].body() == movers[1]);
    CHECK(population.agents()[1].body() == movers[3]);
    CHECK(population.agents()[1].home() == Vec2{6, 0});
    CHECK(bodies.body(movers[3]).position == Vec2{6, 0});
    CHECK_FALSE(selection.home().has_value());
}

TEST_CASE("the passing coordinator's tuning keeps its rules in seconds at every tick rate") {
    const demo::MotionTuning motion;
    const auto at = [&](double ticks_per_second) {
        return demo::passing_coordination(motion, float(1.0 / ticks_per_second), 1);
    };
    const auto reference = at(120);
    CHECK(reference.prediction.sample_interval == 4);
    // The sample interval is the same time and the progress the same distance at every tick
    // rate; the timeout was in seconds already.
    for (const auto &[rate, samples] : {std::pair{60.0, 2}, std::pair{240.0, 8}, std::pair{480.0, 16}}) {
        CAPTURE(rate);
        const auto tuning = at(rate);
        CHECK(tuning.prediction.sample_interval == samples);
        CHECK(tuning.progress_distance == reference.progress_distance);
        CHECK(tuning.timeout_steps == std::uint64_t(4 * rate));
    }
}

TEST_CASE("reciprocal avoidance escapes an overlap within one reference tick at every tick rate") {
    BodyStore bodies;
    Body player = at(0);
    player.motion = kinetra::Motion::controlled;
    bodies.add_mover(player);
    bodies.set_player(bodies.movers()[0]);
    TerrainStreamer terrain(1);
    terrain.arrange({}, {{-20, -20}, {20, 20}});
    std::vector<demo::Agent> agents;
    PlayerWalker walker;
    SteeringRecord record;
    demo::PassingAdapter passing;
    record.begin(bodies.movers(), kinetra::DiagnosticInputs::dropped);
    const PlayerControl control;
    for (const float dt : {1.f / 60, 1.f / 240}) {
        CAPTURE(dt);
        const demo::Tuning tuning;
        demo::TickContext tick{.dt = dt,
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
        CHECK(tick.snapshot.avoidance.overlap_horizon == demo::reference_tick_seconds);
    }
    // The reference tick is Demo's tick at 120 ticks per second, as the simulation receives it.
    CHECK(demo::reference_tick_seconds == float(demo::tick_seconds));
}

TEST_CASE("a steering wanderer's angle drifts once per reference tick at any tick rate") {
    TerrainStreamer terrain(1);
    terrain.arrange({}, {{-20, -20}, {20, 20}});
    // A body that travels, within its home range: its goal follows from its velocity and its
    // wander angle alone.
    Body body = at(1);
    body.velocity = {3, 1};
    const auto goals = [&](double ticks_per_second, int ticks) {
        const demo::Tuning tuning;
        demo::Agent agent({}, 0, {0, 0}, 7);
        agent.update_visibility(kinetra::bounds(body), body);
        REQUIRE(agent.active());
        std::vector<Vec2> result;
        for (int tick = 0; tick < ticks; ++tick)
            result.push_back(
                agent.advance_navigation(float(1.0 / ticks_per_second), body, terrain.navigation(), tuning));
        return result;
    };
    const auto reference = goals(120, 12);
    for (const auto rate : {60, 240, 480}) {
        CAPTURE(rate);
        // After the same seconds, the same angle: the same draws, each of one reference tick.
        CHECK(goals(rate, 12 * rate / 120).back() == reference.back());
    }
    // At 240 ticks per second the angle holds for two ticks between draws.
    const auto fine = goals(240, 4);
    CHECK(fine[1] == reference[0]);
    CHECK(fine[3] == reference[1]);
}

TEST_CASE("an agent arrives in the tick whose step reached its goal") {
    // An agent 0.65 units short of its goal at 4 units per second: the step of 1/60 s brings it
    // within its 0.6 units of arrival distance.
    const auto arrives_in_first_tick = [] {
        BodyStore bodies;
        Body player = at(-10);
        player.motion = kinetra::Motion::controlled;
        bodies.add_mover(player);
        bodies.set_player(bodies.movers()[0]);
        Body body = at(0);
        body.motion = kinetra::Motion::controlled;
        body.radius = 0.4f;
        body.friction = 0;
        body.velocity = {4, 0};
        bodies.add_mover(body);
        TerrainStreamer terrain(1);
        terrain.arrange({}, {{-20, -20}, {20, 20}});
        std::vector<demo::Agent> agents{{bodies.movers()[1], 1, {0, 0}, 3}};
        agents[0].update_visibility(kinetra::bounds(bodies.body(bodies.movers()[1])),
                                    bodies.body(bodies.movers()[1]));
        agents[0].hold_on_arrival();
        agents[0].retarget({0.65f, 0});
        REQUIRE_FALSE(agents[0].holding());
        PlayerWalker walker;
        SteeringRecord record;
        demo::PassingAdapter passing;
        record.begin(bodies.movers(), kinetra::DiagnosticInputs::dropped);
        const demo::Tuning tuning;
        const PlayerControl control;
        demo::TickContext tick{.dt = 1.f / 60,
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
        REQUIRE_FALSE(agents[0].holding());
        demo::StepWorld{}.run(tick);
        REQUIRE(bodies.body(bodies.movers()[1]).position.x > 0.05f);
        return agents[0].holding();
    };
    // The arrival reads the state the step left, before a script's next command.
    CHECK(arrives_in_first_tick());
}
