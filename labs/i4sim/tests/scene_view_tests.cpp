#include "i4sim/blueprint/blueprint.h"
#include "i4sim/control/blueprint_session.h"
#include "i4sim/control/picking.h"
#include "i4sim/control/view_control.h"
#include "i4sim/controller.h"
#include "i4sim/presentation/detail/compare_view.h"
#include "i4sim/presentation/detail/disruption_view.h"
#include "i4sim/presentation/detail/feedback.h"
#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/presentation/session.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/drawn_solids.h"
#include "i4sim/testing/planned_run.h"
#include "i4sim/testing/showcase.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/side_by_side.h"
#include "kinetra_lab/testing/scene_views.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/frame_reader.h>
#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using i4sim::DisruptionKind;
using i4sim::test::Seen;
using kinetra::Camera2D;
using kinetra::Color;
using kinetra::flip_y;
using kinetra::Key;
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
        if (std::abs(int(pixel[i]) - int(std::lround(std::min(1.f, wanted[i]) * 255))) > 2)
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
    const Vec2 cell = simulation.blueprint().cell_size;
    const auto behind_a_station = [&](const i4sim::Mover &mover) {
        return std::ranges::any_of(producers, [&](const auto &producer) {
            const Vec2 apart = producer.definition.position - mover.body.position;
            return std::abs(apart.x) < cell.x / 2 && apart.y > 0 && apart.y < 1.5f * cell.y;
        });
    };
    while (std::ranges::any_of(movers, behind_a_station)) {
        REQUIRE(simulation.ticks() < 24000);
        simulation.tick();
    }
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
    auto planned = i4sim::test::busy_planned_run("1680x960+", 4);
    for (int tick = 0; tick < 100; ++tick)
        planned.tick();
    auto reservations = i4sim::ViewLayers::none();
    reservations.toggle(i4sim::Layer::reservations);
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
            for (const auto layer :
                 {i4sim::Layer::grid, i4sim::Layer::detection, i4sim::Layer::contact_shapes}) {
                auto one = i4sim::ViewLayers::none();
                one.toggle(layer);
                CHECK(drawn(one) != bare);
            }
            CHECK(drawn(every_layer()) != bare);
            const auto planned_picture = [&](const i4sim::ViewLayers &layers) {
                runtime.begin(i4sim::world_background);
                i4sim::draw_world(runtime, planned, layers, 0, 1, {}, view);
                runtime.end();
                return runtime.reader().frame().rgba;
            };
            CHECK(planned_picture(reservations) != planned_picture(i4sim::ViewLayers::none()));
        }
    }
}

TEST_CASE("the reservations paint each band in its mover's color and leave the run alone, in every view") {
    auto bare = i4sim::test::busy_planned_run(), layered = i4sim::test::busy_planned_run();
    auto on = i4sim::ViewLayers::none();
    on.toggle(i4sim::Layer::reservations);
    for (const Vec2 window : {desktop, phone}) {
        CAPTURE(window.x);
        Runtime runtime("i4sim reservations", int(window.x), int(window.y));
        runtime.reader().read_back(true);
        runtime.poll(false);
        runtime.camera.viewport = window;
        frame_floor(runtime.camera, layered);
        std::array<int, scene_views.size()> painted{};
        for (int tick = 1; tick <= 400; ++tick) {
            bare.tick();
            layered.tick();
            if (tick % 40 != 0)
                continue;
            CAPTURE(tick);
            const auto bands = i4sim::reservation_bands(layered);
            for (std::size_t i = 0; i < scene_views.size(); ++i) {
                const auto &[name, view] = scene_views[i];
                CAPTURE(name);
                const auto ends_drawn = [&](const i4sim::Simulation &simulation,
                                            const i4sim::ViewLayers &layers) {
                    runtime.begin(i4sim::world_background);
                    i4sim::draw_world(runtime, simulation, layers, std::nullopt, 1, {}, view);
                    runtime.end();
                    std::vector<Pixel> pixels;
                    for (const auto &stretch : bands.stretches)
                        pixels.push_back(
                            drawn_at(runtime, pixel_at(runtime.camera, view, flip_y(stretch.to))));
                    return pixels;
                };
                const auto before = ends_drawn(bare, i4sim::ViewLayers::none());
                const auto after = ends_drawn(layered, on);
                for (std::size_t at = 0; at < bands.stretches.size(); ++at) {
                    const auto &stretch = bands.stretches[at];
                    painted[i] += after[at] != before[at] &&
                                  shows(after[at], i4sim::reservation_color(stretch.mover, stretch.ahead));
                }
                CHECK(bare.fingerprint() == layered.fingerprint());
            }
        }
        for (std::size_t i = 0; i < painted.size(); ++i) {
            CAPTURE(scene_views[i].name);
            CHECK(painted[i] > 50);
        }
    }
}

