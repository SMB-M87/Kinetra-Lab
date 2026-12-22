#include "i4sim/control/picking.h"
#include "i4sim/controller.h"
#include "i4sim/testing/drawn_solids.h"
#include "i4sim/testing/showcase.h"
#include "kinetra_lab/testing/scene_views.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

using i4sim::DisruptionKind;
using i4sim::FactoryAction;
using i4sim::FactoryController;
using i4sim::test::Seen;
using kinetra::Camera2D;
using kinetra::flip_y;
using kinetra::MouseButton;
using kinetra::SceneView;
using kinetra::SyntheticInput;
using kinetra::Vec2;
using kinetra::ViewMode;
using kinetra_lab::testing::in_window;
using kinetra_lab::testing::pixel_at;
using kinetra_lab::testing::scene_views;
using kinetra_lab::testing::tilted_views;

namespace {
constexpr Vec2 desktop{1280, 800}, phone{390, 844};
constexpr float room_around = 0.6f;
constexpr float clear_of_edges = 2, near_an_edge = 14;

struct Factory {
    FactoryController controller{42, true, 200};
    Camera2D camera;
    SyntheticInput input;
    SceneView view;

    Factory(const std::filesystem::path &blueprint, Vec2 viewport, SceneView seen) : view(seen) {
        REQUIRE(controller.load(blueprint));
        camera.viewport = viewport;
        controller.update_camera(camera);
        camera.pixels_per_unit *= room_around;
    }

    void frame(double elapsed = 0) {
        REQUIRE(controller.run_frame(elapsed, input.next_frame(), camera, {}, view));
    }
    void click(Vec2 at) {
        input.move_to(at).click();
        frame();
        frame();
    }
    void tap(Vec2 at) {
        input.touch_tap(1, at);
        frame();
        frame();
    }
    void shift_click(Vec2 at) {
        input.press(i4sim::bindings()[FactoryAction::shift].chords.front().front()).move_to(at).click();
        frame();
        input.release(i4sim::bindings()[FactoryAction::shift].chords.front().front());
        frame();
    }
    const i4sim::Simulation &simulation() const { return controller.simulation(); }
    float height(float share) const { return i4sim::solid_height(simulation().blueprint(), share); }
    Vec2 mover_top(std::size_t index) const {
        return pixel_at(camera, view, flip_y(simulation().fleet().movers.at(index).body.position),
                        height(i4sim::solid_share::mover));
    }
    Vec2 producer_top(std::size_t index) const {
        return pixel_at(camera, view,
                        flip_y(simulation().production().producers().at(index).definition.position),
                        height(i4sim::solid_share::producer));
    }
    Vec2 floor(Vec2 position) const { return pixel_at(camera, view, flip_y(position)); }
};

std::filesystem::path busy_floor() {
    return i4sim::test::blueprint_directory() / "3840x2400.json";
}

std::filesystem::path corridor() {
    return i4sim::test::showcase_blueprint("corridor-passing");
}

bool standing_in_front(const Factory &factory, int cell) {
    const auto &grid = factory.simulation().floor_plan().grid();
    const int below = cell + grid.width();
    return below >= grid.width() * grid.height() || grid.blocked(below);
}

template <typename Look> void across_window(Vec2 viewport, float step, const Look &look) {
    for (float y = step / 2; y < viewport.y; y += step)
        for (float x = step / 2; x < viewport.x; x += step)
            look(Vec2{x, y});
}

struct Tally {
    int tried{}, wrong{};
    std::string first;

    void add(bool right, Vec2 at) {
        ++tried;
        if (right)
            return;
        if (++wrong == 1)
            first = "first at pixel " + std::to_string(int(at.x)) + ", " + std::to_string(int(at.y));
    }
};
}

