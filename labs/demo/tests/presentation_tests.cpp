#include "demo/input/picking.h"
#include "demo/presentation/renderer.h"
#include "demo/presentation/session.h"
#include "demo/presentation/theme.h"
#include "demo/zoom.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/testing/scene_views.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/sound.h>
#include <kinetra/view/debug_arrow.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>
#include <glad/glad.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace kinetra;

namespace {
Vec2 row_point(kinetra_lab::Session &session, Vec2 viewport, std::string_view label) {
    return kinetra_lab::debug_row_point(viewport, session.debug_rows(), label);
}
}

TEST_CASE("Demo inspector coexists with group goals, Ghost teleport and debug pause") {
    Runtime runtime("Demo inspector", 1280, 800);
    auto session = demo::create_session(6, 42);
    auto &camera = runtime.camera;
    camera.pixels_per_unit = demo::initial_zoom;
    SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    const auto &application = session->application();
    const auto &scene = application.simulation();
    session->advance(0, input.tap(Key::shift).tap(Key::control).next_frame(), camera);
    const auto click = [&](Vec2 point) {
        session->advance(0, input.move_to(point).click().next_frame(), camera);
    };
    const auto row = [&](std::string_view label) { click(row_point(*session, camera.viewport, label)); };
    const auto agents = scene.population().agents();
    const auto active = std::ranges::find_if(agents, [&](const auto &agent) {
        const auto position = camera.world_to_screen(scene.bodies().world().body(agent.body()).position);
        return agent.active() && position.x > 350 && position.x < 900 && position.y > 300 && position.y < 700;
    });
    REQUIRE(active != agents.end());
    click(camera.world_to_screen(scene.bodies().world().body(active->body()).position));
    REQUIRE(scene.selection().home());
    row("AGENTS");
    row("CLICK SETS GOAL");
    click(camera.world_to_screen({0, 0}));
    CHECK(application.last_action() == demo::ActionResult::agent_goals_set);
    CHECK(scene.selection().home());
    row("SIMULATION");
    row("GHOST CAMERA");
    click(camera.world_to_screen({0, 0}));
    REQUIRE(application.last_action() == demo::ActionResult::teleported);
    REQUIRE(scene.selection().home());
    const auto player = scene.bodies().world().body(scene.bodies().player()).position;
    row("RUNNING");
    CHECK(application.paused());
    click({1260, 20});
    CHECK_FALSE(scene.selection().home());
    CHECK(length(scene.bodies().world().body(scene.bodies().player()).position - player) == 0);
    CHECK(application.last_action() == demo::ActionResult::teleported);
}

TEST_CASE("routes and steering forces render at different camera zoom levels") {
    Runtime runtime("Demo graphics", 160, 120);
    runtime.reader().read_back(true);
    runtime.camera.pixels_per_unit = 73;
    demo::Application application(0, 42);
    application.advance(0, {}, runtime.camera);
    demo::render(runtime, application);
    demo::FrameCommands debug;
    debug.pointer = demo::PointerCommand{demo::PointerAction::walk, runtime.camera.world_to_screen({0, -17})};
    application.advance(0, debug, runtime.camera);
    REQUIRE_MESSAGE(application.last_action() == demo::ActionResult::walking,
                    "Missing route for renderer check");
    demo::render(runtime, application, {demo::Layer::paths, demo::Layer::velocity});
    CHECK_MESSAGE(glGetError() == GL_NO_ERROR, "Simulation renderer reported an OpenGL error");
    demo::FrameCommands forces;
    forces.forces = true;
    application.advance(1.0 / 60, forces, runtime.camera);
    const auto &scene = application.simulation();
    const auto *steering = scene.record().forces(scene.bodies().player());
    REQUIRE_MESSAGE(steering != nullptr, "The walking player recorded no steering");
    const demo::Layers layers{demo::Layer::forces, demo::Layer::seek};
    const float limit = application.tuning().motion.max_acceleration;
    for (float zoom : {20.f, 73.f}) {
        CAPTURE(zoom);
        runtime.camera.pixels_per_unit = zoom;
        const auto arrow = debug_arrow(application.presented_pose(scene.bodies().player()).position,
                                       arrow_vector(steering->seek, limit, demo::arrow_reference),
                                       demo::arrow_reference, zoom, force_arrow);
        REQUIRE(arrow);
        runtime.camera.position = lerp(arrow->start, arrow->shaft_end, 0.5f);
        demo::render(runtime, application, layers);
        const auto &frame = runtime.reader().frame();
        const auto pixel = frame.pixel(frame.width / 2, frame.height / 2);
        CHECK_MESSAGE((pixel[1] > 200 && pixel[0] < 60 && pixel[2] < 60),
                      "Seek force disappeared at camera zoom");
    }
}

TEST_CASE("a route passes under the agents it crosses and starts over its own body") {
    Runtime runtime("Demo routes under bodies", 1280, 800);
    runtime.reader().read_back(true);
    runtime.camera.pixels_per_unit = 30;
    demo::Application application(0, 7, demo::Scenario::doorway);
    application.advance(0, {}, runtime.camera);
    const auto &scene = application.simulation();
    const auto &world = scene.bodies().world();
    const auto player_color = [](std::array<std::uint8_t, 4> pixel) {
        return std::abs(pixel[0] - 153) < 30 && pixel[1] > 225 && std::abs(pixel[2] - 77) < 30;
    };
    const auto screen = [&](Vec2 point) {
        const auto at = runtime.camera.world_to_screen(point);
        return std::pair{int(std::lround(at.x)), int(std::lround(at.y))};
    };
    std::optional<Vec2> crossing;
    const auto player = application.presented_pose(scene.bodies().player()).position;
    for (const auto &target_agent : scene.population().agents()) {
        const auto beyond = application.presented_pose(target_agent.body()).position;
        application.advance(0, {}, runtime.camera);
        demo::FrameCommands walk;
        walk.pointer =
            demo::PointerCommand{demo::PointerAction::walk,
                                 runtime.camera.world_to_screen(beyond + normalized(beyond - player) * 2.f)};
        application.advance(0, walk, runtime.camera);
        if (application.last_action() != demo::ActionResult::walking)
            continue;
        Vec2 from = player;
        for (const auto waypoint : scene.walker().route()) {
            for (const auto &agent : scene.population().agents()) {
                const auto &body = world.body(agent.body());
                const auto pose = application.presented_pose(agent.body());
                const auto segment = waypoint - from;
                const float t =
                    std::clamp(dot(pose.position - from, segment) / dot(segment, segment), 0.f, 1.f);
                auto point = from + segment * t;
                if (length(point - pose.position) < 0.25f * body.radius)
                    point = point + normalized(segment) * (0.4f * body.radius);
                const auto away = [&](Vec2 direction) {
                    return length(direction) == 0 ||
                           dot(normalized(direction), normalized(point - pose.position)) < 0.7f;
                };
                const bool on_route = distance_to_segment(point, from, waypoint) < 0.01f &&
                                      length(point - pose.position) < 0.65f * body.radius;
                const bool own_route_clear =
                    agent.route().empty() || away(agent.route().front() - pose.position);
                if (on_route && length(pose.position - player) > 3 && own_route_clear &&
                    away(rotated(Vec2{1, 0}, pose.angle))) {
                    crossing = point;
                    break;
                }
            }
            if (crossing)
                break;
            from = waypoint;
        }
        if (crossing)
            break;
    }
    REQUIRE_MESSAGE(crossing, "No route of the player crossed an agent");
    demo::render(runtime, application, {demo::Layer::paths});
    const auto &frame = runtime.reader().frame();
    const auto [x, y] = screen(*crossing);
    CHECK_MESSAGE(!player_color(frame.pixel(x, y)), "The player's route covers an agent it crosses");
    const auto first = scene.walker().route().front() - player;
    const auto half = world.body(scene.bodies().player()).half_extents;
    const auto [px, py] = screen(player + normalized(first) * (0.6f * std::min(half.x, half.y)));
    CHECK_MESSAGE(player_color(frame.pixel(px, py)), "The start of the player's route is hidden");
}