TEST_CASE("where reserved bands cross the floor taken soonest is on top, and every mover stands over them") {
    auto simulation = i4sim::test::busy_planned_run();
    auto on = i4sim::ViewLayers::none();
    on.toggle(i4sim::Layer::reservations);
    Runtime runtime("i4sim crossing reservations", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    runtime.poll(false);
    runtime.camera.viewport = desktop;
    frame_floor(runtime.camera, simulation);
    const float pixel = 1 / runtime.camera.pixels_per_unit;
    const auto box = [](Vec2 position, Vec2 half_extents) {
        kinetra::Body body;
        body.shape = kinetra::Shape::box;
        body.position = position;
        body.half_extents = half_extents;
        return kinetra::convex_shape(body);
    };
    const auto picture = [&](const i4sim::ViewLayers &layers) {
        runtime.begin(i4sim::world_background);
        i4sim::draw_world(runtime, simulation, layers, std::nullopt, 1, {}, {});
        runtime.end();
    };
    const auto seen_at = [&](Vec2 place) {
        return drawn_at(runtime, pixel_at(runtime.camera, {}, flip_y(place)));
    };
    int crossings = 0;
    for (int tick = 1; tick <= 1600; ++tick) {
        simulation.tick();
        if (tick % 80 != 0)
            continue;
        CAPTURE(tick);
        const auto &movers = simulation.fleet().movers;
        const auto bands = i4sim::reservation_bands(simulation);
        std::vector<kinetra::ConvexShape> stretches, solids;
        for (const auto &stretch : bands.stretches)
            stretches.push_back(i4sim::reserved_outline(simulation, stretch));
        for (const auto &mover : movers)
            solids.push_back(box(mover.body.position, mover.body.half_extents));
        for (const auto &end : bands.ends)
            solids.push_back(box(end.position, movers[end.mover].body.half_extents));
        for (const auto &producer : simulation.production().producers())
            solids.push_back(box(producer.definition.position, simulation.blueprint().cell_size / 2));
        picture(i4sim::ViewLayers::none());
        std::vector<Pixel> bare;
        std::vector<bool> bare_floor;
        for (const auto &mover : movers)
            bare.push_back(seen_at(mover.body.position));
        for (const auto &stretch : bands.stretches)
            bare_floor.push_back(shows(seen_at(stretch.to), i4sim::plan_color::floor));
        picture(on);
        for (std::size_t mover = 0; mover < movers.size(); ++mover) {
            CAPTURE(mover);
            CHECK(seen_at(movers[mover].body.position) == bare[mover]);
        }
        for (std::size_t spotted = 0; spotted < bands.stretches.size(); ++spotted) {
            const Vec2 place = bands.stretches[spotted].to;
            const auto spot = box(place, {2 * pixel, 2 * pixel});
            if (!bare_floor[spotted] || std::ranges::any_of(solids, [&](const auto &solid) {
                    return kinetra::distance(spot, solid).distance < 2 * pixel;
                }))
                continue;
            std::optional<std::size_t> top;
            bool clear = true;
            std::vector<std::size_t> crossing;
            for (std::size_t i = 0; i < stretches.size(); ++i) {
                if (kinetra::distance(spot, stretches[i]).distance > 0)
                    continue;
                const auto &stretch = bands.stretches[i];
                crossing.push_back(stretch.mover);
                if (top && stretch.ahead == bands.stretches[*top].ahead)
                    clear = clear && stretch.mover == bands.stretches[*top].mover;
                if (!top || stretch.ahead < bands.stretches[*top].ahead) {
                    top = i;
                    clear = kinetra::covered(spot, std::array{stretches[i]});
                }
            }
            REQUIRE(top);
            if (!clear ||
                std::ranges::all_of(crossing, [&](std::size_t mover) { return mover == crossing.front(); }))
                continue;
            const auto &soonest = bands.stretches[*top];
            CAPTURE(place.x);
            CAPTURE(place.y);
            CHECK(shows(seen_at(place), i4sim::reservation_color(soonest.mover, soonest.ahead)));
            ++crossings;
        }
    }
    CHECK(crossings > 40);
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
    compare.start(leader, i4sim::CompareChoice::make_way);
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

TEST_CASE("the picture shows each solid at its height, hiding what lies behind it and nothing more") {
    auto blueprint = i4sim::load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json");
    for (auto &mover : blueprint.movers)
        mover.id.clear();
    for (auto &producer : blueprint.producers)
        producer.id.clear();
    i4sim::Simulation simulation(blueprint, 42);
    simulation.run();
    for (int tick = 0; tick < 800; ++tick)
        simulation.tick();
    const auto solids = i4sim::test::drawn_solids(simulation, true);
    for (const Vec2 window : {desktop, phone}) {
        Runtime runtime("i4sim heights", int(window.x), int(window.y));
        runtime.reader().read_back(true);
        runtime.poll(false);
        runtime.camera.viewport = window;
        frame_floor(runtime.camera, simulation);
        runtime.camera.pixels_per_unit *= window.x < window.y ? 4 : 1;
        for (const auto &[name, view] : scene_views) {
            CAPTURE(window.x);
            CAPTURE(name);
            runtime.begin(i4sim::world_background);
            i4sim::draw_world(runtime, simulation, i4sim::ViewLayers::none(), std::nullopt, 1, {}, view);
            runtime.end();
            const auto frame = runtime.reader().frame();
            const kinetra::SceneCamera eye{runtime.camera, view};
            const auto under_a_label = [&](Vec2 at) {
                return std::ranges::any_of(solids, [&](const auto &solid) {
                    if (solid.seen.kind != Seen::Kind::mover && solid.seen.kind != Seen::Kind::producer)
                        return false;
                    const Vec2 anchor = pixel_at(runtime.camera, view, solid.center, solid.top);
                    return std::abs(at.x - anchor.x) < 8 && std::abs(at.y - anchor.y) < 26;
                });
            };
            int tops = 0, wrong_tops = 0, elsewhere = 0, wrong_elsewhere = 0;
            for (int y = 0; y < frame.height; y += 2)
                for (int x = 0; x < frame.width; x += 2) {
                    const Vec2 at{float(x) + 0.5f, float(y) + 0.5f};
                    const auto seen = i4sim::test::plainly_seen_at(solids, eye, at, 2);
                    if (!seen || seen->side || under_a_label(at))
                        continue;
                    const bool mover_drawn = shows(frame.pixel(x, y), i4sim::mover_color::normal);
                    if (seen->kind == Seen::Kind::mover) {
                        ++tops;
                        wrong_tops += !mover_drawn;
                    } else {
                        ++elsewhere;
                        wrong_elsewhere += mover_drawn;
                    }
                }
            CHECK(tops > 20);
            CHECK(elsewhere > 1000);
            CHECK(wrong_tops == 0);
            CHECK(wrong_elsewhere == 0);
        }
    }
}

TEST_CASE("the chip of a mover below the window waits at the bottom, however far below the mover is") {
    const auto simulation = factory("3840x2400");
    const Vec2 mover = flip_y(simulation.fleet().movers[0].body.position);
    for (const auto &[name, view] : scene_views)
        for (const Vec2 window : {desktop, phone})
            for (const float windows_away : {0.8f, 1.2f, 1.6f, 2.f, 3.f}) {
                CAPTURE(name);
                CAPTURE(window.x);
                CAPTURE(windows_away);
                Camera2D camera;
                camera.viewport = window;
                camera.pixels_per_unit = 2;
                camera.position = mover + Vec2{0, windows_away * camera.world_length(window.y)};
                const auto chip =
                    i4sim::place_disruption_chip(simulation, {DisruptionKind::mover_failure, 0, true}, camera,
                                                 kinetra::Device::mouse, 1, 100, std::nullopt, view);
                REQUIRE(chip);
                CHECK(chip->rect.center().y > window.y / 2);
            }
}

TEST_CASE("in COMPARE a click on a mover's drawn top selects it, also after a drag in either half") {
    const auto simulation = factory("3840x2400");
    const float top = i4sim::solid_height(simulation.blueprint(), i4sim::solid_share::mover);
    for (const auto &[name, view] : scene_views)
        for (const Vec2 window : {desktop, phone})
            for (const auto &[right_half, mover] :
                 {std::pair{false, 0u}, std::pair{true, 0u}, std::pair{true, 10u}, std::pair{true, 20u}}) {
                CAPTURE(name);
                CAPTURE(window.x);
                CAPTURE(right_half);
                CAPTURE(mover);
                Played played(window, view);
                played.input.tap(Key::c);
                played.run(1, 0);
                played.input.tap(Key::enter);
                played.run(2, 0);
                REQUIRE(played.session->status().find(" | COMPARE ") != std::string::npos);

                const auto sides = kinetra_lab::side_by_side(i4sim::compare_area(window));
                const auto &dragged = right_half ? sides.b : sides.a;
                Camera2D half;
                half.viewport = sides.a.size;
                i4sim::ViewControl control;
                control.frame_scene_now(
                    half, simulation.blueprint().dimension, view,
                    i4sim::solid_height(simulation.blueprint(), i4sim::solid_share::producer));

                const Vec2 grab = dragged.center() + Vec2{30, 60};
                played.input.move_to(grab).press_button(kinetra::MouseButton::left);
                played.run(1, 0);
                const Vec2 first = grab + Vec2{0, 16}, last = first + Vec2{-20, -50};
                const auto held = [&](Vec2 pixel) {
                    return kinetra::SceneCamera{half, view}.ground(pixel - dragged.corner);
                };
                const auto drag_to = [&](Vec2 from, Vec2 to) {
                    played.input.move_to(to);
                    played.run(1, 0);
                    const Vec2 moved = held(from) - held(to);
                    half.position += moved;
                };
                drag_to(grab, first);
                drag_to(first, last);
                played.input.release_button(kinetra::MouseButton::left);
                played.run(2, 0);

                const Vec2 in_half =
                    pixel_at(half, view, flip_y(simulation.fleet().movers[mover].body.position), top);
                REQUIRE(kinetra_lab::testing::in_window(half, in_half));
                played.input.move_to(sides.a.corner + in_half).click();
                played.run(2, 0);
                const auto &entries = played.session->explained().entries();
                const auto chip = std::ranges::find(entries, i4sim::disruption_chip_card,
                                                    [](const auto &entry) { return entry.card; });
                REQUIRE(chip != entries.end());
                const auto beside = i4sim::place_disruption_chip(
                    simulation, {DisruptionKind::mover_failure, mover, true}, half, kinetra::Device::mouse, 1,
                    chip->rect.size.x - 20, std::nullopt, view);
                REQUIRE(beside);
                CHECK(distance(beside->rect.center() + sides.a.corner, chip->rect.center()) < 3);
            }
}

TEST_CASE("a drag in COMPARE follows its own half, and from between the halves the one under the pointer") {
    const auto simulation = factory("3840x2400");
    const auto &movers = simulation.fleet().movers;
    const float top = i4sim::solid_height(simulation.blueprint(), i4sim::solid_share::mover);
    constexpr float clear_of_border = 25;
    enum class Start { first_half, second_half, between };
    enum class End { first_half, second_half };
    for (const auto &[name, view] : scene_views)
        for (const Vec2 window : {desktop, phone})
            for (const Start start : {Start::first_half, Start::second_half, Start::between})
                for (const bool touch : {false, true})
                    for (const End end : {End::first_half, End::second_half}) {
                        CAPTURE(name);
                        CAPTURE(window.x);
                        CAPTURE(int(start));
                        CAPTURE(touch);
                        CAPTURE(int(end));
                        Played played(window, view);
                        played.input.tap(Key::c);
                        played.run(1, 0);
                        played.input.tap(Key::enter);
                        played.run(2, 0);

                        const auto sides = kinetra_lab::side_by_side(i4sim::compare_area(window));
                        Camera2D half;
                        half.viewport = sides.a.size;
                        i4sim::ViewControl control;
                        control.frame_scene_now(
                            half, simulation.blueprint().dimension, view,
                            i4sim::solid_height(simulation.blueprint(), i4sim::solid_share::producer));

                        const Vec2 border = sides.between.center();
                        const Vec2 inside = sides.upright
                                                ? Vec2{0, sides.between.size.y / 2 + clear_of_border}
                                                : Vec2{sides.between.size.x / 2 + clear_of_border, 0};
                        const Vec2 in_first = border - inside, in_second = border + inside;
                        const Vec2 grab = start == Start::between      ? border
                                          : start == Start::first_half ? in_first
                                                                       : in_second;
                        std::vector<Vec2> path{border, in_first + Vec2{0, 25}, border, in_second};
                        if (end == End::first_half)
                            path = {border, in_second + Vec2{0, 25}, border, in_first};
                        path.push_back(path.back() + (sides.upright ? Vec2{-15, 10} : Vec2{-15, 90}));
                        touch ? played.input.touch_down(1, grab)
                              : played.input.move_to(grab).press_button(kinetra::MouseButton::left);
                        played.run(1, 0);
                        for (const Vec2 at : path) {
                            touch ? played.input.touch_move(1, at) : played.input.move_to(at);
                            played.run(1, 0);
                        }
                        touch ? played.input.touch_up(1)
                              : played.input.release_button(kinetra::MouseButton::left);
                        played.run(2, 0);

                        const auto held = [&](const kinetra::ui::Rect &own, Vec2 pixel) {
                            if (view.mode == kinetra::ViewMode::perspective)
                                pixel.y = std::max(pixel.y, own.top());
                            return kinetra::SceneCamera{half, view}.ground(pixel - own.corner);
                        };
                        Vec2 from = grab;
                        for (const Vec2 to : path) {
                            const bool second =
                                start == Start::between ? sides.b.contains(to) : start == Start::second_half;
                            const auto &own = second ? sides.b : sides.a;
                            const Vec2 moved = held(own, from) - held(own, to);
                            half.position += moved;
                            from = to;
                        }

                        const kinetra::SceneCamera eye{half, view};
                        std::optional<std::size_t> shown;
                        Vec2 in_half;
                        for (std::size_t i = 0; i < movers.size(); ++i) {
                            const Vec2 at = pixel_at(half, view, flip_y(movers[i].body.position), top);
                            const auto hit =
                                i4sim::picked_target(simulation, eye, at, i4sim::mouse_pick_pixels);
                            const Vec2 middle = half.viewport / 2;
                            if (!hit || hit->kind != DisruptionKind::mover_failure || hit->index != i ||
                                !kinetra_lab::testing::in_window(half, at) ||
                                (shown && distance(in_half, middle) <= distance(at, middle)))
                                continue;
                            shown = i;
                            in_half = at;
                        }
                        REQUIRE(shown);
                        played.input.move_to(sides.a.corner + in_half).click();
                        played.run(2, 0);
                        const auto &entries = played.session->explained().entries();
                        const auto chip = std::ranges::find(entries, i4sim::disruption_chip_card,
                                                            [](const auto &entry) { return entry.card; });
                        CHECK(chip != entries.end());
                        if (chip == entries.end())
                            continue;
                        const auto beside = i4sim::place_disruption_chip(
                            simulation, {DisruptionKind::mover_failure, *shown, true}, half,
                            kinetra::Device::mouse, 1, chip->rect.size.x - 20, std::nullopt, view);
                        REQUIRE(beside);
                        CHECK(distance(beside->rect.center() + sides.a.corner, chip->rect.center()) < 3);
                    }
}

TEST_CASE("a comparison that starts or is fitted right after TAB shows the floor as after a fit at rest") {
    Runtime runtime("i4sim compare after TAB", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    for (const bool starts : {true, false})
        for (const int tabs : {1, 2}) {
            CAPTURE(starts);
            CAPTURE(tabs);
            Played played(desktop);
            played.session = i4sim::create_session(42, i4sim::default_blueprint_directory(),
                                                   i4sim::test::blueprint_directory() / "3840x2400.json",
                                                   false, 200, played.memory);
            const auto press = [&](Key key) {
                played.input.tap(key);
                played.run(1);
            };
            const auto choose_view = [&] {
                for (int tab = 0; tab < tabs; ++tab)
                    press(Key::tab);
            };
            if (starts)
                choose_view();
            press(Key::c);
            press(Key::enter);
            if (!starts) {
                played.run(5);
                choose_view();
                press(Key::f);
            }
            REQUIRE(played.memory->view != tilted_views.at(std::size_t(tabs) - 1).view);
            played.run(60);
            REQUIRE(played.session->status().find(" | COMPARE ") != std::string::npos);
            REQUIRE(played.memory->view == tilted_views.at(std::size_t(tabs) - 1).view);
            const auto shown = played.picture(runtime);
            press(Key::f);
            played.run(2);
            CHECK((shown == played.picture(runtime)));
        }
}
