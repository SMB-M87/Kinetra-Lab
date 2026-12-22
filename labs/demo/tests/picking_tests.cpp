#include "demo/application.h"
#include "demo/input/picking.h"
#include "demo/scenario.h"
#include "demo/testing/scenes.h"
#include "demo/world/terrain.h"
#include "demo/zoom.h"
#include "kinetra_lab/testing/scene_views.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/scene_camera.h>

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

using demo::ActionResult;
using demo::Application;
using demo::FrameCommands;
using demo::PointerAction;
using demo::Scenario;
using kinetra::Aabb;
using kinetra::Camera2D;
using kinetra::SceneCamera;
using kinetra::SceneView;
using kinetra::Vec2;
using kinetra_lab::testing::in_window;
using kinetra_lab::testing::pixel_at;
using kinetra_lab::testing::scene_views;
using kinetra_lab::testing::tilted_views;

namespace {
constexpr Vec2 desktop{1280, 800}, phone{390, 844};
constexpr std::size_t scenario_count = 12;
constexpr float tolerance = 0.02f;

Camera2D window_camera(Vec2 viewport) {
    Camera2D camera;
    camera.viewport = viewport;
    camera.pixels_per_unit = demo::initial_zoom;
    return camera;
}

FrameCommands click(PointerAction action, Vec2 pixel) {
    FrameCommands commands;
    commands.pointer = demo::PointerCommand{action, pixel};
    return commands;
}

FrameCommands ghost(FrameCommands commands = {}) {
    commands.debug = commands.ghost = true;
    return commands;
}

struct Visit {
    ActionResult walk, teleport;
    Vec2 aimed, route_end, player;
    bool hidden;
};

std::vector<Visit> visits(Scenario scenario, Vec2 window, SceneView view, std::span<const Vec2> offsets) {
    Application application(demo::default_agent_count, 7, scenario);
    const auto &simulation = application.simulation();
    auto camera = window_camera(window);
    application.advance(0, {}, camera, view);
    const Vec2 center = camera.position;
    std::vector<Visit> result;
    const auto clicked = [&](Vec2 at, FrameCommands commands) {
        const Vec2 pixel = pixel_at(camera, view, at);
        REQUIRE(in_window(camera, pixel));
        commands.pointer = demo::PointerCommand{PointerAction::walk_player, pixel};
        application.advance(0, commands, camera, view);
        return application.last_action();
    };
    for (const Vec2 offset : offsets) {
        const Vec2 aimed = center + offset;
        const SceneCamera eye{camera, view};
        const bool hidden = demo::pointed_at(simulation, eye, pixel_at(camera, view, aimed)).body.has_value();
        const auto walk = clicked(aimed, {});
        const auto route = simulation.walker().route();
        result.push_back({walk, {}, aimed, route.empty() ? Vec2{} : route.back(), {}, hidden});
    }
    application.advance(0, ghost(), camera, view);
    for (Visit &visit : result) {
        visit.teleport = clicked(visit.aimed, ghost());
        visit.player = demo::testing::player_position(simulation);
    }
    return result;
}
}

TEST_CASE("in every scenario and view a click walks or teleports the player to the floor point under it") {
    const std::vector<Vec2> offsets{{3.2f, 4.8f},  {-6.1f, 2.2f}, {7.3f, -4.2f}, {-9.2f, 9.1f},
                                    {0.2f, 12.1f}, {9.1f, 11.2f}, {-4.2f, -9.1f}};
    for (const Vec2 window : {desktop, phone})
        for (std::size_t s = 0; s < scenario_count; ++s) {
            const auto scenario = demo::scenario_at(s);
            CAPTURE(window.x);
            CAPTURE(demo::scenario_name(scenario));
            const auto flat = visits(scenario, window, {}, offsets);
            for (const auto &[name, view] : scene_views) {
                CAPTURE(name);
                const auto seen = visits(scenario, window, view, offsets);
                int walked = 0, teleported = 0;
                for (std::size_t i = 0; i < seen.size(); ++i) {
                    CAPTURE(i);
                    if (seen[i].hidden)
                        continue;
                    CHECK(seen[i].walk == flat[i].walk);
                    CHECK(seen[i].teleport == flat[i].teleport);
                    if (seen[i].walk == ActionResult::walking) {
                        CHECK(distance(seen[i].route_end, flat[i].route_end) < tolerance);
                        walked += distance(seen[i].route_end, flat[i].aimed) < tolerance;
                    }
                    if (seen[i].teleport == ActionResult::teleported) {
                        ++teleported;
                        CHECK(distance(seen[i].player, flat[i].aimed) < tolerance);
                    }
                }
                CHECK(walked > 0);
                CHECK(teleported > 0);
            }
        }
}

