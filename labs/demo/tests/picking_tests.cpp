#include "demo/application.h"
#include "demo/input/picking.h"
#include "demo/scenario.h"
#include "demo/testing/scenes.h"
#include "demo/world/terrain.h"
#include "demo/zoom.h"
#include "kinetra_lab/testing/scene_views.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/math3.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/scene_camera.h>

#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <sstream>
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

TEST_CASE("in every scenario and view a click walks or teleports the player to the floor point under it" *
          doctest::test_suite("long")) {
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

TEST_CASE("the same commands give the same run, fingerprint and loaded terrain in every view" *
          doctest::test_suite("long")) {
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

TEST_CASE("every obstacle of the seed that a view shows is loaded or in the preview, also while following" *
          doctest::test_suite("long")) {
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

namespace {
constexpr SceneView turned_view{kinetra::ViewMode::angled, kinetra::radians(35), kinetra::radians(30), 0};

bool covers(const kinetra::Body &body, Vec2 point, float margin) {
    const Vec2 local = kinetra::rotated(point - body.position, -body.angle);
    switch (body.shape) {
    case kinetra::Shape::circle:
        return length(local) <= body.radius + margin;
    case kinetra::Shape::box:
        return std::abs(local.x) <= body.half_extents.x + margin &&
               std::abs(local.y) <= body.half_extents.y + margin;
    case kinetra::Shape::polygon:
        break;
    }
    for (std::size_t i = 0; i < body.vertices.size(); ++i) {
        const Vec2 from = body.vertices[i], edge = body.vertices[(i + 1) % body.vertices.size()] - from;
        if (cross(edge, local - from) / length(edge) < -margin)
            return false;
    }
    return true;
}

struct Seen {
    std::optional<kinetra::BodyHandle> body;
    Vec2 at;
    float height;
};

Seen first_seen(const demo::Simulation &simulation, const SceneCamera &eye, Vec2 pixel, float margin) {
    constexpr int steps = 400;
    constexpr float longest_shadow = 6;
    const auto &world = simulation.bodies().world();
    const auto sight = eye.ray(pixel);
    const Vec2 floor = eye.ground(pixel);
    std::vector<kinetra::BodyHandle> near;
    for (const auto handle : world.handles())
        if (bounds(world.body(handle)).expanded({longest_shadow, longest_shadow}).overlaps({floor, floor}))
            near.push_back(handle);
    for (int step = 0; step <= steps; ++step) {
        const float height = demo::solid_height::player * (1 - float(step) / steps);
        const auto point = sight.at((height - sight.origin.z) / sight.direction.z);
        for (const auto handle : near)
            if (demo::height_of(world.body(handle), handle == simulation.bodies().player()) >= height &&
                covers(world.body(handle), {point.x, point.y}, margin))
                return {handle, {point.x, point.y}, height};
    }
    return {std::nullopt, floor, 0};
}

std::size_t missing_obstacles(const Application &application) {
    const auto &simulation = application.simulation();
    const auto &streamer = simulation.streamer();
    demo::Terrain whole(application.seed());
    whole.update({simulation.view().min + simulation.origin(), simulation.view().max + simulation.origin()},
                 0);
    std::size_t missing = 0;
    for (const auto &[coordinate, bodies] : whole.chunks())
        for (std::size_t i = 0; i < bodies.size(); ++i)
            missing += simulation.view().overlaps(bounds(streamer.local(bodies[i]))) &&
                       !streamer.loads(coordinate, i) && !streamer.preview().chunks().contains(coordinate);
    return missing;
}
}

TEST_CASE("a click points at the first body on the way down the line of sight, at the place it is met" *
          doctest::test_suite("long")) {
    constexpr float margin = 0.02f;
    std::vector<SceneView> views{turned_view};
    for (const auto &[name, view] : tilted_views)
        views.push_back(view);
    for (std::size_t s = 0; s < scenario_count; ++s)
        for (const auto view : views) {
            const auto scenario = demo::scenario_at(s);
            CAPTURE(demo::scenario_name(scenario));
            CAPTURE(int(view.mode));
            CAPTURE(view.turn);
            Application application(demo::default_agent_count, 7, scenario);
            auto camera = window_camera(desktop);
            for (int frame = 0; frame < 45; ++frame)
                application.advance(1.0 / 60, {}, camera, view);
            const auto &simulation = application.simulation();
            const auto &world = simulation.bodies().world();
            const SceneCamera eye{camera, view};
            int bodies = 0, floors = 0, wrong_body = 0, wrong_place = 0;
            for (float y = 9; y < desktop.y; y += 37)
                for (float x = 7; x < desktop.x; x += 29) {
                    const Seen wide = first_seen(simulation, eye, {x, y}, margin);
                    const Seen narrow = first_seen(simulation, eye, {x, y}, -margin);
                    if (wide.body != narrow.body || wide.height - narrow.height > 0.1f)
                        continue;
                    const auto pointed = demo::pointed_at(simulation, eye, {x, y});
                    ++(wide.body ? bodies : floors);
                    wrong_place += distance(pointed.at, narrow.at) > 0.2f;
                    if (pointed.body == narrow.body)
                        continue;
                    const bool shared_edge =
                        pointed.body && narrow.body && covers(world.body(*pointed.body), narrow.at, margin) &&
                        world.body(*pointed.body).motion == world.body(*narrow.body).motion;
                    wrong_body += !shared_edge;
                }
            CHECK(bodies > 0);
            CHECK(floors > 0);
            CHECK(wrong_body == 0);
            CHECK(wrong_place == 0);
        }
}

TEST_CASE("a click on a wall that is drawn beyond the loaded terrain means that wall, in every view") {
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Application application(0, 7);
        auto camera = window_camera(desktop);
        application.advance(0, ghost(), camera, view);
        camera.position += Vec2{400, 300};
        application.advance(0, ghost(), camera, view);
        const auto &simulation = application.simulation();
        const auto &streamer = simulation.streamer();
        const float top = view.mode == kinetra::ViewMode::flat ? 0 : demo::solid_height::fixed;
        int elsewhere = 0, passed_through = 0;
        std::vector<Vec2> clicks;
        for (const auto &[coordinate, bodies] : streamer.preview().chunks())
            for (std::size_t i = 0; i < bodies.size(); ++i) {
                const Vec2 wall = streamer.local(bodies[i]).position;
                const auto pixel = SceneCamera{camera, view}.screen(kinetra::at_height(wall, top));
                if (streamer.loads(coordinate, i) || !pixel || !in_window(camera, *pixel))
                    continue;
                clicks.push_back(*pixel);
                const auto pointed = demo::pointed_at(simulation, SceneCamera{camera, view}, *pixel);
                elsewhere += distance(pointed.at, wall) > tolerance;
            }
        for (const Vec2 pixel : clicks) {
            application.advance(0, ghost(click(PointerAction::walk, pixel)), camera, view);
            passed_through += application.last_action() != ActionResult::teleport_blocked;
        }
        CHECK(clicks.size() > 5);
        CHECK(elsewhere == 0);
        CHECK(passed_through == 0);
    }
}

TEST_CASE("a tilted view keeps its terrain and its clicks when the origin moves along with the player" *
          doctest::test_suite("long")) {
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        Application application(demo::default_agent_count, 7);
        auto camera = window_camera(desktop);
        const auto &simulation = application.simulation();
        const Vec2 first_origin = simulation.origin();
        FrameCommands looking;
        looking.debug = true;
        camera.pixels_per_unit = demo::debug_zoom_limits.minimum;
        application.advance(0, looking, camera, view);
        const auto check_view = [&] {
            const Aabb floor = demo::visible_floor(SceneCamera{camera, view});
            CHECK(distance(simulation.view().min, floor.min) < tolerance);
            CHECK(distance(simulation.view().max, floor.max) < tolerance);
            CHECK(missing_obstacles(application) == 0);
        };
        for (int step = 0; step < 60 && simulation.origin() == first_origin; ++step) {
            CAPTURE(step);
            bool moved = false;
            for (const Vec2 ahead : {Vec2{3, 21}, Vec2{-2, 19}, Vec2{1, 16}, Vec2{6, 13}, Vec2{-6, 11}}) {
                const Vec2 pixel = pixel_at(camera, view, camera.position + ahead);
                application.advance(0, ghost(click(PointerAction::walk, pixel)), camera, view);
                moved = application.last_action() == ActionResult::teleported;
                if (moved)
                    break;
            }
            REQUIRE(moved);
            check_view();
            application.advance(0, looking, camera, view);
            check_view();
        }
        REQUIRE(simulation.origin() != first_origin);
        int walked = 0;
        for (const Vec2 offset :
             {Vec2{3.2f, 4.8f}, Vec2{-6.1f, 2.2f}, Vec2{7.3f, -4.2f}, Vec2{-4.2f, -9.1f}}) {
            const Vec2 aimed = camera.position + offset;
            application.advance(0, click(PointerAction::walk_player, pixel_at(camera, view, aimed)), camera,
                                view);
            const auto route = simulation.walker().route();
            walked += application.last_action() == ActionResult::walking && !route.empty() &&
                      distance(route.back(), aimed) < tolerance;
        }
        CHECK(walked > 0);
    }
}

TEST_CASE("only an active agent is selected by its body, and a refusal keeps the selection") {
    auto scene = demo::testing::arena({{0, 0}, {6, 0}}, {demo::testing::wall({0, 8}, {4, 0.5f})});
    const auto agents = scene.population().agents();
    REQUIRE(agents.size() == 2);
    REQUIRE(scene.select(agents[1].body()));
    CHECK(scene.selected_body() == agents[1].body());
    CHECK_FALSE(scene.select(scene.bodies().player()));
    CHECK_FALSE(scene.select(kinetra::BodyHandle{}));
    int refused = 0;
    for (const auto handle : scene.bodies().world().handles())
        if (scene.bodies().body(handle).motion == kinetra::Motion::fixed)
            refused += !scene.select(handle);
    CHECK(refused == 5);
    CHECK(scene.selected_body() == agents[1].body());
    REQUIRE(scene.select(agents[0].body()));
    CHECK(scene.selected_body() == agents[0].body());
}

TEST_CASE("a run stored in a tilted view goes on as it does, with the same terrain to draw") {
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        Application application(demo::default_agent_count, 7);
        auto camera = window_camera(desktop);
        camera.pixels_per_unit = demo::debug_zoom_limits.minimum;
        FrameCommands walk;
        walk.debug = true;
        walk.player.direction = {0.6f, 1};
        for (int frame = 0; frame < 30; ++frame)
            application.advance(1.0 / 60, walk, camera, view);
        const auto &simulation = application.simulation();
        std::stringstream text;
        simulation.store(text);
        auto restored = demo::Simulation::restored(text);
        CHECK(restored.fingerprint() == simulation.fingerprint());
        const auto &chunks = simulation.streamer().preview().chunks();
        REQUIRE(chunks.size() > simulation.streamer().terrain().chunks().size());
        restored.stream(camera, demo::visible_floor(SceneCamera{camera, view}));
        CHECK(restored.streamer().preview().chunks().size() == chunks.size());
        for (const auto &[coordinate, bodies] : chunks) {
            REQUIRE(restored.streamer().preview().chunks().contains(coordinate));
            for (std::size_t i = 0; i < bodies.size(); ++i)
                CHECK(restored.streamer().loads(coordinate, i) == simulation.streamer().loads(coordinate, i));
        }
        CHECK(restored.fingerprint() == simulation.fingerprint());
    }
}

