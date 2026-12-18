// Window-free tests for the i4sim session's controller (labs/i4sim/include/controller.h):
// loading, keys, pointer, camera, modal pause and the debug menu's entries. The blueprints
// come from the source tree.
#include "i4sim/controller.h"
#include "i4sim/testing/showcase.h"
#include "kinetra_lab/testing/menu_ids.h"

#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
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
/// Reaches the scene a session replays. A blueprint that loads also replays, because a
/// replay builds the same blueprint with settings the simulation already accepted; so a test
/// plants a scene that cannot be replayed here.
struct SessionAccess {
    static Scenario &scenario(FactoryController &controller) { return *controller.blueprint_.scenario_; }
};
} // namespace i4sim::test

namespace {
/// The test environment (the reference's MAS demonstrator), a test fixture outside the catalog.
const auto factory = i4sim::test::fixture_blueprint("test-environment");
/// An open floor of 2400 by 1600 mm with two movers at (500, 800) and (1900, 800).
const auto open_floor = i4sim::test::showcase_blueprint("predictive-passing");
const Layer top_layers[]{Layer::grid,    Layer::heatmap,   Layer::paths,         Layer::forces,
                         Layer::borders, Layer::detection, Layer::contact_shapes};

Camera2D camera_for(FactoryController &controller) {
    Camera2D camera;
    camera.viewport = {1280, 800};
    controller.update_camera(camera);
    return camera;
}

/// The first key of `action` in i4sim's bindings.
Key key_of(FactoryAction action) {
    return i4sim::bindings()[action].chords.front().front();
}

/// Presses and releases the first key of `action` in the next frame of `input`.
SyntheticInput &tap(SyntheticInput &input, FactoryAction action) {
    return input.tap(key_of(action));
}

/// One frame in the session's order, without panels.
void frame(FactoryController &controller, Camera2D &camera, const Input &input, double elapsed = 0,
           PanelState panels = {}) {
    REQUIRE(controller.run_frame(elapsed, input, camera, panels));
}

/// One frame in the session's order, without panels, with the next frame of `input`.
void frame(FactoryController &controller, Camera2D &camera, SyntheticInput &input, double elapsed = 0,
           PanelState panels = {}) {
    frame(controller, camera, input.next_frame(), elapsed, panels);
}

/// Moves the pointer of `input` to factory position `point` and clicks there: with the left
/// button, or with `right` the right one.
SyntheticInput &click(SyntheticInput &input, const Camera2D &camera, Vec2 point, bool right = false) {
    return input.move_to(camera.world_to_screen(flip_y(point)))
        .click(right ? MouseButton::right : MouseButton::left);
}

/// The frame of `input` in which Shift is down while it clicks at factory position `point`,
/// with the left button or with `right` the right one; Shift goes up after it.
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

/// Runs the entry `label` of the current menu, as a click on its row does.
void choose(FactoryController &controller, std::string_view label) {
    entry(controller, label).action();
}

/// Opens the menu section with the heading `label`, unless it is open already.
void open_section(FactoryController &controller, std::string_view label) {
    auto heading = entry(controller, label);
    REQUIRE(heading.kind == kinetra::DebugEntryKind::group);
    if (!heading.active())
        heading.action();
}

/// Clicks the [+] button of the number row `label`, or with `up` false its [-] button.
void step(FactoryController &controller, std::string_view label, bool up = true) {
    auto row = entry(controller, label);
    REQUIRE((row.decrease && row.increase));
    (up ? row.increase : row.decrease)();
}

/// Opens the list of the MOTION row `list` and chooses `value` from it.
void choose_value(FactoryController &controller, std::string_view list, std::string_view value) {
    open_section(controller, "MOTION");
    choose(controller, list);
    choose(controller, value);
}

Vec2 mover_position(const FactoryController &controller, std::size_t index) {
    return controller.simulation().fleet().movers.at(index).body.position;
}
} // namespace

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
    // 2160 by 1200 mm in 1280 by 800 pixels, of which 120 stay free for the toolbar and the
    // HUD: the height decides, with a tenth as margin.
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
    // At the layout tests' sizes, landscape and portrait phones included, the box's center is the
    // viewport's.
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
    // Pan so that mover 0 sits under the middle of the button.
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

