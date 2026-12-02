#pragma once

#include "demo/application.h"
#include "demo/zoom.h"
#include "kinetra_lab/testing/test_support.h"

#include <kinetra/simulation/physics.h>
#include <kinetra/view/camera.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/// What Demo's suites share: the tick, the session's camera, the bodies and the arena of a
/// hand-built scene, the overlap between movers and the comparison with a recorded line.
/// The class split changes these helpers, not every case
/// (https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program#demo).
namespace demo::testing {

/// The Demo's fixed tick in seconds, for Simulation::update().
inline constexpr float tick = float(tick_seconds);
/// Elapsed time of one frame in seconds that runs exactly one tick at the real-time UPS,
/// for Application::advance().
inline constexpr double frame_seconds = tick_seconds;
/// Largest allowed overlap between two moving bodies, in world units: contact correction
/// leaves about 0.001, more means the bodies ran into each other.
inline constexpr float max_penetration = 0.01f;
/// Navigation area of the authored scenarios, in world units; arena() uses the same.
inline constexpr kinetra::Aabb arena_area{{-22, -14}, {22, 14}};

/// The camera of a new Demo session in a 1280 by 800 window.
inline kinetra::Camera2D session_camera() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = initial_zoom;
    return camera;
}

/// A fixed box of the given half extents: a wall.
inline kinetra::Body wall(kinetra::Vec2 position, kinetra::Vec2 half_extents) {
    kinetra::Body body;
    body.shape = kinetra::Shape::box;
    body.motion = kinetra::Motion::fixed;
    body.position = position;
    body.half_extents = half_extents;
    return body;
}

/// A controlled disc without friction: the player or an agent. The default radius is an
/// agent's, in world units.
inline kinetra::Body mover(kinetra::Vec2 position, float radius = 0.45f) {
    kinetra::Body body;
    body.motion = kinetra::Motion::controlled;
    body.position = position;
    body.radius = radius;
    body.friction = 0;
    return body;
}

/// A scene in the authored arena: the frame walls of the fixed scenarios with `inner`
/// walls inside them, the player of `player_radius` in a corner as body 0, and one awake
/// agent at each of `starts`, agent i on body i + 1. It starts from Gravity, the one
/// authored scenario without agents; the agents hold no showcase and wander until commanded.
inline Simulation arena(const std::vector<kinetra::Vec2> &starts, std::vector<kinetra::Body> inner = {},
                        float player_radius = 0.45f) {
    Simulation scene(0, 7, Scenario::gravity);
    std::vector walls{wall({0, -14.5f}, {23, 0.5f}), wall({0, 14.5f}, {23, 0.5f}),
                      wall({-22.5f, 0}, {0.5f, 14}), wall({22.5f, 0}, {0.5f, 14})};
    walls.insert(walls.end(), inner.begin(), inner.end());
    std::vector movers{mover({-20, -12}, player_radius)};
    std::vector<std::size_t> agents;
    for (const auto start : starts) {
        agents.push_back(movers.size());
        movers.push_back(mover(start));
    }
    scene.arrange(std::move(movers), 0, std::move(walls), arena_area);
    scene.place_agents(agents, 7);
    return scene;
}

/// Where the body of agent `agent` (an index into the population's agents) is.
inline kinetra::Vec2 position(const Simulation &scene, std::size_t agent) {
    return scene.bodies().world().body(scene.population().agents()[agent].body_id()).position;
}

/// Where the player's body is.
inline kinetra::Vec2 player_position(const Simulation &scene) {
    return scene.bodies().world().body(scene.bodies().player()).position;
}

/// Largest overlap between two moving bodies of the scene right now, in world units; zero
/// when none touch.
inline float deepest_overlap(const Simulation &scene) {
    const auto bodies = scene.bodies().world().bodies();
    float deepest = 0;
    for (std::size_t a = 0; a < scene.bodies().moving_count(); ++a)
        for (std::size_t b = a + 1; b < scene.bodies().moving_count(); ++b)
            if (const auto hit = kinetra::collide(bodies[a], bodies[b]))
                deepest = std::max(deepest, hit->penetration);
    return deepest;
}

/// The overlap check of require_crowd_invariants() is quadratic in the number of moving
/// bodies, so it runs every this many frames.
inline constexpr int overlap_interval_frames = 20;

/// Requires the crowd invariants of `scene` after frame `frame` of a run: an intact
/// swept-event budget, finite motion, a population within its cap, every agent on a moving
/// body of its own that is not the player's, and, every overlap_interval_frames frames, no
/// two moving bodies deeper into each other than max_penetration. The first violation stops
/// the case, because later frames build on the broken state.
inline void require_crowd_invariants(const Simulation &scene, int frame) {
    const auto &world = scene.bodies().world();
    REQUIRE_MESSAGE(!world.sweep_budget_exhausted(), "Crowd contact exhausted the swept-event budget");
    const auto bodies = world.bodies();
    REQUIRE_MESSAGE(scene.bodies().moving_count() <= bodies.size(), "More moving bodies than world bodies");
    for (const auto &body : bodies)
        REQUIRE_MESSAGE((kinetra::finite(body.position) && kinetra::finite(body.velocity)),
                        "Nonfinite body motion");
    REQUIRE_MESSAGE(scene.population().agents().size() <= Population::maximum_agents,
                    "Population exceeded its cap");
    std::set<std::size_t> agent_bodies;
    for (const auto &agent : scene.population().agents()) {
        REQUIRE_MESSAGE(agent.body_id() < scene.bodies().moving_count(),
                        "Agent refers to a body outside the movers");
        REQUIRE_MESSAGE(agent_bodies.insert(agent.body_id()).second, "Two agents share one body");
    }
    REQUIRE_MESSAGE((scene.bodies().player() < scene.bodies().moving_count() &&
                     !agent_bodies.contains(scene.bodies().player())),
                    "Player body is not a separate mover");
    if (frame % overlap_interval_frames == 0)
        REQUIRE_MESSAGE(deepest_overlap(scene) <= max_penetration, "Moving bodies overlap too deeply");
}

/// Adds the motion of every moving body of `scene` to `fingerprint`, in body order.
inline void add_motion(kinetra_lab::testing::Fingerprint &fingerprint, const Simulation &scene) {
    const auto bodies = scene.bodies().world().bodies();
    for (std::size_t i = 0; i < scene.bodies().moving_count(); ++i) {
        fingerprint.add(bodies[i].position);
        fingerprint.add(bodies[i].velocity);
        fingerprint.add(bodies[i].angle);
        fingerprint.add(bodies[i].angular_velocity);
    }
}

/// True when KINETRA_PRINT_GOLDEN=1 asks for the current recorded lines.
inline bool print_golden() {
    const char *print = std::getenv("KINETRA_PRINT_GOLDEN");
    return print && std::string_view(print) == "1";
}

/// Compares the line `actual` of the run `name` with the recorded `expected`; a mismatch
/// shows both. With KINETRA_PRINT_GOLDEN=1 it also prints `actual`, for a deliberate update.
inline void check_recorded(std::string_view name, const std::string &actual, const std::string &expected) {
    if (print_golden())
        MESSAGE(name << "\n    \"" << actual << "\"");
    CHECK(actual == expected);
}

} // namespace demo::testing