TEST_CASE("a click and a tap on the drawn top of every mover and producer selects it, in every view") {
    for (const auto &[name, view] : scene_views)
        for (const Vec2 viewport : {desktop, phone}) {
            CAPTURE(name);
            CAPTURE(viewport.x);
            Factory factory(busy_floor(), viewport, view);
            for (int i = 0; i < 240; ++i)
                factory.frame(1.0 / 60);
            const auto movers = factory.simulation().fleet().movers.size();
            const auto producers = factory.simulation().production().producers().size();
            REQUIRE(movers > 10);
            REQUIRE(producers > 10);
            for (const bool touch : {false, true}) {
                CAPTURE(touch);
                const auto point = [&](Vec2 at) {
                    REQUIRE(in_window(factory.camera, at));
                    touch ? factory.tap(at) : factory.click(at);
                };
                for (std::size_t i = 0; i < movers; ++i) {
                    CAPTURE(i);
                    point(factory.mover_top(i));
                    CHECK(factory.controller.selected_mover() == i);
                    CHECK_FALSE(factory.controller.selected_producer());
                }
                for (std::size_t i = 0; i < producers; ++i) {
                    CAPTURE(i);
                    point(factory.producer_top(i));
                    CHECK(factory.controller.selected_producer() == i);
                }
            }
        }
}

TEST_CASE("on a phone a tap just below a mover, on the open floor, still selects it, in every view") {
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Factory factory(busy_floor(), phone, view);
        factory.camera.pixels_per_unit /= room_around;
        const auto &simulation = factory.simulation();
        const auto solids = i4sim::test::drawn_solids(simulation, true);
        const kinetra::SceneCamera eye{factory.camera, view};
        const auto movers = simulation.fleet().movers.size();
        REQUIRE(movers > 10);
        for (std::size_t i = 0; i < movers; ++i) {
            CAPTURE(i);
            const Vec2 beside = factory.mover_top(i) + Vec2{0, 15};
            REQUIRE(in_window(factory.camera, beside));
            REQUIRE(i4sim::test::plainly_seen_at(solids, eye, beside, clear_of_edges) == Seen{});
            factory.tap(beside);
            CHECK(factory.controller.selected_mover() == i);
        }
    }
}

TEST_CASE("where a producer is drawn over a mover, the click is the producer's") {
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        Factory factory(busy_floor(), desktop, view);
        const auto &simulation = factory.simulation();
        const kinetra::SceneCamera eye{factory.camera, view};
        const auto &producers = simulation.production().producers();
        int overlaps = 0;
        for (std::size_t p = 0; p < producers.size(); ++p) {
            const auto front = i4sim::target_screen_box(simulation, eye, DisruptionKind::producer_stop, p);
            for (std::size_t back = 0; back < producers.size(); ++back) {
                const auto behind =
                    i4sim::target_screen_box(simulation, eye, DisruptionKind::producer_stop, back);
                const Vec2 at{front.center().x, front.top() + 1};
                if (producers[back].definition.position.y >= producers[p].definition.position.y ||
                    !behind.contains(at))
                    continue;
                ++overlaps;
                const auto hit = i4sim::picked_target(simulation, eye, at, 0);
                REQUIRE(hit);
                CHECK(hit->kind == DisruptionKind::producer_stop);
                CHECK(hit->index == p);
            }
        }
        CHECK(overlaps > 0);
    }
}

TEST_CASE("a click on the floor picks the aisle drawn there, in every view and at both window sizes") {
    for (const auto &[name, view] : scene_views)
        for (const Vec2 viewport : {desktop, phone}) {
            CAPTURE(name);
            CAPTURE(viewport.x);
            Factory factory(corridor(), viewport, view);
            const auto &floor = factory.simulation().floor_plan();
            const auto &grid = floor.grid();
            const float clear = 2 * grid.cell_size().x;
            int picked = 0;
            for (int cell = 0; cell < grid.width() * grid.height(); ++cell) {
                const bool near_mover =
                    std::ranges::any_of(factory.simulation().fleet().movers, [&](const auto &mover) {
                        return distance(mover.body.position, grid.center(cell)) < clear;
                    });
                if (!floor.aisle_origin(cell) || near_mover || standing_in_front(factory, cell))
                    continue;
                CAPTURE(cell);
                factory.click(factory.floor(grid.center(cell)));
                CHECK(factory.controller.selected_aisle() == cell);
                factory.click(factory.floor(grid.center(cell)));
                CHECK_FALSE(factory.controller.selected_aisle());
                ++picked;
            }
            CHECK(picked > 3);
        }
}

