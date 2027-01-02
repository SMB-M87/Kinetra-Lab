#include "i4sim/control/picking.h"
#include "i4sim/controller.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/planned_run.h"
#include "i4sim/testing/showcase.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/testing/menu_ids.h"
#include "kinetra_lab/testing/scene_views.h"

#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

using namespace kinetra;
using i4sim::FactoryAction;
using i4sim::FactoryController;
using i4sim::Layer;
using i4sim::PanelState;
using i4sim::RunState;
using kinetra::DebugEntry;
using kinetra::flip_y;

namespace i4sim::test {
struct SessionAccess {
    static Scenario &scenario(FactoryController &controller) { return *controller.blueprint_.scenario_; }
    static Simulation &simulation(FactoryController &controller) {
        return controller.blueprint_.simulation();
    }
};
}

namespace {
const auto factory = i4sim::test::fixture_blueprint("test-environment");
const auto open_floor = i4sim::test::showcase_blueprint("predictive-passing");
const Layer top_layers[]{Layer::grid,    Layer::reservations, Layer::paths,         Layer::forces,
                         Layer::borders, Layer::detection,    Layer::contact_shapes};

Camera2D camera_for(FactoryController &controller) {
    Camera2D camera;
    camera.viewport = {1280, 800};
    controller.update_camera(camera);
    return camera;
}

Key key_of(FactoryAction action) {
    return i4sim::bindings()[action].chords.front().front();
}

SyntheticInput &tap(SyntheticInput &input, FactoryAction action) {
    return input.tap(key_of(action));
}

void frame(FactoryController &controller, Camera2D &camera, const Input &input, double elapsed = 0,
           PanelState panels = {}) {
    REQUIRE(controller.run_frame(elapsed, input, camera, panels));
}

void frame(FactoryController &controller, Camera2D &camera, SyntheticInput &input, double elapsed = 0,
           PanelState panels = {}) {
    frame(controller, camera, input.next_frame(), elapsed, panels);
}

SyntheticInput &click(SyntheticInput &input, const Camera2D &camera, Vec2 point, bool right = false) {
    return input.move_to(camera.world_to_screen(flip_y(point)))
        .click(right ? MouseButton::right : MouseButton::left);
}

Input shift_click(SyntheticInput &input, const Camera2D &camera, Vec2 point, bool right = false) {
    const auto frame = click(input.press(key_of(FactoryAction::shift)), camera, point, right).next_frame();
    input.release(key_of(FactoryAction::shift));
    return frame;
}

std::vector<std::string> labels(FactoryController &controller) {
    std::vector<std::string> result;
    for (const auto &entry : controller.menu())
        result.emplace_back(entry.label);
    return result;
}

DebugEntry entry(FactoryController &controller, std::string_view label) {
    for (auto &candidate : controller.menu())
        if (candidate.label == label)
            return candidate;
    FAIL("The menu page has no entry " << label);
    return {};
}

void choose(FactoryController &controller, std::string_view label) {
    entry(controller, label).action();
}

void open_section(FactoryController &controller, std::string_view label) {
    auto heading = entry(controller, label);
    REQUIRE(heading.kind == kinetra::DebugEntryKind::group);
    if (!heading.active())
        heading.action();
}

void step(FactoryController &controller, std::string_view label, bool up = true) {
    auto row = entry(controller, label);
    REQUIRE((row.decrease && row.increase));
    (up ? row.increase : row.decrease)();
}

void choose_value(FactoryController &controller, std::string_view list, std::string_view value) {
    open_section(controller, "MOTION");
    choose(controller, list);
    choose(controller, value);
}

Vec2 mover_position(const FactoryController &controller, std::size_t index) {
    return controller.simulation().fleet().movers.at(index).body.position;
}
}

TEST_CASE("a blueprint loads paused at the session's update rate with a camera fit pending") {
    FactoryController controller(42, false, 400);
    CHECK_FALSE(controller.loaded());
    REQUIRE(controller.load(factory));
    REQUIRE(controller.loaded());
    const auto &simulation = controller.simulation();
    CHECK(simulation.blueprint().name == "test-environment");
    CHECK(simulation.state() == RunState::paused);
    CHECK_MESSAGE(controller.awaiting_start(), "a paused blueprint shows the RUN button");
    CHECK(simulation.updates_per_second() == 400);
    CHECK(simulation.seed() == 42);
    CHECK(controller.message().empty());
    CHECK(controller.description().empty());
    CHECK_FALSE(controller.selected_mover());
    CHECK_FALSE(controller.selected_producer());

    Camera2D camera;
    camera.viewport = {1280, 800};
    camera.position = {-5, 7};
    controller.update_camera(camera);
    const auto floor = simulation.blueprint().dimension;
    const Vec2 expected{floor.x / 2, -floor.y / 2};
    CHECK_MESSAGE(camera.position == expected,
                  "Camera position (" << camera.position.x << ", " << camera.position.y << ") expected ("
                                      << expected.x << ", " << expected.y << ")");
    CHECK(camera.pixels_per_unit == doctest::Approx((800.0 - 120) / 1200 * 0.9));
    camera.position = {1, 2};
    controller.update_camera(camera);
    CHECK_MESSAGE(camera.position.x == 1, "the fit runs once per request");
}

TEST_CASE("a controller built running starts its blueprints running") {
    FactoryController controller(7, true, 200);
    REQUIRE(controller.load(factory));
    CHECK(controller.simulation().state() == RunState::running);
    CHECK(controller.simulation().seed() == 7);
    CHECK_FALSE(controller.awaiting_start());
}

TEST_CASE("an update rate outside 1 to 1,000,000 is rejected") {
    CHECK_THROWS_AS(FactoryController(42, false, 0), std::invalid_argument);
    CHECK_THROWS_AS(FactoryController(42, false, 1000001), std::invalid_argument);
    CHECK_NOTHROW(FactoryController(42, false, 1));
    CHECK_NOTHROW(FactoryController(42, false, 1000000));
}

TEST_CASE("a failed load keeps the loaded blueprint and reports the path and the cause") {
    FactoryController controller(42, false, 200);
    const auto missing = factory.parent_path() / "missing.json";
    CHECK_FALSE(controller.load(missing));
    CHECK_FALSE(controller.loaded());
    CHECK(controller.message().find("missing.json") != std::string::npos);

    REQUIRE(controller.load(factory));
    CHECK_MESSAGE(controller.message().empty(), "a successful load clears the message");
    CHECK_FALSE(controller.load(missing));
    REQUIRE(controller.loaded());
    CHECK(controller.simulation().blueprint().name == "test-environment");
    CHECK(controller.message().find("missing.json") != std::string::npos);
    REQUIRE(controller.begin_frame(60));
    CHECK_MESSAGE(!controller.message().empty(), "a reported error does not expire");
    controller.clear_message();
    CHECK(controller.message().empty());
}

TEST_CASE("a showcase scene arrives with its description, settings and goals") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(i4sim::test::showcase_blueprint("junction-crossing")));
    const auto &simulation = controller.simulation();
    CHECK(controller.description().find("Junction traffic") != std::string_view::npos);
    CHECK(simulation.motion_settings().profile == i4sim::SteeringProfile::reciprocal);
    CHECK(simulation.motion_settings().junction_traffic);
    CHECK_FALSE(simulation.workload());
    for (const auto &mover : simulation.fleet().movers) {
        CHECK(mover.moving());
        CHECK(mover.goal_source == i4sim::GoalKind::manual);
    }
    CHECK_MESSAGE(simulation.state() == RunState::running, "a scene plays without waiting for Space");
    CHECK_FALSE(controller.awaiting_start());
}

TEST_CASE("space pauses and resumes through the run's time, and p no longer pauses") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, input.tap(Key::space));
    CHECK(controller.simulation().state() == RunState::running);
    CHECK_FALSE(controller.time().paused());
    CHECK_FALSE(controller.awaiting_start());
    frame(controller, camera, input.tap(Key::p));
    CHECK_MESSAGE(controller.simulation().state() == RunState::running, "P is the shared Space now");
    frame(controller, camera, input.tap(Key::space));
    CHECK(controller.simulation().state() == RunState::paused);
    CHECK(controller.time().paused());
    CHECK_MESSAGE(!controller.awaiting_start(), "a later pause does not bring the RUN button back");
    frame(controller, camera, input);
    CHECK_MESSAGE(controller.simulation().state() == RunState::paused,
                  "a frame without the key changes nothing");
}

TEST_CASE("the run button is centered in the screen and fits a narrow viewport") {
    const auto box = i4sim::start_button({1280, 800});
    CHECK(box.min.x == 540);
    CHECK(box.max.x == 740);
    CHECK(box.min.y == 380);
    CHECK(box.max.y == 420);
    const auto narrow = i4sim::start_button({200, 300});
    CHECK(narrow.min.x == 16);
    CHECK(narrow.max.x == 184);
    CHECK(narrow.min.y == 130);
    CHECK(narrow.max.y - narrow.min.y == 40);
    for (const Vec2 viewport : {Vec2{640, 480}, Vec2{1280, 800}, Vec2{1920, 1080}, Vec2{844, 390},
                                Vec2{390, 844}, Vec2{640, 400}}) {
        CAPTURE(viewport.x);
        CAPTURE(viewport.y);
        const auto centered = i4sim::start_button(viewport);
        CHECK(centered.center().x == doctest::Approx(viewport.x / 2));
        CHECK(centered.center().y == doctest::Approx(viewport.y / 2));
    }
}

TEST_CASE("a click on the run button starts a paused blueprint and reaches nothing below it") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    REQUIRE(controller.awaiting_start());
    const auto box = i4sim::start_button(camera.viewport);
    camera.position +=
        flip_y(mover_position(controller, 0)) - camera.screen_to_world((box.min + box.max) / 2);
    SyntheticInput input;
    const auto on_button = camera.world_to_screen(flip_y(mover_position(controller, 0)));
    REQUIRE(box.overlaps({on_button, on_button}));
    frame(controller, camera, click(input, camera, mover_position(controller, 0), true));
    CHECK_MESSAGE(controller.awaiting_start(), "a right click on the button does not start");
    CHECK_FALSE(controller.selected_mover());
    CHECK_FALSE(controller.simulation().fleet().movers[0].operator_held);

    const auto beside = mover_position(controller, 0) + Vec2{0, 400};
    REQUIRE_FALSE(
        box.overlaps({camera.world_to_screen(flip_y(beside)), camera.world_to_screen(flip_y(beside))}));
    frame(controller, camera, click(input, camera, beside));
    CHECK_MESSAGE(controller.awaiting_start(), "a click outside the button does not start");

    frame(controller, camera, click(input, camera, mover_position(controller, 0)));
    CHECK(controller.simulation().running());
    CHECK_FALSE(controller.awaiting_start());
    CHECK_MESSAGE(!controller.selected_mover(), "the button's click selects nothing");

    frame(controller, camera, input.tap(Key::space));
    REQUIRE_FALSE(controller.simulation().running());
    frame(controller, camera, click(input, camera, mover_position(controller, 0)));
    CHECK_MESSAGE(controller.selected_mover() == 0, "after the start, a click there is the floor's again");
    CHECK_FALSE(controller.simulation().running());
}

TEST_CASE("a running blueprint advances by the frame time and a paused one stands still") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, input, 0.1);
    CHECK(controller.simulation().ticks() == 0);
    frame(controller, camera, input.tap(Key::space));
    frame(controller, camera, input, 0.1);
    CHECK_MESSAGE(controller.simulation().ticks() == 20, "0.1 s at 200 updates per second");
}

bool same_state(const i4sim::Simulation &a, const i4sim::Simulation &b) {
    if (a.ticks() != b.ticks() || a.fleet().movers.size() != b.fleet().movers.size())
        return false;
    for (std::size_t i = 0; i < a.fleet().movers.size(); ++i) {
        const auto &left = a.fleet().movers[i].body, &right = b.fleet().movers[i].body;
        if (left.position.x != right.position.x || left.position.y != right.position.y ||
            left.velocity.x != right.velocity.x || left.velocity.y != right.velocity.y)
            return false;
    }
    return true;
}

TEST_CASE("with debug mode off Space, T and V change nothing in the run's time, paused or running (#939)") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    const PanelState off{.debug_mode = false};
    const auto keys = [&] {
        for (const Key key : {Key::space, Key::t, Key::v})
            frame(controller, camera, input.tap(key), 0, off);
    };
    INFO("awaiting the start: the keys do not start the run");
    keys();
    CHECK(controller.awaiting_start());
    CHECK(controller.time().paused());
    CHECK(controller.simulation().ticks() == 0);

    INFO("running: none pauses, steps or slows it");
    frame(controller, camera, input.tap(Key::space));
    REQUIRE_FALSE(controller.time().paused());
    keys();
    CHECK_FALSE(controller.time().paused());
    CHECK_FALSE(controller.time().step_pending());
    CHECK(controller.time().speed() == 1);
    frame(controller, camera, input, 0.1, off);
    CHECK_MESSAGE(controller.simulation().ticks() == 20, "the run keeps 200 updates per second");

    INFO("paused: none plays it or runs a tick");
    frame(controller, camera, input.tap(Key::space));
    REQUIRE(controller.time().paused());
    keys();
    frame(controller, camera, input, 1, off);
    CHECK(controller.time().paused());
    CHECK(controller.simulation().ticks() == 20);
    CHECK(controller.time().speed() == 1);

    INFO("debug mode on again: T runs one tick");
    frame(controller, camera, input.tap(Key::t), 1);
    CHECK(controller.simulation().ticks() == 21);
}

