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

namespace demo::testing {

inline constexpr float tick = float(tick_seconds);
inline constexpr double frame_seconds = tick_seconds;
inline constexpr float max_penetration = 0.01f;
inline constexpr kinetra::Aabb arena_area{{-22, -14}, {22, 14}};

inline kinetra::Camera2D session_camera() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = initial_zoom;
    return camera;
}

inline kinetra::Body wall(kinetra::Vec2 position, kinetra::Vec2 half_extents) {
    kinetra::Body body;
    body.shape = kinetra::Shape::box;
    body.motion = kinetra::Motion::fixed;
    body.position = position;
    body.half_extents = half_extents;
    return body;
}

inline kinetra::Body mover(kinetra::Vec2 position, float radius = 0.45f) {
    kinetra::Body body;
    body.motion = kinetra::Motion::controlled;
    body.position = position;
    body.radius = radius;
    body.friction = 0;
    return body;
}

inline Simulation arena(const std::vector<kinetra::Vec2> &starts, std::vector<kinetra::Body> inner = {},
                        float player_radius = 0.45f) {
    Simulation scene(0, 7, Scenario::gravity);
    std::vector walls{wall({0, -14.5f}, {23, 0.5f}), wall({0, 14.5f}, {23, 0.5f}),
                      wall({-22.5f, 0}, {0.5f, 14}), wall({22.5f, 0}, {0.5f, 14})};
    walls.insert(walls.end(), inner.begin(), inner.end());
    std::vector movers{mover({-20, -12}, player_radius)};
    for (const auto start : starts)
        movers.push_back(mover(start));
    scene.arrange(std::move(movers), 0, std::move(walls), arena_area);
    scene.place_agents(scene.bodies().movers().subspan(1), 7);
    return scene;
}

inline kinetra::Vec2 position(const Simulation &scene, std::size_t agent) {
    return scene.bodies().world().body(scene.population().agents()[agent].body()).position;
}

inline kinetra::Vec2 player_position(const Simulation &scene) {
    return scene.bodies().world().body(scene.bodies().player()).position;
}

inline float deepest_overlap(const Simulation &scene) {
    const auto movers = scene.bodies().movers();
    float deepest = 0;
    for (std::size_t a = 0; a < movers.size(); ++a)
        for (std::size_t b = a + 1; b < movers.size(); ++b)
            if (const auto hit =
                    kinetra::collide(scene.bodies().body(movers[a]), scene.bodies().body(movers[b])))
                deepest = std::max(deepest, hit->penetration);
    return deepest;
}

inline constexpr int overlap_interval_frames = 20;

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
        REQUIRE_MESSAGE(scene.bodies().moves(agent.body()), "Agent refers to a body outside the movers");
        REQUIRE_MESSAGE(agent_bodies.insert(scene.bodies().mover_index(agent.body())).second,
                        "Two agents share one body");
    }
    REQUIRE_MESSAGE((scene.bodies().moves(scene.bodies().player()) &&
                     !agent_bodies.contains(scene.bodies().mover_index(scene.bodies().player()))),
                    "Player body is not a separate mover");
    if (frame % overlap_interval_frames == 0)
        REQUIRE_MESSAGE(deepest_overlap(scene) <= max_penetration, "Moving bodies overlap too deeply");
}

inline void add_motion(kinetra::Fingerprint &fingerprint, const Simulation &scene) {
    for (const auto mover : scene.bodies().movers()) {
        const auto &body = scene.bodies().body(mover);
        fingerprint.add(body.position);
        fingerprint.add(body.velocity);
        fingerprint.add(body.angle);
        fingerprint.add(body.angular_velocity);
    }
}

inline bool print_golden() {
    const char *print = std::getenv("KINETRA_PRINT_GOLDEN");
    return print && std::string_view(print) == "1";
}

inline void check_recorded(std::string_view name, const std::string &actual, const std::string &expected) {
    if (print_golden())
        MESSAGE(name << "\n    \"" << actual << "\"");
    CHECK(actual == expected);
}

}
