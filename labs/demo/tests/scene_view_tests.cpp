#include "demo/application.h"
#include "demo/input/picking.h"
#include "demo/presentation/renderer.h"
#include "demo/presentation/session.h"
#include "demo/scenario.h"
#include "demo/testing/scenes.h"
#include "demo/world/terrain.h"
#include "demo/zoom.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/testing/scene_views.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/font.h>
#include <kinetra/runtime/frame_reader.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <vector>

using demo::Application;
using demo::FrameCommands;
using demo::Layer;
using demo::Layers;
using demo::PointerAction;
using demo::Scenario;
using kinetra::Body;
using kinetra::Camera2D;
using kinetra::Color;
using kinetra::Key;
using kinetra::Runtime;
using kinetra::SceneView;
using kinetra::SyntheticInput;
using kinetra::Vec2;
using kinetra_lab::testing::in_window;
using kinetra_lab::testing::pixel_at;
using kinetra_lab::testing::scene_views;
using kinetra_lab::testing::tilted_views;

namespace {
constexpr Vec2 desktop{1280, 800}, phone{390, 844};
constexpr std::size_t scenario_count = 13;
using Pixel = std::array<std::uint8_t, 4>;
using Picture = std::vector<std::uint8_t>;

bool shows(Pixel pixel, Color color) {
    const std::array wanted{color.r, color.g, color.b};
    for (std::size_t i = 0; i < wanted.size(); ++i)
        if (std::abs(int(pixel[i]) - int(std::lround(std::min(1.f, wanted[i]) * 255))) > 2)
            return false;
    return true;
}

Pixel drawn_at(Runtime &runtime, Vec2 pixel) {
    return runtime.reader().frame().pixel(int(pixel.x), int(pixel.y));
}

void open_window(Runtime &runtime, Vec2 window, float zoom = demo::initial_zoom) {
    runtime.reader().read_back(true);
    runtime.poll(false);
    runtime.camera.viewport = window;
    runtime.camera.pixels_per_unit = zoom;
}

struct Played {
    std::shared_ptr<kinetra_lab::GuideMemory> memory = std::make_shared<kinetra_lab::GuideMemory>();
    std::unique_ptr<demo::Session> session;
    SyntheticInput input;
    Camera2D camera;

    Played(Scenario scenario, Vec2 window, SceneView view = {}) {
        memory->view = view;
        session = demo::create_session(demo::default_agent_count, 7, scenario, memory);
        session->run_every_due_tick();
        camera.viewport = window;
        camera.pixels_per_unit = demo::initial_zoom;
    }
    void run(int frames) {
        for (int i = 0; i < frames; ++i)
            session->advance(1.0 / 60, input.next_frame(), camera);
    }
    Picture picture(Runtime &runtime) {
        runtime.camera = camera;
        session->render(runtime);
        camera = runtime.camera;
        return runtime.reader().frame().rgba;
    }
    std::uint64_t fingerprint() const { return session->application().simulation().fingerprint(); }
};

Color color_of(const Body &body, bool is_player) {
    if (is_player)
        return demo::motion_color::player;
    if (body.motion == kinetra::Motion::fixed)
        return demo::motion_color::fixed;
    return body.motion == kinetra::Motion::controlled ? demo::motion_color::controlled
                                                      : demo::motion_color::dynamic;
}
}