TEST_CASE("T runs exactly one tick and leaves the blueprint paused") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, input.tap(Key::t), 1);
    CHECK_MESSAGE(controller.simulation().ticks() == 1, "one tick, whatever the frame time");
    CHECK(controller.simulation().state() == RunState::paused);
    CHECK(controller.time().paused());
    frame(controller, camera, input, 1);
    CHECK_MESSAGE(controller.simulation().ticks() == 1, "the step is not repeated");
    frame(controller, camera, input.tap(Key::space));
    frame(controller, camera, input, 0.1);
    REQUIRE(controller.simulation().ticks() == 21);
    frame(controller, camera, input.tap(Key::t), 1);
    CHECK(controller.simulation().ticks() == 22);
    CHECK(controller.simulation().state() == RunState::paused);
}

TEST_CASE("a pause and a resume keep the blueprint's state: the run goes on as if never paused") {
    FactoryController paused(42, true, 200), straight(42, true, 200);
    REQUIRE(paused.load(factory));
    REQUIRE(straight.load(factory));
    auto paused_camera = camera_for(paused), straight_camera = camera_for(straight);
    SyntheticInput paused_input, straight_input;
    constexpr double step = 0.0625;
    for (int i = 0; i < 3; ++i) {
        frame(paused, paused_camera, paused_input, step);
        frame(straight, straight_camera, straight_input, step);
    }
    frame(paused, paused_camera, paused_input.tap(Key::space));
    const auto ticks = paused.simulation().ticks();
    for (int i = 0; i < 10; ++i)
        frame(paused, paused_camera, paused_input, step);
    CHECK_MESSAGE(paused.simulation().ticks() == ticks, "no tick while paused");
    frame(paused, paused_camera, paused_input.tap(Key::space));
    for (int i = 0; i < 5; ++i) {
        frame(paused, paused_camera, paused_input, step);
        frame(straight, straight_camera, straight_input, step);
    }
    CHECK(paused.simulation().state() == RunState::running);
    CHECK(same_state(paused.simulation(), straight.simulation()));
}

TEST_CASE("slow motion at 1/4 reaches in four times the frames exactly the states of real time") {
    FactoryController slowed(42, true, 200), real_time(42, true, 200);
    REQUIRE(slowed.load(factory));
    REQUIRE(real_time.load(factory));
    auto slowed_camera = camera_for(slowed), real_camera = camera_for(real_time);
    SyntheticInput slowed_input, real_input;
    frame(slowed, slowed_camera, slowed_input.tap(Key::v));
    frame(slowed, slowed_camera, slowed_input.tap(Key::v));
    REQUIRE(slowed.time().speed() == 0.25);
    constexpr double step = 0.0625;
    for (int i = 0; i < 8; ++i) {
        frame(real_time, real_camera, real_input, step);
        for (int j = 0; j < 4; ++j)
            frame(slowed, slowed_camera, slowed_input, step);
        CHECK(same_state(slowed.simulation(), real_time.simulation()));
    }
    CHECK(real_time.simulation().ticks() == 100);
    CHECK_MESSAGE(slowed.simulation().updates_per_second() == 200, "slow motion leaves the UPS alone");
    frame(slowed, slowed_camera, slowed_input.tap(Key::v));
    frame(slowed, slowed_camera, slowed_input.tap(Key::v));
    CHECK(slowed.time().speed() == 1);
}

TEST_CASE("the run's time outlives a blueprint: a reload sets its pause and keeps its speed") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, input.tap(Key::v));
    frame(controller, camera, input.tap(Key::space));
    REQUIRE_FALSE(controller.time().paused());
    auto *const time = &controller.time();
    REQUIRE(controller.load(factory));
    CHECK(&controller.time() == time);
    CHECK_MESSAGE(controller.time().paused(), "a floor waits for RUN again");
    CHECK(controller.awaiting_start());
    CHECK(controller.time().speed() == 0.5);
}

TEST_CASE("an invalid frame time is rejected before any input is applied") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    const auto click_and_space =
        click(input, camera, mover_position(controller, 0)).tap(Key::space).next_frame();
    CHECK_THROWS_AS(controller.handle_input(-1, click_and_space, camera, {}), std::invalid_argument);
    CHECK_THROWS_AS(controller.handle_input(std::nan(""), click_and_space, camera, {}),
                    std::invalid_argument);
    CHECK(controller.simulation().state() == RunState::paused);
    CHECK_FALSE(controller.selected_mover());
}

TEST_CASE("g toggles the workload") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    CHECK(controller.simulation().workload());
    frame(controller, camera, tap(input, FactoryAction::workload));
    CHECK_FALSE(controller.simulation().workload());
    frame(controller, camera, tap(input, FactoryAction::workload));
    CHECK(controller.simulation().workload());
}

TEST_CASE("a session starts with every layer and part but the reservations, contact shapes and aids") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    const auto &layers = controller.layers();
    for (std::size_t i = 0; i < i4sim::layer_count; ++i) {
        const auto layer = static_cast<Layer>(i);
        CAPTURE(i);
        const bool off = layer == Layer::reservations || layer == Layer::contact_shapes ||
                         layer == Layer::aids || layer == Layer::all_movers;
        CHECK(layers.selected(layer) == !off);
        CHECK(layers.shows(layer) == (!off && i4sim::parent_layer(layer) != Layer::aids));
    }
}

TEST_CASE("the keys one to six toggle their layers") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    const auto &layers = controller.layers();
    frame(controller, camera, tap(input, FactoryAction::grid));
    CHECK_FALSE(layers.selected(Layer::grid));
    frame(controller, camera, tap(input, FactoryAction::reservations));
    CHECK_MESSAGE(layers.selected(Layer::reservations), "key two turns on the reservations, which start off");
    frame(controller, camera, tap(input, FactoryAction::paths));
    CHECK_FALSE(layers.selected(Layer::paths));
    frame(controller, camera, tap(input, FactoryAction::forces));
    CHECK_FALSE(layers.selected(Layer::forces));
    frame(controller, camera, tap(input, FactoryAction::borders));
    CHECK_FALSE(layers.selected(Layer::borders));
    frame(controller, camera, tap(input, FactoryAction::detection));
    CHECK_FALSE(layers.selected(Layer::detection));
    CHECK_FALSE_MESSAGE(layers.selected(Layer::contact_shapes),
                        "contact shapes have a menu entry only, so no key turned them on");
    frame(controller, camera, tap(input, FactoryAction::grid));
    CHECK(layers.selected(Layer::grid));
}

TEST_CASE("q and e halve and double the update rate within its bounds") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, tap(input, FactoryAction::faster));
    CHECK(controller.simulation().updates_per_second() == 400);
    frame(controller, camera, tap(input, FactoryAction::slower));
    frame(controller, camera, tap(input, FactoryAction::slower));
    CHECK(controller.simulation().updates_per_second() == 100);
    for (int i = 0; i < 10; ++i)
        frame(controller, camera, tap(input, FactoryAction::slower));
    CHECK(controller.simulation().updates_per_second() == 1);
    for (int i = 0; i < 25; ++i)
        frame(controller, camera, tap(input, FactoryAction::faster));
    CHECK(controller.simulation().updates_per_second() == 1000000);
}

TEST_CASE("a number typed over the UPS row sets the rate, and the tick limit caps a frame") {
    FactoryController controller(42, true, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    entry(controller, "UPS").set(750);
    CHECK(controller.simulation().updates_per_second() == 750);
    step(controller, "UPS", false);
    CHECK_MESSAGE(controller.simulation().updates_per_second() == 375, "halving starts from the typed rate");
    entry(controller, "UPS").set(5000000);
    CHECK(controller.simulation().updates_per_second() == 1000000);
    controller.limit_ticks(50);
    const auto before = controller.simulation().ticks();
    SyntheticInput input;
    controller.handle_input(1, input.next_frame(), camera, {});
    CHECK(controller.simulation().ticks() - before == 50);
}

TEST_CASE("the FPS row follows UPS and keeps its setting across blueprints") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    entry(controller, "FPS").set(30);
    CHECK(controller.frame_rate().limit() == 30);
    REQUIRE(controller.load(factory));
    CHECK(entry(controller, "FPS").value() == "30");
}

TEST_CASE("r restarts a blueprint paused, awaiting its start, with its update rate and motion settings") {
    FactoryController controller(42, true, 360);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    choose_value(controller, "PROFILE", "ORIGINAL");
    step(controller, "SPEED");
    frame(controller, camera, click(input, camera, mover_position(controller, 0)));
    REQUIRE(controller.selected_mover() == 0);
    frame(controller, camera, input, 0.5);
    REQUIRE(controller.simulation().ticks() == 180);

    frame(controller, camera, tap(input, FactoryAction::restart));
    const auto &simulation = controller.simulation();
    CHECK(simulation.ticks() == 0);
    CHECK(simulation.state() == RunState::paused);
    CHECK_MESSAGE(controller.awaiting_start(), "R shows the RUN button again");
    CHECK(simulation.updates_per_second() == 360);
    CHECK(simulation.motion_settings().profile == i4sim::SteeringProfile::original);
    CHECK(simulation.motion_settings().speed == 500);
    CHECK_FALSE(controller.selected_mover());
    CHECK(controller.message().empty());

    frame(controller, camera, tap(input, FactoryAction::faster));
    REQUIRE(controller.simulation().updates_per_second() == 720);
    frame(controller, camera, tap(input, FactoryAction::restart));
    CHECK(controller.simulation().updates_per_second() == 720);
}

TEST_CASE("r replays a scene's goals with the motion settings in use and keeps it running") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(i4sim::test::showcase_blueprint("corridor-passing")));
    auto camera = camera_for(controller);
    SyntheticInput input;
    const Vec2 start = mover_position(controller, 0);
    choose_value(controller, "PLANNER", "A*");
    REQUIRE_FALSE(controller.simulation().motion_settings().heatmap);
    frame(controller, camera, input, 0.5);
    REQUIRE(mover_position(controller, 0).x != start.x);

    frame(controller, camera, tap(input, FactoryAction::restart));
    const auto &simulation = controller.simulation();
    CHECK(simulation.ticks() == 0);
    CHECK(mover_position(controller, 0).x == start.x);
    CHECK_FALSE(simulation.motion_settings().heatmap);
    CHECK(simulation.motion_settings().corridor_traffic);
    CHECK_FALSE(simulation.workload());
    for (const auto &mover : simulation.fleet().movers)
        CHECK_MESSAGE(mover.moving(), "the scene's goals are sent again");
    CHECK_FALSE(controller.description().empty());
    CHECK(simulation.running());
    CHECK_FALSE(controller.awaiting_start());

    frame(controller, camera, input.tap(Key::space));
    frame(controller, camera, tap(input, FactoryAction::restart));
    CHECK_MESSAGE(controller.simulation().running(), "R plays a scene also when it was paused");
}

TEST_CASE("a restarting scene starts again by itself and keeps its rate and run state") {
    FactoryController controller(42, true, 200);
    REQUIRE(controller.load(i4sim::test::showcase_blueprint("corridor-recovery")));
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, tap(input, FactoryAction::faster));
    const Vec2 start = mover_position(controller, 0);
    const auto settled = [&] {
        for (const auto &mover : controller.simulation().fleet().movers)
            if (mover.lifecycle != i4sim::MoverLifecycle::idle)
                return false;
        return true;
    };
    std::uint64_t ticks_at_settle = 0;
    for (int f = 0; f < 10000 && !ticks_at_settle; ++f) {
        frame(controller, camera, input, 0.01);
        if (settled())
            ticks_at_settle = controller.simulation().ticks();
    }
    REQUIRE_MESSAGE(ticks_at_settle > 0, "The corridor-recovery scene did not settle");
    REQUIRE(mover_position(controller, 0).x != start.x);
    for (int f = 0; f < 200 && controller.simulation().ticks() >= ticks_at_settle; ++f)
        frame(controller, camera, input, 0.01);
    REQUIRE_MESSAGE(controller.simulation().ticks() < ticks_at_settle, "The scene did not restart");
    const auto &simulation = controller.simulation();
    CHECK_MESSAGE(simulation.ticks() <= 4, "The scene did not start again from tick zero");
    CHECK(simulation.running());
    CHECK(simulation.updates_per_second() == 400);
    CHECK(simulation.motion_settings().corridor_traffic);
    for (const auto &mover : simulation.fleet().movers)
        CHECK_MESSAGE(mover.moving(), "the restarted scene sends its goals again");
}

TEST_CASE("a paused restarting scene stepped past its pause restarts paused without awaiting its start") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(i4sim::test::showcase_blueprint("corridor-recovery")));
    REQUIRE(controller.simulation().running());
    auto camera = camera_for(controller);
    SyntheticInput input;
    const auto settled = [&] {
        for (const auto &mover : controller.simulation().fleet().movers)
            if (mover.lifecycle != i4sim::MoverLifecycle::idle)
                return false;
        return true;
    };
    for (int f = 0; f < 10000 && !settled(); ++f)
        frame(controller, camera, input, 0.05);
    REQUIRE_MESSAGE(settled(), "The corridor-recovery scene did not settle");
    frame(controller, camera, input.tap(Key::space));
    REQUIRE_FALSE(controller.simulation().running());
    REQUIRE_FALSE(controller.awaiting_start());

    const auto ticks_before = controller.simulation().ticks();
    for (int i = 0; i < 1000 && controller.simulation().ticks() >= ticks_before; ++i) {
        choose(controller, "SINGLE TICK");
        frame(controller, camera, input);
    }
    REQUIRE_MESSAGE(controller.simulation().ticks() < ticks_before, "The paused scene did not restart");
    CHECK_FALSE(controller.simulation().running());
    CHECK_MESSAGE(!controller.awaiting_start(), "a scheduled replay is not a start to wait for");
}

