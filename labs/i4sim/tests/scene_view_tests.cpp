#include "i4sim/blueprint/blueprint.h"
#include "i4sim/control/blueprint_session.h"
#include "i4sim/control/picking.h"
#include "i4sim/control/view_control.h"
#include "i4sim/presentation/detail/compare_view.h"
#include "i4sim/presentation/detail/disruption_view.h"
#include "i4sim/presentation/detail/feedback.h"
#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/presentation/session.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/showcase.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/side_by_side.h"
#include "kinetra_lab/testing/scene_views.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/frame_reader.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using i4sim::DisruptionKind;
using kinetra::Camera2D;
using kinetra::Color;
using kinetra::flip_y;
using kinetra::Key;
using kinetra::MouseButton;
using kinetra::Runtime;
using kinetra::SceneView;
using kinetra::SyntheticInput;
using kinetra::Vec2;
using kinetra_lab::testing::pixel_at;
using kinetra_lab::testing::scene_views;
using kinetra_lab::testing::tilted_views;

namespace {
constexpr Vec2 desktop{1280, 800}, phone{390, 844};
using Pixel = std::array<std::uint8_t, 4>;

bool shows(Pixel pixel, Color color) {
    const std::array wanted{color.r, color.g, color.b};
    for (std::size_t i = 0; i < wanted.size(); ++i)
        if (std::abs(int(pixel[i]) - int(std::min(1.f, wanted[i]) * 255 + 0.5f)) > 2)
            return false;
    return true;
}

Pixel drawn_at(Runtime &runtime, Vec2 pixel) {
    return runtime.reader().frame().pixel(int(pixel.x), int(pixel.y));
}

i4sim::Simulation factory(std::string_view blueprint) {
    i4sim::Simulation simulation(
        i4sim::load_blueprint(i4sim::test::blueprint_directory() / (std::string(blueprint) + ".json")), 42);
    simulation.run();
    return simulation;
}

void frame_floor(Camera2D &camera, const i4sim::Simulation &simulation) {
    i4sim::ViewControl control;
    control.fit_later();
    control.update_camera(camera, simulation.blueprint().dimension);
    camera.pixels_per_unit *= 0.6f;
}

i4sim::ViewLayers every_layer() {
    i4sim::ViewLayers layers;
    for (std::size_t i = 0; i < i4sim::layer_count; ++i)
        if (!layers.selected(i4sim::Layer(i)))
            layers.toggle(i4sim::Layer(i));
    return layers;
}

struct Played {
    std::shared_ptr<kinetra_lab::GuideMemory> memory = std::make_shared<kinetra_lab::GuideMemory>();
    std::unique_ptr<kinetra_lab::Session> session;
    SyntheticInput input;
    Camera2D camera;

    explicit Played(Vec2 viewport, SceneView view = {}) {
        memory->view = view;
        session =
            i4sim::create_session(42, i4sim::default_blueprint_directory(),
                                  i4sim::test::blueprint_directory() / "3840x2400.json", true, 200, memory);
        session->run_every_due_tick();
        camera.viewport = viewport;
    }
    void run(int frames, double elapsed = 1.0 / 60) {
        for (int i = 0; i < frames; ++i)
            session->advance(elapsed, input.next_frame(), camera);
    }
    std::vector<std::uint8_t> picture(Runtime &runtime) {
        runtime.camera = camera;
        session->render(runtime);
        camera = runtime.camera;
        return runtime.reader().frame().rgba;
    }
};
}

TEST_CASE("the top of every mover and producer is drawn where a click on it lands, in every view") {
    auto simulation = factory("3840x2400");
    for (int tick = 0; tick < 1200; ++tick)
        simulation.tick();
    const auto &movers = simulation.fleet().movers;
    const auto &producers = simulation.production().producers();
    const float mover_top = i4sim::solid_height(simulation.blueprint(), i4sim::solid_share::mover),
                producer_top = i4sim::solid_height(simulation.blueprint(), i4sim::solid_share::producer);
    for (const Vec2 window : {desktop, phone}) {
        Runtime runtime("i4sim tops", int(window.x), int(window.y));
        runtime.reader().read_back(true);
        runtime.poll(false);
        runtime.camera.viewport = window;
        frame_floor(runtime.camera, simulation);
        const float zoom = runtime.camera.pixels_per_unit * 6;
        for (const auto &[name, view] : scene_views) {
            CAPTURE(window.x);
            CAPTURE(name);
            const auto look = [&](Vec2 position, float height) {
                runtime.camera.position = flip_y(position);
                runtime.camera.pixels_per_unit = zoom;
                runtime.begin(i4sim::world_background);
                i4sim::draw_world(runtime, simulation, i4sim::ViewLayers::none(), std::nullopt, 1, {}, view);
                runtime.end();
                return pixel_at(runtime.camera, view, flip_y(position), height);
            };
            for (std::size_t i = 0; i < movers.size(); ++i) {
                CAPTURE(i);
                const Vec2 corner = movers[i].body.half_extents * 0.8f;
                const Vec2 at = look(movers[i].body.position + corner, mover_top);
                CHECK(shows(drawn_at(runtime, at), i4sim::mover_color::normal));
                const auto hit =
                    i4sim::picked_target(simulation, kinetra::SceneCamera{runtime.camera, view}, at, 0);
                REQUIRE(hit);
                CHECK(hit->kind == DisruptionKind::mover_failure);
                CHECK(hit->index == i);
            }
            for (std::size_t i = 0; i < producers.size(); ++i) {
                CAPTURE(i);
                const Vec2 aside{0.35f * simulation.blueprint().cell_size.x, 0};
                const Vec2 at = look(producers[i].definition.position + aside, producer_top);
                const auto pixel = drawn_at(runtime, at);
                CHECK(std::ranges::any_of(i4sim::producer_color::all,
                                          [&](Color color) { return shows(pixel, color); }));
                const auto hit =
                    i4sim::picked_target(simulation, kinetra::SceneCamera{runtime.camera, view}, at, 0);
                REQUIRE(hit);
                CHECK(hit->kind == DisruptionKind::producer_stop);
                CHECK(hit->index == i);
            }
        }
    }
}