TEST_CASE("a free camera shows every wall of the visible floor while the player walks and after it (#1355)") {
    Runtime runtime("Demo walls at the edge of the loaded terrain", 1280, 800);
    runtime.reader().read_back(true);
    demo::Application application(0, 42, demo::Scenario::terrain);
    const auto &scene = application.simulation();
    const auto player = [&] { return scene.bodies().body(scene.bodies().player()).position; };
    const Vec2 start = player();
    application.advance(0, {}, runtime.camera);
    for (const float aside : {0.f, 4.f, -4.f, 8.f, -8.f}) {
        demo::FrameCommands walk;
        walk.pointer = demo::PointerCommand{demo::PointerAction::walk_player,
                                            runtime.camera.world_to_screen(start + Vec2{26, aside})};
        application.advance(0, walk, runtime.camera);
        if (application.last_action() == demo::ActionResult::walking)
            break;
    }
    REQUIRE(application.last_action() == demo::ActionResult::walking);
    demo::FrameCommands free_camera;
    free_camera.debug = free_camera.ghost = true;
    application.advance(0, free_camera, runtime.camera);
    runtime.camera.pixels_per_unit = demo::debug_zoom_limits.minimum;
    runtime.camera.position = start + Vec2{100, 0};
    application.advance(0, free_camera, runtime.camera);
    const auto missing_walls = [&] {
        demo::render(runtime, application, {});
        const auto &frame = runtime.reader().frame();
        const Vec2 half = runtime.camera.viewport / (2 * runtime.camera.pixels_per_unit);
        const Aabb floor{runtime.camera.position - half, runtime.camera.position + half};
        demo::Terrain terrain(42);
        terrain.update(floor, 0);
        int missing = 0;
        int seen = 0;
        for (const auto &[coordinate, walls] : terrain.chunks())
            for (const auto &wall : walls) {
                const auto at = runtime.camera.world_to_screen(wall.position);
                if (at.x < 1 || at.y < 1 || at.x > runtime.camera.viewport.x - 2 ||
                    at.y > runtime.camera.viewport.y - 2)
                    continue;
                ++seen;
                const auto pixel = frame.pixel(int(at.x), int(at.y));
                const auto differs = [&](std::size_t channel, float value) {
                    return std::abs(float(pixel[channel]) - value * 255) > 3;
                };
                const auto color = demo::motion_color::fixed;
                missing += differs(0, color.r) || differs(1, color.g) || differs(2, color.b);
            }
        CHECK(seen > 50);
        return missing;
    };
    CHECK(missing_walls() == 0);
    int frames = 0;
    for (; frames < 300 && !scene.walker().route().empty(); ++frames) {
        application.advance(0.1, free_camera, runtime.camera);
        if (frames % 10 == 0)
            CHECK_MESSAGE(missing_walls() == 0, "Walls missing after ", player().x - start.x, " units");
    }
    CHECK(frames > 20);
    CHECK(player().x > start.x + 20);
    application.advance(1, free_camera, runtime.camera);
    CHECK(missing_walls() == 0);
}

TEST_CASE("steering forces go over the agents they cross") {
    Runtime runtime("Demo forces over bodies", 1280, 800);
    runtime.reader().read_back(true);
    runtime.camera.pixels_per_unit = 30;
    demo::Application application(48, 123);
    const auto &scene = application.simulation();
    const auto &world = scene.bodies().world();
    demo::FrameCommands forces;
    forces.forces = true;
    const demo::Layers layers{demo::Layer::forces, demo::Layer::seek};
    const auto seek_color = [](std::array<std::uint8_t, 4> pixel) {
        return pixel[0] < 40 && pixel[1] > 215 && pixel[2] < 40;
    };
    const auto shaft = [&](kinetra::BodyHandle id) {
        const auto start = application.presented_pose(id).position;
        const auto *steering = scene.record().forces(id);
        const auto arrow =
            steering ? debug_arrow(start,
                                   arrow_vector(steering->seek, application.tuning().motion.max_acceleration,
                                                demo::arrow_reference),
                                   demo::arrow_reference, runtime.camera.pixels_per_unit, force_arrow)
                     : std::nullopt;
        return arrow ? std::pair{arrow->start, arrow->shaft_end} : std::pair{start, start};
    };
    std::vector<Vec2> crossings;
    for (int frame = 0; frame < 1200 && crossings.empty(); ++frame) {
        application.advance(1.0 / 60, forces, runtime.camera);
        for (const auto &steered : scene.population().agents()) {
            const auto id = steered.body();
            const auto [start, end] = shaft(id);
            if (start == end || !scene.view().overlaps(bounds(world.body(id))))
                continue;
            for (const auto &agent : scene.population().agents()) {
                if (agent.body() == id)
                    continue;
                const auto center = application.presented_pose(agent.body()).position;
                const float radius = world.body(agent.body()).radius;
                const auto segment = end - start;
                const auto point =
                    start +
                    segment * std::clamp(dot(center - start, segment) / dot(segment, segment), 0.f, 1.f);
                const auto [own_start, own_end] = shaft(agent.body());
                const auto screen = runtime.camera.world_to_screen(point);
                if (length(point - center) < 0.6f * radius &&
                    distance_to_segment(point, own_start, own_end) > 0.25f * radius && screen.x > 0 &&
                    screen.y > 0 && screen.x < 1280 && screen.y < 800)
                    crossings.push_back(point);
            }
        }
    }
    REQUIRE_MESSAGE(!crossings.empty(), "No seek force crossed an agent");
    demo::render(runtime, application, layers);
    const auto &frame = runtime.reader().frame();
    for (const auto point : crossings) {
        CAPTURE(point.x);
        CAPTURE(point.y);
        const auto at = runtime.camera.world_to_screen(point);
        CHECK_MESSAGE(seek_color(frame.pixel(int(std::lround(at.x)), int(std::lround(at.y)))),
                      "An agent covers a force that crosses it");
    }
}