TEST_CASE("a shuttling scene does not restart") {
    FactoryController controller(42, true, 200);
    REQUIRE(controller.load(i4sim::test::showcase_blueprint("junction-crossing")));
    auto camera = camera_for(controller);
    SyntheticInput input;
    for (int f = 0; f < 50; ++f)
        frame(controller, camera, input, 0.5);
    CHECK_MESSAGE(controller.simulation().ticks() == 5000, "A shuttling scene was restarted");
}

TEST_CASE("a restarting scene that cannot be replayed closes, and its frame reads nothing of it after") {
    FactoryController controller(42, true, 200);
    REQUIRE(controller.load(i4sim::test::showcase_blueprint("corridor-recovery")));
    auto camera = camera_for(controller);
    SyntheticInput input;
    open_section(controller, "LAYERS");
    choose(controller, "AIDS");
    if (!entry(controller, "ALL BODIES").active())
        choose(controller, "ALL BODIES");
    frame(controller, camera, click(input, camera, mover_position(controller, 0)));
    REQUIRE(controller.selected_mover() == 0u);
    controller.toggle_camera_lock();
    i4sim::test::SessionAccess::scenario(controller).goals.push_back({"missing", {100, 100}});

    for (int f = 0; f < 20000 && controller.loaded(); ++f) {
        frame(controller, camera, input, 0.01);
    }
    REQUIRE_MESSAGE(!controller.loaded(), "The scheduled replay did not close the blueprint");
    CHECK(controller.message() == "Scenario goal names no mover: missing");
    CHECK_FALSE(controller.selected_mover());
    CHECK_FALSE(controller.begin_frame(0));

    REQUIRE(controller.load(i4sim::test::showcase_blueprint("corridor-recovery")));
    i4sim::test::SessionAccess::scenario(controller).goals.push_back({"missing", {100, 100}});
    frame(controller, camera, tap(input, FactoryAction::restart));
    CHECK_FALSE(controller.loaded());
    CHECK(controller.message() == "Scenario goal names no mover: missing");
}

TEST_CASE("the RESTART FLOOR row restarts a blueprint as R does: paused, awaiting its start, settings kept") {
    FactoryController controller(42, true, 360);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    choose_value(controller, "PROFILE", "ORIGINAL");
    step(controller, "SPEED");
    frame(controller, camera, click(input, camera, mover_position(controller, 0)));
    REQUIRE(controller.selected_mover() == 0);
    frame(controller, camera, input, 0.5);
    REQUIRE(controller.simulation().ticks() == 180);
    REQUIRE(controller.simulation().running());

    open_section(controller, "SIMULATION");
    choose(controller, "RESTART FLOOR");
    const auto &simulation = controller.simulation();
    CHECK(simulation.ticks() == 0);
    CHECK(simulation.state() == RunState::paused);
    CHECK_MESSAGE(controller.awaiting_start(), "the row shows the RUN button again");
    CHECK(simulation.updates_per_second() == 360);
    CHECK(simulation.motion_settings().profile == i4sim::SteeringProfile::original);
    CHECK(simulation.motion_settings().speed == 500);
    CHECK_FALSE(controller.selected_mover());
    CHECK(controller.message().empty());

    frame(controller, camera, input, 0.5);
    CHECK_MESSAGE(controller.simulation().ticks() == 0, "a restarted floor waits for RUN");
}

TEST_CASE("the RESTART FLOOR row replays a scene's goals and keeps it running, paused or not") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(i4sim::test::showcase_blueprint("corridor-passing")));
    auto camera = camera_for(controller);
    SyntheticInput input;
    const Vec2 start = mover_position(controller, 0);
    frame(controller, camera, input, 0.5);
    REQUIRE(mover_position(controller, 0).x != start.x);

    open_section(controller, "SIMULATION");
    choose(controller, "RESTART FLOOR");
    const auto &simulation = controller.simulation();
    CHECK(simulation.ticks() == 0);
    CHECK(mover_position(controller, 0).x == start.x);
    for (const auto &mover : simulation.fleet().movers)
        CHECK_MESSAGE(mover.moving(), "the scene's goals are sent again");
    CHECK(simulation.running());
    CHECK_FALSE(controller.awaiting_start());

    frame(controller, camera, input.tap(Key::space));
    REQUIRE_FALSE(controller.simulation().running());
    choose(controller, "RESTART FLOOR");
    CHECK_MESSAGE(controller.simulation().running(), "the row plays a scene also when it was paused");
}

TEST_CASE("a scene restarted from the RESTART FLOOR row repeats a fresh load's run exactly") {
    const auto scene = i4sim::test::showcase_blueprint("corridor-passing");
    FactoryController restarted(42, false, 200);
    REQUIRE(restarted.load(scene));
    auto camera = camera_for(restarted);
    SyntheticInput input;
    for (int f = 0; f < 30; ++f)
        frame(restarted, camera, input, 0.05);
    REQUIRE(restarted.simulation().ticks() > 0);
    open_section(restarted, "SIMULATION");
    choose(restarted, "RESTART FLOOR");

    FactoryController fresh(42, false, 200);
    REQUIRE(fresh.load(scene));
    const Vec2 start = mover_position(fresh, 0);
    for (auto *controller : {&restarted, &fresh})
        for (int f = 0; f < 40; ++f)
            frame(*controller, camera, input, 0.05);
    REQUIRE(fresh.simulation().ticks() > 0);
    REQUIRE(mover_position(fresh, 0).x != start.x);
    CHECK(restarted.simulation().ticks() == fresh.simulation().ticks());
    const auto &left = restarted.simulation().fleet().movers;
    const auto &right = fresh.simulation().fleet().movers;
    REQUIRE(left.size() == right.size());
    for (std::size_t i = 0; i < left.size(); ++i) {
        CHECK(left[i].body.position.x == right[i].body.position.x);
        CHECK(left[i].body.position.y == right[i].body.position.y);
    }
}

TEST_CASE("the RESTART FLOOR row on a scene that cannot be replayed closes it and reports the cause") {
    FactoryController controller(42, true, 200);
    REQUIRE(controller.load(i4sim::test::showcase_blueprint("corridor-recovery")));
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, click(input, camera, mover_position(controller, 0)));
    REQUIRE(controller.selected_mover() == 0u);
    i4sim::test::SessionAccess::scenario(controller).goals.push_back({"missing", {100, 100}});

    open_section(controller, "SIMULATION");
    choose(controller, "RESTART FLOOR");
    CHECK_FALSE(controller.loaded());
    CHECK(controller.message() == "Scenario goal names no mover: missing");
    CHECK_FALSE(controller.selected_mover());
    CHECK_FALSE(controller.begin_frame(0));
}

TEST_CASE("i4sim's bindings keep today's keys") {
    const auto &bindings = i4sim::bindings();
    const auto keys = [&bindings](FactoryAction action) { return bindings[action].chords; };
    using Chords = std::vector<std::vector<Key>>;
    for (const auto action :
         {FactoryAction::restart, FactoryAction::workload, FactoryAction::fit, FactoryAction::slower,
          FactoryAction::faster, FactoryAction::shift, FactoryAction::grid, FactoryAction::reservations,
          FactoryAction::paths, FactoryAction::forces, FactoryAction::borders, FactoryAction::detection})
        for (const auto &chord : keys(action))
            for (const Key key : {Key::space, Key::t, Key::v, Key::p})
                CHECK(std::find(chord.begin(), chord.end(), key) == chord.end());
    CHECK(keys(FactoryAction::restart) == Chords{{Key::r}});
    CHECK(keys(FactoryAction::workload) == Chords{{Key::g}});
    CHECK(keys(FactoryAction::fit) == Chords{{Key::f}});
    CHECK(keys(FactoryAction::slower) == Chords{{Key::q}});
    CHECK(keys(FactoryAction::faster) == Chords{{Key::e}});
    CHECK(keys(FactoryAction::shift) == Chords{{Key::shift}});
    CHECK(keys(FactoryAction::hold).empty());
    CHECK(bindings[FactoryAction::hold].buttons == std::vector<MouseButton>{MouseButton::right});
    const std::pair<FactoryAction, Key> layers[]{
        {FactoryAction::grid, Key::one},     {FactoryAction::reservations, Key::two},
        {FactoryAction::paths, Key::three},  {FactoryAction::forces, Key::four},
        {FactoryAction::borders, Key::five}, {FactoryAction::detection, Key::six}};
    for (const auto &[action, key] : layers)
        CHECK(keys(action) == Chords{{key}});
    for (const auto *direction :
         {&bindings.move.up, &bindings.move.down, &bindings.move.left, &bindings.move.right})
        CHECK(direction->chords.empty());
    for (const auto &binding : bindings.actions)
        for (const auto &chord : binding.chords)
            for (const Key key : kinetra_lab::steering_keys)
                CHECK(std::find(chord.begin(), chord.end(), key) == chord.end());
    CHECK(bindings.point.buttons.empty());
    CHECK(bindings.drag.buttons == std::vector<MouseButton>{MouseButton::left});
}

TEST_CASE("a tap selects as a left click does and presses the RUN button") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    REQUIRE(controller.awaiting_start());
    frame(controller, camera,
          input.touch_tap(1, camera.world_to_screen(flip_y(mover_position(controller, 2)))));
    CHECK(controller.selected_mover() == 2);
    CHECK_MESSAGE(controller.awaiting_start(), "a tap on the floor does not start the blueprint");
    CHECK_FALSE_MESSAGE(controller.simulation().fleet().movers[2].operator_held, "a tap holds nothing");
    frame(controller, camera, input.touch_tap(1, i4sim::start_button(camera.viewport).center()));
    CHECK_FALSE(controller.awaiting_start());
    CHECK(controller.simulation().state() == RunState::running);
}

TEST_CASE("a mover stays selected until the inspector closes or selects another mover") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, click(input, camera, mover_position(controller, 2)));
    CHECK(controller.selected_mover() == 2);
    CHECK_FALSE(controller.selected_producer());

    frame(controller, camera, click(input, camera, {360 + 100, 120}));
    CHECK(controller.selected_producer() == 0);
    CHECK(controller.selected_mover() == 2);
    CHECK_FALSE(controller.simulation().production().producers()[0].blocked);

    frame(controller, camera, click(input, camera, {1900, 600}));
    CHECK(controller.selected_mover() == 2);
    CHECK_FALSE(controller.selected_producer());
    frame(controller, camera, click(input, camera, mover_position(controller, 2)));
    CHECK(controller.selected_mover() == 2);
    frame(controller, camera, click(input, camera, mover_position(controller, 1)));
    CHECK(controller.selected_mover() == 1);
    controller.clear_selected_mover();
    CHECK_FALSE(controller.selected_mover());
}

TEST_CASE("the forces are diagnosed in debug mode and while a mover is selected") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, input, 0, {.debug_mode = false});
    CHECK_FALSE(controller.simulation().motion().diagnosing_forces());
    frame(controller, camera, input);
    CHECK_MESSAGE(controller.simulation().motion().diagnosing_forces(), "debug mode draws the forces");
    frame(controller, camera, click(input, camera, mover_position(controller, 1)), 0, {.debug_mode = false});
    REQUIRE(controller.selected_mover() == 1);
    CHECK_MESSAGE(controller.simulation().motion().diagnosing_forces(), "the inspector lists the forces");
    controller.clear_selected_mover();
    frame(controller, camera, input, 0, {.debug_mode = false});
    CHECK_FALSE(controller.simulation().motion().diagnosing_forces());
}

TEST_CASE("while paused, the aids follow the layers and the selected mover at once") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, input.tap(Key::space));
    const auto moving = [&] {
        return std::ranges::count_if(controller.simulation().fleet().movers,
                                     [](const auto &m) { return m.moving() && !m.operator_held; });
    };
    for (int f = 0; f < 2000 && moving() < 3; ++f)
        frame(controller, camera, input, 0.1);
    REQUIRE(moving() >= 3);
    frame(controller, camera, input.tap(Key::space));
    REQUIRE(controller.simulation().state() == RunState::paused);
    const auto ticks = controller.simulation().ticks();
    const auto &motion = controller.simulation().motion();
    const auto aided = [&] {
        std::vector<std::size_t> movers;
        for (std::size_t i = 0; i < controller.simulation().fleet().movers.size(); ++i)
            if (motion.aids(i))
                movers.push_back(i);
        return movers;
    };
    open_section(controller, "LAYERS");
    choose(controller, "AIDS");
    if (!entry(controller, "ALL BODIES").active())
        choose(controller, "ALL BODIES");
    frame(controller, camera, input);
    const auto steered = aided();
    REQUIRE_MESSAGE(steered.size() >= 2, "turning AIDS on while paused shows the last tick's aids");

    choose(controller, "ALL BODIES");
    frame(controller, camera, click(input, camera, mover_position(controller, steered[0])));
    REQUIRE(controller.selected_mover() == steered[0]);
    CHECK(aided() == std::vector{steered[0]});
    frame(controller, camera, click(input, camera, mover_position(controller, steered[1])));
    REQUIRE(controller.selected_mover() == steered[1]);
    CHECK(aided() == std::vector{steered[1]});
    controller.clear_selected_mover();
    frame(controller, camera, input);
    CHECK(aided().empty());
    CHECK(controller.simulation().ticks() == ticks);
}

TEST_CASE("a right click holds a mover or blocks a producer and keeps the selection on empty floor") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, click(input, camera, mover_position(controller, 1), true));
    CHECK(controller.selected_mover() == 1);
    CHECK(controller.simulation().fleet().movers[1].operator_held);
    frame(controller, camera, click(input, camera, {1900, 600}, true));
    CHECK_MESSAGE(controller.selected_mover() == 1, "a right click on empty floor keeps the selection");
    frame(controller, camera, click(input, camera, mover_position(controller, 1), true));
    CHECK_FALSE(controller.simulation().fleet().movers[1].operator_held);

    frame(controller, camera, click(input, camera, {360, 120}, true));
    CHECK(controller.selected_producer() == 0);
    CHECK(controller.simulation().production().producers()[0].blocked);
}