/// Whether two simulations stand at the same tick with every mover at the same position and
/// velocity, bit for bit.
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
    // While running, T pauses and runs one tick in the same frame.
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
    // 1/16 s is 12.5 ticks: the fraction of a tick carries over the pause too.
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
    // 1/16 s is 12.5 ticks at 200 UPS and 3.125 at 1/4 of it, both exact.
    constexpr double step = 0.0625;
    for (int i = 0; i < 8; ++i) {
        frame(real_time, real_camera, real_input, step);
        for (int j = 0; j < 4; ++j)
            frame(slowed, slowed_camera, slowed_input, step);
        CHECK(same_state(slowed.simulation(), real_time.simulation()));
    }
    CHECK(real_time.simulation().ticks() == 100);
    CHECK_MESSAGE(slowed.simulation().updates_per_second() == 200, "slow motion leaves the UPS alone");
    // V from 1/8 comes back to real time.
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

TEST_CASE("a session starts with every layer and part but the heatmap, contact shapes and aids") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    const auto &layers = controller.layers();
    for (std::size_t i = 0; i < i4sim::layer_count; ++i) {
        const auto layer = static_cast<Layer>(i);
        CAPTURE(i);
        // AIDS starts off with its parts on, but ALL BODIES, so the parts show only once it is on.
        const bool off = layer == Layer::heatmap || layer == Layer::contact_shapes || layer == Layer::aids ||
                         layer == Layer::all_movers;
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
    frame(controller, camera, tap(input, FactoryAction::heatmap));
    CHECK_MESSAGE(layers.selected(Layer::heatmap), "key two turns on the heatmap, which starts off");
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
    // A second at a million ticks per second is a backlog the limit cuts to 50 ticks.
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
    frame(controller, camera, tap(input, FactoryAction::faster)); // 400 ticks per second
    const Vec2 start = mover_position(controller, 0);
    const auto settled = [&] {
        for (const auto &mover : controller.simulation().fleet().movers)
            if (mover.lifecycle != i4sim::MoverLifecycle::idle)
                return false;
        return true;
    };
    // A frame of 0.01 s runs four ticks, so the restart comes within a frame of the pause.
    std::uint64_t ticks_at_settle = 0;
    for (int f = 0; f < 10000 && !ticks_at_settle; ++f) {
        frame(controller, camera, input, 0.01);
        if (settled())
            ticks_at_settle = controller.simulation().ticks();
    }
    REQUIRE_MESSAGE(ticks_at_settle > 0, "The corridor-recovery scene did not settle");
    REQUIRE(mover_position(controller, 0).x != start.x);
    // The pause is 400 ticks, 100 frames; give it twice that before calling it missing.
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

    // SINGLE TICK advances the pause tick by tick; the frame after it lets the scene restart.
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
    // With the trails of every mover and a locked selection, the rest of the frame reads the
    // simulation (ViewControl::update_trails, follow_selected); the sanitizers catch a read
    // of the closed one.
    open_section(controller, "LAYERS");
    choose(controller, "AIDS");
    if (!entry(controller, "ALL BODIES").active())
        choose(controller, "ALL BODIES");
    frame(controller, camera, click(input, camera, mover_position(controller, 0)));
    REQUIRE(controller.selected_mover() == 0u);
    controller.toggle_camera_lock();
    i4sim::test::SessionAccess::scenario(controller).goals.push_back({"missing", {100, 100}});

    // The scene settles and, after its pause, replays on its own: that replay fails.
    for (int f = 0; f < 20000 && controller.loaded(); ++f) {
        frame(controller, camera, input, 0.01);
    }
    REQUIRE_MESSAGE(!controller.loaded(), "The scheduled replay did not close the blueprint");
    CHECK(controller.message() == "Scenario goal names no mover: missing");
    CHECK_FALSE(controller.selected_mover());
    CHECK_FALSE(controller.begin_frame(0));

    // R fails the same way, in the frame's keys.
    REQUIRE(controller.load(i4sim::test::showcase_blueprint("corridor-recovery")));
    i4sim::test::SessionAccess::scenario(controller).goals.push_back({"missing", {100, 100}});
    frame(controller, camera, tap(input, FactoryAction::restart));
    CHECK_FALSE(controller.loaded());
    CHECK(controller.message() == "Scenario goal names no mover: missing");
}