TEST_CASE("in every scenario a visit to the other views changes neither the 2D picture nor the run") {
    for (const Vec2 window : {desktop, phone}) {
        CAPTURE(window.x);
        Runtime runtime("Demo round trip", int(window.x), int(window.y));
        open_window(runtime, window);
        for (std::size_t s = 0; s < scenario_count; ++s) {
            const auto scenario = demo::scenario_at(s);
            CAPTURE(demo::scenario_name(scenario));
            Played stayed(scenario, window), visited(scenario, window);
            stayed.run(20);
            visited.run(20);
            const auto before = stayed.picture(runtime);
            REQUIRE(visited.picture(runtime) == before);
            for (const auto &[name, view] : tilted_views) {
                CAPTURE(name);
                visited.memory->view = view;
                CHECK(visited.picture(runtime) != before);
            }
            visited.memory->view = {};
            CHECK(visited.picture(runtime) == before);
            for (const auto &[name, view] : tilted_views) {
                visited.memory->view = view;
                for (auto *played : {&stayed, &visited}) {
                    played->input.press(Key::w);
                    played->run(15);
                    played->input.release(Key::w);
                    played->run(5);
                    played->picture(runtime);
                }
            }
            visited.memory->view = {};
            for (auto *played : {&stayed, &visited})
                played->run(1);
            CHECK(visited.picture(runtime) == stayed.picture(runtime));
            CHECK(visited.fingerprint() == stayed.fingerprint());
        }
    }
}

TEST_CASE("a new session starts in 2D") {
    CHECK(kinetra_lab::GuideMemory{}.view == SceneView{});
    Runtime runtime("Demo first start", int(desktop.x), int(desktop.y));
    open_window(runtime, desktop);
    Played shared(Scenario::doorway, desktop);
    const auto alone = demo::create_session(demo::default_agent_count, 7, Scenario::doorway);
    alone->run_every_due_tick();
    shared.run(1);
    Camera2D camera = shared.camera;
    SyntheticInput input;
    alone->advance(1.0 / 60, input.next_frame(), camera);
    const auto wanted = shared.picture(runtime);
    runtime.camera = camera;
    alone->render(runtime);
    CHECK(runtime.reader().frame().rgba == wanted);
}

TEST_CASE("one seed and one input give one fingerprint in a session of each view") {
    for (const auto scenario : {Scenario::terrain, Scenario::maze, Scenario::rally})
        for (const Vec2 window : {desktop, phone}) {
            CAPTURE(demo::scenario_name(scenario));
            CAPTURE(window.x);
            std::vector<std::uint64_t> flat;
            for (const auto &[name, view] : scene_views) {
                CAPTURE(name);
                Played played(scenario, window, view);
                std::vector<std::uint64_t> prints;
                for (const Key key : {Key::w, Key::d, Key::s}) {
                    played.input.press(key);
                    played.run(60);
                    played.input.release(key);
                    prints.push_back(played.fingerprint());
                }
                if (flat.empty())
                    flat = prints;
                CHECK(prints == flat);
            }
        }
}

TEST_CASE("the top of every body is drawn in its own color where its height says, in every view") {
    for (const Vec2 window : {desktop, phone}) {
        Runtime runtime("Demo tops", int(window.x), int(window.y));
        open_window(runtime, window);
        for (std::size_t s = 0; s < scenario_count; ++s) {
            const auto scenario = demo::scenario_at(s);
            CAPTURE(window.x);
            CAPTURE(demo::scenario_name(scenario));
            for (const auto &[name, view] : scene_views) {
                CAPTURE(name);
                Application application(demo::default_agent_count, 7, scenario);
                FrameCommands closer;
                closer.zoom_steps = 10;
                runtime.camera.pixels_per_unit = demo::initial_zoom;
                application.advance(1.0 / 60, closer, runtime.camera, view);
                demo::render(runtime, application, {}, {}, view);
                const auto &bodies = application.simulation().bodies();
                int seen = 0;
                for (std::size_t i = 0; i < bodies.world().bodies().size(); ++i) {
                    CAPTURE(i);
                    const auto handle = bodies.world().handle(i);
                    const Body &body = bodies.world().body(handle);
                    const bool is_player = handle == bodies.player();
                    const auto pose = body.motion == kinetra::Motion::fixed
                                          ? demo::Pose{body.position, body.angle}
                                          : application.presented_pose(handle);
                    const Vec2 behind =
                        kinetra::rotated({-0.5f * kinetra::inner_radius(body), 0}, pose.angle);
                    Camera2D drawn = runtime.camera;
                    drawn.position += demo::drawn_camera_shift(application);
                    const auto at = kinetra::SceneCamera{drawn, view}.screen(
                        kinetra::at_height(pose.position + behind, demo::height_of(body, is_player)));
                    if (!at || !in_window(drawn, *at))
                        continue;
                    CHECK(shows(drawn_at(runtime, *at), color_of(body, is_player)));
                    ++seen;
                }
                CHECK((seen > 0 || window == phone));
            }
        }
    }
}