TEST_CASE("a shift right click selects like a left click and holds or blocks nothing") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    const auto shift_right_click = [&](Vec2 point) { return shift_click(input, camera, point, true); };
    frame(controller, camera, shift_right_click(mover_position(controller, 1)));
    CHECK(controller.selected_mover() == 1);
    CHECK_FALSE(controller.simulation().fleet().movers[1].operator_held);

    frame(controller, camera, shift_right_click({360, 120}));
    CHECK(controller.selected_producer() == 0);
    CHECK_FALSE(controller.simulation().production().producers()[0].blocked);
    CHECK_MESSAGE(controller.selected_mover() == 1, "selecting a producer keeps the mover");

    frame(controller, camera, shift_right_click({1900, 600}));
    CHECK_MESSAGE(!controller.selected_producer(),
                  "on empty floor it clears the producer, as a left click does");
    CHECK(controller.selected_mover() == 1);
    CHECK_MESSAGE(controller.simulation().fleet().movers[1].goal_source != i4sim::GoalKind::manual,
                  "a goal needs a left click");
}

TEST_CASE("shift-click sends the selected mover and a rejected goal shows a message for four seconds") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(open_floor));
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, click(input, camera, mover_position(controller, 0)));
    REQUIRE(controller.selected_mover() == 0);
    frame(controller, camera, shift_click(input, camera, {1200, 400}));
    const auto &west = controller.simulation().fleet().movers[0];
    CHECK(west.destination.x == doctest::Approx(1200));
    CHECK(west.destination.y == doctest::Approx(400));
    CHECK(west.goal_source == i4sim::GoalKind::manual);
    CHECK(controller.message().empty());
    CHECK_MESSAGE(controller.selected_mover() == 0, "a goal keeps the selection");

    frame(controller, camera, click(input, camera, mover_position(controller, 0), true));
    REQUIRE(west.operator_held);
    frame(controller, camera, shift_click(input, camera, {1200, 1200}));
    CHECK(controller.message() == "GOAL REJECTED: MOVER HELD");
    CHECK(west.destination.y == doctest::Approx(400));
    frame(controller, camera, input, 3.9);
    CHECK_FALSE(controller.message().empty());
    frame(controller, camera, input, 0.2);
    CHECK_MESSAGE(controller.message().empty(), "the message expires after four seconds");
}

TEST_CASE("a shift-click above APM4330_3's parking place on 1680x960- sends it to where it fits") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(i4sim::test::blueprint_directory() / "1680x960-.json"));
    auto camera = camera_for(controller);
    SyntheticInput input;
    const auto &movers = controller.simulation().fleet().movers;
    const auto found = std::find_if(movers.begin(), movers.end(),
                                    [](const i4sim::Mover &m) { return m.definition.id == "APM4330_3"; });
    REQUIRE(found != movers.end());
    const auto index = std::size_t(found - movers.begin());
    const auto &mover = movers[index];
    REQUIRE(mover.body.half_extents.y == doctest::Approx(77.5f));
    frame(controller, camera, click(input, camera, mover.body.position));
    REQUIRE(controller.selected_mover() == index);
    const Vec2 near_wall{mover.body.position.x, 930};
    frame(controller, camera, shift_click(input, camera, near_wall));
    CHECK(controller.message().empty());
    CHECK(mover.goal_source == i4sim::GoalKind::manual);
    CHECK(mover.destination.x == doctest::Approx(near_wall.x));
    CHECK(mover.destination.y == doctest::Approx(960 - 77.5f));

    frame(controller, camera, shift_click(input, camera, {120, 120}));
    CHECK(controller.message() == "GOAL REJECTED: CELL BLOCKED");
}

TEST_CASE("each goal rejection has its own message") {
    using i4sim::GoalRejection;
    CHECK(i4sim::goal_rejection_message(GoalRejection::held) == "GOAL REJECTED: MOVER HELD");
    CHECK(i4sim::goal_rejection_message(GoalRejection::carrying) == "GOAL REJECTED: MOVER CARRIES A PRODUCT");
    CHECK(i4sim::goal_rejection_message(GoalRejection::blocked) == "GOAL REJECTED: CELL BLOCKED");
    CHECK(i4sim::goal_rejection_message(GoalRejection::no_room) == "GOAL REJECTED: NO ROOM FOR THE MOVER");
    CHECK(i4sim::goal_rejection_message(GoalRejection::unreachable) == "GOAL REJECTED: NO ROUTE");
    CHECK(i4sim::goal_rejection_message(GoalRejection::aisle_closed) == "GOAL REJECTED: AISLE CLOSED");
}

TEST_CASE("a captured pointer selects nothing and does not zoom") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    const float zoom = camera.pixels_per_unit;
    frame(controller, camera, click(input, camera, mover_position(controller, 0)).scroll(2), 0, {true, true});
    CHECK_FALSE(controller.selected_mover());
    CHECK(camera.pixels_per_unit == zoom);
    frame(controller, camera, input.tap(Key::space), 0, {true, true});
    CHECK_MESSAGE(controller.simulation().running(), "keys still work while the pointer is on a panel");
}

TEST_CASE("the camera pans with frame time and zoom, and the wheel zooms in debug mode only") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    camera.pixels_per_unit = 2;
    const Vec2 start = camera.position;
    for (const Key key : kinetra_lab::steering_keys) {
        frame(controller, camera, input.press(key), 0.05);
        frame(controller, camera, input.release(key), 0.05);
    }
    CHECK_MESSAGE(camera.position == start, "no key and no gamepad button pans");
    const Vec2 grip = camera.world_to_screen(start);
    frame(controller, camera, input.move_to(grip));
    frame(controller, camera, input.press_button(MouseButton::left), 0.05);
    frame(controller, camera, input.move_to(grip + Vec2{-40, 0}), 0.05);
    CHECK_MESSAGE(camera.position.x - start.x == doctest::Approx(20), "40 pixels at 2 pixels per mm");
    CHECK(camera.position.y == doctest::Approx(start.y));
    frame(controller, camera, input.move_to(grip + Vec2{-40, 30}), 5);
    CHECK_MESSAGE(camera.position.x - start.x == doctest::Approx(20),
                  "the drag follows the pointer, not the time");
    CHECK(std::abs(camera.position.y - start.y) == doctest::Approx(15));
    frame(controller, camera, input.release_button(MouseButton::left));
    CHECK_FALSE(controller.selected_mover());

    frame(controller, camera, input.scroll(1), 0, {false, false});
    CHECK_MESSAGE(camera.pixels_per_unit == 2, "outside debug mode the wheel does not zoom");
    frame(controller, camera, input.scroll(1));
    CHECK(camera.pixels_per_unit == doctest::Approx(2.2));
    camera.pixels_per_unit = 500;
    frame(controller, camera, input);
    CHECK_MESSAGE(camera.pixels_per_unit == i4sim::zoom_limits.maximum, "every frame clamps the zoom");
}

TEST_CASE("while the left button drags, the floor under the pointer stays under it") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    camera.pixels_per_unit = 3;
    SyntheticInput input;
    const Vec2 grip = camera.world_to_screen(camera.position);
    frame(controller, camera, input.move_to(grip));
    frame(controller, camera, input.press_button(MouseButton::left), 1.0 / 60);
    Vec2 at = grip;
    for (const Vec2 step : {Vec2{-45, 30}, Vec2{20, -25}, Vec2{-5, 40}}) {
        const Vec2 under = camera.screen_to_world(at);
        at = at + step;
        frame(controller, camera, input.move_to(at), 1.0 / 60);
        const Vec2 now = camera.screen_to_world(at);
        CHECK(now.x == doctest::Approx(under.x));
        CHECK(now.y == doctest::Approx(under.y));
    }
    frame(controller, camera, input.release_button(MouseButton::left), 1.0 / 60);
}

TEST_CASE("the right button blocks and pans nothing: only the left button drags the camera") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    const Vec2 start = camera.position;
    const Vec2 grip = camera.world_to_screen(start);
    frame(controller, camera, input.move_to(grip));
    frame(controller, camera, input.press_button(MouseButton::right), 1.0 / 60);
    frame(controller, camera, input.move_to(grip + Vec2{-60, 0}), 1.0 / 60);
    frame(controller, camera, input.move_to(grip + Vec2{-120, 40}), 1.0 / 60);
    frame(controller, camera, input.release_button(MouseButton::right), 1.0 / 60);
    CHECK(camera.position == start);
}

TEST_CASE("f and the frame scene entry fit the camera again") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    const auto fitted = camera;
    camera.position = {0, 0};
    camera.pixels_per_unit = 3;
    frame(controller, camera, tap(input, FactoryAction::fit));
    CHECK(camera.position.x == fitted.position.x);
    CHECK(camera.pixels_per_unit == fitted.pixels_per_unit);

    camera.position = {0, 0};
    choose(controller, "FRAME SCENE");
    frame(controller, camera, input);
    CHECK_MESSAGE(camera.position == fitted.position,
                  "Camera position (" << camera.position.x << ", " << camera.position.y << ") expected ("
                                      << fitted.position.x << ", " << fitted.position.y << ")");
}

TEST_CASE("an open panel pauses a running blueprint and restores it afterwards") {
    FactoryController controller(42, true, 200);
    REQUIRE(controller.load(factory));
    controller.suspend(false);
    CHECK(controller.simulation().running());
    controller.suspend(true);
    CHECK_FALSE(controller.simulation().running());
    controller.suspend(true);
    CHECK_FALSE(controller.simulation().running());
    controller.suspend(false);
    CHECK(controller.simulation().running());
}

TEST_CASE("an open panel leaves a paused blueprint paused") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    controller.suspend(true);
    controller.suspend(false);
    CHECK(controller.simulation().state() == RunState::paused);
}

TEST_CASE("the menu starts with the simulation section open") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    CHECK(labels(controller) == std::vector<std::string>{"SIMULATION", "RUNNING", "SINGLE TICK",
                                                         "RESTART FLOOR", "UPS", "FPS", "WORKLOAD", "ZOOM",
                                                         "FRAME SCENE", "LAYERS", "MOTION", "TRAFFIC",
                                                         "SYSTEMS"});
    const auto menu = controller.menu();
    CHECK((menu[0].kind == kinetra::DebugEntryKind::group && menu[0].active() && menu[0].depth == 0));
    CHECK_FALSE(menu[9].active());
    CHECK(menu[1].depth == 1);
    CHECK_MESSAGE((menu[3].label == "RESTART FLOOR" && menu[3].depth == 1 && menu[3].value() == "R"),
                  "RESTART FLOOR is a row of SIMULATION that shows its key");
    CHECK_MESSAGE((menu[7].label == "ZOOM" && menu[7].depth == 1 && !menu[7].rule_above),
                  "ZOOM is a row of SIMULATION");
    CHECK_MESSAGE((menu[8].label == "FRAME SCENE" && menu[8].depth == 1), "so is FRAME SCENE");
}

TEST_CASE("a section heading opens its rows and closes the open section") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    choose(controller, "TRAFFIC");
    CHECK(labels(controller) == std::vector<std::string>{"SIMULATION", "LAYERS", "MOTION", "TRAFFIC",
                                                         "CORRIDOR TRAFFIC", "JUNCTION TRAFFIC",
                                                         "PARKING TRAFFIC", "PREDICTIVE PASS", "MAKE WAY",
                                                         "DEPARTURE CHECK", "RIGHT OF WAY", "SYSTEMS"});
    choose(controller, "TRAFFIC");
    CHECK(labels(controller) ==
          std::vector<std::string>{"SIMULATION", "LAYERS", "MOTION", "TRAFFIC", "SYSTEMS"});
}

TEST_CASE("the layers section lists every layer as a check box, each with its parts") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    open_section(controller, "LAYERS");
    CHECK(labels(controller) ==
          std::vector<std::string>{
              "SIMULATION",      "LAYERS",          "GRID",           "RESERVATIONS", "PATHS",   "ROUTES",
              "RETREAT TARGETS", "PASSING TARGETS", "VELOCITY",       "FORCES",       "SEEK",    "COLLISION",
              "BORDER",          "PREDICTIVE",      "RESULT",         "AIDS",         "BORDERS", "WALLS",
              "TRAFFIC ZONES",   "DETECTION",       "CONTACT SHAPES", "MOTION",       "TRAFFIC", "SYSTEMS"});
    const auto velocity = entry(controller, "VELOCITY");
    CHECK((velocity.kind == kinetra::DebugEntryKind::check && velocity.depth == 1));
    CHECK(entry(controller, "RESULT").depth == 2);
    CHECK(i4sim::parent_layer(Layer::velocity) == Layer::velocity);
    CHECK(i4sim::parent_layer(Layer::result_force) == Layer::forces);
    const auto paths = entry(controller, "PATHS");
    CHECK((paths.kind == kinetra::DebugEntryKind::check && paths.depth == 1));
    const auto routes = entry(controller, "ROUTES");
    CHECK((routes.kind == kinetra::DebugEntryKind::check && routes.depth == 2));
    CHECK_MESSAGE(!routes.swatch, "without colors no row has a swatch");
}

TEST_CASE("a layer row gets the swatch the drawing code gives for its layer") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    open_section(controller, "LAYERS");
    const auto menu = controller.menu([](Layer layer) -> std::optional<kinetra::Color> {
        if (layer == Layer::paths)
            return std::nullopt;
        return kinetra::Color{float(layer), 0, 0};
    });
    for (const auto &row : menu) {
        if (row.label == "ROUTES") {
            REQUIRE(row.swatch);
            CHECK(row.swatch->r == float(Layer::routes));
        }
        if (row.label == "CONTACT SHAPES") {
            REQUIRE(row.swatch);
            CHECK(row.swatch->r == float(Layer::contact_shapes));
        }
        if (row.label == "PATHS" || row.label == "LAYERS" || row.label == "ZOOM")
            CHECK_MESSAGE(!row.swatch, row.label << " has a swatch");
    }
}