TEST_CASE("a click on the top of a blocked cell picks no aisle behind it") {
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Factory factory(corridor(), desktop, view);
        const auto &floor = factory.simulation().floor_plan();
        const auto &grid = floor.grid();
        const Vec2 cell_size = factory.simulation().blueprint().cell_size;
        int tried = 0;
        for (int cell = grid.width(); cell < grid.width() * grid.height(); ++cell) {
            if (!grid.blocked(cell) || !floor.aisle_origin(cell - grid.width()))
                continue;
            CAPTURE(cell);
            const Vec2 back_edge = grid.center(cell) - Vec2{0, 0.49f * cell_size.y};
            const Vec2 at =
                pixel_at(factory.camera, view, flip_y(back_edge),
                         view.mode == ViewMode::flat ? 0 : factory.height(i4sim::solid_share::blocked_cell));
            const Vec2 ground = flip_y(kinetra::SceneCamera{factory.camera, view}.ground(at));
            if (view.mode != ViewMode::flat)
                REQUIRE(grid.cell(ground) != cell);
            factory.click(at);
            CHECK_FALSE(factory.controller.selected_aisle());
            ++tried;
        }
        CHECK(tried > 0);
    }
}

TEST_CASE("a shift-click sends the selected mover to the floor point under the pointer, in every view") {
    std::optional<Vec2> destination;
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Factory factory(corridor(), desktop, view);
        factory.click(factory.mover_top(0));
        REQUIRE(factory.controller.selected_mover() == 0);
        const Vec2 goal = factory.simulation().fleet().movers[0].body.position + Vec2{260, 0};
        factory.shift_click(factory.floor(goal));
        CHECK(factory.controller.message().empty());
        const auto &mover = factory.simulation().fleet().movers[0];
        CHECK(mover.goal_source == i4sim::GoalKind::manual);
        if (!destination)
            destination = mover.destination;
        CHECK(distance(mover.destination, *destination) < 0.1f);
    }
}

TEST_CASE("a shift-click on a producer is refused, and does not send the mover to the floor behind it") {
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Factory factory(busy_floor(), desktop, view);
        std::size_t free = 0;
        while (factory.simulation().fleet().movers.at(free).product)
            ++free;
        factory.click(factory.mover_top(free));
        REQUIRE(factory.controller.selected_mover() == free);
        for (std::size_t p = 0; p < factory.simulation().production().producers().size(); ++p) {
            CAPTURE(p);
            factory.controller.clear_message();
            factory.shift_click(factory.producer_top(p));
            CHECK(factory.controller.message() ==
                  i4sim::goal_rejection_message(i4sim::GoalRejection::blocked));
        }
    }
}

TEST_CASE("a drag with the mouse or a finger keeps the floor point under the pointer, in every view") {
    for (const auto &[name, view] : scene_views)
        for (const Vec2 viewport : {desktop, phone})
            for (const bool touch : {false, true}) {
                CAPTURE(name);
                CAPTURE(viewport.x);
                CAPTURE(touch);
                Factory factory(busy_floor(), viewport, view);
                Vec2 at = viewport * 0.5f + Vec2{20, 120};
                const auto held = [&] { return kinetra::SceneCamera{factory.camera, view}.ground(at); };
                touch ? factory.input.touch_down(1, at)
                      : factory.input.move_to(at).press_button(MouseButton::left);
                factory.frame();
                const Vec2 first = at + Vec2{40, 0};
                touch ? factory.input.touch_move(1, first) : factory.input.move_to(first);
                factory.frame();
                at = first;
                const Vec2 grip = held(), start = factory.camera.position;
                for (const Vec2 step : {Vec2{-45, 30}, Vec2{70, -180}, Vec2{-5, 140}}) {
                    at = at + step;
                    touch ? factory.input.touch_move(1, at) : factory.input.move_to(at);
                    factory.frame();
                    CHECK(distance(held(), grip) * factory.camera.pixels_per_unit < 0.1f);
                }
                CHECK(distance(factory.camera.position, start) * factory.camera.pixels_per_unit > 5);
            }
}