namespace {
struct Clicks {
    int bodies = 0, floors = 0, marks = 0, in_marks = 0, unloaded = 0, wrong = 0;
};

Pixel commonest(const kinetra::FramePixels &frame) {
    std::map<Pixel, int> counts;
    for (int y = 0; y < frame.height; y += 5)
        for (int x = 0; x < frame.width; x += 5)
            ++counts[frame.pixel(x, y)];
    return std::ranges::max_element(counts, {}, [](const auto &entry) { return entry.second; })->first;
}

bool body_under(const demo::Simulation &simulation, const kinetra::SceneCamera &eye, Vec2 pixel) {
    constexpr int heights = 16;
    const auto &world = simulation.bodies().world();
    return std::ranges::any_of(world.handles(), [&](kinetra::BodyHandle handle) {
        const Body &body = world.body(handle);
        const float top = demo::height_of(body, handle == simulation.bodies().player());
        for (int i = 0; i <= heights; ++i)
            if (collide(kinetra::circle_body(eye.ground(pixel, top * float(i) / heights), 0.001f,
                                             kinetra::Motion::fixed),
                        body))
                return true;
        return false;
    });
}

bool on_entrance_mark(Runtime &runtime, const kinetra::SceneCamera &eye, Vec2 pixel,
                      const demo::EntranceRing &ring) {
    using Ring = demo::EntranceRing;
    if (std::abs(distance(eye.ground(pixel), ring.at) - Ring::radius) <= Ring::width / 2 + 0.01f)
        return true;
    const auto middle = kinetra::at_height(ring.at, 0);
    const auto center = eye.screen(middle);
    if (!center)
        return false;
    const float height = Ring::number_height * eye.pixels_per_unit(middle);
    const float width =
        kinetra::drawn_text_width(runtime, std::to_string(ring.agents)) * height / kinetra::font::cap_height;
    return std::abs(pixel.x - center->x) <= width / 2 && std::abs(pixel.y - center->y) <= height / 2 + 1;
}

Clicks clicked_everywhere(Runtime &runtime, const demo::Simulation &simulation, const SceneView &view) {
    const auto frame = runtime.reader().frame();
    const auto &world = simulation.bodies().world();
    const kinetra::SceneCamera eye{runtime.camera, view};
    const Pixel background = commonest(frame);
    const auto rings = demo::entrance_rings(simulation);
    Clicks clicks;
    for (int y = 2; y < frame.height - 2; y += 5)
        for (int x = 2; x < frame.width - 2; x += 5) {
            const auto pixel = frame.pixel(x, y);
            if (frame.pixel(x - 2, y) != pixel || frame.pixel(x + 2, y) != pixel ||
                frame.pixel(x, y - 2) != pixel || frame.pixel(x, y + 2) != pixel)
                continue;
            const Vec2 at{float(x) + 0.5f, float(y) + 0.5f};
            const auto pointed = demo::pointed_at(simulation, eye, at);
            if (pixel == background) {
                ++clicks.floors;
                clicks.wrong += pointed.body || distance(pointed.at, eye.ground(at)) > 0;
                continue;
            }
            const bool entrance_mark = std::ranges::any_of(rings, [&](const demo::EntranceRing &ring) {
                return shows(pixel, ring.color) && on_entrance_mark(runtime, eye, at, ring);
            });
            if (entrance_mark && !pointed.body && !body_under(simulation, eye, at)) {
                ++clicks.marks;
                clicks.wrong += distance(pointed.at, eye.ground(at)) > 0;
                continue;
            }
            clicks.in_marks += entrance_mark;
            ++clicks.bodies;
            const bool unloaded_wall = !pointed.body && simulation.scenario() == Scenario::terrain &&
                                       distance(pointed.at, eye.ground(at)) > 0;
            if (!pointed.body && !unloaded_wall) {
                ++clicks.wrong;
                continue;
            }
            clicks.unloaded += unloaded_wall;
            Body wall;
            wall.motion = kinetra::Motion::fixed;
            const bool is_player = pointed.body == simulation.bodies().player();
            const Color top = color_of(pointed.body ? world.body(*pointed.body) : wall, is_player);
            const bool another_top = std::ranges::any_of(demo::motion_color::all,
                                                         [&](Color color) { return shows(pixel, color); }) &&
                                     !shows(pixel, top);
            clicks.wrong += another_top;
        }
    return clicks;
}
}

