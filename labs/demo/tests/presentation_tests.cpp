// Graphics tests for the Demo inspector, routes, velocity arrows and steering forces: arrows as
// long as their share of the limit at every zoom, the ring at the limit around the selected
// agent, routes drawn under the bodies they cross and arrows over them.
#include "demo/presentation/renderer.h"
#include "demo/presentation/session.h"
#include "demo/zoom.h"
#include "kinetra_lab/session.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/hud_text.h>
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
/// Where a click acts on the debug-menu row labelled `label` of `session`, as the session
/// lists its rows now, with the menu where sessions place it. Throws, naming the rows, when
/// no row has the label or it lies below the window (kinetra_lab::debug_row_point).
Vec2 row_point(kinetra_lab::Session &session, Vec2 viewport, std::string_view label) {
    return kinetra_lab::debug_row_point(viewport, session.debug_rows(), label);
}
} // namespace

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
    // One tick with FORCES on, without the route and the vectors, which lie along the seek.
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
        // The middle of the shaft at the window's center.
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
    // The doorway scenario places its own six agents, in two groups of three.
    demo::Application application(0, 7, demo::Scenario::doorway);
    application.advance(0, {}, runtime.camera);
    const auto &scene = application.simulation();
    const auto &world = scene.bodies().world();
    const auto player_color = [](std::array<std::uint8_t, 4> pixel) {
        // The player's route, {0.6, 1, 0.3}.
        return std::abs(pixel[0] - 153) < 30 && pixel[1] > 225 && std::abs(pixel[2] - 77) < 30;
    };
    const auto screen = [&](Vec2 point) {
        const auto at = runtime.camera.world_to_screen(point);
        return std::pair{int(std::lround(at.x)), int(std::lround(at.y))};
    };
    // Walk the player to a point just beyond each agent in turn until its route crosses the
    // middle of one, away from that agent's own route start and heading line.
    std::optional<Vec2> crossing;
    const auto player = application.presented_pose(scene.bodies().player()).position;
    for (const auto &target_agent : scene.population().agents()) {
        const auto beyond = application.presented_pose(target_agent.body()).position;
        // The scenario places the camera; click through the camera it left.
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
                // A point of the route inside the agent but off its center, where the agent's
                // heading line and own route start begin.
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
    // The route starts over the player itself: a pixel on its first segment, inside its body.
    const auto first = scene.walker().route().front() - player;
    // The player is a box; its route start reaches the smaller half extent.
    const auto half = world.body(scene.bodies().player()).half_extents;
    const auto [px, py] = screen(player + normalized(first) * (0.6f * std::min(half.x, half.y)));
    CHECK_MESSAGE(player_color(frame.pixel(px, py)), "The start of the player's route is hidden");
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
        // SEEK, {0, 1, 0}.
        return pixel[0] < 40 && pixel[1] > 215 && pixel[2] < 40;
    };
    // The shaft of a body's seek arrow in the force style: its share of ACCELERATION.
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
    // Points (world space) where the seek arrow of one agent crosses the middle of another,
    // clear of that agent's own arrow, which starts over it.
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
        // A force is short: one that ended under a neighbor would not say how it ends.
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
        // The vectors, {0.8, 0.95, 0.4}.
        return std::abs(pixel[0] - 204) < 20 && std::abs(pixel[1] - 242) < 15 &&
               std::abs(pixel[2] - 102) < 20;
    };
    // The shaft of a body's velocity arrow: its share of MAX SPEED.
    const auto shaft = [&](kinetra::BodyHandle id) {
        const auto start = application.presented_pose(id).position;
        return std::pair{start,
                         start + arrow_vector(world.body(id).velocity, application.tuning().motion.max_speed,
                                              demo::arrow_reference)};
    };
    // Points (world space) where the vector of one moving body crosses the middle of an agent,
    // clear of that agent's own vector, which starts over it.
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
    // No agents: the player's arrows are the only ones.
    demo::Application application(0, 42);
    application.advance(0, {}, runtime.camera);
    demo::FrameCommands walk;
    walk.forces = true;
    walk.pointer = demo::PointerCommand{demo::PointerAction::walk, runtime.camera.world_to_screen({0, -17})};
    application.advance(0, walk, runtime.camera);
    REQUIRE(application.last_action() == demo::ActionResult::walking);
    demo::FrameCommands forces;
    forces.forces = true;
    // The first ticks of the walk: the player gains speed, so it has a velocity below MAX SPEED
    // and an acceleration.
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
    // The pixel at `point` (world space), which the camera centers on.
    const auto pixel_at = [&](Vec2 point, const demo::Layers &layers) {
        runtime.camera.position = point;
        demo::render(runtime, application, layers);
        return runtime.reader().frame().pixel(runtime.reader().frame().width / 2,
                                              runtime.reader().frame().height / 2);
    };
    const auto velocity_color = [](std::array<std::uint8_t, 4> pixel) {
        // VELOCITY, {0.8, 0.95, 0.4}.
        return std::abs(pixel[0] - 204) < 25 && std::abs(pixel[1] - 242) < 20 &&
               std::abs(pixel[2] - 102) < 25;
    };
    const auto white = [](std::array<std::uint8_t, 4> pixel) {
        return pixel[0] > 215 && pixel[1] > 215 && pixel[2] > 215;
    };
    // VELOCITY and FORCES without a part, and with RESULT.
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
        // The arrow covers its vector and ends there: it is neither stretched nor cut short.
        CHECK_MESSAGE(velocity_color(pixel_at(start + shown_velocity * 0.7f, velocity_only)),
                      "The velocity arrow does not reach its share of MAX SPEED");
        CHECK_MESSAGE(!velocity_color(pixel_at(start + shown_velocity * 1.15f, velocity_only)),
                      "The velocity arrow is longer than its share of MAX SPEED");
        // RESULT is the acceleration that was applied, as its share of ACCELERATION. The pixel
        // beside the start of its head lies on its wide shaft.
        CHECK_MESSAGE(white(pixel_at(start + shown_result * 0.4f, result_only)),
                      "RESULT does not reach its share of ACCELERATION");
        CHECK_MESSAGE(!white(pixel_at(start + shown_result * 1.15f, result_only)),
                      "RESULT is longer than its share of ACCELERATION");
        CHECK_MESSAGE(!white(pixel_at(start + shown_result * 0.4f, velocity_only)),
                      "RESULT shows while its part is off");
    }
    // Twice the limit halves the share, and so the arrow.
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
    // Brightness of the frame at 16 points on a circle of the reference length around the agent.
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
    // How many of the points are clearly brighter in `with` than in `without`.
    const auto brighter = [](const std::array<int, 16> &with, const std::array<int, 16> &without) {
        int count = 0;
        for (std::size_t i = 0; i < with.size(); ++i)
            count += with[i] > without[i] + 60;
        return count;
    };
    const demo::Layers velocity{demo::Layer::velocity};
    const auto unselected = ring(velocity);
    // advance() puts the camera on the player before it resolves a click, so the click is
    // placed with that camera.
    application.advance(0, {}, runtime.camera);
    demo::FrameCommands select;
    select.pointer = demo::PointerCommand{demo::PointerAction::walk, runtime.camera.world_to_screen(center)};
    application.advance(0, select, runtime.camera);
    REQUIRE(scene.selection().home());
    // Arrows and bodies may lie on a few of the points; most of the ring is clear.
    CHECK_MESSAGE(brighter(ring(velocity), unselected) >= 12,
                  "No ring at the limit around the selected agent");
    // Without VELOCITY and FORCES there is no arrow to read against it.
    const auto without_layers = ring({});
    demo::FrameCommands clear;
    clear.pointer = demo::PointerCommand{demo::PointerAction::clear_selection, {}};
    application.advance(0, clear, runtime.camera);
    REQUIRE_FALSE(scene.selection().home());
    CHECK_MESSAGE(brighter(without_layers, ring({})) == 0, "The ring shows without VELOCITY or FORCES");
}