TEST_CASE("one seed and one input give one fingerprint in every view") {
    std::vector<std::uint64_t> fingerprints;
    for (const auto &[name, view] : scene_views) {
        Factory factory(busy_floor(), desktop, view);
        const auto run = [&] {
            for (int i = 0; i < 60; ++i)
                factory.frame(1.0 / 60);
        };
        run();
        factory.click(factory.mover_top(3));
        factory.input.tap(i4sim::bindings()[FactoryAction::disrupt].chords.front().front());
        run();
        factory.input.move_to(factory.producer_top(2)).click(MouseButton::right);
        run();
        factory.input.move_to(desktop * 0.5f).press_button(MouseButton::left);
        factory.frame();
        factory.input.move_to(desktop * 0.5f + Vec2{90, 60});
        factory.frame();
        factory.input.release_button(MouseButton::left);
        run();
        CHECK(factory.simulation().disrupted(DisruptionKind::mover_failure, 3));
        CHECK(factory.simulation().disrupted(DisruptionKind::producer_stop, 2));
        fingerprints.push_back(factory.simulation().fingerprint());
    }
    CHECK(fingerprints[1] == fingerprints[0]);
    CHECK(fingerprints[2] == fingerprints[0]);
}

TEST_CASE("wherever a mover or a producer can be seen, a click there selects it and not its neighbor" *
          doctest::test_suite("long")) {
    for (const auto &[name, view] : scene_views)
        for (const Vec2 viewport : {desktop, phone}) {
            CAPTURE(name);
            CAPTURE(viewport.x);
            Factory factory(busy_floor(), viewport, view);
            factory.camera.pixels_per_unit /= room_around;
            for (int i = 0; i < 240; ++i)
                factory.frame(1.0 / 60);
            const auto solids = i4sim::test::drawn_solids(factory.simulation(), true);
            const kinetra::SceneCamera eye{factory.camera, view};
            Tally movers, producers;
            across_window(viewport, 7, [&](Vec2 at) {
                const auto seen = i4sim::test::plainly_seen_at(solids, eye, at, clear_of_edges);
                if (!seen || i4sim::test::plainly_seen_at(solids, eye, at, near_an_edge) ||
                    (seen->kind != Seen::Kind::mover && seen->kind != Seen::Kind::producer))
                    return;
                factory.click(at);
                if (seen->kind == Seen::Kind::mover)
                    movers.add(factory.controller.selected_mover() == seen->index &&
                                   !factory.controller.selected_producer(),
                               at);
                else
                    producers.add(factory.controller.selected_producer() == seen->index, at);
            });
            CHECK(movers.tried > 5);
            CHECK(producers.tried > 20);
            CHECK_MESSAGE(movers.wrong == 0, movers.wrong << " of " << movers.tried << ", " << movers.first);
            CHECK_MESSAGE(producers.wrong == 0,
                          producers.wrong << " of " << producers.tried << ", " << producers.first);
        }
}

TEST_CASE("a shift-click means what is seen there: open floor as in 2D, a block or a producer refused" *
          doctest::test_suite("long")) {
    for (const auto &[name, view] : tilted_views)
        for (const Vec2 viewport : {desktop, phone}) {
            CAPTURE(name);
            CAPTURE(viewport.x);
            Factory tilted(busy_floor(), viewport, view), flat(busy_floor(), viewport, {});
            for (auto *factory : {&tilted, &flat}) {
                factory->click(factory->mover_top(0));
                REQUIRE(factory->controller.selected_mover() == 0);
            }
            for (auto *factory : {&tilted, &flat})
                factory->camera.pixels_per_unit /= room_around;
            const auto solids = i4sim::test::drawn_solids(tilted.simulation(), false);
            const kinetra::SceneCamera eye{tilted.camera, view};
            const Vec2 dimension = tilted.simulation().blueprint().dimension;
            Tally floor, blocks;
            across_window(viewport, 5, [&](Vec2 at) {
                const auto seen = i4sim::test::plainly_seen_at(solids, eye, at, clear_of_edges);
                const Vec2 ground = flip_y(eye.ground(at));
                if (!seen || i4sim::test::plainly_seen_at(solids, eye, at, near_an_edge) ||
                    (seen->kind == Seen::Kind::floor &&
                     !kinetra::Aabb{{1, 1}, dimension - Vec2{1, 1}}.overlaps({ground, ground})))
                    return;
                tilted.controller.clear_message();
                tilted.shift_click(at);
                const auto &sent = tilted.simulation().fleet().movers[0];
                if (seen->kind != Seen::Kind::floor) {
                    blocks.add(tilted.controller.message() ==
                                   i4sim::goal_rejection_message(i4sim::GoalRejection::blocked),
                               at);
                    return;
                }
                flat.controller.clear_message();
                flat.shift_click(flat.floor(ground));
                const auto &wanted = flat.simulation().fleet().movers[0];
                floor.add(tilted.controller.message() == flat.controller.message() &&
                              (!flat.controller.message().empty() ||
                               distance(sent.destination, wanted.destination) < 1),
                          at);
            });
            CHECK(floor.tried > 100);
            CHECK(blocks.tried > 10);
            CHECK_MESSAGE(floor.wrong == 0, floor.wrong << " of " << floor.tried << ", " << floor.first);
            CHECK_MESSAGE(blocks.wrong == 0, blocks.wrong << " of " << blocks.tried << ", " << blocks.first);
        }
}