TEST_CASE("everywhere in the window a click means the body or the floor that the picture shows there") {
    for (const Vec2 window : {desktop, phone}) {
        Runtime runtime("Demo pointing", int(window.x), int(window.y));
        open_window(runtime, window);
        for (std::size_t s = 0; s < scenario_count; ++s)
            for (const auto &[name, view] : tilted_views) {
                const auto scenario = demo::scenario_at(s);
                CAPTURE(window.x);
                CAPTURE(demo::scenario_name(scenario));
                CAPTURE(name);
                Application application(demo::default_agent_count, 7, scenario);
                runtime.camera.pixels_per_unit = demo::initial_zoom;
                for (int frame = 0; frame < 60; ++frame)
                    application.advance(1.0 / 60, {}, runtime.camera, view);
                application.time().set_paused(true);
                application.advance(0, {}, runtime.camera, view);
                demo::render(runtime, application, {}, {}, view);
                const Clicks clicks = clicked_everywhere(runtime, application.simulation(), view);
                CHECK(clicks.bodies > 0);
                CHECK(clicks.floors > 1000);
                CHECK(clicks.wrong == 0);
            }
    }
}

TEST_CASE(
    "an agent in its own group's ring is the agent to a click, and the ring beside it the floor (#911)") {
    demo::SceneLayout layout;
    layout.player = {0, 1};
    layout.rules = {
        {.at = 0.5f, .every = 4, .enter = {.agents = 4, .area = {{-2, 3}, {2, 7}}, .stops = {{0, 5}}}}};
    layout.rules.front().enter.leave = false;
    for (const Vec2 window : {desktop, phone}) {
        Runtime runtime("Demo agents in a ring", int(window.x), int(window.y));
        open_window(runtime, window);
        int marks = 0, in_marks = 0;
        for (const auto &[name, view] : tilted_views) {
            CAPTURE(window.x);
            CAPTURE(name);
            Application application(7, layout, "Agents in a ring");
            runtime.camera.pixels_per_unit = 2 * demo::initial_zoom;
            for (int frame = 0; frame < 90; ++frame)
                application.advance(1.0 / 60, {}, runtime.camera, view);
            application.time().set_paused(true);
            application.advance(0, {}, runtime.camera, view);
            demo::render(runtime, application, {}, {}, view);
            REQUIRE(demo::entrance_rings(application.simulation()).size() == 1);
            const Clicks clicks = clicked_everywhere(runtime, application.simulation(), view);
            CHECK(clicks.wrong == 0);
            marks += clicks.marks;
            in_marks += clicks.in_marks;
        }
        CHECK(marks > 0);
        CHECK(in_marks > 0);
    }
}