namespace {
/// The pixels of the last frame within a small distance of `color`.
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
} // namespace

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
    // Run until the selected agent's steering answers a neighbor, keeping its trail; the lock
    // keeps it in view.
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
    // A part that is off draws nothing, and without AIDS no part draws.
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
    // A session starts in debug mode with PATHS on.
    CHECK(session->status().find("paths ON") != std::string::npos);
    // A click on the debug-menu row labelled `label`.
    const auto click_row = [&](std::string_view label) {
        session->advance(0, input.move_to(row_point(*session, camera.viewport, label)).click().next_frame(),
                         camera);
    };
    session->advance(0, input.tap(Key::shift).tap(Key::control).next_frame(), camera);
    // LAYERS opens VELOCITY, FORCES, AIDS and PATHS.
    click_row("LAYERS");
    click_row("PATHS");
    CHECK(session->status().find("paths OFF") != std::string::npos);
    click_row("PATHS");
    CHECK(session->status().find("paths ON") != std::string::npos);
}

TEST_CASE("Demo's statistics line sits between the touch controls while they show, bottom left otherwise") {
    const std::string text = "FPS 60 AGENTS 8/8 CHUNKS 12 AVOID LIMIT 0";
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{800, 400}, Vec2{360, 640}}) {
        CAPTURE(viewport.x);
        auto controls = demo::touch_controls();
        controls.read(SyntheticInput{}.next_frame(), demo::bindings(), {}, viewport);
        REQUIRE_FALSE(controls.shown());
        const auto keys = demo::statistics_place(viewport, text, &controls);
        CHECK(keys.band.corner.x == 0);
        CHECK(keys.scale == hud::text_scale);
        CHECK(keys.origin == Vec2{hud::margin, hud::line_top(viewport, 1)});

        demo::Actions touched;
        touched.device = Device::touch;
        touched.read = true;
        controls.read(SyntheticInput{}.next_frame(), demo::bindings(), touched, viewport);
        REQUIRE(controls.shown());
        const auto touch = demo::statistics_place(viewport, text, &controls);
        const auto move = controls.states()[0], turn = controls.states()[1];
        CHECK(touch.band.corner.x >= move.center.x + move.radius);
        CHECK(touch.band.corner.x + touch.band.size.x <= turn.center.x - turn.radius + 0.01f);
        CHECK(touch.origin.x + text_width(text) * touch.scale <=
              touch.band.corner.x + touch.band.size.x + 0.01f);
        CHECK(touch.band.corner.y + touch.band.size.y < viewport.y);
        CHECK(touch.scale > 0);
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

TEST_CASE("Demo clicks for a press its settings toolbar takes, not for one on the world") {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    const kinetra::Vec2 settings{kinetra::SettingsOverlay::settings_button_right / 2,
                                 kinetra::SettingsOverlay::toolbar_height / 2};
    // UI sounds are on by default since the user chose the felt set (SoundSettings::ui,
    // SMB-M87/Kinetra-Lab#946); a run that switches them off hears no UI click.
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