TEST_CASE("a click on open floor beside a body picks no body, and a producer's own block picks the producer" *
          doctest::test_suite("long")) {
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        Factory factory(busy_floor(), desktop, view);
        factory.camera.pixels_per_unit /= room_around;
        const auto &simulation = factory.simulation();
        const auto &grid = simulation.floor_plan().grid();
        const auto &producers = simulation.production().producers();
        const auto solids = i4sim::test::drawn_solids(simulation, true);
        const kinetra::SceneCamera eye{factory.camera, view};
        Tally floor, blocks;
        across_window(desktop, 11, [&](Vec2 at) {
            const auto seen = i4sim::test::plainly_seen_at(solids, eye, at, clear_of_edges);
            if (!seen)
                return;
            const auto hit = i4sim::picked_target(simulation, eye, at, i4sim::mouse_pick_pixels);
            if (seen->kind == Seen::Kind::floor)
                floor.add(!hit, at);
            if (seen->kind != Seen::Kind::cell)
                return;
            const auto standing = std::ranges::find(producers, int(seen->index), [&](const auto &producer) {
                return grid.cell(producer.definition.position);
            });
            if (standing != producers.end())
                blocks.add(hit && hit->kind == DisruptionKind::producer_stop &&
                               hit->index == std::size_t(standing - producers.begin()),
                           at);
        });
        CHECK(floor.tried > 1000);
        CHECK(blocks.tried > 10);
        CHECK_MESSAGE(floor.wrong == 0, floor.wrong << " of " << floor.tried << ", " << floor.first);
        CHECK_MESSAGE(blocks.wrong == 0, blocks.wrong << " of " << blocks.tried << ", " << blocks.first);
    }
}

TEST_CASE("while the view tips over a click still means the mover or producer seen under it" *
          doctest::test_suite("long")) {
    Factory factory(busy_floor(), desktop, {});
    factory.camera.pixels_per_unit /= room_around;
    for (int i = 0; i < 240; ++i)
        factory.frame(1.0 / 60);
    const auto solids = i4sim::test::drawn_solids(factory.simulation(), true);
    for (const auto view : kinetra_lab::testing::views_on_the_way()) {
        CAPTURE(int(view.mode));
        CAPTURE(view.tilt);
        CAPTURE(view.field_of_view);
        const kinetra::SceneCamera eye{factory.camera, view};
        Tally movers, producers;
        across_window(desktop, 9, [&](Vec2 at) {
            const auto seen = i4sim::test::plainly_seen_at(solids, eye, at, clear_of_edges);
            if (!seen || i4sim::test::plainly_seen_at(solids, eye, at, near_an_edge) ||
                (seen->kind != Seen::Kind::mover && seen->kind != Seen::Kind::producer))
                return;
            const bool mover = seen->kind == Seen::Kind::mover;
            const auto hit = i4sim::picked_target(factory.simulation(), eye, at, i4sim::mouse_pick_pixels);
            const auto kind = mover ? DisruptionKind::mover_failure : DisruptionKind::producer_stop;
            (mover ? movers : producers).add(hit && hit->kind == kind && hit->index == seen->index, at);
        });
        CHECK(movers.tried > 3);
        CHECK(producers.tried > 10);
        CHECK_MESSAGE(movers.wrong == 0, movers.wrong << " of " << movers.tried << ", " << movers.first);
        CHECK_MESSAGE(producers.wrong == 0,
                      producers.wrong << " of " << producers.tried << ", " << producers.first);
    }
}