TEST_CASE("velocity vectors go over the agents they cross") {
    Runtime runtime("Demo vectors over bodies", 1280, 800);
    runtime.reader().read_back(true);
    runtime.camera.pixels_per_unit = 30;
    demo::Application application(48, 123);
    const auto &scene = application.simulation();
    const auto &world = scene.bodies().world();
    for (int frame = 0; frame < 120; ++frame)
        application.advance(1.0 / 60, {}, runtime.camera);
    const auto vector_color = [](std::array<std::uint8_t, 4> pixel) {
        return std::abs(pixel[0] - 204) < 20 && std::abs(pixel[1] - 242) < 15 &&
               std::abs(pixel[2] - 102) < 20;
    };
    const auto shaft = [&](kinetra::BodyHandle id) {
        const auto start = application.presented_pose(id).position;
        return std::pair{start,
                         start + arrow_vector(world.body(id).velocity, application.tuning().motion.max_speed,
                                              demo::arrow_reference)};
    };
    std::vector<Vec2> crossings;
    for (const auto id : world.handles()) {
        const auto &body = world.body(id);
        if (body.motion == Motion::fixed || !scene.view().overlaps(bounds(body)) ||
            length(body.velocity) == 0)
            continue;
        const auto [start, end] = shaft(id);
        for (const auto &agent : scene.population().agents()) {
            if (agent.body() == id)
                continue;
            const auto center = application.presented_pose(agent.body()).position;
            const float radius = world.body(agent.body()).radius;
            const auto segment = end - start;
            const auto point =
                start + segment * std::clamp(dot(center - start, segment) / dot(segment, segment), 0.f, 1.f);
            const auto [own_start, own_end] = shaft(agent.body());
            const auto screen = runtime.camera.world_to_screen(point);
            if (length(point - center) < 0.6f * radius &&
                distance_to_segment(point, own_start, own_end) > 0.25f * radius && screen.x > 0 &&
                screen.y > 0 && screen.x < 1280 && screen.y < 800)
                crossings.push_back(point);
        }
    }
    REQUIRE_MESSAGE(!crossings.empty(), "No vector crossed an agent");
    demo::render(runtime, application, {demo::Layer::velocity});
    const auto &frame = runtime.reader().frame();
    for (const auto point : crossings) {
        CAPTURE(point.x);
        CAPTURE(point.y);
        const auto at = runtime.camera.world_to_screen(point);
        CHECK_MESSAGE(vector_color(frame.pixel(int(std::lround(at.x)), int(std::lround(at.y)))),
                      "An agent covers a vector that crosses it");
    }
}

TEST_CASE("a velocity arrow and RESULT are as long as their share of the limit at every zoom") {
    Runtime runtime("Demo arrow lengths", 320, 240);
    runtime.reader().read_back(true);
    runtime.camera.pixels_per_unit = 40;
    demo::Application application(0, 42);
    application.advance(0, {}, runtime.camera);
    demo::FrameCommands walk;
    walk.forces = true;
    walk.pointer = demo::PointerCommand{demo::PointerAction::walk, runtime.camera.world_to_screen({0, -17})};
    application.advance(0, walk, runtime.camera);
    REQUIRE(application.last_action() == demo::ActionResult::walking);
    demo::FrameCommands forces;
    forces.forces = true;
    for (int frame = 0; frame < 6; ++frame)
        application.advance(1.0 / 60, forces, runtime.camera);
    const auto &scene = application.simulation();
    const auto velocity = scene.bodies().world().body(scene.bodies().player()).velocity;
    const auto *steering = scene.record().forces(scene.bodies().player());
    REQUIRE(steering != nullptr);
    auto &motion = application.tuning().motion;
    REQUIRE((length(velocity) > 0.2f * motion.max_speed && length(velocity) < motion.max_speed));
    REQUIRE(length(steering->acceleration) > 0.2f * motion.max_acceleration);
    const auto start = application.presented_pose(scene.bodies().player()).position;
    const auto pixel_at = [&](Vec2 point, const demo::Layers &layers) {
        runtime.camera.position = point;
        demo::render(runtime, application, layers);
        return runtime.reader().frame().pixel(runtime.reader().frame().width / 2,
                                              runtime.reader().frame().height / 2);
    };
    const auto velocity_color = [](std::array<std::uint8_t, 4> pixel) {
        return std::abs(pixel[0] - 204) < 25 && std::abs(pixel[1] - 242) < 20 &&
               std::abs(pixel[2] - 102) < 25;
    };
    const auto white = [](std::array<std::uint8_t, 4> pixel) {
        return pixel[0] > 215 && pixel[1] > 215 && pixel[2] > 215;
    };
    const demo::Layers velocity_only{demo::Layer::velocity, demo::Layer::forces};
    const demo::Layers result_only{demo::Layer::velocity, demo::Layer::forces, demo::Layer::result};
    const auto shown_velocity = arrow_vector(velocity, motion.max_speed, demo::arrow_reference);
    const auto shown_result =
        arrow_vector(steering->acceleration, motion.max_acceleration, demo::arrow_reference);
    CHECK(length(shown_velocity) ==
          doctest::Approx(demo::arrow_reference * length(velocity) / motion.max_speed));
    for (const float zoom : {40.f, 120.f}) {
        CAPTURE(zoom);
        runtime.camera.pixels_per_unit = zoom;
        CHECK_MESSAGE(velocity_color(pixel_at(start + shown_velocity * 0.7f, velocity_only)),
                      "The velocity arrow does not reach its share of MAX SPEED");
        CHECK_MESSAGE(!velocity_color(pixel_at(start + shown_velocity * 1.15f, velocity_only)),
                      "The velocity arrow is longer than its share of MAX SPEED");
        CHECK_MESSAGE(white(pixel_at(start + shown_result * 0.4f, result_only)),
                      "RESULT does not reach its share of ACCELERATION");
        CHECK_MESSAGE(!white(pixel_at(start + shown_result * 1.15f, result_only)),
                      "RESULT is longer than its share of ACCELERATION");
        CHECK_MESSAGE(!white(pixel_at(start + shown_result * 0.4f, velocity_only)),
                      "RESULT shows while its part is off");
    }
    motion.max_speed *= 2;
    runtime.camera.pixels_per_unit = 40;
    CHECK_MESSAGE(!velocity_color(pixel_at(start + shown_velocity * 0.7f, velocity_only)),
                  "The velocity arrow ignores MAX SPEED");
    CHECK_MESSAGE(velocity_color(pixel_at(start + shown_velocity * 0.35f, velocity_only)),
                  "The velocity arrow is not half as long at twice the MAX SPEED");
}

TEST_CASE("a ring around the selected agent shows where an arrow at its limit ends") {
    Runtime runtime("Demo limit ring", 320, 240);
    runtime.reader().read_back(true);
    runtime.camera.pixels_per_unit = 40;
    demo::Application application(48, 123);
    application.advance(0, {}, runtime.camera);
    const auto &scene = application.simulation();
    const auto agents = scene.population().agents();
    const auto awake = std::ranges::find_if(agents, [](const auto &agent) { return agent.active(); });
    REQUIRE(awake != agents.end());
    const auto center = scene.bodies().world().body(awake->body()).position;
    runtime.camera.position = center;
    const auto ring = [&](const demo::Layers &layers) {
        runtime.camera.position = center;
        demo::render(runtime, application, layers);
        std::array<int, 16> brightness{};
        for (std::size_t i = 0; i < brightness.size(); ++i) {
            const float angle = 6.2831853f * float(i) / float(brightness.size());
            const auto at = runtime.camera.world_to_screen(center + Vec2{std::cos(angle), std::sin(angle)} *
                                                                        demo::arrow_reference);
            const auto pixel = runtime.reader().frame().pixel(int(std::lround(at.x)), int(std::lround(at.y)));
            brightness[i] = pixel[0] + pixel[1] + pixel[2];
        }
        return brightness;
    };
    const auto brighter = [](const std::array<int, 16> &with, const std::array<int, 16> &without) {
        int count = 0;
        for (std::size_t i = 0; i < with.size(); ++i)
            count += with[i] > without[i] + 60;
        return count;
    };
    const demo::Layers velocity{demo::Layer::velocity};
    const auto unselected = ring(velocity);
    application.advance(0, {}, runtime.camera);
    demo::FrameCommands select;
    select.pointer = demo::PointerCommand{demo::PointerAction::walk, runtime.camera.world_to_screen(center)};
    application.advance(0, select, runtime.camera);
    REQUIRE(scene.selection().home());
    CHECK_MESSAGE(brighter(ring(velocity), unselected) >= 12,
                  "No ring at the limit around the selected agent");
    const auto without_layers = ring({});
    demo::FrameCommands clear;
    clear.pointer = demo::PointerCommand{demo::PointerAction::clear_selection, {}};
    application.advance(0, clear, runtime.camera);
    REQUIRE_FALSE(scene.selection().home());
    CHECK_MESSAGE(brighter(without_layers, ring({})) == 0, "The ring shows without VELOCITY or FORCES");
}