TEST_CASE("i4sim's bindings keep today's keys") {
    const auto &bindings = i4sim::bindings();
    const auto keys = [&bindings](FactoryAction action) { return bindings[action].chords; };
    using Chords = std::vector<std::vector<Key>>;
    // Space, T and V are every lab's time keys (kinetra_lab::bindings()); none of i4sim's own
    // actions takes them, and P no longer pauses.
    for (const auto action :
         {FactoryAction::restart, FactoryAction::workload, FactoryAction::fit, FactoryAction::slower,
          FactoryAction::faster, FactoryAction::shift, FactoryAction::grid, FactoryAction::heatmap,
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
        {FactoryAction::grid, Key::one},     {FactoryAction::heatmap, Key::two},
        {FactoryAction::paths, Key::three},  {FactoryAction::forces, Key::four},
        {FactoryAction::borders, Key::five}, {FactoryAction::detection, Key::six}};
    for (const auto &[action, key] : layers)
        CHECK(keys(action) == Chords{{key}});
    CHECK(bindings.move.up.chords == Chords{{Key::w}, {Key::up}});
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

    // Producer 0 is the Kuka at (360, 120); its symbol has a radius of half a cell, 120 mm.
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
    // On until several movers steer.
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
    // Dotio inspects with Shift+right-click, so the same gesture must not stop a mover here.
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
    // The reported case: a click on free floor within half a mover of the wall was refused.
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

    // On the Kuka producer's cell the goal stays refused, now with its reason.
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
    // Held keys pan; the frame they go down in pans too.
    frame(controller, camera, input.press(Key::d), 0.05);
    CHECK_MESSAGE(camera.position.x - start.x == doctest::Approx(10),
                  "0.05 s at 400 pixels per second, 2 pixels per mm");
    CHECK(camera.position.y == start.y);
    frame(controller, camera, input.release(Key::d).press(Key::up), 5);
    CHECK_MESSAGE(camera.position.y - start.y == doctest::Approx(20), "a long frame pans as 0.1 s");

    input.release(Key::up);
    frame(controller, camera, input.scroll(1), 0, {false, false});
    CHECK_MESSAGE(camera.pixels_per_unit == 2, "outside debug mode the wheel does not zoom");
    frame(controller, camera, input.scroll(1));
    CHECK(camera.pixels_per_unit == doctest::Approx(2.2));
    camera.pixels_per_unit = 500;
    frame(controller, camera, input);
    CHECK_MESSAGE(camera.pixels_per_unit == i4sim::zoom_limits.maximum, "every frame clamps the zoom");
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
    CHECK(labels(controller) == std::vector<std::string>{"SIMULATION", "RUNNING", "SINGLE TICK", "UPS", "FPS",
                                                         "WORKLOAD", "ZOOM", "FRAME SCENE", "LAYERS",
                                                         "MOTION", "TRAFFIC", "SYSTEMS"});
    const auto menu = controller.menu();
    CHECK((menu[0].kind == kinetra::DebugEntryKind::group && menu[0].active() && menu[0].depth == 0));
    CHECK_FALSE(menu[8].active());
    CHECK(menu[1].depth == 1);
    CHECK_MESSAGE((menu[6].label == "ZOOM" && menu[6].depth == 1 && !menu[6].rule_above),
                  "ZOOM is a row of SIMULATION");
    CHECK_MESSAGE((menu[7].label == "FRAME SCENE" && menu[7].depth == 1), "so is FRAME SCENE");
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
              "SIMULATION",      "LAYERS",          "GRID",           "HEATMAP", "PATHS",   "ROUTES",
              "RETREAT TARGETS", "PASSING TARGETS", "VELOCITY",       "FORCES",  "SEEK",    "COLLISION",
              "BORDER",          "PREDICTIVE",      "RESULT",         "AIDS",    "BORDERS", "WALLS",
              "TRAFFIC ZONES",   "DETECTION",       "CONTACT SHAPES", "MOTION",  "TRAFFIC", "SYSTEMS"});
    // VELOCITY is a layer of its own, as in Demo and Dotio; RESULT is a part of FORCES.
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
    // Stand-in for layer_color: the layer's number as red, and no color for PATHS.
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
    frame(controller, camera, tap(input, FactoryAction::forces)); // FORCES off
    choose(controller, "BORDERS");
    const auto rows = labels(controller);
    for (const char *part : {"SEEK", "RESULT", "WALLS", "TRAFFIC ZONES"})
        CHECK_MESSAGE(std::find(rows.begin(), rows.end(), part) == rows.end(), part << " is listed");
    CHECK_MESSAGE(std::find(rows.begin(), rows.end(), "ROUTES") != rows.end(), "PATHS is still on");
    // The velocity is no part of FORCES: it shows on with FORCES off.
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
    frame(controller, camera, tap(input, FactoryAction::paths)); // PATHS off with the key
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
                                                         "PLANNER", "RECOVERY", "SAFETY STOP", "SPEED",
                                                         "FORCE", "HORIZON", "STEP", "RESET PARAMETERS",
                                                         "TRAFFIC", "SYSTEMS"});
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
    for (const char *label : {"GRID", "HEATMAP", "PATHS", "FORCES", "BORDERS", "DETECTION", "CONTACT SHAPES"})
        choose(controller, label);
    for (auto layer : top_layers) {
        CAPTURE(static_cast<int>(layer));
        // HEATMAP and CONTACT SHAPES start off, so the click turned them on.
        CHECK(layers.selected(layer) == (layer == Layer::heatmap || layer == Layer::contact_shapes));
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
    // A row acts on the run's time at once; the simulation follows at the frame's ticks.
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

TEST_CASE("the profile list shows the four profiles and closes on a choice") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    open_section(controller, "MOTION");
    CHECK(entry(controller, "PROFILE").value() == "IMPROVED");
    CHECK_FALSE(entry(controller, "PROFILE").active());
    choose(controller, "PROFILE");
    CHECK(entry(controller, "PROFILE").active());
    const auto menu = controller.menu();
    std::vector<std::string> values;
    for (const auto &row : menu)
        if (row.kind == kinetra::DebugEntryKind::choice) {
            values.emplace_back(row.label);
            CHECK(row.depth == 2);
            CHECK(row.active() == (row.label == "IMPROVED"));
        }
    CHECK(values == std::vector<std::string>{"IMPROVED", "ORIGINAL", "RVO EXPERIMENT", "RECIPROCAL"});
    choose(controller, "RECIPROCAL");
    CHECK(controller.simulation().motion_settings().profile == i4sim::SteeringProfile::reciprocal);
    CHECK(entry(controller, "PROFILE").value() == "RECIPROCAL");
    CHECK_MESSAGE(!entry(controller, "PROFILE").active(), "choosing a value closes the list");
    CHECK(labels(controller).size() == 14);
}