TEST_CASE("the zoom row zooms the camera by one step per click within the limits") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, input);
    const float fitted = camera.pixels_per_unit;
    CHECK(entry(controller, "ZOOM").value() == kinetra::debug_number_text(fitted));
    entry(controller, "ZOOM").increase();
    CHECK_MESSAGE(camera.pixels_per_unit == fitted, "the row acts with the frame's camera update");
    frame(controller, camera, input);
    CHECK(camera.pixels_per_unit == doctest::Approx(fitted * kinetra::zoom_factor));
    entry(controller, "ZOOM").decrease();
    entry(controller, "ZOOM").decrease();
    frame(controller, camera, input);
    CHECK(camera.pixels_per_unit == doctest::Approx(fitted / kinetra::zoom_factor));
    for (int i = 0; i < 200; ++i)
        entry(controller, "ZOOM").decrease();
    frame(controller, camera, input);
    CHECK(camera.pixels_per_unit == i4sim::zoom_limits.minimum);
}

TEST_CASE("a layer lists its parts only while it is on") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    open_section(controller, "LAYERS");
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, tap(input, FactoryAction::forces));
    choose(controller, "BORDERS");
    const auto rows = labels(controller);
    for (const char *part : {"SEEK", "RESULT", "WALLS", "TRAFFIC ZONES"})
        CHECK_MESSAGE(std::find(rows.begin(), rows.end(), part) == rows.end(), part << " is listed");
    CHECK_MESSAGE(std::find(rows.begin(), rows.end(), "ROUTES") != rows.end(), "PATHS is still on");
    CHECK(controller.layers().shows(Layer::velocity));
    CHECK_FALSE(controller.layers().shows(Layer::result_force));
    choose(controller, "FORCES");
    CHECK(entry(controller, "SEEK").active());
}

TEST_CASE("a part is drawn only while it and its layer are on") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    open_section(controller, "LAYERS");
    const auto &layers = controller.layers();
    choose(controller, "ROUTES");
    CHECK_FALSE(layers.shows(Layer::routes));
    CHECK(layers.shows(Layer::retreat_targets));
    CHECK_MESSAGE(layers.shows(Layer::paths), "turning a part off keeps its layer");
    choose(controller, "ROUTES");
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, tap(input, FactoryAction::paths));
    CHECK_FALSE(layers.shows(Layer::routes));
    CHECK_MESSAGE(layers.selected(Layer::routes), "the part keeps its selection for when PATHS returns");
    frame(controller, camera, tap(input, FactoryAction::paths));
    CHECK(layers.shows(Layer::routes));
    CHECK_FALSE(i4sim::ViewLayers::none().shows(Layer::routes));
}

TEST_CASE("the motion section lists the profile, the planner and the parameters") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    open_section(controller, "MOTION");
    CHECK(labels(controller) == std::vector<std::string>{"SIMULATION", "LAYERS", "MOTION", "PROFILE",
                                                         "PLANNER", "RECOVERY", "SPEED", "FORCE", "HORIZON",
                                                         "STEP", "RESET PARAMETERS", "TRAFFIC", "SYSTEMS"});
    CHECK_MESSAGE(!entry(controller, "SPEED").action, "a number row changes only with its buttons");
}

TEST_CASE("the workload entry is a check box on the simulation's workload") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    REQUIRE(entry(controller, "WORKLOAD").kind == kinetra::DebugEntryKind::check);
    CHECK(entry(controller, "WORKLOAD").active());
    choose(controller, "WORKLOAD");
    CHECK_FALSE(controller.simulation().workload());
    CHECK_FALSE(entry(controller, "WORKLOAD").active());
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, tap(input, FactoryAction::workload));
    CHECK_MESSAGE(entry(controller, "WORKLOAD").active(), "the box follows the G key");
}

TEST_CASE("the layer entries are check boxes on the layers") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    open_section(controller, "LAYERS");
    const auto &layers = controller.layers();
    for (const char *label :
         {"GRID", "RESERVATIONS", "PATHS", "FORCES", "BORDERS", "DETECTION", "CONTACT SHAPES"})
        choose(controller, label);
    for (auto layer : top_layers) {
        CAPTURE(static_cast<int>(layer));
        CHECK(layers.selected(layer) == (layer == Layer::reservations || layer == Layer::contact_shapes));
    }
    CHECK(entry(controller, "CONTACT SHAPES").active());
    choose(controller, "CONTACT SHAPES");
    CHECK_FALSE(layers.selected(Layer::contact_shapes));
    CHECK_FALSE(entry(controller, "CONTACT SHAPES").active());
    open_section(controller, "SIMULATION");
    CHECK_MESSAGE(entry(controller, "FRAME SCENE").kind == kinetra::DebugEntryKind::button,
                  "a command is a button, not a check box");
}

TEST_CASE("the run entries pause, resume and step a single tick through the run's time") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    choose(controller, "SINGLE TICK");
    CHECK(controller.time().step_pending());
    frame(controller, camera, input, 1);
    CHECK(controller.simulation().ticks() == 1);
    CHECK(controller.simulation().state() == RunState::paused);
    CHECK_MESSAGE(controller.awaiting_start(), "a single tick is not a start");
    CHECK_FALSE(entry(controller, "RUNNING").active());
    choose(controller, "RUNNING");
    frame(controller, camera, input);
    CHECK(controller.simulation().state() == RunState::running);
    CHECK_FALSE(controller.awaiting_start());
    CHECK(entry(controller, "RUNNING").active());
    choose(controller, "RUNNING");
    frame(controller, camera, input);
    CHECK(controller.simulation().state() == RunState::paused);
}

TEST_CASE("the profile list shows the two profiles and closes on a choice") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    open_section(controller, "MOTION");
    CHECK(entry(controller, "PROFILE").value() == "RECIPROCAL");
    CHECK_FALSE(entry(controller, "PROFILE").active());
    choose(controller, "PROFILE");
    CHECK(entry(controller, "PROFILE").active());
    const auto menu = controller.menu();
    std::vector<std::string> values;
    for (const auto &row : menu)
        if (row.kind == kinetra::DebugEntryKind::choice) {
            values.emplace_back(row.label);
            CHECK(row.depth == 2);
            CHECK(row.active() == (row.label == "RECIPROCAL"));
        }
    CHECK(values == std::vector<std::string>{"RECIPROCAL", "ORIGINAL"});
    choose(controller, "ORIGINAL");
    CHECK(controller.simulation().motion_settings().profile == i4sim::SteeringProfile::original);
    CHECK(entry(controller, "PROFILE").value() == "ORIGINAL");
    CHECK_MESSAGE(!entry(controller, "PROFILE").active(), "choosing a value closes the list");
    CHECK(labels(controller).size() == 13);
}

TEST_CASE("choosing the current value only closes the list") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    controller.report_error("KEEP");
    choose_value(controller, "PROFILE", "RECIPROCAL");
    choose_value(controller, "PLANNER", "HEAT A*");
    CHECK(controller.message() == "KEEP");
    CHECK_FALSE(entry(controller, "PLANNER").active());
    choose_value(controller, "PLANNER", "A*");
    CHECK(controller.message().empty());
}

TEST_CASE("the planner list chooses between heat A*, A* and no path planning") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    open_section(controller, "MOTION");
    const auto motion = [&]() -> const i4sim::MotionSettings & {
        return controller.simulation().motion_settings();
    };
    CHECK(entry(controller, "PLANNER").value() == "HEAT A*");
    choose_value(controller, "PLANNER", "A*");
    CHECK_FALSE(motion().heatmap);
    CHECK(motion().path_planning);
    CHECK(entry(controller, "PLANNER").value() == "A*");
    choose_value(controller, "PLANNER", "OFF");
    CHECK_FALSE(motion().path_planning);
    CHECK_MESSAGE(!motion().heatmap, "OFF keeps the heatmap setting for when planning returns");
    CHECK(entry(controller, "PLANNER").value() == "OFF");
    choose_value(controller, "PLANNER", "HEAT A*");
    CHECK(motion().path_planning);
    CHECK(motion().heatmap);
}

TEST_CASE("a list closes with its section") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    open_section(controller, "MOTION");
    choose(controller, "PROFILE");
    open_section(controller, "TRAFFIC");
    open_section(controller, "MOTION");
    CHECK_FALSE(entry(controller, "PROFILE").active());
}

TEST_CASE("the number rows show their value and step it while the blueprint runs") {
    FactoryController controller(42, true, 200);
    REQUIRE(controller.load(factory));
    open_section(controller, "MOTION");
    const auto &motion = controller.simulation().motion_settings();
    CHECK(entry(controller, "SPEED").value() == "400");
    step(controller, "SPEED");
    CHECK(motion.speed == 500);
    CHECK(entry(controller, "SPEED").value() == "500");
    step(controller, "SPEED", false);
    CHECK(motion.speed == 400);
    CHECK(entry(controller, "FORCE").value() == "24000");
    step(controller, "FORCE");
    CHECK(motion.acceleration_limit == 30000);
    step(controller, "FORCE", false);
    CHECK(motion.acceleration_limit == 24000);
    CHECK(entry(controller, "HORIZON").value() == "0.16");
    step(controller, "HORIZON", false);
    CHECK_MESSAGE(motion.horizon == doctest::Approx(0.155), "the horizon moves by one step of 5 ms");
    CHECK(entry(controller, "HORIZON").value() == "0.155");
    for (int i = 0; i < i4sim::longest_horizon_steps; ++i)
        step(controller, "HORIZON");
    CHECK_MESSAGE(horizon_steps(motion) == i4sim::longest_horizon_steps,
                  "the horizon stops at its limit of 1024 steps");
    CHECK(motion.horizon == doctest::Approx(5.12));
    open_section(controller, "SIMULATION");
    CHECK(entry(controller, "UPS").value() == "200");
    step(controller, "UPS");
    CHECK(controller.simulation().updates_per_second() == 400);
    CHECK(entry(controller, "UPS").value() == "400");
    step(controller, "UPS", false);
    CHECK(controller.simulation().updates_per_second() == 200);
    CHECK(controller.simulation().running());
    CHECK(controller.message().empty());
}

namespace {
const auto h_crossing = i4sim::test::showcase_blueprint("h-crossing");

int legs_completed(i4sim::Simulation run, int wanted, double seconds) {
    const double end = run.time() + seconds;
    int legs = 0;
    bool under_way = true;
    while (legs < wanted && run.time() < end) {
        run.tick();
        const bool idle = std::ranges::all_of(run.fleet().movers, [](const i4sim::Mover &mover) {
            return mover.lifecycle == i4sim::MoverLifecycle::idle;
        });
        legs += under_way && idle;
        under_way = !idle;
    }
    CHECK(run.motion().collisions() == 0);
    return legs;
}
}

TEST_CASE("one press of a motion number leaves the h-crossing scene swapping its corners" *
          doctest::test_suite("long")) {
    for (const std::string label : {"SPEED", "FORCE", "HORIZON", "STEP"})
        for (const bool up : {true, false}) {
            CAPTURE(label);
            CAPTURE(up);
            FactoryController controller(42, true, 200);
            REQUIRE(controller.load(h_crossing));
            REQUIRE(controller.simulation().ticks() == 0);
            open_section(controller, "MOTION");
            const auto numbers = [&] {
                const auto &motion = controller.simulation().motion_settings();
                return std::tuple(motion.speed, motion.acceleration_limit, motion.horizon,
                                  motion.steps_per_second);
            };
            const auto before = numbers();
            step(controller, label, up);
            REQUIRE(numbers() != before);
            CHECK_MESSAGE(legs_completed(controller.simulation(), 2, 40) == 2, "The movers locked");
        }
}

TEST_CASE("a finer STEP while the h-crossing scene runs leaves its movers swapping" *
          doctest::test_suite("long")) {
    for (std::uint64_t at = 100; at <= 700; at += 100) {
        CAPTURE(at);
        FactoryController controller(42, true, 200);
        REQUIRE(controller.load(h_crossing));
        open_section(controller, "MOTION");
        auto run = controller.simulation();
        run.run();
        while (run.ticks() < at)
            run.tick();
        auto motion = run.motion_settings();
        step(controller, "STEP");
        motion.steps_per_second = controller.simulation().motion_settings().steps_per_second;
        REQUIRE(motion.steps_per_second == 400);
        run.configure_motion(motion);
        CHECK_MESSAGE(legs_completed(run, 2, 40) == 2, "The movers locked");
    }
}

TEST_CASE("the h-crossing scene refuses a STEP its horizon is too long for, and runs on as it was") {
    FactoryController controller(42, true, 200);
    REQUIRE(controller.load(h_crossing));
    open_section(controller, "MOTION");
    step(controller, "STEP");
    step(controller, "STEP");
    REQUIRE(controller.simulation().motion_settings().steps_per_second == 800);
    REQUIRE(controller.message().empty());
    const auto state = [](const i4sim::Simulation &simulation) {
        std::ostringstream out;
        i4sim::store_snapshot(out, simulation);
        return out.str();
    };
    auto run = controller.simulation();
    run.run();
    while (run.ticks() < 300)
        run.tick();
    const auto under_way = state(run);
    const auto shown = state(controller.simulation());
    const unsigned ups = controller.simulation().updates_per_second();
    step(controller, "STEP");
    CHECK(controller.message() == "HORIZON TOO LONG FOR THIS STEP: AT MOST 1024 STEPS");
    CHECK(entry(controller, "STEP").value() == "800/S");
    CHECK(controller.simulation().updates_per_second() == ups);
    CHECK_MESSAGE(state(controller.simulation()) == shown, "The refused press changed the run");
    for (const unsigned rate : {1600U, 3200U}) {
        CAPTURE(rate);
        auto motion = run.motion_settings();
        motion.steps_per_second = rate;
        CHECK_THROWS_AS(run.configure_motion(motion), std::invalid_argument);
        CHECK_MESSAGE(state(run) == under_way, "The refused step changed the run");
    }
    CHECK_MESSAGE(legs_completed(run, 2, 40) == 2, "The movers locked");
}