namespace {
int pixels_of(const Runtime &runtime, Color color) {
    const auto &frame = runtime.reader().frame();
    int count = 0;
    for (int y = 0; y < frame.height; ++y)
        for (int x = 0; x < frame.width; ++x) {
            const auto pixel = frame.pixel(x, y);
            const auto near = [](std::uint8_t channel, float value) {
                return std::abs(float(channel) - value * 255) <= 20;
            };
            count += near(pixel[0], color.r) && near(pixel[1], color.g) && near(pixel[2], color.b);
        }
    return count;
}
}

TEST_CASE("the aids of the selected agent draw its encounter, wanted velocity, trail and sensing range") {
    Runtime runtime("Demo aids", 640, 480);
    runtime.reader().read_back(true);
    runtime.camera.pixels_per_unit = 40;
    demo::Application application(48, 123);
    application.advance(0, {}, runtime.camera);
    const auto &scene = application.simulation();
    const auto agents = scene.population().agents();
    const auto awake = std::ranges::find_if(agents, [](const auto &agent) { return agent.active(); });
    REQUIRE(awake != agents.end());
    application.advance(0, {}, runtime.camera);
    demo::FrameCommands select;
    select.pointer = demo::PointerCommand{
        demo::PointerAction::walk,
        runtime.camera.world_to_screen(scene.bodies().world().body(awake->body()).position)};
    select.toggle_lock = true;
    application.advance(0, select, runtime.camera);
    REQUIRE(scene.selected_body());
    demo::FrameCommands aid;
    aid.aids = kinetra::AidedBodies::selected;
    aid.trails = true;
    const demo::MotionAids *aids = nullptr;
    for (int frame = 0; frame < 2400 && !(aids && aids->encounter && frame > 240); ++frame) {
        application.advance(1.0 / 120, aid, runtime.camera);
        REQUIRE(scene.selected_body());
        aids = scene.record().aids(*scene.selected_body());
    }
    REQUIRE(aids);
    REQUIRE_MESSAGE(aids->encounter, "the selected agent met no neighbor");
    REQUIRE(application.trail(*scene.selected_body()));
    demo::Layers layers{demo::Layer::aids, demo::Layer::encounter, demo::Layer::wanted, demo::Layer::trail,
                        demo::Layer::sensing};
    demo::render(runtime, application, layers);
    for (const auto &[name, color] :
         {std::pair{"ENCOUNTER", demo::layer_color::encounter},
          std::pair{"WANTED", demo::layer_color::wanted}, std::pair{"TRAIL", demo::layer_color::trail},
          std::pair{"SENSING", demo::layer_color::sensing}}) {
        CAPTURE(name);
        CHECK(pixels_of(runtime, color) > 40);
    }
    layers.deselect(demo::Layer::encounter);
    demo::render(runtime, application, layers);
    CHECK(pixels_of(runtime, demo::layer_color::encounter) == 0);
    CHECK(pixels_of(runtime, demo::layer_color::wanted) > 40);
    layers.deselect(demo::Layer::aids);
    demo::render(runtime, application, layers);
    for (const auto color : {demo::layer_color::encounter, demo::layer_color::wanted,
                             demo::layer_color::trail, demo::layer_color::sensing})
        CHECK(pixels_of(runtime, color) == 0);
}

TEST_CASE("in calm a refused click draws a still ring and does not move the frame") {
    Runtime runtime("Demo calm ring", 640, 480);
    runtime.reader().read_back(true);
    runtime.camera.pixels_per_unit = 40;
    demo::Application application(0, 42);
    application.advance(0, {}, runtime.camera);
    application.time().toggle_pause();
    demo::Effects effects(42);
    const demo::FrameOverlays overlays{
        .particles = &effects.sparks, .shake = &effects.shake, .rings = effects.rings};
    auto theme = runtime.theme();
    theme.motion = kinetra::ui::calm_motion;
    runtime.set_theme(theme);
    const auto pixels = [&] {
        demo::render(runtime, application, {}, overlays);
        const auto &frame = runtime.reader().frame();
        std::vector<std::array<std::uint8_t, 3>> drawn;
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < frame.width; ++x) {
                const auto pixel = frame.pixel(x, y);
                drawn.push_back({pixel[0], pixel[1], pixel[2]});
            }
        return drawn;
    };
    const auto before = pixels();
    const Vec2 at = runtime.camera.position + Vec2{2, 0};
    demo::FrameCommands refused;
    refused.debug = refused.ghost = true;
    refused.pointer =
        demo::PointerCommand{demo::PointerAction::teleport, runtime.camera.world_to_screen({9999, 9999})};
    application.advance(0, refused, runtime.camera);
    REQUIRE(application.last_action() == demo::ActionResult::teleport_blocked);
    effects.advance(1.0 / 60, application, kinetra::ui::calm_motion);
    REQUIRE(effects.rings.front().pulse.highlighted(kinetra::ui::calm_motion));
    effects.rings.front().at = at;
    const auto shown = pixels();
    CHECK(pixels_of(runtime, demo::motion_color::refused) > 40);
    const Vec2 center = runtime.camera.world_to_screen(at);
    const float reach = (demo::action_ring_radius + 0.25f) * runtime.camera.pixels_per_unit;
    REQUIRE(shown.size() == before.size());
    const auto width = static_cast<std::size_t>(runtime.reader().frame().width);
    int moved = 0;
    for (std::size_t pixel = 0; pixel < shown.size(); ++pixel) {
        const std::size_t column = pixel % width, row = pixel / width;
        const Vec2 place{static_cast<float>(column), static_cast<float>(row)};
        moved += shown[pixel] != before[pixel] && length(place - center) > reach;
    }
    CHECK(moved == 0);
    effects.advance(1.0 / 60, application, kinetra::ui::calm_motion);
    CHECK(pixels() == shown);
    effects.advance(1, application, kinetra::ui::calm_motion);
    CHECK(pixels() == before);
}