TEST_CASE("in every scenario a click on the drawn top of an agent selects that agent, in a tilted view") {
    for (const Vec2 window : {desktop, phone})
        for (std::size_t s = 0; s < scenario_count; ++s) {
            const auto scenario = demo::scenario_at(s);
            CAPTURE(window.x);
            CAPTURE(demo::scenario_name(scenario));
            for (const auto &[name, view] : tilted_views) {
                CAPTURE(name);
                Application application(demo::default_agent_count, 7, scenario);
                auto camera = window_camera(window);
                application.advance(0, {}, camera, view);
                const auto &simulation = application.simulation();
                int clicked = 0;
                for (std::size_t i = 0; i < simulation.population().agents().size(); ++i) {
                    CAPTURE(i);
                    const auto &agent = simulation.population().agents()[i];
                    const Vec2 top = pixel_at(camera, view, demo::testing::position(simulation, i),
                                              demo::solid_height::agent);
                    if (!agent.active() || !in_window(camera, top))
                        continue;
                    const auto home = agent.home();
                    application.advance(0, click(PointerAction::walk, top), camera, view);
                    REQUIRE(simulation.selection().home());
                    CHECK(distance(*simulation.selection().home(), home) == 0);
                    application.advance(0, click(PointerAction::clear_selection, {}), camera, view);
                    ++clicked;
                }
                CHECK((clicked > 0 || simulation.population().agents().empty() || window == phone));
            }
        }
}

TEST_CASE("a click on the floor sends the selected agent there, and next to an agent it still selects") {
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Application application(0, 7, Scenario::doorway);
        auto camera = window_camera(desktop);
        application.advance(0, {}, camera, view);
        const auto &simulation = application.simulation();
        const Vec2 agent = demo::testing::position(simulation, 0);
        const Vec2 beside = agent + Vec2{0.8f, 0};
        application.advance(0, click(PointerAction::walk, pixel_at(camera, view, beside)), camera, view);
        REQUIRE(simulation.selection().home());
        const auto selected = simulation.selection().index(simulation.population().agents());
        REQUIRE(selected);
        CHECK(application.last_action() == ActionResult::none);
        const Vec2 goal{-10, 10};
        application.advance(0, click(PointerAction::walk, pixel_at(camera, view, goal)), camera, view);
        CHECK(distance(simulation.population().agents()[*selected].goal(), goal) < tolerance);
        CHECK(application.last_action() == ActionResult::none);
    }
}

TEST_CASE("the same commands give the same run, fingerprint and loaded terrain in every view") {
    const auto played = [](Scenario scenario, Vec2 window, SceneView view) {
        Application application(demo::default_agent_count, 42, scenario);
        auto camera = window_camera(window);
        std::vector<std::uint64_t> state;
        const auto run = [&](FrameCommands commands, int frames) {
            for (int i = 0; i < frames; ++i) {
                application.advance(1.0 / 60, commands, camera, commands.pointer ? SceneView{} : view);
                commands.pointer.reset();
                commands.zoom_steps = 0;
            }
            const auto &simulation = application.simulation();
            state.push_back(simulation.fingerprint());
            state.push_back(simulation.bodies().world().bodies().size());
            state.push_back(simulation.streamer().terrain().chunks().size());
            state.push_back(simulation.streamer().loaded().size());
            state.push_back(simulation.population().agents().size());
            state.push_back(std::uint64_t(application.last_action()));
        };
        FrameCommands walk;
        walk.player.direction = {0.6f, 1};
        walk.debug = true;
        walk.zoom_steps = -40;
        run(walk, 45);
        FrameCommands pan = ghost();
        pan.camera_pan = {4, 2};
        run(pan, 20);
        run(ghost(click(PointerAction::walk, window / 2)), 10);
        FrameCommands closer;
        closer.zoom_steps = 12;
        run(closer, 10);
        run(ghost(pan), 10);
        run(click(PointerAction::target_agents, window / 2), 20);
        return state;
    };
    for (const Vec2 window : {desktop, phone})
        for (std::size_t s = 0; s < (window == phone ? 1 : scenario_count); ++s) {
            const auto scenario = demo::scenario_at(s);
            CAPTURE(window.x);
            CAPTURE(demo::scenario_name(scenario));
            const auto flat = played(scenario, window, {});
            for (const auto &[name, view] : tilted_views) {
                CAPTURE(name);
                CHECK(played(scenario, window, view) == flat);
            }
        }
}