TEST_CASE("a producer hides what stands behind it, and what lies on the floor stays under a mover") {
    auto simulation = factory("3840x2400");
    Runtime runtime("i4sim hiding", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    runtime.poll(false);
    runtime.camera.viewport = desktop;
    const auto &producers = simulation.production().producers();
    const float cell = simulation.blueprint().cell_size.y;
    const float top = i4sim::solid_height(simulation.blueprint(), i4sim::solid_share::producer);
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        int hidden = 0;
        for (const auto &front : producers) {
            const auto behind = std::ranges::find_if(producers, [&](const auto &other) {
                return kinetra::distance(other.definition.position + Vec2{0, cell},
                                         front.definition.position) < 1;
            });
            if (behind == producers.end() || !front.definition.rectangular)
                continue;
            const Vec2 back_edge = front.definition.position - Vec2{0.1f * cell, 0.48f * cell};
            runtime.camera.position = flip_y(back_edge);
            runtime.camera.pixels_per_unit = 1;
            runtime.begin(i4sim::world_background);
            i4sim::draw_world(runtime, simulation, i4sim::ViewLayers::none(), std::nullopt, 1, {}, view);
            runtime.end();
            const Vec2 at = pixel_at(runtime.camera, view, flip_y(back_edge), top);
            const Vec2 ground = flip_y(kinetra::SceneCamera{runtime.camera, view}.ground(at));
            REQUIRE(std::abs(ground.y - behind->definition.position.y) < cell / 2);
            CHECK(shows(drawn_at(runtime, at), i4sim::producer_color::manual));
            ++hidden;
        }
        CHECK(hidden > 0);
    }
}

TEST_CASE("every debug layer draws in every view, alone and together, over a disturbed factory") {
    auto simulation = factory("1680x960+");
    simulation.keep_steering(true);
    simulation.diagnose_forces(true);
    simulation.record_aids(kinetra::AidedBodies::all, std::nullopt);
    i4sim::Feedback feedback;
    feedback.advance(0, simulation, 1);
    simulation.disrupt({DisruptionKind::mover_failure, 0, true});
    simulation.disrupt({DisruptionKind::producer_stop, 0, true});
    const auto &grid = simulation.floor_plan().grid();
    for (int cell = 0; cell < grid.width() * grid.height(); ++cell)
        if (simulation.floor_plan().aisle_origin(cell) &&
            simulation.disrupt({DisruptionKind::aisle_block, std::size_t(cell), true}))
            break;
    REQUIRE_FALSE(simulation.floor_plan().closed_aisles().empty());
    for (int tick = 0; tick < 1500; ++tick)
        simulation.tick();
    for (const auto &mover : simulation.fleet().movers)
        if (mover.product)
            simulation.disrupt({DisruptionKind::rush_order, std::size_t(*mover.product), true});
    feedback.advance(0.01, simulation, 1);
    for (const Vec2 window : {desktop, phone}) {
        Runtime runtime("i4sim layers", int(window.x), int(window.y));
        runtime.reader().read_back(true);
        runtime.poll(false);
        runtime.camera.viewport = window;
        frame_floor(runtime.camera, simulation);
        for (const auto &[name, view] : scene_views) {
            CAPTURE(name);
            const auto drawn = [&](const i4sim::ViewLayers &layers) {
                runtime.begin(i4sim::world_background);
                i4sim::draw_world(runtime, simulation, layers, 0, 1, {}, view);
                i4sim::draw_feedback(runtime, simulation, feedback, view);
                i4sim::draw_selected_aisle(runtime, simulation,
                                           simulation.floor_plan().closed_aisles().front(), view);
                runtime.end();
                return runtime.reader().frame().rgba;
            };
            const auto bare = drawn(i4sim::ViewLayers::none());
            for (std::size_t i = 0; i < i4sim::layer_count; ++i) {
                CAPTURE(i);
                auto one = i4sim::ViewLayers::none();
                const auto layer = i4sim::Layer(i);
                one.toggle(layer);
                if (i4sim::parent_layer(layer) != layer)
                    one.toggle(i4sim::parent_layer(layer));
                CHECK_NOTHROW(drawn(one));
            }
            for (const auto layer : {i4sim::Layer::grid, i4sim::Layer::heatmap, i4sim::Layer::detection,
                                     i4sim::Layer::contact_shapes}) {
                auto one = i4sim::ViewLayers::none();
                one.toggle(layer);
                CHECK(drawn(one) != bare);
            }
            CHECK(drawn(every_layer()) != bare);
        }
    }
}