TEST_CASE(
    "a click in a session draws its ring at the click, and in calm that part of the frame stands still") {
    for (const bool calm : {false, true}) {
        CAPTURE(calm);
        Runtime runtime("Demo session ring", 1280, 800);
        runtime.reader().read_back(true);
        auto memory = std::make_shared<kinetra_lab::GuideMemory>();
        memory->accessibility->calm = calm;
        auto session = demo::create_session(0, 42, demo::Scenario::terrain, memory);
        auto &camera = runtime.camera;
        camera.pixels_per_unit = demo::initial_zoom;
        SyntheticInput input;
        session->advance(0, input.next_frame(), camera);
        session->advance(0, input.tap(Key::shift).tap(Key::control).next_frame(), camera);
        const auto click = [&](Vec2 point) {
            session->advance(0, input.move_to(point).click().next_frame(), camera);
        };
        click(row_point(*session, camera.viewport, "RUNNING"));
        REQUIRE(session->application().paused());
        const Vec2 at = camera.viewport / 2 + Vec2{0, 150};
        const float reach = 2 * demo::action_ring_radius * camera.pixels_per_unit;
        const auto around = [&] {
            session->render(runtime);
            const auto &frame = runtime.reader().frame();
            std::vector<std::array<std::uint8_t, 3>> drawn;
            for (int y = int(at.y - reach); y < int(at.y + reach); ++y)
                for (int x = int(at.x - reach); x < int(at.x + reach); ++x) {
                    const auto pixel = frame.pixel(x, y);
                    drawn.push_back({pixel[0], pixel[1], pixel[2]});
                }
            return drawn;
        };
        session->advance(0, input.move_to(at).next_frame(), camera);
        around();
        const int before = pixels_of(runtime, demo::motion_color::controlled);
        click(at);
        REQUIRE(session->application().last_action() == demo::ActionResult::walking);
        const auto shown = around();
        CHECK(pixels_of(runtime, demo::motion_color::controlled) > before + 40);
        session->advance(kinetra::feedback_neutral.pulse_seconds / 2, input.next_frame(), camera);
        const bool still = around() == shown;
        CHECK(still == calm);
        session->advance(1, input.next_frame(), camera);
        const bool gone = around() != shown;
        CHECK(gone);
        CHECK(pixels_of(runtime, demo::motion_color::controlled) == before);
    }
}

TEST_CASE("the summary names the systems that are off, and only while one is") {
    demo::Application application(4, 42);
    const auto ordinary = demo::status_text(application, {});
    CHECK(ordinary.find("systems off") == std::string::npos);
    application.tick_pipeline().disable(4);
    application.tick_pipeline().disable(6);
    CHECK(demo::status_text(application, {}) == ordinary + " | systems off: STEER AGENTS, STEP WORLD");
    application.tick_pipeline().enable(4);
    application.tick_pipeline().enable(6);
    CHECK(demo::status_text(application, {}) == ordinary);
}

TEST_CASE("the status says whether the paths show, which the PATHS row switches") {
    Runtime runtime("Demo status", 1280, 800);
    auto session = demo::create_session(4, 42);
    auto &camera = runtime.camera;
    camera.pixels_per_unit = demo::initial_zoom;
    SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    CHECK(session->status().find("paths ON") != std::string::npos);
    const auto click_row = [&](std::string_view label) {
        session->advance(0, input.move_to(row_point(*session, camera.viewport, label)).click().next_frame(),
                         camera);
    };
    session->advance(0, input.tap(Key::shift).tap(Key::control).next_frame(), camera);
    click_row("LAYERS");
    click_row("PATHS");
    CHECK(session->status().find("paths OFF") != std::string::npos);
    click_row("PATHS");
    CHECK(session->status().find("paths ON") != std::string::npos);
}

namespace {
kinetra::ui::TouchControls<demo::Action> demo_controls(Vec2 viewport, bool touch) {
    auto controls = demo::touch_controls();
    demo::Actions read;
    read.device = touch ? Device::touch : Device::keyboard;
    read.read = true;
    controls.read(SyntheticInput{}.next_frame(), demo::bindings(), read, viewport);
    REQUIRE(controls.shown() == touch);
    return controls;
}
}

TEST_CASE("Demo's strip stands bottom left, and between the touch controls while they show, whatever the "
          "numbers (#1156, #1237)") {
    const auto theme = demo::theme();
    const demo::Application application(8, 42);
    for (const Vec2 viewport :
         {Vec2{360, 640}, Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 800}, Vec2{1920, 1080}})
        for (const bool touch : {false, true})
            for (const double rate : {0.0, 9.0, 60.0, 144.0, 123456.0}) {
                CAPTURE(viewport.x);
                CAPTURE(touch);
                CAPTURE(rate);
                const auto controls = demo_controls(viewport, touch);
                const auto rows = demo::statistics_rows(
                    application, {.fps = rate, .ups = rate, .target_ups = 1000000}, theme);
                const auto place = demo::statistics_place(theme, viewport, rows, &controls);
                const auto &panel = place.strip.panel;
                float left = 0, right = viewport.x;
                if (touch) {
                    const auto move = controls.states()[0], turn = controls.states()[1];
                    left = move.center.x + move.radius;
                    right = turn.center.x - turn.radius;
                }
                CHECK(panel.left() == doctest::Approx(left + hud::margin));
                CHECK(panel.right() <= right - hud::margin + 0.01f);
                CHECK(panel.bottom() == doctest::Approx(viewport.y - hud::margin));
                CHECK(panel.top() > viewport.y / 2);
                CHECK(place.scale > 0);
                CHECK(place.scale <= hud::text_scale);
                if (!touch)
                    CHECK(place.scale == hud::text_scale);
            }
}

TEST_CASE("Demo's strip names what it counts in sentence case and meters the UPS against the set rate times "
          "the slow motion's speed (#1237)") {
    const auto theme = demo::theme();
    demo::Application application(8, 42, demo::Scenario::doorway);
    const auto rows = [&] {
        return demo::statistics_rows(application, {.fps = 60, .ups = 30, .target_ups = 60}, theme);
    };
    const auto shown = rows();
    REQUIRE(shown.size() == 2);
    CHECK(shown[0][0].name == "FPS");
    CHECK(shown[0][1].name == "UPS");
    CHECK(shown[0][1].value == "30 / 60");
    CHECK(shown[0][1].meter.value() == doctest::Approx(0.5));
    CHECK(shown[0][2].name == "Agents");
    CHECK(shown[0][3].name == "Scene");
    CHECK(shown[0][3].value == "Doorway");
    CHECK(shown[1][0].value == "Running");
    CHECK(shown[1].size() == 2);
    application.time().slower();
    application.time().set_paused(true);
    const auto slowed = rows();
    CHECK(slowed[0][1].value == "30 / 30");
    CHECK(slowed[0][1].meter.value() == doctest::Approx(1));
    CHECK(slowed[1][0].value == "Paused");
    CHECK(slowed[1][1].value == "1/2x");
    const demo::Application terrain(8, 42);
    CHECK(demo::statistics_rows(terrain, {}, theme)[0][3].name == "Chunks");
}

TEST_CASE(
    "Demo's strip stays in the window, clear of the touch controls and of the inspector, in every scene at "
    "every speed (#1237)") {
    const auto theme = demo::theme();
    DebugMenu menu;
    for (std::size_t scene = 0; scene < demo::scenario_labels().size(); ++scene) {
        demo::Application application(8, 42, demo::scenario_at(scene));
        for (std::size_t slowed = 0; slowed < TimeControl::speeds.size(); ++slowed) {
            if (slowed > 0)
                application.time().slower();
            const auto rows =
                demo::statistics_rows(application, {.fps = 144, .ups = 1000, .target_ups = 1000}, theme);
            for (const Vec2 viewport :
                 {Vec2{360, 640}, Vec2{390, 844}, Vec2{640, 360}, Vec2{844, 390}, Vec2{1280, 800}})
                for (const bool touch : {false, true}) {
                    CAPTURE(scene);
                    CAPTURE(slowed);
                    CAPTURE(viewport.x);
                    CAPTURE(touch);
                    const auto controls = demo_controls(viewport, touch);
                    const auto &panel = demo::statistics_place(theme, viewport, rows, &controls).strip.panel;
                    CHECK(panel.left() >= 0);
                    CHECK(panel.right() <= viewport.x);
                    CHECK(panel.bottom() <= viewport.y);
                    CHECK(panel.top() >=
                          inspector_area(menu, viewport, true, kinetra_lab::statistics_space).max.y);
                    if (touch)
                        for (const auto &state : controls.states()) {
                            const Vec2 nearest{std::clamp(state.center.x, panel.left(), panel.right()),
                                               std::clamp(state.center.y, panel.top(), panel.bottom())};
                            CHECK(length(state.center - nearest) >= state.radius);
                        }
                }
        }
    }
}