TEST_CASE("every obstacle of the seed that a view shows is loaded or in the preview, also while following") {
    for (const Vec2 window : {desktop, phone})
        for (const auto &[name, view] : tilted_views)
            for (const float zoom : {demo::debug_zoom_limits.minimum, demo::zoom_limits.minimum}) {
                CAPTURE(window.x);
                CAPTURE(name);
                CAPTURE(zoom);
                Application application(demo::default_agent_count, 7);
                auto camera = window_camera(window);
                camera.pixels_per_unit = zoom;
                const auto &simulation = application.simulation();
                FrameCommands looking;
                looking.debug = true;
                application.advance(0, looking, camera, view);
                Vec2 travelled{};
                for (int step = 0; step < 12; ++step) {
                    CAPTURE(step);
                    for (const Vec2 ahead : {Vec2{3, 11}, Vec2{-2, 9}, Vec2{1, 6}}) {
                        const Vec2 pixel = pixel_at(camera, view, camera.position + ahead);
                        application.advance(0, ghost(click(PointerAction::walk, pixel)), camera, view);
                        if (application.last_action() != ActionResult::teleported)
                            continue;
                        travelled += ahead;
                        break;
                    }
                    application.advance(1.0 / 60, looking, camera, view);
                    REQUIRE(simulation.following());
                    const auto &streamer = simulation.streamer();
                    demo::Terrain whole(application.seed());
                    whole.update({simulation.view().min + simulation.origin(),
                                  simulation.view().max + simulation.origin()},
                                 0);
                    std::size_t visible = 0, missing = 0;
                    for (const auto &[coordinate, bodies] : whole.chunks())
                        for (std::size_t i = 0; i < bodies.size(); ++i) {
                            if (!simulation.view().overlaps(bounds(streamer.local(bodies[i]))))
                                continue;
                            ++visible;
                            missing += !streamer.loads(coordinate, i) &&
                                       !streamer.preview().chunks().contains(coordinate);
                        }
                    CHECK(missing == 0);
                    CHECK((visible > 0 || window == phone));
                }
                CHECK(travelled.y > demo::Terrain::chunk_size);
            }
}

TEST_CASE("a click on a wall means the point seen on it, and open floor beside or behind it is floor") {
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        auto scene = demo::testing::arena({}, {demo::testing::wall({0, 0}, {4, 0.5f})});
        auto camera = window_camera(desktop);
        scene.stream(camera);
        const SceneCamera eye{camera, view};
        const auto pointed = [&](Vec2 world, float height) {
            return demo::pointed_at(scene, eye, pixel_at(camera, view, world, height));
        };
        for (const float x : {-3.9f, 0.f, 3.9f}) {
            CAPTURE(x);
            const auto top = pointed({x, 0.4f}, demo::solid_height::fixed);
            REQUIRE(top.body);
            CHECK(scene.bodies().body(*top.body).motion == kinetra::Motion::fixed);
            CHECK(distance(top.at, Vec2{x, 0.4f}) < tolerance);
            const auto side = pointed({x, -0.5f}, demo::solid_height::fixed / 2);
            REQUIRE(side.body);
            CHECK(distance(side.at, Vec2{x, -0.5f}) < tolerance);
            for (const Vec2 open : {Vec2{x, -0.6f}, Vec2{x, 4}}) {
                CAPTURE(open.y);
                const auto floor = pointed(open, 0);
                CHECK_FALSE(floor.body);
                CHECK(distance(floor.at, open) < tolerance);
            }
        }
        for (const float x : {-4.2f, 4.2f})
            CHECK_FALSE(pointed({x, 0}, 0).body);
    }
}

TEST_CASE("the visible floor holds every floor point of the window, and stays small in a huge window") {
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        for (const Vec2 window : {desktop, phone, Vec2{844, 390}}) {
            auto camera = window_camera(window);
            camera.position = {31, -47};
            const SceneCamera eye{camera, view};
            const Aabb floor = demo::visible_floor(eye);
            for (int x = 0; x <= 8; ++x)
                for (int y = 0; y <= 8; ++y) {
                    const Vec2 point = eye.ground({window.x * float(x) / 8, window.y * float(y) / 8});
                    CHECK(floor.overlaps({point, point}));
                }
            for (const float x : {0.f, window.x / 2, window.x}) {
                const Vec2 foot = eye.ground({x, window.y}) - Vec2{0, demo::solid_height::player / 2};
                const Vec2 top = pixel_at(camera, view, foot, demo::solid_height::player);
                if (top.y < window.y)
                    CHECK(floor.overlaps({foot, foot}));
            }
        }
        auto camera = window_camera({15360, 8640});
        camera.pixels_per_unit = demo::debug_zoom_limits.minimum;
        CHECK(demo::visible_floor(SceneCamera{camera, view}).half_extents().x <= demo::farthest_floor);
        CHECK_NOTHROW(demo::Terrain(7).update(demo::visible_floor(SceneCamera{camera, view}), 0));
    }
}

TEST_CASE("what moves is at least as tall as what stands still, and no two kinds share a height") {
    kinetra::Body body;
    body.motion = kinetra::Motion::fixed;
    const float fixed = demo::height_of(body, false);
    body.motion = kinetra::Motion::dynamic;
    const float loose = demo::height_of(body, false);
    body.motion = kinetra::Motion::controlled;
    const float agent = demo::height_of(body, false), player = demo::height_of(body, true);
    CHECK(fixed < loose);
    CHECK(loose < agent);
    CHECK(agent < player);
}