TEST_CASE("reset parameters restores the default speed, force, horizon and step") {
    FactoryController controller(42, true, 200);
    REQUIRE(controller.load(factory));
    open_section(controller, "MOTION");
    step(controller, "HORIZON", false);
    for (const char *label : {"SPEED", "FORCE", "STEP"})
        step(controller, label);
    REQUIRE(controller.simulation().motion_settings().steps_per_second == 400);
    REQUIRE(controller.simulation().updates_per_second() == 400);

    choose(controller, "RESET PARAMETERS");
    const auto &motion = controller.simulation().motion_settings();
    const i4sim::MotionSettings defaults;
    CHECK(motion.speed == defaults.speed);
    CHECK(motion.acceleration_limit == defaults.acceleration_limit);
    CHECK(motion.horizon == defaults.horizon);
    CHECK(motion.steps_per_second == defaults.steps_per_second);
    CHECK_MESSAGE(controller.simulation().updates_per_second() == 200, "UPS follows the step back");
}

TEST_CASE("reset parameters switches every motion system on again") {
    FactoryController controller(42, true, 200);
    REQUIRE(controller.load(factory));
    open_section(controller, "SYSTEMS");
    choose(controller, "PREPARE ROUTES");
    choose(controller, "RESOLVE CONTACTS");
    REQUIRE(controller.simulation().systems_off().size() == 2);
    open_section(controller, "MOTION");
    choose(controller, "RESET PARAMETERS");
    CHECK(controller.simulation().systems_off().empty());
    for (std::size_t system = 0; system < i4sim::detail::MotionPipeline::size; ++system)
        CHECK(controller.simulation().system_on(system));
}

TEST_CASE("the step row halves and doubles the step with UPS, within the horizon's limit") {
    FactoryController controller(42, true, 300);
    REQUIRE(controller.load(factory));
    open_section(controller, "MOTION");
    const auto &simulation = controller.simulation();
    CHECK(entry(controller, "STEP").value() == "200/S");
    step(controller, "STEP");
    CHECK(simulation.motion_settings().steps_per_second == 400);
    CHECK_MESSAGE(simulation.updates_per_second() == 600, "the factory plays at the same speed on screen");
    CHECK(entry(controller, "STEP").value() == "400/S");
    CHECK(controller.message().empty());
    for (int i = 0; i < 4; ++i)
        step(controller, "STEP");
    CHECK(simulation.motion_settings().steps_per_second == 3200);
    CHECK(controller.message().empty());
    for (int i = 0; i < 3; ++i)
        step(controller, "STEP", false);
    REQUIRE(simulation.motion_settings().steps_per_second == 400);
    for (int i = 0; i < 449; ++i)
        step(controller, "HORIZON");
    REQUIRE(horizon_steps(simulation.motion_settings()) == 513);
    const unsigned ups = simulation.updates_per_second();
    step(controller, "STEP");
    CHECK(simulation.motion_settings().steps_per_second == 400);
    CHECK(simulation.updates_per_second() == ups);
    CHECK(controller.message().find("HORIZON TOO LONG FOR THIS STEP: AT MOST 1024 STEPS") !=
          std::string::npos);
    for (int i = 0; i < 4; ++i)
        step(controller, "STEP", false);
    CHECK_MESSAGE(simulation.motion_settings().steps_per_second == 25,
                  "the row stops at 25 steps per second");
    CHECK(simulation.updates_per_second() == 38);
    CHECK(simulation.running());
}

TEST_CASE("the recovery and traffic entries are check boxes on the motion settings") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    const auto &motion = controller.simulation().motion_settings();
    open_section(controller, "TRAFFIC");
    for (const char *label : {"CORRIDOR TRAFFIC", "JUNCTION TRAFFIC", "PARKING TRAFFIC", "PREDICTIVE PASS",
                              "MAKE WAY", "DEPARTURE CHECK", "RIGHT OF WAY"}) {
        CHECK(entry(controller, label).kind == kinetra::DebugEntryKind::check);
        CHECK_FALSE(entry(controller, label).active());
        choose(controller, label);
        CHECK(entry(controller, label).active());
    }
    CHECK((motion.corridor_traffic && motion.junction_traffic && motion.parking_traffic &&
           motion.predictive_passing && motion.make_way && motion.departure_check && motion.right_of_way));
    CHECK_FALSE(entry(controller, "PREDICTIVE PASS").value);
    CHECK_FALSE(entry(controller, "RIGHT OF WAY").value);

    open_section(controller, "MOTION");
    CHECK_FALSE(entry(controller, "RECOVERY").active());
    choose(controller, "RECOVERY");
    CHECK(motion.route_recovery);
    CHECK(entry(controller, "RECOVERY").active());
    choose_value(controller, "PROFILE", "ORIGINAL");
    open_section(controller, "TRAFFIC");
    CHECK(entry(controller, "PREDICTIVE PASS").value() == "LEGACY");
    CHECK_MESSAGE(entry(controller, "PREDICTIVE PASS").active(), "the legacy profile keeps the setting");
    CHECK(entry(controller, "RIGHT OF WAY").value() == "LEGACY");
    CHECK_MESSAGE(entry(controller, "RIGHT OF WAY").active(), "the legacy profile keeps the setting");
}

TEST_CASE("the policies that do nothing while movers plan ahead say LEGACY, and only those") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    const auto legacy = [&] {
        std::vector<std::string> marked;
        for (const char *section : {"MOTION", "TRAFFIC"}) {
            open_section(controller, section);
            for (const auto &row : controller.menu())
                if (row.value && row.value() == "LEGACY")
                    marked.push_back(row.label);
        }
        return marked;
    };
    CHECK(legacy().empty());
    auto &simulation = i4sim::test::SessionAccess::simulation(controller);
    const auto before = simulation.motion_settings();
    simulation.configure_motion(i4sim::test::planned_motion());
    CHECK(legacy() == std::vector<std::string>{"RECOVERY", "CORRIDOR TRAFFIC", "JUNCTION TRAFFIC",
                                               "PREDICTIVE PASS", "RIGHT OF WAY"});
    choose(controller, "RIGHT OF WAY");
    CHECK_MESSAGE(entry(controller, "RIGHT OF WAY").active(), "the row keeps the setting");
    CHECK(entry(controller, "RIGHT OF WAY").value() == "LEGACY");
    simulation.configure_motion(before);
    CHECK(legacy().empty());
}

TEST_CASE("under ORIGINAL only PREDICTIVE PASS and RIGHT OF WAY say LEGACY") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    open_section(controller, "MOTION");
    choose_value(controller, "PROFILE", "ORIGINAL");
    CHECK_FALSE(entry(controller, "RECOVERY").value);
    open_section(controller, "TRAFFIC");
    for (const char *label : {"PREDICTIVE PASS", "RIGHT OF WAY"})
        CHECK(entry(controller, label).value() == "LEGACY");
    for (const char *label :
         {"CORRIDOR TRAFFIC", "JUNCTION TRAFFIC", "PARKING TRAFFIC", "MAKE WAY", "DEPARTURE CHECK"})
        CHECK_FALSE(entry(controller, label).value);
}

TEST_CASE("pressing a LEGACY row while movers plan ahead keeps the setting and leaves every mover's way") {
    const auto floor = i4sim::test::blueprint_directory() / "4320x2400.json";
    FactoryController pressed(42, false, 200), left_alone(42, false, 200);
    for (FactoryController *controller : {&pressed, &left_alone}) {
        REQUIRE(controller->load(floor));
        auto &simulation = i4sim::test::SessionAccess::simulation(*controller);
        simulation.configure_motion(i4sim::test::planned_motion());
        simulation.run();
    }
    auto &run = i4sim::test::SessionAccess::simulation(pressed),
         &twin = i4sim::test::SessionAccess::simulation(left_alone);
    const auto same_ways = [&](int ticks) {
        for (int tick = 0; tick < ticks; ++tick) {
            run.tick();
            twin.tick();
        }
        return std::ranges::equal(run.fleet().movers, twin.fleet().movers,
                                  [](const i4sim::Mover &a, const i4sim::Mover &b) {
                                      return a.body.position == b.body.position && a.distance == b.distance;
                                  });
    };
    REQUIRE(same_ways(600));
    const std::pair<const char *, const char *> rows[]{{"MOTION", "RECOVERY"},
                                                       {"TRAFFIC", "CORRIDOR TRAFFIC"},
                                                       {"TRAFFIC", "JUNCTION TRAFFIC"},
                                                       {"TRAFFIC", "PREDICTIVE PASS"},
                                                       {"TRAFFIC", "RIGHT OF WAY"}};
    for (const auto &[section, label] : rows) {
        CAPTURE(label);
        open_section(pressed, section);
        const bool on = entry(pressed, label).active();
        choose(pressed, label);
        CHECK(entry(pressed, label).active() != on);
        CHECK(entry(pressed, label).value() == "LEGACY");
        CHECK(same_ways(200));
    }
    CHECK(run.fleet_totals().distance > 0);
    choose(pressed, "PARKING TRAFFIC");
    bool same = true;
    for (int spell = 0; spell < 20 && same; ++spell)
        same = same_ways(200);
    CHECK_FALSE_MESSAGE(same, "a row without LEGACY still steers");
}

TEST_CASE("PROFILE ORIGINAL and PLANNER OFF let the reservations rest, and the way back lets them drive") {
    const std::tuple<const char *, const char *, const char *> rows[]{{"PROFILE", "ORIGINAL", "RECIPROCAL"},
                                                                      {"PLANNER", "OFF", "A*"}};
    for (const auto &[row, away, back] : rows) {
        CAPTURE(row);
        FactoryController controller(42, true, 200);
        REQUIRE(controller.load(i4sim::test::blueprint_directory() / "3840x2400.json"));
        const auto run = [&](int ticks) -> const i4sim::Simulation & {
            auto &simulation = i4sim::test::SessionAccess::simulation(controller);
            simulation.run();
            for (int tick = 0; tick < ticks; ++tick)
                simulation.tick();
            return simulation;
        };
        i4sim::test::SessionAccess::simulation(controller).configure_motion(i4sim::test::planned_motion());
        REQUIRE(run(600).planning().counts().plans > 0);
        open_section(controller, "MOTION");
        choose_value(controller, row, away);
        CHECK(controller.message().empty());
        CHECK(entry(controller, row).value() == away);
        const double driven = controller.simulation().fleet_totals().distance;
        CHECK(run(600).planning().plans().empty());
        CHECK(controller.simulation().fleet_totals().distance > driven);
        controller.restart();
        REQUIRE(controller.loaded());
        CHECK(controller.message().empty());
        CHECK(entry(controller, row).value() == away);
        CHECK(run(200).planning().plans().empty());
        choose_value(controller, row, back);
        CHECK(controller.message().empty());
        CHECK(run(600).planning().counts().plans > 0);
    }
}

TEST_CASE("the systems section switches each motion system that may be off, in tick order") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    open_section(controller, "SYSTEMS");
    CHECK(labels(controller) == std::vector<std::string>{"SIMULATION", "LAYERS", "MOTION", "TRAFFIC",
                                                         "SYSTEMS", "PREPARE ROUTES", "RESOLVE CONTACTS"});
    for (const auto *label : {"PREPARE ROUTES", "RESOLVE CONTACTS"}) {
        CAPTURE(label);
        const auto row = entry(controller, label);
        CHECK((row.kind == kinetra::DebugEntryKind::check && row.depth == 1));
        CHECK_MESSAGE(row.active(), "every system is on in a new simulation");
        choose(controller, label);
        CHECK_FALSE(entry(controller, label).active());
    }
    const auto &simulation = controller.simulation();
    CHECK_FALSE(simulation.system_on(i4sim::detail::motion_system::prepare_routes));
    CHECK_FALSE(simulation.system_on(i4sim::detail::motion_system::contacts));
    CHECK(simulation.systems_off() == std::vector<std::string_view>{"PREPARE ROUTES", "RESOLVE CONTACTS"});
    choose(controller, "PREPARE ROUTES");
    CHECK(simulation.systems_off() == std::vector<std::string_view>{"RESOLVE CONTACTS"});
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, tap(input, FactoryAction::restart));
    CHECK(controller.simulation().ticks() == 0);
    CHECK(controller.simulation().systems_off() == std::vector<std::string_view>{"RESOLVE CONTACTS"});
    REQUIRE(controller.load(factory));
    CHECK(controller.simulation().systems_off().empty());
}

TEST_CASE("every systems row clicked twice leaves the run as it was") {
    FactoryController clicked(42, true, 200), untouched(42, true, 200);
    REQUIRE((clicked.load(factory) && untouched.load(factory)));
    auto camera = camera_for(clicked);
    SyntheticInput input;
    frame(clicked, camera, input, 0.5);
    frame(untouched, camera, input, 0.5);
    open_section(clicked, "SYSTEMS");
    for (const auto *label : {"PREPARE ROUTES", "RESOLVE CONTACTS"}) {
        choose(clicked, label);
        choose(clicked, label);
    }
    CHECK(clicked.simulation().systems_off().empty());
    for (int second = 0; second < 4; ++second) {
        frame(clicked, camera, input, 0.5);
        frame(untouched, camera, input, 0.5);
    }
    REQUIRE(clicked.simulation().ticks() == untouched.simulation().ticks());
    for (std::size_t mover = 0; mover < clicked.simulation().fleet().movers.size(); ++mover) {
        CAPTURE(mover);
        const auto &a = clicked.simulation().fleet().movers[mover].body,
                   &b = untouched.simulation().fleet().movers[mover].body;
        CHECK(std::bit_cast<std::uint64_t>(a.position) == std::bit_cast<std::uint64_t>(b.position));
        CHECK(std::bit_cast<std::uint64_t>(a.velocity) == std::bit_cast<std::uint64_t>(b.velocity));
    }
}