TEST_CASE("a click on either standing barrier of a closed aisle selects that aisle, and B opens it again") {
    for (const auto &[name, view] : tilted_views)
        for (const std::size_t side : {std::size_t{0}, std::size_t{1}}) {
            CAPTURE(name);
            CAPTURE(side);
            Factory factory(busy_floor(), desktop, view);
            const auto &plan = factory.simulation().floor_plan();
            const auto &grid = plan.grid();
            for (int cell = 0; cell < grid.width() * grid.height() && plan.closed_aisles().empty(); ++cell)
                if (plan.aisle_origin(cell))
                    factory.controller.disrupt({DisruptionKind::aisle_block, std::size_t(cell), true});
            REQUIRE(plan.closed_aisles().size() == 1);
            const auto barrier = i4sim::aisle_barriers(plan, plan.closed_aisles().front()).at(side);
            const Vec2 top = pixel_at(factory.camera, view, flip_y((barrier.from + barrier.to) / 2),
                                      factory.height(i4sim::solid_share::barrier));
            factory.click(top);
            CHECK(factory.controller.selected_aisle());
            factory.input.tap(i4sim::bindings()[FactoryAction::disrupt].chords.front().front());
            factory.frame();
            factory.frame();
            CHECK(plan.closed_aisles().empty());
        }
}

TEST_CASE("the box beside which a closed aisle's chip stands holds the tops of its barriers") {
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        Factory factory(busy_floor(), desktop, view);
        const auto &simulation = factory.simulation();
        const auto &plan = simulation.floor_plan();
        const kinetra::SceneCamera eye{factory.camera, view};
        int aisle = 0;
        while (!plan.aisle_origin(aisle))
            ++aisle;
        const auto box = [&] {
            return i4sim::target_screen_box(simulation, eye, DisruptionKind::aisle_block, std::size_t(aisle));
        };
        const auto open = box();
        factory.controller.disrupt({DisruptionKind::aisle_block, std::size_t(aisle), true});
        REQUIRE(plan.aisle_closed(aisle));
        const auto closed = box();
        CHECK(closed.top() < open.top());
        CHECK(closed.bottom() == open.bottom());
        for (const auto &[from, to] : i4sim::aisle_barriers(plan, aisle))
            for (const Vec2 end : {from, to}) {
                const Vec2 top =
                    pixel_at(factory.camera, view, flip_y(end), factory.height(i4sim::solid_share::barrier));
                CHECK(top.x >= closed.left() - 0.5f);
                CHECK(top.x <= closed.right() + 0.5f);
                CHECK(top.y >= closed.top() - 0.5f);
                CHECK(top.y <= closed.bottom() + 0.5f);
            }
    }
}

TEST_CASE("the first picture shows the whole floor of every blueprint, in every tilted view and window" *
          doctest::test_suite("long")) {
    std::vector<std::filesystem::path> blueprints;
    for (const auto &entry :
         std::filesystem::recursive_directory_iterator(i4sim::test::blueprint_directory()))
        if (entry.path().extension() == ".json")
            blueprints.push_back(entry.path());
    REQUIRE(blueprints.size() > 5);
    for (const auto &blueprint : blueprints)
        for (const Vec2 viewport : {desktop, phone, Vec2{844, 390}, Vec2{640, 800}})
            for (const auto &[name, view] : tilted_views) {
                CAPTURE(blueprint.filename().string());
                CAPTURE(viewport.x);
                CAPTURE(name);
                FactoryController controller(42, false, 200);
                REQUIRE(controller.load(blueprint));
                Camera2D camera;
                camera.viewport = viewport;
                SyntheticInput input;
                REQUIRE(controller.run_frame(0, input.next_frame(), camera, {}, view));
                const auto &plan = controller.simulation().blueprint();
                const float producer = i4sim::solid_height(plan, i4sim::solid_share::producer);
                for (const Vec2 corner :
                     {Vec2{0, 0}, Vec2{plan.dimension.x, 0}, Vec2{0, plan.dimension.y}, plan.dimension})
                    for (const float height : {0.f, producer}) {
                        const Vec2 at = pixel_at(camera, view, flip_y(corner), height);
                        CAPTURE(at.x);
                        CAPTURE(at.y);
                        CHECK(in_window(camera, at));
                    }
            }
}