TEST_CASE(
    "Demo's strip shows the slow motion's speed only off real time, and names legacy avoidance (#1237)") {
    const auto theme = demo::theme();
    demo::Application application(8, 42, demo::Scenario::doorway);
    const auto named = [&](std::string_view name) -> std::optional<std::string> {
        for (const auto &row : demo::statistics_rows(application, {.target_ups = 60}, theme))
            for (const auto &item : row)
                if (item.name == name)
                    return item.value;
        return std::nullopt;
    };
    CHECK_FALSE(named("Speed").has_value());
    CHECK(named("Avoid limit") == "0");
    CHECK_FALSE(named("Avoidance").has_value());
    application.time().slower();
    application.time().slower();
    CHECK(named("Speed") == "1/4x");
    CHECK(named("UPS") == "0 / 15");
    demo::FrameCommands commands;
    commands.reciprocal_avoidance = false;
    Camera2D camera;
    camera.viewport = {1280, 800};
    application.advance(0.1, commands, camera);
    CHECK(named("Avoidance") == "Legacy");
    CHECK_FALSE(named("Avoid limit").has_value());
}

TEST_CASE(
    "the bar under Demo's UPS fills to the share reached, and is full but no wider than its track above "
    "the set rate (#1237)") {
    const auto theme = demo::theme();
    const demo::Application application(8, 42);
    const auto meter = [&](double reached) {
        const auto rows = demo::statistics_rows(application, {.ups = reached, .target_ups = 60}, theme);
        return demo::statistics_place(theme, {1280, 800}, rows).strip.rows.at(0).at(1).meter.value();
    };
    CHECK(meter(0).filled == 0);
    const auto half = meter(30), full = meter(60), over = meter(90);
    CHECK(half.filled == doctest::Approx(half.track.size.x / 2));
    CHECK(full.filled == doctest::Approx(full.track.size.x));
    CHECK(over.filled == doctest::Approx(over.track.size.x));
}

TEST_CASE(
    "the bar Demo draws under its UPS stays full in every slow motion while the world keeps up (#1237)") {
    Runtime runtime("Demo UPS", 1280, 800);
    runtime.reader().read_back(true);
    auto session = demo::create_session(8, 42);
    session->run_every_due_tick();
    SyntheticInput input;
    const auto &theme = runtime.theme();
    const auto drawn_share = [&] {
        const auto entries = session->explained().entries();
        const auto strip = std::ranges::find_if(
            entries, [](const auto &entry) { return entry.card == "demo.hud.statistics"; });
        REQUIRE(strip != entries.end());
        const auto &frame = runtime.reader().frame();
        const float scale = float(frame.width) / runtime.camera.viewport.x;
        const auto is = [&](int x, int y, Color color) {
            const auto pixel = frame.pixel(x, y);
            const std::array wanted{color.r, color.g, color.b};
            for (std::size_t channel = 0; channel < wanted.size(); ++channel)
                if (std::abs(float(pixel[channel]) - wanted[channel] * 255) > 3)
                    return false;
            return true;
        };
        double share = 0;
        int longest = 0;
        for (int y = int(strip->rect.top() * scale); y < int(strip->rect.bottom() * scale); ++y)
            for (int x = int(strip->rect.left() * scale); x < int(strip->rect.right() * scale); ++x) {
                int filled = 0, rest = 0;
                while (is(x + filled, y, theme.colors.accent))
                    ++filled;
                while (filled > 0 && is(x + filled + rest, y, theme.colors.border))
                    ++rest;
                if (filled > longest) {
                    longest = filled;
                    share = double(filled) / (filled + rest);
                }
                x += filled;
            }
        return share;
    };
    for (std::size_t speed = 0; speed < TimeControl::speeds.size(); ++speed) {
        CAPTURE(session->application().time().speed());
        double least = 1;
        for (int frame = 0; frame < 370; ++frame) {
            REQUIRE(runtime.poll(false));
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
            if (frame < 130 || frame % 20 != 0)
                continue;
            session->render(runtime);
            least = std::min(least, drawn_share());
        }
        CHECK(least >= 0.95);
        const double before = session->application().time().speed();
        session->advance(0, input.tap(Key::v).next_frame(), runtime.camera);
        CHECK(session->application().time().speed() != before);
    }
}

TEST_CASE("Demo draws its touch controls only while touch is the device") {
    Runtime runtime("Demo touch drawing", 640, 400);
    runtime.reader().read_back(true);
    auto session = demo::create_session(8, 42);
    SyntheticInput input;
    input.move_to({320, 200});
    auto layout = demo::touch_controls();
    layout.read(SyntheticInput{}.next_frame(), demo::bindings(), {}, runtime.camera.viewport);
    const auto turn = layout.states()[1];
    const auto frame_at = [&](const kinetra::Input &frame_input) {
        session->advance(0, frame_input, runtime.camera);
        session->render(runtime);
        const auto pixel =
            runtime.reader().frame().pixel(int(turn.center.x + turn.radius - 2), int(turn.center.y));
        return std::array{pixel[0], pixel[1], pixel[2]};
    };
    const auto without = frame_at(input.next_frame());
    frame_at(input.touch_tap(1, {320, 100}).next_frame());
    const auto with = frame_at(input.next_frame());
    CHECK_MESSAGE(with != without, "the > button must show while touch is the device");
    frame_at(input.tap(Key::w).next_frame());
    CHECK_MESSAGE(frame_at(input.next_frame()) == without, "a key must hide the controls");
}

TEST_CASE("Demo hides its touch controls for digits typed into its debug menu") {
    Runtime runtime("Demo touch keys", 640, 400);
    runtime.reader().read_back(true);
    auto session = demo::create_session(8, 42);
    SyntheticInput input;
    input.move_to({320, 200});
    auto layout = demo::touch_controls();
    layout.read(SyntheticInput{}.next_frame(), demo::bindings(), {}, runtime.camera.viewport);
    const auto turn = layout.states()[1];
    const auto frame_at = [&](const kinetra::Input &frame_input) {
        session->advance(0, frame_input, runtime.camera);
        session->render(runtime);
        const auto pixel =
            runtime.reader().frame().pixel(int(turn.center.x + turn.radius - 2), int(turn.center.y));
        return std::array{pixel[0], pixel[1], pixel[2]};
    };
    frame_at(input.next_frame());
    const auto hidden = frame_at(input.tap(Key::shift).tap(Key::control).next_frame());
    frame_at(input.touch_down(1, row_point(*session, runtime.camera.viewport, "UPS")).next_frame());
    const auto shown = frame_at(input.next_frame());
    REQUIRE_MESSAGE(shown != hidden, "a finger resting on the menu must show the controls");
    frame_at(input.type("3").next_frame());
    CHECK_MESSAGE(frame_at(input.next_frame()) == hidden, "digits the debug menu kept must still hide them");
}