TEST_CASE("a click on a group's color is an agent of that group, in 2.5D and 3D (#911)") {
    demo::SceneLayout layout;
    layout.player = {0, -10};
    layout.walls = {demo::Wall::box({0, -1.5f}, {4, 0.4f})};
    layout.rules = {{.at = 0.5f, .enter = {.agents = 6, .area = {{-8, 1}, {-4, 4}}, .stops = {{6, 0}}}},
                    {.at = 0.5f, .enter = {.agents = 6, .area = {{4, 1}, {8, 4}}, .stops = {{-6, 0}}}}};
    for (const Vec2 window : {desktop, phone}) {
        Runtime runtime("Demo groups", int(window.x), int(window.y));
        open_window(runtime, window);
        for (const auto &[name, view] : tilted_views) {
            CAPTURE(window.x);
            CAPTURE(name);
            Application application(7, layout, "Two groups");
            const auto &rules = application.simulation().rules();
            runtime.camera = {};
            runtime.camera.viewport = window;
            runtime.camera.pixels_per_unit = 2 * demo::initial_zoom;
            for (int frame = 0; frame < 150; ++frame)
                application.advance(1.0 / 60, {}, runtime.camera, view);
            REQUIRE(rules.travellers().size() == 12);
            REQUIRE(demo::entrance_rings(application.simulation()).empty());
            application.time().set_paused(true);
            application.advance(0, {}, runtime.camera, view);
            demo::render(runtime, application, {}, {}, view);
            const auto frame = runtime.reader().frame();
            const kinetra::SceneCamera eye{runtime.camera, view};
            std::array<int, 2> clicked{};
            int wrong = 0;
            for (int y = 3; y < frame.height - 3; y += 3)
                for (int x = 3; x < frame.width - 3; x += 3) {
                    const auto pixel = frame.pixel(x, y);
                    if (frame.pixel(x - 2, y) != pixel || frame.pixel(x + 2, y) != pixel ||
                        frame.pixel(x, y - 2) != pixel || frame.pixel(x, y + 2) != pixel)
                        continue;
                    for (std::size_t rule = 0; rule < clicked.size(); ++rule) {
                        if (!shows(pixel, demo::group_color(rules, rule)))
                            continue;
                        const auto pointed = demo::pointed_at(application.simulation(), eye,
                                                              {float(x) + 0.5f, float(y) + 0.5f});
                        const auto member = std::ranges::any_of(rules.travellers(), [&](const auto &each) {
                            return pointed.body == each.body && each.rule == rule;
                        });
                        ++clicked[rule];
                        wrong += !member;
                    }
                }
            CHECK(clicked[0] > 20);
            CHECK(clicked[1] > 20);
            CHECK(wrong == 0);
        }
    }
}

TEST_CASE("far from the player a click means the wall or the floor that the picture shows there") {
    for (const Vec2 window : {desktop, phone}) {
        Runtime runtime("Demo far away", int(window.x), int(window.y));
        open_window(runtime, window);
        for (const auto &[name, view] : tilted_views) {
            CAPTURE(window.x);
            CAPTURE(name);
            Application application(demo::default_agent_count, 7);
            FrameCommands looking;
            looking.debug = looking.ghost = true;
            runtime.camera.pixels_per_unit = demo::initial_zoom;
            application.advance(0, looking, runtime.camera, view);
            runtime.camera.position += Vec2{400, 300};
            application.advance(0, looking, runtime.camera, view);
            demo::render(runtime, application, {}, {}, view);
            const Clicks clicks = clicked_everywhere(runtime, application.simulation(), view);
            CHECK(clicks.unloaded > 100);
            CHECK(clicks.unloaded == clicks.bodies);
            CHECK(clicks.floors > 1000);
            CHECK(clicks.wrong == 0);
        }
    }
}

