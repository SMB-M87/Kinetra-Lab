// The classes that hold a part of the scene's state: their contracts on their own, without
// a scene around them. The scene's suites and characterizations cover them in use.
#include "demo/world/body_store.h"
#include "demo/world/player_walker.h"
#include "demo/world/selection.h"
#include "demo/world/terrain_streamer.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {
using demo::BodyStore;
using demo::PlayerControl;
using demo::PlayerWalker;
using demo::Selection;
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