TEST_CASE("a visit to the other views changes neither the 2D picture nor the run") {
    for (const Vec2 window : {desktop, phone}) {
        CAPTURE(window.x);
        Runtime runtime("i4sim round trip", int(window.x), int(window.y));
        runtime.reader().read_back(true);
        runtime.poll(false);
        Played stayed(window), visited(window);
        stayed.run(120);
        visited.run(120);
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
                played->input.tap(Key::two);
                played->run(45);
                played->input.tap(Key::two);
                played->run(45);
                played->picture(runtime);
            }
        }
        visited.memory->view = {};
        CHECK(visited.picture(runtime) == stayed.picture(runtime));
        CHECK(visited.session->status() == stayed.session->status());
    }
}

TEST_CASE("in the session a click on a mover's drawn top selects it, and its chip lies beside that top") {
    for (const auto &[name, view] : scene_views)
        for (const Vec2 window : {desktop, phone}) {
            CAPTURE(name);
            CAPTURE(window.x);
            const auto simulation = factory("3840x2400");
            Played played(window, view);
            played.run(1, 0);
            const Vec2 position = simulation.fleet().movers[0].body.position;
            const float top = i4sim::solid_height(simulation.blueprint(), i4sim::solid_share::mover);
            const Vec2 at = pixel_at(played.camera, view, flip_y(position), top);
            played.input.move_to(at).click();
            played.run(1, 0);
            played.run(1, 0);
            const auto &entries = played.session->explained().entries();
            const auto chip = std::ranges::find(entries, i4sim::disruption_chip_card,
                                                [](const auto &entry) { return entry.card; });
            REQUIRE(chip != entries.end());
            CHECK_FALSE(chip->rect.contains(at));
            CHECK(chip->rect.left() >= 0);
            CHECK(chip->rect.right() <= window.x);
        }
}

TEST_CASE("COMPARE keeps every view inside its two halves, and both halves show the same picture") {
    i4sim::BlueprintSession leader(42, true, 200);
    REQUIRE(leader.load(i4sim::test::showcase_blueprint("corridor-passing")));
    i4sim::CompareView compare;
    compare.start(leader, i4sim::CompareChoice::safety_stop);
    REQUIRE(compare.run()->ticks() == leader.simulation().ticks());
    for (const Vec2 window : {desktop, phone}) {
        CAPTURE(window.x);
        Runtime runtime("i4sim compare views", int(window.x), int(window.y));
        runtime.reader().read_back(true);
        runtime.poll(false);
        runtime.camera.viewport = window;
        const auto sides = kinetra_lab::side_by_side(i4sim::compare_area(window));
        Camera2D half = runtime.camera;
        half.viewport = sides.a.size;
        half.position = flip_y(leader.simulation().blueprint().dimension / 2);
        half.pixels_per_unit = 2 * half.viewport.x / leader.simulation().blueprint().dimension.x;
        const auto drawn = [&](SceneView view) {
            runtime.begin(i4sim::world_background);
            compare.draw(runtime, leader.simulation(), half, {}, view);
            runtime.end();
            return runtime.reader().frame();
        };
        const auto flat = drawn({});
        for (const auto &[name, view] : tilted_views) {
            CAPTURE(name);
            const auto tilted = drawn(view);
            int outside = 0, inside = 0, unequal = 0;
            const auto within = [](const kinetra::ui::Rect &side, int x, int y) {
                return x >= int(side.left()) - 1 && x <= int(side.right()) + 1 && y >= int(side.top()) - 1 &&
                       y <= int(side.bottom()) + 1;
            };
            for (int y = 0; y < flat.height; ++y)
                for (int x = 0; x < flat.width; ++x) {
                    const bool changed = flat.pixel(x, y) != tilted.pixel(x, y);
                    (within(sides.a, x, y) || within(sides.b, x, y) ? inside : outside) += changed;
                }
            for (int y = 40; y < int(sides.a.size.y) - 4; ++y)
                for (int x = 0; x < int(sides.a.size.x) - 1; ++x)
                    unequal += tilted.pixel(int(sides.a.left()) + x, int(sides.a.top()) + y) !=
                               tilted.pixel(int(sides.b.left()) + x, int(sides.b.top()) + y);
            CHECK(outside == 0);
            CHECK(inside > 1000);
            CHECK(unequal == 0);
        }
    }
}