TEST_CASE("nothing of a world far below the window is drawn in it, not even the labels") {
    for (const Vec2 window : {desktop, phone}) {
        Runtime runtime("Demo far below", int(window.x), int(window.y));
        open_window(runtime, window);
        for (const auto &[name, view] : scene_views) {
            CAPTURE(window.x);
            CAPTURE(name);
            Application application(demo::default_agent_count, 7, Scenario::crossing);
            FrameCommands aided;
            aided.debug = aided.forces = aided.trails = true;
            aided.aids = kinetra::AidedBodies::all;
            const auto &simulation = application.simulation();
            const auto warned = [&] {
                return std::ranges::any_of(simulation.population().agents(), [&](const auto &agent) {
                    const auto *aids = simulation.record().aids(agent.body());
                    return aids && aids->encounter;
                });
            };
            for (int frame = 0; frame < 600 && !warned(); ++frame)
                application.advance(1.0 / 60, aided, runtime.camera, view);
            application.time().set_paused(true);
            application.advance(0, aided, runtime.camera, view);
            REQUIRE(warned());
            Layers every;
            for (std::size_t i = 0; i < demo::layer_count; ++i)
                every.toggle(Layer(i));
            aided.ghost = true;
            aided.camera_pan = {0, 6};
            for (int step = 0; step < 8; ++step) {
                CAPTURE(step);
                application.advance(0.1, aided, runtime.camera, view);
                if (step < 5)
                    continue;
                demo::render(runtime, application, every, {}, view);
                REQUIRE(warned());
                const auto &rgba = runtime.reader().frame().rgba;
                int drawn = 0;
                for (std::size_t i = 4; i < rgba.size(); i += 4)
                    drawn += !std::equal(rgba.begin(), rgba.begin() + 3, rgba.begin() + std::ptrdiff_t(i));
                CHECK(drawn == 0);
            }
        }
    }
}

TEST_CASE("the time to an encounter stands beside the agent's outline on the floor, in every view") {
    Runtime runtime("Demo encounter labels", int(desktop.x), int(desktop.y));
    open_window(runtime, desktop);
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Application application(demo::default_agent_count, 7, Scenario::crossing);
        FrameCommands aided;
        aided.debug = true;
        aided.aids = kinetra::AidedBodies::all;
        const auto &simulation = application.simulation();
        const auto &agents = simulation.population().agents();
        const auto warned = [&](const auto &agent) {
            const auto *aids = simulation.record().aids(agent.body());
            return aids && aids->encounter;
        };
        for (int frame = 0; frame < 600 && std::ranges::none_of(agents, warned); ++frame)
            application.advance(1.0 / 60, aided, runtime.camera, view);
        const auto agent = std::ranges::find_if(agents, warned);
        REQUIRE(agent != agents.end());
        demo::render(runtime, application, {Layer::aids}, {}, view);
        const auto bare = runtime.reader().frame();
        demo::render(runtime, application, {Layer::aids, Layer::encounter}, {}, view);
        const auto named = runtime.reader().frame();
        const Vec2 met = simulation.record().aids(agent->body())->encounter->agent;
        const Vec2 at = pixel_at(runtime.camera, view, met);
        const kinetra::SceneCamera eye{runtime.camera, view};
        const float radius =
            simulation.bodies().body(agent->body()).radius * eye.pixels_per_unit(kinetra::at_height(met, 0));
        int lettered = 0;
        for (int y = 0; y < 7; ++y)
            for (int x = 0; x < 30; ++x) {
                const int column = int(at.x + radius) + 4 + x, row = int(at.y - radius) - 9 + y;
                lettered += named.pixel(column, row) != bare.pixel(column, row);
            }
        CHECK(lettered > 20);
    }
}