TEST_CASE("in 3D Demo points at the floor ahead with the pointer at the horizon and above it" *
          doctest::test_suite("long")) {
    for (const Vec2 window : {desktop, phone})
        for (const auto scenario : {Scenario::doorway, Scenario::terrain}) {
            CAPTURE(window.x);
            CAPTURE(demo::scenario_name(scenario));
            Application application(demo::default_agent_count, 7, scenario);
            auto camera = window_camera(window);
            application.advance(0, {}, camera, kinetra::perspective_view);
            const SceneCamera eye{camera, kinetra::perspective_view};
            int behind = 0, away = 0, compared = 0;
            for (const float x : {-300.f, window.x / 2, window.x + 300})
                for (float y = 0; y > -2 * window.y; y -= 3) {
                    const Vec2 at = demo::pointed_at(application.simulation(), eye, {x, y}).at;
                    behind += at.y < camera.position.y;
                    away += distance(at, eye.ground({x, y})) > 40;
                    ++compared;
                }
            CHECK_MESSAGE(behind == 0, behind, " of ", compared, " pointers point backwards");
            CHECK_MESSAGE(away == 0, away, " of ", compared, " pointers point far from their floor point");
        }
}

TEST_CASE("while the view tips over Demo points at the first body on the line of sight" *
          doctest::test_suite("long")) {
    constexpr float margin = 0.02f;
    for (const auto scenario : {Scenario::terrain, Scenario::rally}) {
        CAPTURE(demo::scenario_name(scenario));
        Application application(demo::default_agent_count, 7, scenario);
        auto camera = window_camera(desktop);
        for (int frame = 0; frame < 45; ++frame)
            application.advance(1.0 / 60, {}, camera);
        const auto &simulation = application.simulation();
        for (const auto view : kinetra_lab::testing::views_on_the_way()) {
            CAPTURE(int(view.mode));
            CAPTURE(view.tilt);
            CAPTURE(view.field_of_view);
            const SceneCamera eye{camera, view};
            int bodies = 0, floors = 0, wrong_body = 0, wrong_place = 0;
            for (float y = 9; y < desktop.y; y += 37)
                for (float x = 7; x < desktop.x; x += 29) {
                    const Seen wide = first_seen(simulation, eye, {x, y}, margin);
                    const Seen narrow = first_seen(simulation, eye, {x, y}, -margin);
                    if (wide.body != narrow.body || wide.height - narrow.height > 0.1f)
                        continue;
                    const auto pointed = demo::pointed_at(simulation, eye, {x, y});
                    ++(wide.body ? bodies : floors);
                    wrong_place += distance(pointed.at, narrow.at) > 0.2f;
                    wrong_body += pointed.body != narrow.body;
                }
            CHECK(bodies > 0);
            CHECK(floors > 0);
            CHECK(wrong_body == 0);
            CHECK(wrong_place == 0);
        }
    }
}