TEST_CASE("choosing the current value only closes the list") {
    FactoryController controller(42, false, 200);
    REQUIRE(controller.load(factory));
    // A motion change would replan every route and clear the message; the message shows that
    // no change ran.
    controller.report_error("KEEP");
    choose_value(controller, "PROFILE", "IMPROVED");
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
    // 0.16 s are 512 steps at 3,200 per second, within the limit of 1024: the row reaches its
    // finest step with the default horizon and stops there.
    for (int i = 0; i < 4; ++i)
        step(controller, "STEP");
    CHECK(simulation.motion_settings().steps_per_second == 3200);
    CHECK(controller.message().empty());
    for (int i = 0; i < 3; ++i)
        step(controller, "STEP", false);
    REQUIRE(simulation.motion_settings().steps_per_second == 400);
    // A horizon of 513 steps at 400 per second would span 1026 at 800: the row refuses it.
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
    CHECK(entry(controller, "SAFETY STOP").kind == kinetra::DebugEntryKind::check);
    CHECK_MESSAGE(entry(controller, "SAFETY STOP").active(), "SAFETY STOP is on by default");
    choose(controller, "SAFETY STOP");
    CHECK_FALSE(motion.safety_stop);
    CHECK_FALSE(entry(controller, "SAFETY STOP").active());
    choose_value(controller, "PROFILE", "ORIGINAL"); // Original has no predictive passing.
    open_section(controller, "TRAFFIC");
    CHECK(entry(controller, "PREDICTIVE PASS").value() == "LEGACY");
    CHECK_MESSAGE(entry(controller, "PREDICTIVE PASS").active(), "the legacy profile keeps the setting");
    CHECK(entry(controller, "RIGHT OF WAY").value() == "LEGACY");
    CHECK_MESSAGE(entry(controller, "RIGHT OF WAY").active(), "the legacy profile keeps the setting");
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
    // R builds the run anew with the switches, as with the settings, and so does a scene's
    // replay; a new blueprint is a new run, with every system on.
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
    // Speed grows by a quarter per step until it leaves the range of a float.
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
    // Two controllers driven with the same input: one by run_frame, one by the frame order
    // the class comment gives.
    FactoryController helper(42, false, 200), by_hand(42, false, 200);
    REQUIRE(helper.load(factory));
    REQUIRE(by_hand.load(factory));
    auto helper_camera = camera_for(helper);
    auto by_hand_camera = camera_for(by_hand);
    SyntheticInput helper_input, by_hand_input;
    // A panel paused the simulation on the frame before: suspend(false) must resume it.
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
    // Run until a mover is on its way, and select it.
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
    // Only the selected mover is aided, and only it keeps a trail.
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
    // Outside debug mode nothing is drawn, so nothing is recorded or kept.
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
    // Panning by hand takes the camera back.
    const auto before = camera.position;
    frame(controller, camera, input.press(Key::right), 1.0 / 60);
    input.release(Key::right);
    CHECK_FALSE(controller.camera_locked());
    CHECK(camera.position.x > before.x);
    // So do F and FRAME SCENE.
    controller.toggle_camera_lock();
    frame(controller, camera, tap(input, FactoryAction::fit), 1.0 / 60);
    CHECK_FALSE(controller.camera_locked());
    controller.toggle_camera_lock();
    choose(controller, "FRAME SCENE");
    CHECK_FALSE(controller.camera_locked());
    // Without a selection the lock waits: the camera stays where it is.
    controller.toggle_camera_lock();
    controller.clear_selected_mover();
    controller.update_camera(camera);
    const auto standing = camera.position;
    frame(controller, camera, input, 1.0 / 60);
    CHECK(camera.position == standing);
    CHECK(controller.camera_locked());
}