TEST_CASE("a motion setting the simulation rejects shows its reason and changes nothing") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    open_section(controller, "MOTION");
    int steps = 0;
    while (controller.message().empty() && steps < 1000) {
        step(controller, "SPEED");
        ++steps;
    }
    REQUIRE_FALSE(controller.message().empty());
    CHECK(std::isfinite(controller.simulation().motion_settings().speed));
    REQUIRE(controller.begin_frame(4));
    CHECK_MESSAGE(controller.message().empty(), "the reason expires like a rejected goal");
}

TEST_CASE("close_later closes the blueprint at the next frame") {
    FactoryController controller(42, true, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, click(input, camera, mover_position(controller, 0)));
    controller.suspend(true);
    controller.close_later();
    CHECK_MESSAGE(controller.loaded(), "the frame that asked keeps its simulation");
    CHECK_FALSE(controller.begin_frame(0));
    CHECK_FALSE(controller.loaded());
    CHECK_FALSE(controller.selected_mover());

    REQUIRE(controller.load(factory));
    controller.suspend(false);
    CHECK_MESSAGE(controller.simulation().running(), "the next blueprint does not inherit the old pause");
    CHECK(controller.begin_frame(0));

    controller.close_later();
    REQUIRE(controller.load(open_floor));
    CHECK_MESSAGE(controller.begin_frame(0), "a load drops the close requested for the old blueprint");
    CHECK(controller.simulation().blueprint().name == "Predictive passing");
}

TEST_CASE("run_frame is the session's frame without panels, and applies nothing after a close") {
    FactoryController helper(42, false, 200), by_hand(42, false, 200);
    REQUIRE(helper.load(factory));
    REQUIRE(by_hand.load(factory));
    auto helper_camera = camera_for(helper);
    auto by_hand_camera = camera_for(by_hand);
    SyntheticInput helper_input, by_hand_input;
    helper.suspend(true);
    by_hand.suspend(true);
    REQUIRE(helper.run_frame(0.05, helper_input.tap(Key::space).next_frame(), helper_camera));
    REQUIRE(by_hand.begin_frame(0.05));
    by_hand.suspend(false);
    by_hand.handle_input(0.05, by_hand_input.tap(Key::space).next_frame(), by_hand_camera, {});
    for (int f = 0; f < 40; ++f) {
        REQUIRE(helper.run_frame(0.05, helper_input.next_frame(), helper_camera));
        REQUIRE(by_hand.begin_frame(0.05));
        by_hand.suspend(false);
        by_hand.handle_input(0.05, by_hand_input.next_frame(), by_hand_camera, {});
    }
    REQUIRE(helper.simulation().running());
    REQUIRE(helper.simulation().ticks() > 0);
    CHECK(helper.simulation().ticks() == by_hand.simulation().ticks());
    const auto &movers = helper.simulation().fleet().movers;
    const auto &expected = by_hand.simulation().fleet().movers;
    REQUIRE(movers.size() == expected.size());
    for (std::size_t i = 0; i < movers.size(); ++i)
        CHECK(movers[i].body.position == expected[i].body.position);

    helper.close_later();
    CHECK_FALSE(helper.run_frame(0.05, helper_input.tap(Key::space).next_frame(), helper_camera));
    CHECK_FALSE(helper.loaded());
}

TEST_CASE("AIDS records the selected mover's aids in debug mode, or every mover's with ALL BODIES") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    const auto &simulation = controller.simulation();
    frame(controller, camera, input.tap(Key::space));
    std::optional<std::size_t> moving;
    for (int i = 0; i < 2000 && !moving; ++i) {
        frame(controller, camera, input, 1.0 / 60);
        for (std::size_t mover = 0; mover < simulation.fleet().movers.size() && !moving; ++mover)
            if (simulation.fleet().movers[mover].moving() &&
                simulation.fleet().movers[mover].route.route().size() > 2)
                moving = mover;
    }
    REQUIRE(moving);
    frame(controller, camera, click(input, camera, mover_position(controller, *moving)));
    REQUIRE(controller.selected_mover() == moving);
    open_section(controller, "LAYERS");
    choose(controller, "AIDS");
    const auto rows = labels(controller);
    const auto aids = std::ranges::find(rows, "AIDS");
    REQUIRE(aids != rows.end());
    CHECK(std::vector<std::string>(aids + 1, aids + 6) ==
          std::vector<std::string>{"ENCOUNTER", "WANTED", "TRAIL", "SENSING", "ALL BODIES"});
    CHECK(entry(controller, "ENCOUNTER").depth == 2);
    CHECK(entry(controller, "ENCOUNTER").active());
    CHECK_FALSE(entry(controller, "ALL BODIES").active());
    bool selected_aided = false;
    for (int i = 0; i < 300; ++i) {
        frame(controller, camera, input, 1.0 / 60);
        for (std::size_t mover = 0; mover < simulation.fleet().movers.size(); ++mover)
            if (mover != *moving) {
                CAPTURE(mover);
                CHECK(simulation.motion().aids(mover) == nullptr);
                CHECK(controller.trail(mover) == nullptr);
            }
        selected_aided = selected_aided || simulation.motion().aids(*moving) != nullptr;
    }
    CHECK(selected_aided);
    REQUIRE(controller.trail(*moving));
    CHECK(controller.trail(*moving)->times().back() - controller.trail(*moving)->times().front() <=
          FactoryController::trail_seconds);
    choose(controller, "ALL BODIES");
    std::size_t aided = 0;
    for (int i = 0; i < 300; ++i) {
        frame(controller, camera, input, 1.0 / 60);
        std::size_t now = 0;
        for (std::size_t mover = 0; mover < simulation.fleet().movers.size(); ++mover)
            now += simulation.motion().aids(mover) != nullptr;
        aided = std::max(aided, now);
    }
    CHECK(aided > 1);
    for (std::size_t mover = 0; mover < simulation.fleet().movers.size(); ++mover)
        CHECK(controller.trail(mover) != nullptr);
    frame(controller, camera, input, 1.0 / 60, {.debug_mode = false});
    for (std::size_t mover = 0; mover < simulation.fleet().movers.size(); ++mover) {
        CHECK(simulation.motion().aids(mover) == nullptr);
        CHECK(controller.trail(mover) == nullptr);
    }
}

TEST_CASE("LOCKED keeps the camera on the selected mover until panning, F or FRAME SCENE clears it") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, click(input, camera, mover_position(controller, 1)));
    REQUIRE(controller.selected_mover() == 1);
    frame(controller, camera, input.tap(Key::space));
    controller.toggle_camera_lock();
    CHECK(controller.camera_locked());
    const auto drawn = [&] {
        const auto &mover = controller.simulation().fleet().movers[1];
        return flip_y(lerp(mover.previous_position, mover.body.position,
                           float(controller.simulation().interpolation())));
    };
    for (int i = 0; i < 120; ++i) {
        frame(controller, camera, input, 1.0 / 60);
        CHECK(camera.position == drawn());
    }
    const auto before = camera.position;
    const Vec2 grip = camera.world_to_screen(before);
    frame(controller, camera, input.move_to(grip).press_button(MouseButton::left), 1.0 / 60);
    CHECK(controller.camera_locked());
    frame(controller, camera, input.move_to(grip - Vec2{30, 0}), 1.0 / 60);
    frame(controller, camera, input.release_button(MouseButton::left), 1.0 / 60);
    CHECK_FALSE(controller.camera_locked());
    CHECK(camera.position.x > before.x);
    controller.toggle_camera_lock();
    frame(controller, camera, tap(input, FactoryAction::fit), 1.0 / 60);
    CHECK_FALSE(controller.camera_locked());
    controller.toggle_camera_lock();
    choose(controller, "FRAME SCENE");
    CHECK_FALSE(controller.camera_locked());
    controller.toggle_camera_lock();
    controller.clear_selected_mover();
    controller.update_camera(camera);
    const auto standing = camera.position;
    frame(controller, camera, input, 1.0 / 60);
    CHECK(camera.position == standing);
    CHECK(controller.camera_locked());
}

TEST_CASE("a BlueprintSession loads, waits for its start, restarts and closes on its own") {
    CHECK_THROWS_AS(i4sim::BlueprintSession(42, false, 0), std::invalid_argument);
    i4sim::BlueprintSession session(42, false, 200);
    CHECK_FALSE(session.loaded());
    CHECK_FALSE(session.begin_frame(0));
    CHECK_FALSE(session.load(factory.parent_path() / "missing.json"));
    CHECK_FALSE(session.loaded());
    CHECK_FALSE(session.message().empty());
    REQUIRE(session.load(factory));
    CHECK(session.message().empty());
    CHECK(session.awaiting_start());
    CHECK(session.simulation().updates_per_second() == 200);
    CHECK_FALSE(session.advance(1));
    CHECK_MESSAGE(session.simulation().ticks() == 0, "a blueprint awaiting its start stands still");
    session.toggle_pause();
    CHECK_FALSE(session.awaiting_start());
    session.limit_ticks(3);
    CHECK_FALSE(session.advance(1));
    CHECK(session.simulation().ticks() == 3);
    session.double_update_rate();
    session.restart();
    CHECK(session.simulation().ticks() == 0);
    CHECK(session.awaiting_start());
    CHECK(session.simulation().updates_per_second() == 400);
    session.halve_update_rate();
    CHECK(session.simulation().updates_per_second() == 200);
    session.show_for_a_while("REFUSED");
    REQUIRE(session.begin_frame(3.9));
    CHECK(session.message() == "REFUSED");
    REQUIRE(session.begin_frame(0.2));
    CHECK(session.message().empty());
    session.report_error("STAYS");
    REQUIRE(session.begin_frame(10));
    CHECK(session.message() == "STAYS");
    session.toggle_pause();
    session.suspend(true);
    CHECK_FALSE(session.simulation().running());
    session.suspend(false);
    CHECK(session.simulation().running());
    session.close_later();
    CHECK(session.loaded());
    CHECK_FALSE(session.begin_frame(0));
    CHECK_FALSE(session.loaded());
}

TEST_CASE("a ViewControl keeps the selection, the camera's fit and lock, and the trails") {
    i4sim::ViewControl view;
    CHECK(view.layers().selected(Layer::grid));
    CHECK_FALSE(view.layers().selected(Layer::aids));
    view.toggle_layer(Layer::grid);
    CHECK_FALSE(view.layers().selected(Layer::grid));

    view.select_producer(2);
    view.select_mover(1);
    CHECK(view.selected_mover() == 1u);
    CHECK_FALSE(view.selected_producer());
    view.select_producer(3);
    CHECK_MESSAGE(view.selected_mover() == 1u, "a producer keeps the mover for the next Shift+click");
    view.forget_selection();
    CHECK_FALSE(view.selected_mover());
    CHECK_FALSE(view.selected_producer());

    Camera2D camera;
    camera.viewport = {1280, 800};
    camera.position = {5, 5};
    view.update_camera(camera, {2000, 1000});
    CHECK_MESSAGE((camera.position == Vec2{5, 5}), "no fit without a request");
    view.toggle_camera_lock();
    view.frame_scene();
    CHECK_FALSE(view.camera_locked());
    view.update_camera(camera, {2000, 1000});
    CHECK((camera.position == Vec2{1000, -500}));
    view.toggle_camera_lock();
    view.move_camera(camera, 0, {});
    CHECK_MESSAGE(view.camera_locked(), "standing still keeps LOCKED");
    view.move_camera(camera, 0, {-40, 0});
    CHECK_FALSE(view.camera_locked());
    CHECK_MESSAGE(camera.position.x > 1000, "a drag to the left shows what lies to the right");

    CHECK(view.aided_movers(true) == kinetra::AidedBodies::none);
    view.toggle_layer(Layer::aids);
    CHECK(view.aided_movers(false) == kinetra::AidedBodies::none);
    CHECK(view.aided_movers(true) == kinetra::AidedBodies::selected);
    view.toggle_layer(Layer::all_movers);
    CHECK(view.aided_movers(true) == kinetra::AidedBodies::all);
    view.toggle_layer(Layer::all_movers);

    i4sim::BlueprintSession session(42, true, 200);
    REQUIRE(session.load(open_floor));
    view.select_mover(0);
    for (int i = 0; i < 20; ++i) {
        session.advance(1.0 / 60);
        view.update_trails(session.simulation(), true);
    }
    REQUIRE(view.trail(0));
    CHECK(view.trail(0)->points().size() > 1);
    CHECK_MESSAGE(view.trail(1) == nullptr, "only the selected mover keeps a trail");
    view.toggle_layer(Layer::trail);
    view.update_trails(session.simulation(), true);
    CHECK(view.trail(0) == nullptr);
}