TEST_CASE("Demo clicks for a press its settings toolbar takes, not for one on the world") {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    const kinetra::Vec2 settings{kinetra::SettingsOverlay::settings_button_right / 2,
                                 kinetra::SettingsOverlay::toolbar_height / 2};
    auto quiet_memory = std::make_shared<kinetra_lab::GuideMemory>();
    quiet_memory->sound->ui = false;
    auto quiet = demo::create_session(6, 42, demo::Scenario::terrain, quiet_memory);
    kinetra::SyntheticInput quiet_input;
    quiet->advance(0, quiet_input.next_frame(), camera);
    quiet->advance(0, quiet_input.move_to(settings).click().next_frame(), camera);
    CHECK_MESSAGE(quiet->sounds().empty(), "UI sounds off play no UI click");

    auto memory = std::make_shared<kinetra_lab::GuideMemory>();
    REQUIRE_MESSAGE(memory->sound->ui, "UI sounds are on by default");
    auto session = demo::create_session(6, 42, demo::Scenario::terrain, memory);
    kinetra::SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    session->advance(0, input.move_to({900, 500}).click().next_frame(), camera);
    CHECK_MESSAGE(session->sounds().empty(), "a click on the world plays nothing");
    session->advance(0, input.move_to(settings).click().next_frame(), camera);
    REQUIRE(session->sounds().size() == 1);
    CHECK(session->sounds()[0].effect.count == kinetra::sounds::ui::click().count);
    CHECK(session->sounds()[0].effect.tones[0].start_hz == kinetra::sounds::ui::click().tones[0].start_hz);
}

TEST_CASE("on a phone a tap on ? turns explain mode on, and it stays on after the finger lifts (#1167)") {
    Runtime runtime("Demo phone", 412, 915);
    auto session = demo::create_session(6, 42);
    SyntheticInput input;
    const auto frame = [&] {
        REQUIRE(runtime.poll(false));
        session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        session->render(runtime);
    };
    frame();
    input.touch_tap(1, kinetra_lab::Guide::help_rect().center());
    frame();
    CHECK(session->explaining());
    for (int i = 0; i < 10; ++i)
        frame();
    CHECK_MESSAGE(session->explaining(), "the drawn frame took the lifted finger as a second tap");
}

TEST_CASE("on a phone a second tap on ? turns explain mode off, and it stays off after the finger lifts") {
    Runtime runtime("Demo phone off", 412, 915);
    auto session = demo::create_session(6, 42);
    SyntheticInput input;
    const auto frame = [&] {
        REQUIRE(runtime.poll(false));
        session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        session->render(runtime);
    };
    frame();
    input.touch_tap(1, kinetra_lab::Guide::help_rect().center());
    frame();
    for (int i = 0; i < 10; ++i)
        frame();
    REQUIRE(session->explaining());
    input.touch_tap(2, kinetra_lab::Guide::help_rect().center());
    frame();
    CHECK_FALSE(session->explaining());
    for (int i = 0; i < 10; ++i)
        frame();
    CHECK_FALSE_MESSAGE(session->explaining(), "the drawn frame took the lifted finger as a second tap");
}

namespace {
std::vector<std::uint8_t> card_rows(kinetra_lab::Session &session, Runtime &runtime, kinetra::ui::Rect card) {
    session.render(runtime);
    std::vector<std::uint8_t> pixels;
    const auto &frame = runtime.reader().frame();
    for (int y = int(card.top()) + 26; y < int(card.bottom()) - 2; ++y)
        for (int x = int(card.left()) + 2; x < int(card.right()) - 6; ++x)
            for (const auto channel : frame.pixel(x, y))
                pixels.push_back(channel);
    return pixels;
}

void finger_drag(kinetra_lab::Session &session, SyntheticInput &input, Camera2D &camera, Vec2 from,
                 float by) {
    session.advance(0, input.touch_down(2, from).next_frame(), camera);
    for (int step = 1; step <= 12; ++step)
        session.advance(0, input.touch_move(2, from + Vec2{0, by * float(step) / 12}).next_frame(), camera);
    session.advance(0, input.touch_up(2).next_frame(), camera);
}
}

TEST_CASE(
    "on a phone on its side a finger drag scrolls the agent inspector to its lower groups and back (#1170)") {
    Runtime runtime("Demo inspector on its side", 844, 390);
    runtime.reader().read_back(true);
    auto session = demo::create_session(6, 42);
    auto &camera = runtime.camera;
    camera.pixels_per_unit = demo::initial_zoom;
    SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    const auto &scene = session->application().simulation();
    const auto agents = scene.population().agents();
    const auto active = std::ranges::find_if(agents, [&](const auto &agent) {
        const auto position = camera.world_to_screen(scene.bodies().world().body(agent.body()).position);
        return agent.active() && position.x > 40 && position.x < 620 && position.y > 40 && position.y < 350;
    });
    REQUIRE(active != agents.end());
    input.touch_tap(1, camera.world_to_screen(scene.bodies().world().body(active->body()).position));
    session->advance(0, input.next_frame(), camera);
    session->advance(0, input.next_frame(), camera);
    REQUIRE(scene.selection().home());
    session->render(runtime);
    std::optional<kinetra::ui::Rect> card;
    for (const auto &entry : session->explained().entries())
        if (!entry.world && entry.card == "demo.inspector.panel")
            card = entry.rect;
    REQUIRE(card.has_value());

    const auto rows = [&] { return card_rows(*session, runtime, *card); };
    const auto first = rows();
    for (int pass = 0; pass < 3; ++pass)
        finger_drag(*session, input, camera, {card->center().x, card->bottom() - 6}, -150);
    CHECK_MESSAGE(rows() != first, "a drag begun on the card scrolls it to its lower groups");
    for (int pass = 0; pass < 3; ++pass)
        finger_drag(*session, input, camera, {card->center().x, card->top() + 30}, 150);
    CHECK_MESSAGE(rows() == first, "a finger drag down returns the card to its first line");
}

TEST_CASE("the mark of an active agent lies on its top in Demo's tilted views") {
    Runtime runtime("Demo tops", 1280, 800);
    runtime.reader().read_back(true);
    runtime.poll(false);
    auto &camera = runtime.camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = 40;
    demo::Application application(demo::default_agent_count, 7, demo::Scenario::crossing);
    demo::Layers layers;
    layers.toggle(demo::Layer::active_agents);
    for (const auto &[name, view] : kinetra_lab::testing::tilted_views) {
        CAPTURE(name);
        application.advance(1.0 / 60, {}, camera, view);
        const auto agents = application.simulation().population().agents();
        int marked = 0;
        for (const auto &agent : agents) {
            const auto &body = application.simulation().bodies().world().body(agent.body());
            const Vec2 at = kinetra_lab::testing::pixel_at(camera, view,
                                                           application.presented_pose(agent.body()).position,
                                                           demo::height_of(body, false));
            if (!agent.active() || !kinetra_lab::testing::in_window(camera, at))
                continue;
            demo::render(runtime, application, layers, {}, view);
            const auto pixel = runtime.reader().frame().pixel(int(at.x), int(at.y));
            const Color wanted = demo::layer_color::active_agents;
            CHECK(std::abs(pixel[0] - wanted.r * 255) < 3);
            CHECK(std::abs(pixel[1] - wanted.g * 255) < 3);
            CHECK(std::abs(pixel[2] - wanted.b * 255) < 3);
            ++marked;
        }
        CHECK(marked > 0);
    }
}

TEST_CASE("Demo's pointer keeps pointing ahead at and above the horizon of the tilted views") {
    demo::Application application(demo::default_agent_count, 7, demo::Scenario::terrain);
    Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = demo::initial_zoom;
    application.advance(1.0 / 60, {}, camera);
    for (const auto &[name, view] : kinetra_lab::testing::tilted_views) {
        CAPTURE(name);
        const SceneCamera eye{camera, view};
        for (float x = -300; x < 1600; x += 380)
            for (float y = 200; y > -3000; y -= 20) {
                CAPTURE(x);
                CAPTURE(y);
                const Vec2 at = demo::pointed_at(application.simulation(), eye, {x, y}).at;
                REQUIRE(at.y > camera.position.y);
                REQUIRE((at.x - camera.position.x) * (x - 640) > 0);
                REQUIRE(distance(at, camera.position) < 100 * 800 / camera.pixels_per_unit);
            }
    }
}