TEST_CASE("every layer draws in every view, alone and together, with an agent selected") {
    for (const Vec2 window : {desktop, phone}) {
        Runtime runtime("Demo layers", int(window.x), int(window.y));
        open_window(runtime, window);
        for (const auto scenario : {Scenario::terrain, Scenario::crossing, Scenario::fleet})
            for (const auto &[name, view] : scene_views) {
                CAPTURE(demo::scenario_name(scenario));
                CAPTURE(name);
                Application application(demo::default_agent_count, 7, scenario);
                FrameCommands aided;
                aided.debug = aided.forces = aided.trails = true;
                aided.aids = kinetra::AidedBodies::all;
                aided.zoom_steps = window == phone ? -40.f : 0.f;
                for (int frame = 0; frame < 60; ++frame)
                    application.advance(1.0 / 60, aided, runtime.camera, view);
                aided.zoom_steps = 0;
                const auto &agents = application.simulation().population().agents();
                const auto active =
                    std::ranges::find_if(agents, [](const auto &agent) { return agent.active(); });
                REQUIRE(active != agents.end());
                const auto body = active->body();
                aided.pointer = demo::PointerCommand{
                    PointerAction::walk,
                    pixel_at(runtime.camera, view,
                             application.simulation().bodies().world().body(body).position)};
                application.advance(0, aided, runtime.camera, view);
                REQUIRE(application.simulation().selection().home());
                const auto drawn = [&](const Layers &layers) {
                    demo::render(runtime, application, layers, {}, view);
                    return runtime.reader().frame().rgba;
                };
                const auto bare = drawn({});
                Layers every;
                for (std::size_t i = 0; i < demo::layer_count; ++i) {
                    CAPTURE(i);
                    const auto layer = Layer(i);
                    Layers one;
                    one.toggle(layer);
                    if (demo::parent_layer(layer) != layer)
                        one.toggle(demo::parent_layer(layer));
                    every.toggle(layer);
                    CHECK_NOTHROW(drawn(one));
                }
                for (const auto layer : {Layer::velocity, Layer::collision_shapes, Layer::active_agents}) {
                    CAPTURE(int(layer));
                    Layers one;
                    one.toggle(layer);
                    CHECK(drawn(one) != bare);
                }
                CHECK(drawn(every) != bare);
            }
    }
}

TEST_CASE(
    "Terrain has no empty strip at the top of a tilted view, at the widest zoom, while the player walks") {
    for (const Vec2 window : {desktop, phone}) {
        Runtime runtime("Demo horizon", int(window.x), int(window.y));
        for (const float zoom : {demo::zoom_limits.minimum, demo::debug_zoom_limits.minimum})
            for (const auto &[name, view] : tilted_views) {
                CAPTURE(window.x);
                CAPTURE(zoom);
                CAPTURE(name);
                open_window(runtime, window, zoom);
                Application application(0, 7);
                FrameCommands walk;
                walk.debug = true;
                walk.player.direction = {0, 1};
                for (int frame = 0; frame < 90; ++frame)
                    application.advance(1.0 / 30, walk, runtime.camera, view);
                demo::render(runtime, application, {}, {}, view);
                Camera2D drawn = runtime.camera;
                drawn.position += demo::drawn_camera_shift(application);
                const auto &simulation = application.simulation();
                REQUIRE(simulation.following());
                demo::Terrain whole(application.seed());
                const auto view_area = simulation.view();
                whole.update({view_area.min + simulation.origin(), view_area.max + simulation.origin()}, 0);
                int in_strip = 0;
                for (const auto &[coordinate, bodies] : whole.chunks())
                    for (const auto &placed : bodies) {
                        const Body body = simulation.streamer().local(placed);
                        const auto top = kinetra::SceneCamera{drawn, view}.screen(
                            kinetra::at_height(body.position, demo::solid_height::fixed));
                        if (!top || !in_window(drawn, *top) || top->y > window.y / 5)
                            continue;
                        ++in_strip;
                        CAPTURE(top->x);
                        CAPTURE(top->y);
                        const auto pixel = drawn_at(runtime, *top);
                        CHECK(int(pixel[0]) + pixel[1] + pixel[2] > 100);
                    }
                if (window == desktop || zoom < demo::zoom_limits.minimum)
                    CHECK(in_strip > 0);
            }
    }
}