TEST_CASE("a trail goes on when STEP changes during a run") {
    constexpr double frame_seconds = 1.0 / 60;
    for (const unsigned rate : {100u, 400u})
        for (const unsigned updates : {200u, 20u}) {
            CAPTURE(rate);
            CAPTURE(updates);
            i4sim::BlueprintSession session(42, true, updates);
            REQUIRE(session.load(open_floor));
            i4sim::ViewControl view;
            view.toggle_layer(Layer::aids);
            view.select_mover(0);
            for (int i = 0; i < 100; ++i) {
                session.advance(frame_seconds);
                view.update_trails(session.simulation(), true);
            }
            REQUIRE(view.trail(0));
            REQUIRE(session.simulation().interpolation() > 0);
            const auto before = view.trail(0)->points().size();
            const double first = view.trail(0)->times().front(), last = view.trail(0)->times().back();
            REQUIRE(before > 50);

            session.change_step(session.simulation().motion_settings(), rate);
            REQUIRE(session.simulation().motion_settings().steps_per_second == rate);
            view.update_trails(session.simulation(), true);
            CHECK(view.trail(0)->points().size() >= before);
            CHECK(view.trail(0)->times().front() == first);
            CHECK(view.trail(0)->times().back() == doctest::Approx(session.simulation().time()));
            CHECK(view.trail(0)->times().back() - last <= 1.0 / 200);
            const auto at_change = view.trail(0)->points().size();
            for (int i = 0; i < 12; ++i) {
                session.advance(frame_seconds);
                view.update_trails(session.simulation(), true);
            }
            CHECK(view.trail(0)->points().size() > at_change);
            CHECK(view.trail(0)->times().back() > view.trail(0)->times()[at_change - 1]);
            CHECK(view.trail(0)->times().front() == first);
        }
}

TEST_CASE("a trail's points keep to the mover's speed across STEP changes, running and paused") {
    constexpr double frame_seconds = 1.0 / 60;
    for (const unsigned updates : {200u, 25u}) {
        CAPTURE(updates);
        i4sim::BlueprintSession session(42, true, updates);
        REQUIRE(session.load(open_floor));
        auto &simulation = session.simulation();
        const Vec2 start = simulation.fleet().movers[0].body.position;
        REQUIRE(simulation.move_to(0, {1900, 800}));
        i4sim::ViewControl view;
        view.toggle_layer(Layer::aids);
        view.select_mover(0);
        const auto run = [&](int frames) {
            for (int i = 0; i < frames; ++i) {
                session.advance(frame_seconds);
                view.update_trails(simulation, true);
            }
        };
        const auto change = [&](unsigned rate) {
            session.change_step(simulation.motion_settings(), rate);
            REQUIRE(simulation.motion_settings().steps_per_second == rate);
            view.update_trails(simulation, true);
        };
        run(40);
        REQUIRE(view.trail(0));
        const double first = view.trail(0)->times().front();
        change(400);
        run(5);
        change(100);
        change(200);
        run(5);
        simulation.pause();
        view.update_trails(simulation, true);
        change(100);
        CHECK(view.trail(0)->times().back() == simulation.time());
        const auto &trail = *view.trail(0);
        CHECK(trail.times().front() == first);
        REQUIRE(trail.points().size() > 40);
        CHECK(length(trail.points().back() - start) > 10);
        const double fastest = simulation.motion_settings().speed * simulation.blueprint().length_scale;
        for (std::size_t i = 1; i < trail.points().size(); ++i) {
            CAPTURE(i);
            const double seconds = trail.times()[i] - trail.times()[i - 1];
            CHECK(seconds > 0);
            CHECK(length(trail.points()[i] - trail.points()[i - 1]) <= fastest * seconds * 1.01 + 0.01);
        }
    }
}

TEST_CASE("a ControllerMenu's rows change the session and the view it was built with") {
    i4sim::BlueprintSession session(42, false, 200);
    i4sim::ViewControl view;
    i4sim::ControllerMenu menu(session, view);
    REQUIRE(session.load(factory));
    const auto row = [&menu](std::string_view label) {
        for (auto &candidate : menu.entries())
            if (candidate.label == label)
                return candidate;
        FAIL("The menu has no entry " << label);
        return DebugEntry{};
    };
    row("RUNNING").action();
    CHECK_FALSE(session.time().paused());
    session.advance(0);
    CHECK(session.simulation().running());
    CHECK_FALSE(session.awaiting_start());
    row("UPS").increase();
    CHECK(session.simulation().updates_per_second() > 200);
    CHECK(row("RESTART FLOOR").value() == "R");
    row("RESTART FLOOR").action();
    CHECK(session.awaiting_start());
    CHECK(session.time().paused());
    CHECK(session.simulation().ticks() == 0);
    CHECK_MESSAGE(session.simulation().updates_per_second() > 200, "a restart keeps the update rate");
    row("LAYERS").action();
    row("GRID").action();
    CHECK_FALSE(view.layers().selected(Layer::grid));
    view.toggle_camera_lock();
    row("SIMULATION").action();
    row("FRAME SCENE").action();
    CHECK_FALSE(view.camera_locked());
    row("MOTION").action();
    const double speed = session.simulation().motion_settings().speed;
    row("SPEED").increase();
    CHECK(session.simulation().motion_settings().speed > speed);
    row("SIMULATION").action();
    CHECK_MESSAGE(row("FPS").set, "the FPS row types into the menu's own setting");
}

TEST_CASE("every row of every section and list of the debug menu has its own valid id (#424)") {
    i4sim::FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    const auto found = kinetra_lab::testing::menu_ids([&] { return controller.menu(); });
    for (const auto &problem : found.problems)
        FAIL_CHECK(problem);
    CHECK(found.labels.size() > 40);
    CHECK(found.labels.contains("i4sim.sections.systems"));
}

TEST_CASE("a mover that carries a product offers U RUSH next to B, and U rushes its order once") {
    FactoryController controller(42, true, 400);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    std::optional<std::size_t> carrier;
    for (int step = 0; step < 4000 && !carrier; ++step) {
        frame(controller, camera, input, 1.0 / 60);
        const auto &movers = controller.simulation().fleet().movers;
        for (std::size_t i = 0; i < movers.size() && !carrier; ++i)
            if (movers[i].product)
                carrier = i;
    }
    REQUIRE(carrier);
    const auto product = *controller.simulation().fleet().movers[*carrier].product;
    controller.time().set_paused(true);
    frame(controller, camera,
          click(input, camera, controller.simulation().fleet().movers[*carrier].body.position));
    REQUIRE(controller.selected_mover() == carrier);
    const auto offered = controller.selected_disruptions();
    REQUIRE(offered.size() == 2);
    CHECK(offered[0].kind == i4sim::DisruptionKind::mover_failure);
    CHECK(offered[1] == i4sim::Disruption{i4sim::DisruptionKind::rush_order, std::size_t(product), true});
    frame(controller, camera, tap(input, FactoryAction::rush));
    CHECK(controller.simulation().production().rushed(product));
    const auto records = controller.simulation().disruptions().size();
    CHECK_MESSAGE(controller.selected_disruptions().size() == 1, "a rushed order is offered no second rush");
    frame(controller, camera, tap(input, FactoryAction::rush));
    CHECK(controller.simulation().disruptions().size() == records);
}

TEST_CASE("U rushes nothing without a selected carrier, and U is the rush key") {
    CHECK(key_of(FactoryAction::rush) == Key::u);
    FactoryController controller(42, true, 400);
    REQUIRE(controller.load(factory));
    auto camera = camera_for(controller);
    SyntheticInput input;
    frame(controller, camera, tap(input, FactoryAction::rush));
    CHECK(controller.simulation().disruptions().empty());
}

TEST_CASE("with the 3D eye inside a producer a click picks it only by its block, which is still drawn") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(i4sim::test::blueprint_directory() / "3840x2400.json"));
    const auto &simulation = controller.simulation();
    Camera2D camera;
    camera.viewport = {1280, 800};
    camera.position = flip_y(Vec2{120, 896});
    camera.pixels_per_unit = 10;
    const SceneCamera eye{camera, perspective_view};
    const auto &producers = simulation.production().producers();
    const auto around = std::ranges::find_if(producers, [](const auto &producer) {
        return distance(producer.definition.position, Vec2{120, 1080}) < 1;
    });
    REQUIRE(around != producers.end());
    const Vec3 from = eye.ray(camera.viewport / 2).origin;
    const Vec2 inside = flip_y(Vec2{from.x, from.y}) - around->definition.position;
    const float half = simulation.blueprint().cell_size.x / 2;
    REQUIRE(std::abs(inside.x) < half);
    REQUIRE(std::abs(inside.y) < half);
    REQUIRE(from.z < i4sim::solid_height(simulation.blueprint(), i4sim::solid_share::producer));
    const auto surrounding = std::size_t(around - producers.begin());
    const float block = i4sim::solid_height(simulation.blueprint(), i4sim::solid_share::blocked_cell);
    CHECK_FALSE(i4sim::picked_target(simulation, eye, camera.viewport / 2, i4sim::mouse_pick_pixels));
    for (float y = 20; y < camera.viewport.y; y += 40)
        for (float x = 20; x < camera.viewport.x; x += 40) {
            const auto hit = i4sim::picked_target(simulation, eye, {x, y}, i4sim::mouse_pick_pixels);
            if (!hit || hit->kind != i4sim::DisruptionKind::producer_stop || hit->index != surrounding)
                continue;
            const Vec2 on_block = flip_y(eye.ground({x, y}, block)) - around->definition.position;
            CHECK(std::abs(on_block.x) <= half + 0.1f);
            CHECK(std::abs(on_block.y) <= half + 0.1f);
        }
}

TEST_CASE("a click on a barrier of a closed aisle points into that aisle and past nothing behind it") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(i4sim::test::blueprint_directory() / "3840x2400.json"));
    auto camera = camera_for(controller);
    const auto &floor = controller.simulation().floor_plan();
    const auto &grid = floor.grid();
    for (int cell = 0; cell < grid.width() * grid.height() && floor.closed_aisles().empty(); ++cell)
        if (floor.aisle_origin(cell))
            controller.disrupt({i4sim::DisruptionKind::aisle_block, std::size_t(cell), true});
    REQUIRE_FALSE(floor.closed_aisles().empty());
    const int aisle = floor.closed_aisles().front();
    const auto cells = floor.aisle_cells(aisle);
    const float top = i4sim::solid_height(controller.simulation().blueprint(), i4sim::solid_share::barrier);
    for (const auto &[name, view] : kinetra_lab::testing::tilted_views)
        for (const auto &barrier : i4sim::aisle_barriers(floor, aisle)) {
            CAPTURE(name);
            const Vec2 middle = flip_y((barrier.from + barrier.to) / 2);
            const Vec2 at = kinetra_lab::testing::pixel_at(camera, view, middle, top);
            const SceneCamera eye{camera, view};
            const int cell = grid.cell(i4sim::pointed_floor(controller.simulation(), eye, at));
            CHECK(std::ranges::find(cells, cell) != cells.end());
            CHECK_FALSE(i4sim::picked_target(controller.simulation(), eye, at, 0));
        }
}

TEST_CASE("F fits the whole floor and its tallest solids in the window of each view, and no wider") {
    for (const Vec2 window : {Vec2{1280, 800}, Vec2{390, 844}})
        for (const auto &[name, view] : kinetra_lab::testing::scene_views) {
            CAPTURE(window.x);
            CAPTURE(name);
            FactoryController controller(42, false, 200);
            REQUIRE(controller.load(i4sim::test::blueprint_directory() / "3840x2400.json"));
            const auto &blueprint = controller.simulation().blueprint();
            const float top = i4sim::solid_height(blueprint, i4sim::solid_share::producer);
            Camera2D camera;
            camera.viewport = window;
            SyntheticInput input;
            REQUIRE(controller.run_frame(0, input.next_frame(), camera, {}, view));
            const auto spread = [&](const Camera2D &seen) {
                Vec2 low = window, high{};
                for (const Vec2 corner : {Vec2{0, 0}, Vec2{1, 0}, Vec2{0, 1}, Vec2{1, 1}})
                    for (const float height : {0.f, top}) {
                        const Vec2 at = kinetra_lab::testing::pixel_at(
                            seen, view,
                            flip_y(Vec2{corner.x * blueprint.dimension.x, corner.y * blueprint.dimension.y}),
                            height);
                        low = {std::min(low.x, at.x), std::min(low.y, at.y)};
                        high = {std::max(high.x, at.x), std::max(high.y, at.y)};
                    }
                return std::pair{low, high};
            };
            const auto [low, high] = spread(camera);
            CHECK(low.x > 0);
            CHECK(low.y > 0);
            CHECK(high.x < window.x);
            CHECK(high.y < window.y);
            const bool fills = high.x - low.x > window.x * 0.88f || high.y - low.y > (window.y - 120) * 0.88f;
            CHECK(fills);

            const Camera2D fitted = camera;
            camera.position += Vec2{500, 300};
            camera.pixels_per_unit *= 2;
            REQUIRE(controller.run_frame(0, input.tap(key_of(FactoryAction::fit)).next_frame(), camera, {},
                                         view));
            CHECK(distance(camera.position, fitted.position) < 0.1f);
            CHECK(camera.pixels_per_unit == doctest::Approx(fitted.pixels_per_unit));
        }
}

TEST_CASE("i4sim's pointer keeps pointing ahead at and above the horizon of the tilted views") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(i4sim::test::blueprint_directory() / "3840x2400.json"));
    const Camera2D camera = camera_for(controller);
    for (const auto &[name, view] : kinetra_lab::testing::tilted_views) {
        CAPTURE(name);
        const SceneCamera eye{camera, view};
        for (float x = -300; x < 1600; x += 380)
            for (float y = 0; y > -3000; y -= 20) {
                CAPTURE(x);
                CAPTURE(y);
                const Vec2 at = flip_y(i4sim::pointed_floor(controller.simulation(), eye, {x, y}));
                REQUIRE(at.y > camera.position.y);
                REQUIRE((at.x - camera.position.x) * (x - 640) > 0);
                REQUIRE(distance(at, camera.position) < 100 * 800 / camera.pixels_per_unit);
            }
    }
}