namespace {
bool near(std::array<std::uint8_t, 4> pixel, Color color) {
    const std::array wanted{color.r, color.g, color.b};
    for (std::size_t i = 0; i < wanted.size(); ++i)
        if (std::abs(int(pixel[i]) - int(std::lround(wanted[i] * 255))) > 24)
            return false;
    return true;
}

void play_rush_hour(demo::Application &application, Camera2D &camera, double seconds, SceneView view) {
    for (int frame = 0; frame < int(seconds * 60); ++frame)
        application.advance(1.0 / 60, {}, camera, view);
}
}

TEST_CASE("Rush Hour's ring, number, doors and groups show in their colors, on a phone too (#911)") {
    for (const Vec2 window : {Vec2{1280, 720}, Vec2{390, 844}}) {
        CAPTURE(window.x);
        Runtime runtime("Rush Hour", int(window.x), int(window.y));
        runtime.reader().read_back(true);
        runtime.poll(false);
        for (const auto &[name, view] : kinetra_lab::testing::scene_views) {
            CAPTURE(name);
            runtime.camera = {};
            runtime.camera.viewport = window;
            runtime.camera.pixels_per_unit = demo::initial_zoom;
            demo::Application application(0, 42, demo::Scenario::rush_hour);
            const auto &rules = application.simulation().rules();
            const auto &door = rules.doors().front();
            const auto drawn = [&](Vec2 at, float height) {
                const auto pixel = SceneCamera{runtime.camera, view}.screen(at_height(at, height));
                REQUIRE(pixel);
                REQUIRE(pixel->x > 0);
                REQUIRE(pixel->x < window.x);
                return runtime.reader().frame().pixel(int(pixel->x), int(pixel->y));
            };
            const float door_side = door.body.half_extents.y;

            play_rush_hour(application, runtime.camera, 1.5, view);
            demo::render(runtime, application, {}, {}, view);
            const auto rings = demo::entrance_rings(application.simulation());
            REQUIRE(rings.size() == 2);
            const auto &ring = rings[1];
            REQUIRE(ring.left == doctest::Approx(0.5).epsilon(0.02));
            const auto colored = [&](float side) {
                for (float off = -0.12f; off <= 0.12f; off += 0.04f)
                    if (near(drawn(ring.at + Vec2{side + off, 0}, 0), ring.color))
                        return true;
                return false;
            };
            CHECK(colored(demo::EntranceRing::radius));
            CHECK_FALSE(colored(-demo::EntranceRing::radius));
            int inked = 0;
            for (float x = -0.8f; x <= 0.8f; x += 0.05f)
                for (float y = -0.6f; y <= 0.6f; y += 0.05f)
                    inked += near(drawn(ring.at + Vec2{x, y}, 0), ring.color);
            CHECK(inked > 40);
            REQUIRE_FALSE(door.open);
            const float height = demo::height_of(door.body, false);
            CHECK(near(drawn(door.body.position - Vec2{0, door_side}, height), demo::rule_color::shut));

            play_rush_hour(application, runtime.camera, 1.5, view);
            demo::render(runtime, application, {}, {}, view);
            REQUIRE(rules.travellers().size() == 10);
            for (const auto &traveller : rules.travellers()) {
                const auto &body = application.simulation().bodies().body(traveller.body);
                const Vec2 at = application.presented_pose(traveller.body).position - Vec2{0, 0.25f};
                CHECK(
                    near(drawn(at, demo::height_of(body, false)), demo::group_color(rules, traveller.rule)));
            }

            play_rush_hour(application, runtime.camera, 9.5, view);
            demo::render(runtime, application, {}, {}, view);
            REQUIRE(door.open);
            CHECK(near(drawn(door.body.position - Vec2{0, door_side}, 0), demo::rule_color::open));
            CHECK_FALSE(near(drawn(door.body.position, 0), demo::motion_color::fixed));
        }
    }
}

TEST_CASE("drawing Rush Hour's rings and doors never changes the run (#911)") {
    Runtime runtime("Rush Hour runs", 320, 200);
    runtime.poll(false);
    for (const auto &[name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(name);
        demo::Application drawn(0, 42, demo::Scenario::rush_hour), alone(0, 42, demo::Scenario::rush_hour);
        Camera2D camera;
        camera.pixels_per_unit = demo::initial_zoom;
        for (int frame = 0; frame < 60 * 14; ++frame) {
            drawn.advance(1.0 / 60, {}, camera);
            alone.advance(1.0 / 60, {}, camera);
            if (frame % 10 == 0) {
                runtime.camera = camera;
                demo::render(runtime, drawn, {}, {}, view);
                REQUIRE(drawn.simulation().fingerprint() == alone.simulation().fingerprint());
            }
        }
        CHECK(drawn.simulation().rules().doors().front().open);
    }
}

TEST_CASE("a round door is outlined on its top when shut and on the floor when open, in every view (#911)") {
    Runtime runtime("A round door", 1280, 720);
    runtime.reader().read_back(true);
    runtime.poll(false);
    demo::SceneLayout layout;
    layout.player = {-12, -8};
    layout.walls = {demo::Wall::circle({4, 2}, 2)};
    layout.walls.back().name = "round";
    layout.rules = {{.at = 1, .open = demo::OpenPlan{"round", 5}}};
    for (const auto &[name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(name);
        runtime.camera = {};
        runtime.camera.viewport = {1280, 720};
        runtime.camera.pixels_per_unit = demo::initial_zoom;
        demo::Application application(42, layout, "Round door");
        const auto &door = application.simulation().rules().doors().front();
        const auto outlined = [&](float height, Color color) {
            int found = 0;
            for (int part = 0; part < 12; ++part) {
                const Vec2 rim =
                    door.body.position +
                    kinetra::rotated(Vec2{2, 0}, kinetra::Rotation{kinetra::radians(30.f * float(part))});
                const auto pixel = SceneCamera{runtime.camera, view}.screen(at_height(rim, height));
                REQUIRE(pixel);
                bool line = false;
                for (int y = -1; y <= 1; ++y)
                    for (int x = -1; x <= 1; ++x)
                        line =
                            line ||
                            near(runtime.reader().frame().pixel(int(pixel->x) + x, int(pixel->y) + y), color);
                found += line;
            }
            return found;
        };
        play_rush_hour(application, runtime.camera, 0.5, view);
        demo::render(runtime, application, {}, {}, view);
        REQUIRE_FALSE(door.open);
        const float top = demo::height_of(door.body, false);
        CHECK(outlined(top, demo::rule_color::shut) == 12);
        if (view.mode != kinetra::ViewMode::flat)
            CHECK(outlined(0, demo::rule_color::shut) < 6);
        play_rush_hour(application, runtime.camera, 1, view);
        demo::render(runtime, application, {}, {}, view);
        REQUIRE(door.open);
        CHECK(outlined(0, demo::rule_color::open) == 12);
        if (view.mode != kinetra::ViewMode::flat)
            CHECK(outlined(top, demo::rule_color::open) < 6);
        CHECK_FALSE(near(runtime.reader().frame().pixel(640, 360), demo::rule_color::open));
    }
}