TEST_CASE("while the view tips over, each picture shows every body that the next one shows at rest") {
    for (const Vec2 window : {desktop, phone})
        for (const bool calm : {false, true}) {
            CAPTURE(window.x);
            CAPTURE(calm);
            Runtime runtime("Demo tipping over", int(window.x), int(window.y));
            open_window(runtime, window);
            Played played(Scenario::terrain, window);
            played.memory->accessibility->calm = calm;
            played.run(5);
            const auto above_status = [&] {
                auto picture = played.picture(runtime);
                picture.resize(std::size_t(window.x) * std::size_t(window.y * 0.9f) * 4);
                return picture;
            };
            int pictures = 0;
            for (const auto mode : {kinetra::ViewMode::angled, kinetra::ViewMode::perspective,
                                    kinetra::ViewMode::flat, kinetra::ViewMode::perspective}) {
                played.memory->chosen_view->mode = mode;
                do {
                    CAPTURE(pictures);
                    played.run(1);
                    const auto tipping = above_status();
                    const auto view = played.memory->view;
                    played.session->advance(0, played.input.next_frame(), played.camera);
                    REQUIRE(played.memory->view == view);
                    CHECK((above_status() == tipping));
                    ++pictures;
                } while (played.memory->view != played.memory->settled_view());
            }
            CHECK(pictures >= (calm ? 4 : 90));
        }
}

TEST_CASE("in a session a click on an agent's drawn top selects it, and one on the floor walks the player") {
    int selected = 0;
    for (const auto &[name, view] : scene_views)
        for (const Vec2 window : {desktop, phone}) {
            CAPTURE(name);
            CAPTURE(window.x);
            Played played(Scenario::doorway, window, view);
            played.run(1);
            const auto &application = played.session->application();
            const auto &simulation = application.simulation();
            for (std::size_t i = 0; i < simulation.population().agents().size(); ++i) {
                const auto home = simulation.population().agents()[i].home();
                const Vec2 top = pixel_at(played.camera, view, demo::testing::position(simulation, i),
                                          demo::solid_height::agent);
                if (!in_window(played.camera, top))
                    continue;
                played.input.move_to(top).click();
                played.run(1);
                REQUIRE(simulation.selection().home());
                CHECK(distance(*simulation.selection().home(), home) == 0);
                ++selected;
            }
            const Vec2 floor = pixel_at(played.camera, view, Vec2{-5, -6});
            REQUIRE(in_window(played.camera, floor));
            played.input.press(Key::shift).move_to(floor).click();
            played.run(1);
            played.input.release(Key::shift);
            REQUIRE(application.last_action() == demo::ActionResult::walking);
            CHECK(distance(simulation.walker().route().back(), Vec2{-5, -6}) < 0.02f);
        }
    CHECK(selected > 0);
}

TEST_CASE("every wall in a tilted window is drawn, on both sides of the edge of the loaded terrain") {
    Runtime runtime("Demo edge of the terrain", int(desktop.x), int(desktop.y));
    for (const auto &[name, view] : tilted_views)
        for (const float side : {-1.f, 1.f}) {
            CAPTURE(name);
            CAPTURE(side);
            open_window(runtime, desktop);
            runtime.camera.position = {};
            Application application(0, 7);
            FrameCommands free_camera;
            free_camera.debug = free_camera.ghost = true;
            application.advance(0, free_camera, runtime.camera, view);
            runtime.camera.position += Vec2{150, 90} * side;
            application.advance(0, free_camera, runtime.camera, view);
            demo::render(runtime, application, {}, {}, view);
            const auto frame = runtime.reader().frame();
            const auto &streamer = application.simulation().streamer();
            int loaded = 0, unloaded = 0, missing = 0;
            for (const auto &[coordinate, bodies] : streamer.preview().chunks())
                for (std::size_t i = 0; i < bodies.size(); ++i) {
                    const auto top = kinetra::SceneCamera{runtime.camera, view}.screen(
                        kinetra::at_height(streamer.local(bodies[i]).position, demo::solid_height::fixed));
                    if (!top || !in_window(runtime.camera, *top))
                        continue;
                    ++(streamer.loads(coordinate, i) ? loaded : unloaded);
                    missing += !shows(frame.pixel(int(top->x), int(top->y)), demo::motion_color::fixed);
                }
            CHECK(loaded > 0);
            CHECK(unloaded > 0);
            CHECK(missing == 0);
        }
}