// The controller's parts on their own: the loaded blueprint, the view and the menu, without a
// FactoryController ordering them.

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
    // R: a floor is built anew and waits for RUN again, with its rate.
    session.double_update_rate();
    session.restart();
    CHECK(session.simulation().ticks() == 0);
    CHECK(session.awaiting_start());
    CHECK(session.simulation().updates_per_second() == 400);
    session.halve_update_rate();
    CHECK(session.simulation().updates_per_second() == 200);
    // A message shown for a while expires; a reported error stays.
    session.show_for_a_while("REFUSED");
    REQUIRE(session.begin_frame(3.9));
    CHECK(session.message() == "REFUSED");
    REQUIRE(session.begin_frame(0.2));
    CHECK(session.message().empty());
    session.report_error("STAYS");
    REQUIRE(session.begin_frame(10));
    CHECK(session.message() == "STAYS");
    // An open panel pauses, and its close restores the run.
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
    view.move_camera(camera, 0, {}, 1);
    CHECK_MESSAGE(view.camera_locked(), "standing still keeps LOCKED");
    view.move_camera(camera, 0, {1, 0}, 1);
    CHECK_FALSE(view.camera_locked());
    CHECK(camera.position.x > 1000);

    // The AIDS layer decides whose aids and trails show: none outside debug mode.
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
    // The simulation follows the run's time at the frame's ticks.
    session.advance(0);
    CHECK(session.simulation().running());
    CHECK_FALSE(session.awaiting_start());
    row("UPS").increase();
    CHECK(session.simulation().updates_per_second() > 200);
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
