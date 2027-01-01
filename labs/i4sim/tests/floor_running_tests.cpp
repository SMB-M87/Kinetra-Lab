#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/control/floor_draft.h"
#include "i4sim/controller.h"
#include "i4sim/presentation/detail/compare_view.h"
#include "i4sim/presentation/detail/disruption_view.h"
#include "i4sim/presentation/detail/floor_desk.h"
#include "i4sim/presentation/detail/hud.h"
#include "i4sim/presentation/end_report.h"
#include "i4sim/presentation/floor_files.h"
#include "i4sim/presentation/session.h"
#include "i4sim/presentation/start_cards.h"
#include "i4sim/simulation/event_log_entry.h"
#include "i4sim/testing/failing_store.h"
#include "i4sim/testing/floor_screen.h"
#include "kinetra_lab/testing/explain_session.h"
#include "kinetra_lab/testing/scene_views.h"

#include <kinetra/runtime/error_view.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/simulation/log.h>
#include <kinetra/view/gestures.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

using namespace i4sim;
using i4sim::testing::desktop;
using i4sim::testing::FailingStore;
using i4sim::testing::phone;
using i4sim::testing::Screen;
using kinetra::Key;
using kinetra_lab::testing::count_shown;
using kinetra_lab::testing::rect_of;
using kinetra_lab::testing::shows;
using kinetra_lab::testing::unexplained;

namespace {
const std::filesystem::path catalog{KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR};
const std::filesystem::path plain = catalog / "1680x960+.json";
const std::filesystem::path scene = catalog / "showcase" / "junction-crossing.json";

struct Hand {
    Vec2 viewport;
    bool touch{};
};
constexpr Vec2 narrow{320, 568};
constexpr std::array hands{Hand{desktop, false}, Hand{desktop, true}, Hand{phone, false}, Hand{phone, true}};

std::shared_ptr<kinetra_lab::Store> memory_store() {
    return std::make_shared<kinetra_lab::MemoryStore>();
}

std::vector<FloorFile> kept_in(const std::shared_ptr<kinetra_lab::Store> &store) {
    return FloorFiles(store).list().floors;
}

void keep_floor(const std::shared_ptr<kinetra_lab::Store> &store) {
    FloorFiles files(store);
    auto file = files.fresh(starting_floor("ANY"));
    REQUIRE(files.save(file, *file.floor));
}

FloorFile keep_large_floor(const std::shared_ptr<kinetra_lab::Store> &store, int columns) {
    auto large = starting_floor("ANY");
    large.dimension = {float(columns) * 240, 100 * 240};
    FloorFiles files(store);
    auto file = files.fresh(large);
    REQUIRE(files.save(file, large));
    return file;
}

std::string bytes_of(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

void run_shipped(Screen &screen, const std::filesystem::path &shipped, bool running = true) {
    screen.session = create_session(42, catalog, shipped, running, 200, screen.memory);
    screen.frames(20);
}

void press_with_another(Screen &screen, Vec2 button, Vec2 other) {
    screen.input.touch_down(1, button);
    screen.frames(1);
    screen.input.touch_up(1);
    screen.input.touch_down(2, other);
    screen.frames(2);
}

void take_away(Screen &screen, std::string_view piece) {
    screen.click(piece);
    screen.click("i4sim.editor.delete");
}

void run_own(Screen &screen, std::size_t card = 0) {
    screen.open("i4sim.screen.own", card);
    screen.click("i4sim.floor.run");
    REQUIRE(screen.session->status().ends_with(" | RUNNING"));
    screen.frames(10);
}

void to_the_list(Screen &screen, std::string_view leave) {
    screen.input.tap(Key::control);
    screen.frames();
    screen.click(leave);
    REQUIRE(screen.session->status() == "Loadscreen");
}

void open_lit_card(Screen &screen) {
    screen.input.move_to({2, 2});
    screen.frames();
    screen.input.tap(Key::enter);
    screen.frames();
    REQUIRE(shows(*screen.session, "i4sim.floor.panel"));
}

bool placed(const Screen &screen, std::string_view station) {
    return count_shown(*screen.session, station) == 2;
}

bool stands(const FloorFile &file, Model model) {
    return std::ranges::count(file.floor->producers, model, &ProducerDefinition::model) == 1;
}

struct Phone {
    Vec2 window;
    bool gif{}, touch{};
};

std::vector<Phone> every_phone() {
    std::vector<Phone> all;
    for (const Vec2 window : {narrow, Vec2{360, 640}, Vec2{375, 667}, phone})
        for (const bool gif : {true, false})
            for (const bool touch : {false, true})
                all.push_back({window, gif, touch});
    return all;
}

std::unique_ptr<Screen> running_on(const Phone &hand) {
    auto screen = std::make_unique<Screen>(hand.window);
    screen->touch = hand.touch;
    if (!hand.gif)
        screen->memory->gif.reset();
    run_shipped(*screen, plain);
    REQUIRE(shows(*screen->session, "i4sim.settings.gif_button") == hand.gif);
    return screen;
}

Vec2 below_edit(const Screen &screen) {
    const auto edit = rect_of(*screen.session, "i4sim.hud.edit");
    REQUIRE(edit.has_value());
    return {edit->center().x, edit->center().y + kinetra::min_touch_target / 2 - 1};
}

void check_still_running(const Screen &screen) {
    CHECK(screen.session->status() == load_blueprint(plain).name + " | RUNNING");
    CHECK_FALSE(shows(*screen.session, report_screen_card));
}

void select_mover(Screen &screen) {
    const Vec2 mover = screen.session->explained().world_points().back();
    screen.press_at(kinetra_lab::testing::pixel_at(screen.camera, {}, mover));
    REQUIRE(shows(*screen.session, "i4sim.inspector.panel"));
    REQUIRE_FALSE(shows(*screen.session, recovery_panel_card));
}

void bring_to(Screen &screen, Vec2 place, Vec2 pixel) {
    screen.camera.position += place - screen.camera.screen_to_world(pixel);
    screen.frames(2);
}

void drag(Screen &screen, Vec2 from, Vec2 to) {
    screen.input.touch_down(1, from);
    screen.frames(2);
    screen.input.touch_move(1, to);
    screen.frames(2);
    screen.input.touch_up(1);
    screen.frames(2);
}

struct Watched {
    kinetra::Log log{kinetra::LogLevel::info};
    const kinetra::RingLogSink &ring = log.add_sink<kinetra::RingLogSink>(100000);
    kinetra_lab::Session &session;

    explicit Watched(kinetra_lab::Session &watched) : session(watched) {
        session.run_every_due_tick();
        session.attach_log(&log);
    }
    ~Watched() { session.attach_log(nullptr); }
    Watched(const Watched &) = delete;
    Watched &operator=(const Watched &) = delete;

    std::uint64_t tick() const { return log.time().tick; }
    const std::vector<Vec2> &places() const { return session.explained().world_points(); }
    std::vector<kinetra::LogRecord> events() const {
        std::vector<kinetra::LogRecord> found;
        for (auto record : ring.records())
            if (record.category == events_category) {
                record.time.frame = 0;
                found.push_back(std::move(record));
            }
        return found;
    }
};

struct PausedRun {
    FactoryController controller{42, true, 200};
    kinetra::Camera2D camera{.viewport = desktop};
    FloorDesk desk{memory_store()};
    std::optional<FloorEditor> editor;

    explicit PausedRun(const std::filesystem::path &path) { REQUIRE(controller.load(path)); }
    void frames(int count) {
        for (int frame = 0; frame < count; ++frame)
            controller.run_frame(1.0 / 60, {}, camera);
    }
    bool pause() {
        if (desk.open_copy(editor, controller.simulation().blueprint(), false))
            return false;
        auto run = controller.set_aside();
        REQUIRE(run != nullptr);
        editor->hold_run(std::move(run));
        return true;
    }
    bool go_on() { return controller.continue_with(desk.named(editor->draft().recorded())); }
};

void check_same_as_fresh(Screen &screen, const Blueprint &floor) {
    Watched again(*screen.session);
    screen.click("i4sim.editor.from_start");
    REQUIRE(screen.session->status() == floor.name + " | RUNNING");
    REQUIRE(again.tick() > 0);
    CHECK_MESSAGE(again.tick() < 40, "the run starts at tick 0");
    Screen fresh(screen.camera.viewport);
    fresh.session = create_floor_session({.run = floor}, 42, catalog, 200, fresh.memory);
    Watched first(*fresh.session);
    while (first.tick() < again.tick())
        fresh.frames(1);
    for (int look = 0; look < 40; ++look) {
        CAPTURE(look);
        REQUIRE(first.tick() == again.tick());
        REQUIRE(first.places().size() > floor.movers.size());
        REQUIRE(first.places() == again.places());
        fresh.frames(30);
        screen.frames(30);
    }
    CHECK(first.tick() > 3000);
    CHECK(first.events() == again.events());
}
}

TEST_CASE("EDIT in a run of the editor's floor goes back to it with its history and selection") {
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        const auto store = memory_store();
        Screen screen(hand.viewport, store);
        screen.touch = hand.touch;
        screen.open_editor();
        CHECK_FALSE(shows(*screen.session, "i4sim.editor.stopped"));
        screen.click("i4sim.editor.viper");
        screen.click("i4sim.editor.delete");
        screen.click("i4sim.editor.kuka");
        screen.click("i4sim.editor.run");
        REQUIRE(screen.session->status() == "MY FLOOR 1 | RUNNING");
        screen.frames(20);
        CHECK(unexplained(*screen.session) == 0);
        screen.click("i4sim.hud.edit");
        CHECK(screen.editing());
        CHECK(unexplained(*screen.session) == 0);
        CHECK(shows(*screen.session, "i4sim.editor.paused"));
        CHECK(shows(*screen.session, "i4sim.editor.turn"));
        screen.click("i4sim.editor.close");
        CHECK(shows(*screen.session, "i4sim.editor.problems"));
        screen.click("i4sim.editor.undo");
        CHECK_FALSE(shows(*screen.session, "i4sim.editor.problems"));
        CHECK(kept_in(store).size() == 1);
        check_same_as_fresh(screen, *kept_in(store).at(0).floor);
        screen.click("i4sim.hud.edit");
        CHECK(screen.editing());
    }
}

TEST_CASE("EDIT in a run of a floor of your own opens that floor and saves in it") {
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        const auto store = memory_store();
        keep_floor(store);
        const auto before = kept_in(store).at(0);
        Screen screen(hand.viewport, store);
        screen.touch = hand.touch;
        screen.open("i4sim.screen.own");
        screen.click("i4sim.floor.run");
        REQUIRE(screen.session->status() == "MY FLOOR 1 | RUNNING");
        screen.frames(20);
        screen.click("i4sim.hud.edit");
        REQUIRE(screen.editing());
        CHECK(kept_in(store).at(0).text == before.text);
        screen.click("i4sim.editor.mover");
        screen.click("i4sim.editor.delete");
        const auto kept = kept_in(store);
        REQUIRE(kept.size() == 1);
        CHECK(kept[0].entry == before.entry);
        CHECK(kept[0].floor->movers.size() + 1 == before.floor->movers.size());
        check_same_as_fresh(screen, *kept[0].floor);
        screen.input.tap(Key::control);
        screen.frames();
        screen.click("i4sim.editor.back");
        CHECK(screen.editing());
        CHECK(shows(*screen.session, "i4sim.editor.paused"));
        screen.leave_editor();
        CHECK(screen.session->status() == "Loadscreen");
        CHECK(kept_in(store).size() == 1);
    }
}

TEST_CASE("EDIT in a run of a shipped floor makes a copy at its first change and leaves the file alone") {
    for (const auto &shipped : {plain, scene})
        for (const Hand hand : hands) {
            CAPTURE(shipped.filename().string());
            CAPTURE(hand.viewport.x);
            CAPTURE(hand.touch);
            const auto file = bytes_of(shipped);
            const auto original = load_blueprint(shipped);
            const auto store = memory_store();
            Screen screen(hand.viewport, store);
            screen.touch = hand.touch;
            run_shipped(screen, shipped);
            screen.click("i4sim.hud.edit");
            REQUIRE(screen.editing());
            CHECK(unexplained(*screen.session) == 0);
            CHECK(store->entries().empty());
            screen.leave_editor();
            CHECK(screen.session->status() == "Loadscreen");
            CHECK(store->entries().empty());
            CHECK_FALSE(shows(*screen.session, "i4sim.screen.own"));

            run_shipped(screen, shipped);
            screen.click("i4sim.hud.edit");
            REQUIRE(screen.editing());
            screen.click("i4sim.editor.undo");
            CHECK(store->entries().empty());
            const auto columns = floor_size(original).columns;
            if (!shows(*screen.session, "i4sim.editor.columns"))
                screen.click("i4sim.editor.size");
            screen.click("i4sim.editor.columns", 1);
            const auto kept = kept_in(store);
            REQUIRE(kept.size() == 1);
            CHECK(kept[0].name == "MY FLOOR 1");
            CHECK(floor_size(*kept[0].floor).columns == columns + 1);
            CHECK(kept[0].floor->producers.size() == original.producers.size());
            CHECK(kept[0].floor->movers.size() == original.movers.size());
            CHECK(bytes_of(shipped) == file);
        }
}

TEST_CASE("RUN after EDIT of a shipped floor runs as a fresh start of its copy, without a change too") {
    auto copy = std::get<Edit>(open_floor(load_blueprint(plain))).floor;
    copy.name = "MY FLOOR 1";
    Screen screen(desktop);
    run_shipped(screen, plain);
    screen.frames(200);
    screen.click("i4sim.hud.edit");
    REQUIRE(screen.editing());
    check_same_as_fresh(screen, copy);
}

TEST_CASE("a copy of a running scene says that its scenario is left out") {
    for (const bool had_scenario : {true, false}) {
        FloorDesk desk(memory_store());
        std::optional<FloorEditor> editor;
        CHECK_FALSE(desk.open_copy(editor, load_blueprint(scene), had_scenario).has_value());
        REQUIRE(editor.has_value());
        CHECK(editor->draft().message() == (had_scenario ? "This copy leaves the scenario out" : ""));
        CHECK(editor->label().kept == FloorKept::untouched);
    }
}

TEST_CASE("EDIT before the first tick opens the floor and speaks of no stopped run") {
    Screen screen(desktop);
    run_shipped(screen, plain, false);
    REQUIRE(shows(*screen.session, "i4sim.hud.run"));
    screen.click("i4sim.hud.edit");
    CHECK(screen.editing());
    CHECK_FALSE(shows(*screen.session, "i4sim.editor.stopped"));
    screen.click("i4sim.editor.run");
    CHECK(screen.session->status() == "MY FLOOR 1 | RUNNING");
}

TEST_CASE("the keys work in the editor that EDIT opened, and lead back to the list") {
    for (const Vec2 viewport : {desktop, phone}) {
        CAPTURE(viewport.x);
        const auto store = memory_store();
        keep_floor(store);
        const auto movers = kept_in(store).at(0).floor->movers.size();
        Screen screen(viewport, store);
        screen.open("i4sim.screen.own");
        screen.click("i4sim.floor.run");
        screen.frames(10);
        screen.click("i4sim.hud.edit");
        REQUIRE(screen.editing());
        screen.click("i4sim.editor.mover");
        screen.input.tap(Key::del);
        screen.frames();
        CHECK(kept_in(store).at(0).floor->movers.size() + 1 == movers);
        screen.input.press(Key::control);
        screen.frames(2);
        screen.input.tap(Key::z);
        screen.frames(2);
        screen.input.release(Key::control);
        screen.frames(2);
        CHECK(kept_in(store).at(0).floor->movers.size() == movers);
        CHECK_FALSE(shows(*screen.session, "i4sim.settings.panel"));
        screen.leave_editor();
        CHECK(screen.session->status() == "Loadscreen");
    }
}

TEST_CASE("EDIT is there only where a single run stands in the window, and explain mode only reads it") {
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        Screen screen(hand.viewport);
        screen.touch = hand.touch;
        run_shipped(screen, plain);
        const Vec2 edit = edit_button_rect(kinetra::GifButton::shown).center();
        const auto still_running = [&] {
            CHECK_FALSE(shows(*screen.session, "i4sim.hud.edit"));
            screen.press_at(edit);
            CHECK(screen.session->status().starts_with("1680x960+"));
        };
        REQUIRE(shows(*screen.session, "i4sim.hud.edit"));

        screen.click("i4sim.hud.help");
        REQUIRE(screen.session->explaining());
        screen.press_at(edit);
        CHECK(screen.session->status().starts_with("1680x960+"));
        screen.click("i4sim.hud.help");
        REQUIRE_FALSE(screen.session->explaining());

        screen.input.tap(Key::control);
        screen.frames();
        REQUIRE(shows(*screen.session, "i4sim.settings.panel"));
        CHECK_FALSE(shows(*screen.session, "i4sim.hud.edit"));
        screen.input.tap(Key::control);
        screen.frames();

        screen.click("i4sim.compare.button");
        screen.input.tap(Key::enter);
        screen.frames();
        REQUIRE(shows(*screen.session, "i4sim.compare.view"));
        still_running();
        screen.click("i4sim.compare.button");
        REQUIRE(shows(*screen.session, "i4sim.hud.edit"));

        screen.input.tap(Key::p);
        screen.frames(60);
        REQUIRE(shows(*screen.session, "i4sim.report.screen"));
        CHECK_FALSE(shows(*screen.session, "i4sim.hud.edit"));
        screen.input.tap(Key::escape);
        screen.frames(3);
        screen.click("i4sim.compare.button");
        REQUIRE(shows(*screen.session, "i4sim.compare.chooser"));
        screen.click("i4sim.hud.edit");
        CHECK(screen.editing());
    }
}

TEST_CASE("every button of the top bar stands apart and inside the window") {
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        Screen screen(hand.viewport);
        run_shipped(screen, plain);
        kinetra_lab::testing::check_toolbar(*screen.session,
                                            {"i4sim.settings.settings_button", "i4sim.hud.help",
                                             "i4sim.settings.gif_button", "i4sim.settings.debug_button",
                                             "i4sim.report.button", "i4sim.compare.button", "i4sim.hud.edit"},
                                            hand.viewport.x);
    }
}

TEST_CASE("a change that could not be saved survives RUN, EDIT and leaving") {
    const auto store = std::make_shared<FailingStore>();
    Screen screen(desktop, store);
    run_shipped(screen, plain);
    screen.click("i4sim.hud.edit");
    store->fault = FailingStore::Fault::full;
    screen.click("i4sim.editor.columns", 1);
    screen.click("i4sim.editor.from_start");
    screen.frames(10);
    screen.click("i4sim.hud.edit");
    screen.leave_editor();
    CHECK(store->kept.empty());
    screen.open("i4sim.screen.own");
    screen.click("i4sim.floor.run");
    screen.frames(10);
    screen.click("i4sim.hud.edit");
    CHECK(screen.editing());
    screen.leave_editor();
    REQUIRE(shows(*screen.session, "i4sim.screen.own"));
    store->fault = FailingStore::Fault::none;
    screen.open("i4sim.screen.own");
    screen.click("i4sim.floor.edit");
    screen.leave_editor();
    const auto kept = kept_in(store);
    REQUIRE(kept.size() == 1);
    CHECK(floor_size(*kept[0].floor).columns == floor_size(load_blueprint(plain)).columns + 1);
}

TEST_CASE("a floor that changed in another window while it ran goes on as a new one") {
    const auto store = memory_store();
    keep_floor(store);
    Screen screen(desktop, store);
    screen.open("i4sim.screen.own");
    screen.click("i4sim.floor.run");
    screen.frames(10);
    FloorFiles elsewhere(store);
    auto theirs = elsewhere.list().floors.at(0);
    REQUIRE(elsewhere.save(theirs, std::get<Edit>(delete_piece(*theirs.floor, {PieceKind::mover, 0})).floor));
    screen.click("i4sim.hud.edit");
    screen.click("i4sim.editor.viper");
    screen.click("i4sim.editor.delete");
    CHECK(screen.session->status() == "Editing | MY FLOOR 2");
    CHECK(kept_in(store).size() == 2);
    CHECK(store->read(theirs.entry) == theirs.text);
}

TEST_CASE("a finger that lands on the run while another presses EDIT draws, presses and holds nothing") {
    for (const Vec2 viewport : {desktop, phone}) {
        CAPTURE(viewport.x);
        const auto store = memory_store();
        Screen screen(viewport, store);
        screen.touch = true;
        screen.open_editor();
        screen.click("i4sim.editor.viper");
        screen.click("i4sim.editor.run");
        screen.click("i4sim.hud.edit");
        REQUIRE(screen.editing());
        const Vec2 remove = rect_of(*screen.session, "i4sim.editor.delete")->center();
        const auto edit = [&](Vec2 other) {
            screen.click("i4sim.editor.from_start");
            REQUIRE(screen.session->status() == "MY FLOOR 1 | RUNNING");
            press_with_another(screen, rect_of(*screen.session, "i4sim.hud.edit")->center(), other);
            REQUIRE(screen.editing());
        };
        edit(remove);
        screen.input.touch_up(2);
        screen.frames();
        CHECK_MESSAGE(shows(*screen.session, "i4sim.editor.delete"), "the Viper is still selected");
        CHECK(store->entries().empty());

        screen.click("i4sim.editor.wall");
        const auto mover = rect_of(*screen.session, "i4sim.editor.mover").value();
        const Vec2 above = mover.center() - Vec2{0, mover.size.y}, beside = above + Vec2{mover.size.x, 0};
        edit(above);
        screen.input.touch_move(2, beside);
        screen.frames();
        screen.input.touch_up(2);
        screen.frames();
        screen.input.move_to(above);
        screen.frames();
        CHECK(store->entries().empty());

        screen.input.touch_down(1, above);
        screen.frames(1);
        screen.input.touch_move(1, beside);
        screen.frames(1);
        screen.input.touch_up(1);
        screen.frames();
        REQUIRE_MESSAGE(kept_in(store).size() == 1, "a new finger draws again");
        CHECK_FALSE(kept_in(store).at(0).floor->zones.empty());
    }
}

TEST_CASE("a finger that landed before RUN or BLUEPRINTS presses nothing on the next screen") {
    for (const Vec2 viewport : {desktop, phone}) {
        CAPTURE(viewport.x);
        const auto store = memory_store();
        keep_floor(store);
        Screen screen(viewport, store);
        screen.touch = true;
        const auto launcher = rect_of(*screen.session, "i4sim.screen.launcher");
        REQUIRE(launcher.has_value());
        screen.open("i4sim.screen.own");
        screen.click("i4sim.floor.edit");
        REQUIRE(screen.editing());
        press_with_another(screen, rect_of(*screen.session, "i4sim.editor.run")->center(),
                           edit_button_rect(kinetra::GifButton::shown).center());
        REQUIRE(screen.session->status() == "MY FLOOR 1 | RUNNING");
        screen.input.touch_up(2);
        screen.frames();
        CHECK(screen.session->status() == "MY FLOOR 1 | RUNNING");

        screen.click("i4sim.hud.edit");
        REQUIRE(screen.editing());
        screen.input.tap(Key::control);
        screen.frames();
        press_with_another(screen, rect_of(*screen.session, "i4sim.editor.leave")->center(),
                           launcher->center());
        REQUIRE(screen.session->status() == "Loadscreen");
        screen.input.touch_up(2);
        screen.frames();
        CHECK(screen.session->request() == kinetra::SessionRequest::none);
        screen.click("i4sim.screen.launcher");
        CHECK(screen.session->request() == kinetra::SessionRequest::menu);
    }
}

TEST_CASE("EDIT in a run of an unsaved floor opens that one, and the store keeps each floor once") {
    const auto store = std::make_shared<FailingStore>();
    store->fault = FailingStore::Fault::full;
    Screen screen(desktop, store);
    for (const std::string_view station : {"i4sim.editor.viper", "i4sim.editor.kuka"}) {
        screen.open("i4sim.screen.new_floor");
        take_away(screen, station);
        screen.leave_editor();
    }
    for (std::size_t card = 0; card < 2; ++card) {
        CAPTURE(card);
        run_own(screen, card);
        const auto name = screen.session->status().substr(0, std::string_view("MY FLOOR 1").size());
        screen.click("i4sim.hud.edit");
        REQUIRE(screen.session->status() == "Editing | " + name);
        CHECK(placed(screen, "i4sim.editor.viper") == (name == "MY FLOOR 2"));
        CHECK(placed(screen, "i4sim.editor.kuka") == (name == "MY FLOOR 1"));
        screen.leave_editor();
        CHECK(count_shown(*screen.session, "i4sim.screen.own") == 2);
        open_lit_card(screen);
        screen.click("i4sim.floor.run");
        CHECK(screen.session->status() == name + " | RUNNING");
        screen.click("i4sim.hud.edit");
        take_away(screen, "i4sim.editor.mover");
        screen.click("i4sim.editor.from_start");
        screen.frames(10);
        screen.click("i4sim.hud.edit");
        screen.leave_editor();
        CHECK(count_shown(*screen.session, "i4sim.screen.own") == 2);
    }
    CHECK(store->kept.empty());
    store->fault = FailingStore::Fault::none;
    run_own(screen);
    screen.click("i4sim.hud.edit");
    take_away(screen, "i4sim.editor.mover");
    CHECK(store->kept.size() == 1);
    screen.click("i4sim.editor.from_start");
    screen.frames(10);
    screen.click("i4sim.hud.edit");
    take_away(screen, "i4sim.editor.mover");
    CHECK(store->kept.size() == 1);
    screen.leave_editor();
    CHECK(count_shown(*screen.session, "i4sim.screen.own") == 2);
    auto kept = kept_in(store);
    REQUIRE(kept.size() == 2);
    std::ranges::sort(kept, {}, &FloorFile::name);
    CHECK(kept[0].name == "MY FLOOR 1");
    CHECK_FALSE(stands(kept[0], Model::viper));
    CHECK(stands(kept[0], Model::kuka));
    CHECK(kept[1].name == "MY FLOOR 2");
    CHECK(stands(kept[1], Model::viper));
    CHECK_FALSE(stands(kept[1], Model::kuka));
}

TEST_CASE("EDIT tells your unsaved floor from another window's version with the same name") {
    const auto store = std::make_shared<FailingStore>();
    keep_floor(store);
    Screen screen(desktop, store);
    run_own(screen);
    FloorFiles elsewhere(store);
    auto theirs = elsewhere.list().floors.at(0);
    REQUIRE(elsewhere.save(theirs, std::get<Edit>(delete_piece(*theirs.floor, {PieceKind::mover, 0})).floor));
    store->fault = FailingStore::Fault::full;
    screen.click("i4sim.hud.edit");
    take_away(screen, "i4sim.editor.viper");
    CHECK(screen.editing());
    screen.leave_editor();
    REQUIRE(count_shown(*screen.session, "i4sim.screen.own") == 2);
    for (std::size_t card = 0; card < 2; ++card) {
        CAPTURE(card);
        run_own(screen, card);
        REQUIRE(screen.session->status() == "MY FLOOR 1 | RUNNING");
        screen.click("i4sim.hud.edit");
        REQUIRE(screen.editing());
        CHECK(placed(screen, "i4sim.editor.viper") == (card == 1));
        screen.leave_editor();
        CHECK(count_shown(*screen.session, "i4sim.screen.own") == 2);
        open_lit_card(screen);
        CHECK(shows(*screen.session, "i4sim.floor.rename") == (card == 1));
        screen.click("i4sim.floor.close");
    }
    store->fault = FailingStore::Fault::none;
    run_own(screen, 0);
    screen.click("i4sim.hud.edit");
    take_away(screen, "i4sim.editor.kuka");
    CHECK(screen.session->status() == "Editing | MY FLOOR 2");
    CHECK(store->kept.size() == 2);
    CHECK(store->read(theirs.entry) == theirs.text);
}

TEST_CASE("EXIT's card in a run of your own floor says what is lost, and a shipped run keeps its own card") {
    const auto store = memory_store();
    keep_floor(store);
    Screen screen(desktop, store);
    const auto check_exit = [&](std::string_view card, std::string_view other) {
        screen.input.tap(Key::control);
        screen.frames();
        CHECK(shows(*screen.session, card));
        CHECK_FALSE(shows(*screen.session, other));
        screen.input.tap(Key::control);
        screen.frames();
    };
    run_own(screen);
    check_exit("i4sim.editor.exit", "i4sim.settings.exit");
    run_shipped(screen, plain);
    check_exit("i4sim.settings.exit", "i4sim.editor.exit");
}

TEST_CASE("a floor that another window deleted while it ran is kept again at your next change") {
    const auto store = memory_store();
    keep_floor(store);
    Screen screen(desktop, store);
    run_own(screen);
    FloorFiles elsewhere(store);
    REQUIRE_FALSE(elsewhere.remove(elsewhere.list().floors.at(0)).has_value());
    screen.click("i4sim.hud.edit");
    REQUIRE(screen.editing());
    CHECK(store->entries().empty());
    take_away(screen, "i4sim.editor.viper");
    CHECK(screen.editing());
    screen.click("i4sim.editor.from_start");
    screen.frames(10);
    screen.click("i4sim.hud.edit");
    take_away(screen, "i4sim.editor.kuka");
    const auto kept = kept_in(store);
    REQUIRE(kept.size() == 1);
    CHECK_FALSE(stands(kept[0], Model::viper));
    CHECK_FALSE(stands(kept[0], Model::kuka));
    screen.leave_editor();
    CHECK(count_shown(*screen.session, "i4sim.screen.own") == 1);
}

TEST_CASE("two windows that press EDIT in a run of one floor both keep their work") {
    const auto store = memory_store();
    keep_floor(store);
    Screen one(desktop, store), two(desktop, store);
    for (auto *screen : {&one, &two}) {
        run_own(*screen);
        screen->click("i4sim.hud.edit");
        REQUIRE(screen->editing());
    }
    take_away(one, "i4sim.editor.viper");
    take_away(two, "i4sim.editor.kuka");
    CHECK(one.session->status() == "Editing | MY FLOOR 1");
    CHECK(two.session->status() == "Editing | MY FLOOR 2");
    for (auto *screen : {&one, &two}) {
        screen->click("i4sim.editor.from_start");
        screen->frames(10);
        screen->click("i4sim.hud.edit");
        take_away(*screen, "i4sim.editor.mover");
        screen->leave_editor();
    }
    auto kept = kept_in(store);
    REQUIRE(kept.size() == 2);
    std::ranges::sort(kept, {}, &FloorFile::name);
    CHECK_FALSE(stands(kept[0], Model::viper));
    CHECK(stands(kept[0], Model::kuka));
    CHECK(stands(kept[1], Model::viper));
    CHECK_FALSE(stands(kept[1], Model::kuka));
    for (const auto &file : kept)
        CHECK(file.floor->movers.size() + 1 == starting_floor("ANY").movers.size());
}

TEST_CASE("i4sim closes after EDIT: a changed copy is tried once more, one you only looked at is not") {
    for (const bool changed : {false, true})
        for (const bool running : {false, true}) {
            CAPTURE(changed);
            CAPTURE(running);
            const auto store = std::make_shared<FailingStore>();
            store->fault = FailingStore::Fault::full;
            Screen screen(desktop, store);
            run_shipped(screen, plain);
            screen.click("i4sim.hud.edit");
            REQUIRE(screen.editing());
            if (changed)
                screen.click("i4sim.editor.columns", 1);
            if (running)
                screen.click("i4sim.editor.from_start");
            screen.input.tap(Key::control);
            screen.frames();
            CHECK(shows(*screen.session, "i4sim.editor.exit"));
            store->fault = FailingStore::Fault::none;
            screen.session.reset();
            CHECK(kept_in(store).size() == (changed ? 1 : 0));
        }
}

TEST_CASE("a run whose floor is too large to edit goes on, and says why for a while") {
    const auto path = std::filesystem::temp_directory_path() / "kinetra-i4sim-too-large-to-edit.json";
    auto large = starting_floor("LARGE");
    large.dimension = {101 * 240, 100 * 240};
    std::ofstream(path) << format_blueprint(large);
    Screen screen(desktop);
    run_shipped(screen, path);
    REQUIRE(screen.session->status() == "LARGE | RUNNING");
    screen.click("i4sim.hud.edit");
    CHECK(screen.session->status() == "LARGE | RUNNING");
    CHECK(shows(*screen.session, "i4sim.hud.message"));
    screen.frames(60 * 10);
    CHECK_FALSE(shows(*screen.session, "i4sim.hud.message"));
    screen.input.tap(Key::control);
    screen.frames();
    screen.click("i4sim.settings.blueprints");
    CHECK(screen.session->status() == "Loadscreen");
    std::filesystem::remove(path);
}

TEST_CASE("EDIT in a run of a shipped floor leaves the floor of your own that ran before it alone") {
    const auto store = memory_store();
    keep_floor(store);
    const auto mine = kept_in(store).at(0);
    Screen screen(desktop, store);
    run_own(screen);
    to_the_list(screen, "i4sim.settings.blueprints");
    screen.open("i4sim.screen.scene");
    screen.click("i4sim.floor.run");
    REQUIRE(screen.session->status().ends_with(" | RUNNING"));
    REQUIRE_FALSE(screen.session->status().starts_with(mine.name));
    screen.frames(10);
    screen.click("i4sim.hud.edit");
    CHECK(screen.session->status() == "Editing | MY FLOOR 2");
    screen.click("i4sim.editor.columns", 1);
    const auto kept = kept_in(store);
    REQUIRE(kept.size() == 2);
    CHECK(store->read(mine.entry) == mine.text);
}

TEST_CASE("each run of a shipped floor gives EDIT a copy of the shipped floor, not of your last copy") {
    const auto store = memory_store();
    Screen screen(desktop, store);
    const auto shipped = catalog_cards(catalog).at(0);
    REQUIRE(shipped.showcase);
    const int columns = floor_size(load_blueprint(shipped.path)).columns;
    for (const auto *name : {"MY FLOOR 1", "MY FLOOR 2"}) {
        CAPTURE(name);
        screen.open("i4sim.screen.scene");
        screen.click("i4sim.floor.run");
        screen.frames(10);
        screen.click("i4sim.hud.edit");
        REQUIRE(screen.session->status() == "Editing | " + std::string(name));
        screen.click("i4sim.editor.columns", 1);
        screen.leave_editor();
    }
    const auto kept = kept_in(store);
    REQUIRE(kept.size() == 2);
    for (const auto &file : kept)
        CHECK(floor_size(*file.floor).columns == columns + 1);
}

TEST_CASE(
    "EDIT in a run and EDIT A COPY open the same copy of every shipped floor, also after a disruption") {
    std::size_t opened = 0;
    for (const auto &entry : std::filesystem::recursive_directory_iterator(catalog)) {
        if (entry.path().extension() != ".json")
            continue;
        CAPTURE(entry.path().string());
        FactoryController controller(42, true, 200);
        REQUIRE(controller.load(entry.path()));
        controller.disrupt({DisruptionKind::mover_failure, 0, true});
        kinetra::Camera2D camera;
        camera.viewport = desktop;
        for (int frame = 0; frame < 20; ++frame)
            controller.run_frame(1.0 / 60, {}, camera);
        REQUIRE(controller.simulation().ticks() > 0);

        FloorDesk listed(memory_store()), running(memory_store());
        std::optional<FloorEditor> from_list, from_run;
        const auto refused = listed.open_copy(from_list, entry.path());
        CHECK(running.open_copy(from_run, controller.simulation().blueprint(),
                                controller.blueprint().plays_scenario()) == refused);
        REQUIRE(from_run.has_value() == from_list.has_value());
        if (!from_run)
            continue;
        ++opened;
        CHECK(from_run->draft().recorded() == from_list->draft().recorded());
        CHECK(from_run->draft().message() == from_list->draft().message());
        CHECK(from_run->label().name == from_list->label().name);
    }
    CHECK(opened > 10);
}

TEST_CASE("RUN after EDIT forgets the disruptions, the rules and the pause of the stopped run") {
    const auto store = memory_store();
    keep_floor(store);
    const auto floor = *kept_in(store).at(0).floor;
    Screen screen(desktop, store);
    run_own(screen);
    const std::string_view closed = "i4sim.object.closed_aisle";
    for (float y = 120; y < floor.dimension.y; y += 240)
        for (float x = 120; x < floor.dimension.x && !shows(*screen.session, closed); x += 240) {
            screen.press_at(kinetra_lab::testing::pixel_at(screen.camera, {}, kinetra::flip_y({x, y})));
            screen.input.tap(Key::b);
            screen.frames();
        }
    REQUIRE(shows(*screen.session, closed));
    if (!shows(*screen.session, "i4sim.menu.panel"))
        screen.click("i4sim.settings.debug_button");
    const std::string_view parking = "i4sim.hud.park_wait";
    REQUIRE_FALSE(shows(*screen.session, parking));
    screen.click("i4sim.menu.motion");
    screen.click("i4sim.menu.traffic");
    screen.click("i4sim.menu.parking_traffic");
    REQUIRE(shows(*screen.session, parking));
    screen.input.tap(Key::space);
    screen.frames();
    REQUIRE(screen.session->status() == "MY FLOOR 1 | PAUSED");
    screen.click("i4sim.hud.edit");
    REQUIRE(screen.editing());
    check_same_as_fresh(screen, floor);
    CHECK_FALSE(shows(*screen.session, closed));
    CHECK_FALSE(shows(*screen.session, parking));
}

TEST_CASE("the line about the paused run goes with its editor and with a run that was still at its start") {
    Screen screen(desktop);
    screen.open_editor();
    const auto run_and_edit = [&](std::string_view run, bool restarted) {
        screen.click(run);
        screen.frames(20);
        if (restarted) {
            screen.input.tap(Key::r);
            screen.frames();
            REQUIRE_MESSAGE(shows(*screen.session, "i4sim.hud.run"), "R waits at tick 0");
        }
        screen.click("i4sim.hud.edit");
        REQUIRE(screen.editing());
        CHECK_FALSE(shows(*screen.session, "i4sim.editor.stopped"));
        CHECK(shows(*screen.session, "i4sim.editor.paused") == !restarted);
        CHECK(shows(*screen.session, "i4sim.editor.continue") == !restarted);
        CHECK(shows(*screen.session, "i4sim.editor.from_start") == !restarted);
        CHECK(shows(*screen.session, "i4sim.editor.run") == restarted);
    };
    run_and_edit("i4sim.editor.run", false);
    run_and_edit("i4sim.editor.from_start", true);
    run_and_edit("i4sim.editor.run", false);
    run_and_edit("i4sim.editor.continue", true);
    run_and_edit("i4sim.editor.run", false);
    screen.leave_editor();
    screen.open_editor();
    CHECK_FALSE(shows(*screen.session, "i4sim.editor.paused"));
    CHECK(shows(*screen.session, "i4sim.editor.run"));
}

TEST_CASE("a mouse button that is still down from EDIT takes nothing along in the editor") {
    for (const Vec2 viewport : {desktop, phone}) {
        CAPTURE(viewport.x);
        const auto store = memory_store();
        keep_floor(store);
        const auto before = kept_in(store).at(0);
        Screen screen(viewport, store);
        run_own(screen);
        screen.input.move_to(rect_of(*screen.session, "i4sim.hud.edit")->center());
        screen.input.press_button(kinetra::MouseButton::left);
        screen.frames();
        REQUIRE(screen.editing());
        const auto station = rect_of(*screen.session, "i4sim.editor.viper");
        REQUIRE(station.has_value());
        for (const Vec2 step : {Vec2{0, 0}, Vec2{0, -station->size.y}}) {
            screen.input.move_to(station->center() + step);
            screen.frames();
        }
        screen.input.release_button(kinetra::MouseButton::left);
        screen.frames();
        CHECK(kept_in(store).at(0).text == before.text);
        CHECK_FALSE(shows(*screen.session, "i4sim.editor.delete"));
    }
}

TEST_CASE("a floor of your own that is too large to edit keeps running, and its file stays as it is") {
    const auto store = memory_store();
    auto large = starting_floor("ANY");
    large.dimension = {101 * 240, 100 * 240};
    FloorFiles files(store);
    auto file = files.fresh(large);
    REQUIRE(files.save(file, large));
    Screen screen(desktop, store);
    run_own(screen);
    screen.click("i4sim.hud.edit");
    CHECK(screen.session->status() == "MY FLOOR 1 | RUNNING");
    CHECK(shows(*screen.session, "i4sim.hud.message"));
    CHECK(store->read(file.entry) == file.text);
}

TEST_CASE("a floor that another window renamed while it ran keeps that name, and yours goes on beside it") {
    const auto store = memory_store();
    keep_floor(store);
    Screen screen(desktop, store);
    run_own(screen);
    FloorFiles elsewhere(store);
    auto theirs = elsewhere.list().floors.at(0);
    REQUIRE_FALSE(elsewhere.rename(theirs, "THEIR NAME").has_value());
    screen.click("i4sim.hud.edit");
    REQUIRE(screen.session->status().starts_with("Editing | "));
    CHECK(kept_in(store).size() == 1);
    screen.click("i4sim.editor.columns", 1);
    const auto kept = kept_in(store);
    REQUIRE(kept.size() == 2);
    CHECK(kept[0].name != kept[1].name);
    CHECK(store->read(theirs.entry) == theirs.text);
}

TEST_CASE("EDIT stands beside COMPARE and works where the window has no GIF button") {
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        Screen screen(hand.viewport);
        screen.touch = hand.touch;
        screen.memory->gif.reset();
        run_shipped(screen, plain);
        REQUIRE_FALSE(shows(*screen.session, "i4sim.settings.gif_button"));
        kinetra_lab::testing::check_place(*screen.session, "i4sim.hud.edit",
                                          edit_button_rect(kinetra::GifButton::hidden));
        screen.click("i4sim.hud.edit");
        CHECK(screen.editing());
    }
}

TEST_CASE("REPORT, COMPARE and EDIT stand whole and apart in the toolbar of every window from 320 wide") {
    using Overlay = kinetra::SettingsOverlay;
    for (const auto gif : {kinetra::GifButton::shown, kinetra::GifButton::hidden})
        for (float width = 320; width <= 420; ++width) {
            CAPTURE(int(gif));
            CAPTURE(width);
            const auto toolbar = run_toolbar(gif, width);
            CHECK(toolbar.report.left() >= Overlay::debug_cell(gif).right());
            CHECK(toolbar.compare.left() > toolbar.report.right());
            CHECK(toolbar.edit.left() > toolbar.compare.right());
            CHECK(toolbar.edit.right() <= width);
            CHECK(toolbar.edit.size.x >= kinetra::min_touch_target);
            CHECK(toolbar.edit.bottom() <= Overlay::toolbar_height);
            CHECK(toolbar.report == report_button_rect(gif, width));
            CHECK(toolbar.compare == compare_button_rect(gif, width));
            CHECK(toolbar.edit == edit_button_rect(gif, width));
        }
    CHECK(run_toolbar(kinetra::GifButton::shown, phone.x).edit ==
          run_toolbar(kinetra::GifButton::shown, desktop.x).edit);
}

TEST_CASE("EDIT works in a window 320 wide, with and without the GIF button") {
    for (const bool gif : {true, false})
        for (const bool touch : {false, true}) {
            CAPTURE(gif);
            CAPTURE(touch);
            Screen screen(narrow);
            screen.touch = touch;
            if (!gif)
                screen.memory->gif.reset();
            run_shipped(screen, plain);
            REQUIRE(shows(*screen.session, "i4sim.settings.gif_button") == gif);
            CHECK(unexplained(*screen.session) == 0);
            const auto edit = rect_of(*screen.session, "i4sim.hud.edit");
            REQUIRE(edit.has_value());
            CHECK(edit->left() >= 0);
            CHECK(edit->right() <= narrow.x);
            screen.press_at({edit->right() - 1, edit->center().y});
            CHECK(screen.editing());
        }
}

TEST_CASE("at 320 wide REPORT and COMPARE answer where they are drawn") {
    for (const bool touch : {false, true}) {
        CAPTURE(touch);
        Screen screen(narrow);
        screen.touch = touch;
        run_shipped(screen, plain);
        const auto compare = rect_of(*screen.session, "i4sim.compare.button");
        REQUIRE(compare.has_value());
        screen.press_at({compare->right() - 1, compare->center().y});
        CHECK(shows(*screen.session, "i4sim.compare.chooser"));
        screen.press_at({compare->left() + 1, compare->center().y});
        CHECK_FALSE(shows(*screen.session, "i4sim.compare.chooser"));
        const auto report = rect_of(*screen.session, report_button_card);
        REQUIRE(report.has_value());
        screen.press_at({report->right() - 1, report->center().y});
        CHECK(shows(*screen.session, report_screen_card));
    }
}

TEST_CASE("a finger just below EDIT presses it, a mouse there does not") {
    for (const Vec2 window : {narrow, phone, desktop})
        for (const bool touch : {false, true}) {
            CAPTURE(window.x);
            CAPTURE(touch);
            Screen screen(window);
            screen.touch = touch;
            run_shipped(screen, plain);
            const auto edit = rect_of(*screen.session, "i4sim.hud.edit");
            REQUIRE(edit.has_value());
            screen.press_at({edit->center().x, edit->center().y + kinetra::min_touch_target / 2 - 1});
            CHECK(screen.editing() == touch);
        }
}

TEST_CASE("a finger below EDIT on the open chooser of COMPARE stops no run") {
    Screen screen(narrow);
    screen.touch = true;
    run_shipped(screen, plain);
    screen.click("i4sim.compare.button");
    const auto panel = rect_of(*screen.session, "i4sim.compare.chooser");
    const auto edit = rect_of(*screen.session, "i4sim.hud.edit");
    REQUIRE(panel.has_value());
    REQUIRE(edit.has_value());
    const Vec2 below{edit->center().x, edit->center().y + kinetra::min_touch_target / 2 - 1};
    REQUIRE(panel->contains(below));
    screen.press_at(below);
    CHECK(shows(*screen.session, "i4sim.compare.chooser"));
    CHECK(screen.session->status().find(" | RUNNING") != std::string::npos);
    screen.press_at(edit->center());
    CHECK(screen.editing());
}

TEST_CASE("a finger below EDIT on the panel of a mover stops no run") {
    for (const Vec2 window : {narrow, phone}) {
        CAPTURE(window.x);
        Screen screen(window);
        screen.touch = true;
        run_shipped(screen, plain);
        const auto places = screen.session->explained().world_points();
        for (const Vec2 at : places)
            if (!shows(*screen.session, "i4sim.inspector.panel"))
                screen.press_at(kinetra_lab::testing::pixel_at(screen.camera, {}, at));
        const auto panel = rect_of(*screen.session, "i4sim.inspector.panel");
        const auto edit = rect_of(*screen.session, "i4sim.hud.edit");
        REQUIRE(panel.has_value());
        REQUIRE(edit.has_value());
        const Vec2 below{edit->center().x, edit->center().y + kinetra::min_touch_target / 2 - 1};
        REQUIRE(panel->contains(below));
        screen.press_at(below);
        CHECK(screen.session->status().find(" | RUNNING") != std::string::npos);
        screen.press_at(edit->center());
        CHECK(screen.editing());
    }
}

TEST_CASE("a floor of your own that is too large to edit says so on the start screen and stays as it is") {
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        const auto store = memory_store();
        const auto file = keep_large_floor(store, 101);
        Screen screen(hand.viewport, store);
        screen.touch = hand.touch;
        screen.open("i4sim.screen.own");
        screen.click("i4sim.floor.edit");
        CHECK(screen.session->status() == "Loadscreen | " + refusal_message(EditRefusal::floor_size));
        CHECK(store->read(file.entry) == file.text);
        CHECK(kept_in(store).size() == 1);
        const auto close =
            kinetra::error_panel::close_bounds(refusal_message(EditRefusal::floor_size), hand.viewport);
        screen.press_at((close.min + close.max) / 2);
        CHECK(screen.session->status() == "Loadscreen");
        CHECK(shows(*screen.session, "i4sim.screen.own"));
    }
}

TEST_CASE("the desk opens a floor of your own up to the most cells and leaves the open one at a refusal") {
    const auto store = memory_store();
    const auto largest = keep_large_floor(store, 100);
    const auto larger = keep_large_floor(store, 101);
    FloorDesk desk(store);
    std::optional<FloorEditor> editor;
    CHECK(desk.open_own(editor, larger) == refusal_message(EditRefusal::floor_size));
    CHECK_FALSE(editor.has_value());
    CHECK_FALSE(desk.open_own(editor, largest).has_value());
    REQUIRE(editor.has_value());
    CHECK(desk.open_own(editor, larger) == refusal_message(EditRefusal::floor_size));
    CHECK(editor->label().name == largest.name);
    CHECK(desk.file().entry == largest.entry);
    CHECK(store->read(larger.entry) == larger.text);
}

TEST_CASE(
    "under the toolbar of a phone LOCKED and X of a mover's panel do their own work, and the run goes on") {
    for (const Phone &hand : every_phone()) {
        CAPTURE(hand.window.x);
        CAPTURE(hand.gif);
        CAPTURE(hand.touch);
        const auto shown = running_on(hand);
        Screen &screen = *shown;
        select_mover(screen);
        const auto panel = rect_of(*screen.session, "i4sim.inspector.panel");
        const auto edit = rect_of(*screen.session, "i4sim.hud.edit");
        REQUIRE(edit.has_value());
        CHECK_FALSE(kinetra_lab::testing::overlap(*panel, *edit));
        CHECK(panel->bottom() <= hand.window.y);
        const Vec2 before = screen.camera.position;
        screen.click("i4sim.inspector.lock");
        check_still_running(screen);
        CHECK(shows(*screen.session, "i4sim.inspector.panel"));
        CHECK_MESSAGE(screen.camera.position != before, "LOCKED puts the camera on the mover");
        screen.click("i4sim.inspector.lock");
        const Vec2 let_go = screen.camera.position;
        screen.frames(60);
        CHECK_MESSAGE(screen.camera.position == let_go, "LOCKED again lets the mover go");
        screen.click("i4sim.inspector.close");
        check_still_running(screen);
        CHECK_FALSE(shows(*screen.session, "i4sim.inspector.panel"));
    }
}

TEST_CASE("a chip that lies under the panel of a mover takes no press from LOCKED, and X closes the panel") {
    for (const Phone &hand : every_phone()) {
        CAPTURE(hand.window.x);
        CAPTURE(hand.gif);
        CAPTURE(hand.touch);
        const auto shown = running_on(hand);
        Screen &screen = *shown;
        const Vec2 mover = screen.session->explained().world_points().back();
        select_mover(screen);
        const auto over = [&](std::string_view button) {
            const auto place = rect_of(*screen.session, button);
            REQUIRE(place.has_value());
            for (float top = 0; top <= 120; top += 20)
                for (float left = -100; left <= 100; left += 10) {
                    bring_to(screen, mover, {place->center().x + left, top});
                    const auto chip = rect_of(*screen.session, disruption_chip_card);
                    if (chip.has_value() && chip->contains(place->center()))
                        return true;
                }
            return false;
        };
        REQUIRE(over("i4sim.inspector.lock"));
        const Vec2 before = screen.camera.position;
        screen.click("i4sim.inspector.lock");
        check_still_running(screen);
        CHECK_FALSE(shows(*screen.session, recovery_panel_card));
        CHECK_MESSAGE(screen.camera.position != before, "LOCKED puts the camera on the mover");
        screen.click("i4sim.inspector.lock");
        REQUIRE(over("i4sim.inspector.close"));
        screen.click("i4sim.inspector.close");
        check_still_running(screen);
        CHECK_FALSE(shows(*screen.session, recovery_panel_card));
        CHECK_FALSE(shows(*screen.session, "i4sim.inspector.panel"));
    }
}

TEST_CASE("a station's chip that lies under the debug menu takes no press from its rows") {
    for (const Phone &hand : every_phone()) {
        CAPTURE(hand.window.x);
        CAPTURE(hand.gif);
        CAPTURE(hand.touch);
        const auto shown = running_on(hand);
        Screen &screen = *shown;
        const Vec2 station = kinetra::flip_y(load_blueprint(plain).producers.at(0).position);
        bring_to(screen, station, hand.window / 2);
        screen.press_at(hand.window / 2);
        REQUIRE(shows(*screen.session, disruption_chip_card));
        screen.click("i4sim.settings.debug_button");
        const Vec2 row = kinetra_lab::debug_row_point(hand.window, screen.session->debug_rows(), "RUNNING");
        bool covered = false;
        for (float down = 0; down <= 100 && !covered; down += 10)
            for (float left = -100; left <= 100 && !covered; left += 10) {
                bring_to(screen, station, row + Vec2{left, down});
                const auto chip = rect_of(*screen.session, disruption_chip_card);
                covered = chip.has_value() && chip->contains(row);
            }
        REQUIRE(covered);
        screen.press_at(row);
        CHECK(screen.session->status().ends_with(" | PAUSED"));
        CHECK_FALSE(shows(*screen.session, recovery_panel_card));
    }
}

TEST_CASE("above the panel of a mover REPORT, COMPARE and EDIT of a phone do their own work") {
    for (const Phone &hand : every_phone())
        for (const std::string_view button : {report_button_card, std::string_view("i4sim.compare.button"),
                                              std::string_view("i4sim.hud.edit")}) {
            CAPTURE(hand.window.x);
            CAPTURE(hand.gif);
            CAPTURE(hand.touch);
            CAPTURE(button);
            const auto shown = running_on(hand);
            Screen &screen = *shown;
            select_mover(screen);
            screen.click(button);
            CHECK(shows(*screen.session, report_screen_card) == (button == report_button_card));
            CHECK(shows(*screen.session, "i4sim.compare.chooser") == (button == "i4sim.compare.button"));
            CHECK(screen.editing() == (button == "i4sim.hud.edit"));
        }
}

TEST_CASE("under the toolbar of a phone every row of COMPARE's chooser is chosen, and START compares") {
    for (const Phone &hand : every_phone())
        for (std::size_t i = 0; i < compare_choices.size(); ++i) {
            CAPTURE(hand.window.x);
            CAPTURE(hand.gif);
            CAPTURE(hand.touch);
            CAPTURE(i);
            const auto shown = running_on(hand);
            Screen &screen = *shown;
            screen.click("i4sim.compare.button");
            const auto gif = hand.gif ? kinetra::GifButton::shown : kinetra::GifButton::hidden;
            const auto chooser = chooser_layout(hand.window, gif);
            kinetra_lab::testing::check_place(*screen.session, "i4sim.compare.chooser", chooser.panel);
            screen.press_at(chooser.rows.at(i).center());
            CHECK(screen.session->status().ends_with(" | RUNNING | CHOOSING"));
            screen.press_at(chooser.start.center());
            CHECK(screen.session->status().find(
                      " | COMPARE " + std::string(compare_name(compare_choices[i]))) != std::string::npos);
        }
}

TEST_CASE("under the toolbar of a phone the rows of the debug menu do their own work, and the run goes on") {
    int reaches_edit = 0;
    for (const Phone &hand : every_phone()) {
        CAPTURE(hand.window.x);
        CAPTURE(hand.gif);
        CAPTURE(hand.touch);
        const auto shown = running_on(hand);
        Screen &screen = *shown;
        screen.click("i4sim.settings.debug_button");
        const auto menu = rect_of(*screen.session, "i4sim.menu.panel");
        const auto edit = rect_of(*screen.session, "i4sim.hud.edit");
        REQUIRE(menu.has_value());
        REQUIRE(edit.has_value());
        CHECK(menu->top() >= kinetra::SettingsOverlay::toolbar_height);
        if (menu->right() > edit->left() + 1) {
            ++reaches_edit;
            const Vec2 below{(edit->left() + menu->right()) / 2, menu->top() + 1};
            REQUIRE(below.y < edit->center().y + kinetra::min_touch_target / 2);
            screen.press_at(below);
            check_still_running(screen);
        }
        const auto press_row = [&](std::string_view label) {
            screen.press_at(kinetra_lab::debug_row_point(hand.window, screen.session->debug_rows(), label));
        };
        press_row("RUNNING");
        CHECK(screen.session->status().ends_with(" | PAUSED"));
        press_row("RUNNING");
        for (const std::string_view heading : {"SIMULATION", "LAYERS", "MOTION", "TRAFFIC", "SYSTEMS"}) {
            CAPTURE(heading);
            const auto rows = screen.session->debug_rows().size();
            press_row(heading);
            check_still_running(screen);
            CHECK_MESSAGE(screen.session->debug_rows().size() != rows, "the heading folds or unfolds");
        }
        CHECK(shows(*screen.session, "i4sim.menu.panel"));
    }
    CHECK(reaches_edit > 0);
}

TEST_CASE("a station's chip that lies below EDIT stops the station, not the run") {
    for (const Phone &hand : every_phone())
        for (const bool on_the_edge : {false, true}) {
            CAPTURE(hand.window.x);
            CAPTURE(hand.gif);
            CAPTURE(hand.touch);
            CAPTURE(on_the_edge);
            const auto shown = running_on(hand);
            Screen &screen = *shown;
            const auto edit = rect_of(*screen.session, "i4sim.hud.edit");
            REQUIRE(edit.has_value());
            const Vec2 station = kinetra::flip_y(load_blueprint(plain).producers.at(0).position);
            bring_to(screen, station, {hand.window.x / 2, hand.window.y / 2});
            screen.press_at(hand.window / 2);
            REQUIRE(shows(*screen.session, disruption_chip_card));
            std::optional<Vec2> below;
            for (float left = -60; left < 200 && !below; left += 4) {
                bring_to(screen, station, {edit->center().x - left, 40});
                const auto chip = rect_of(*screen.session, disruption_chip_card);
                REQUIRE(chip.has_value());
                const float from = std::max(chip->left(), edit->left());
                const float to = std::min(chip->right(), edit->right());
                const Vec2 at{(from + to) / 2, below_edit(screen).y};
                if (to - from > 4 && chip->contains(at))
                    below = at;
            }
            REQUIRE(below.has_value());
            const auto chip = rect_of(*screen.session, disruption_chip_card);
            CHECK(chip->top() >= kinetra::SettingsOverlay::toolbar_height);
            REQUIRE_FALSE(shows(*screen.session, recovery_panel_card));
            screen.press_at(on_the_edge ? *below : chip->center());
            check_still_running(screen);
            CHECK(shows(*screen.session, recovery_panel_card));
        }
}

TEST_CASE("while two runs are compared a finger just below EDIT's place reaches the compared floor") {
    for (const Phone &hand : every_phone()) {
        if (!hand.touch)
            continue;
        CAPTURE(hand.window.x);
        CAPTURE(hand.gif);
        const auto shown = running_on(hand);
        Screen &screen = *shown;
        const Vec2 below = below_edit(screen);
        screen.click("i4sim.compare.button");
        screen.input.tap(Key::enter);
        screen.frames();
        REQUIRE(screen.session->status().find(" | COMPARE ") != std::string::npos);
        const auto side = kinetra_lab::side_by_side(compare_area(hand.window)).a;
        REQUIRE(side.contains(below));
        drag(screen, side.center(), below);
        REQUIRE_FALSE(shows(*screen.session, disruption_chip_card));
        screen.press_at(below);
        CHECK(shows(*screen.session, disruption_chip_card));
        CHECK(screen.session->status().find(" | COMPARE ") != std::string::npos);
    }
}

TEST_CASE("with the settings open a finger just below EDIT's place reaches the settings") {
    constexpr Vec2 low{480, 240};
    constexpr float density = 4;
    const auto shown = running_on({low, false, true});
    Screen &screen = *shown;
    const auto tap = [&](Vec2 at) {
        screen.input.touch_tap(1, at);
        for (int frame = 0; frame < 10; ++frame) {
            auto now = screen.input.next_frame();
            now.density = density;
            screen.session->advance(1.0 / 60, now, screen.camera);
        }
    };
    REQUIRE(shows(*screen.session, "i4sim.settings.debug_button"));
    tap(rect_of(*screen.session, "i4sim.settings.settings_button")->center());
    REQUIRE(shows(*screen.session, "i4sim.settings.panel"));
    std::optional<Vec2> on_row;
    for (const auto &entry : screen.session->explained().entries())
        if (!entry.world && entry.card == "i4sim.settings.debug_mode") {
            const Vec2 at{entry.rect.right() - 6, entry.rect.center().y};
            if (on_edit_button(at, density * kinetra::min_touch_target, kinetra::GifButton::hidden, low.x))
                on_row = at;
        }
    REQUIRE(on_row.has_value());
    tap(*on_row);
    screen.input.tap(Key::control);
    screen.frames();
    REQUIRE_FALSE(shows(*screen.session, "i4sim.settings.panel"));
    CHECK_FALSE(shows(*screen.session, "i4sim.settings.debug_button"));
}

TEST_CASE(
    "the panel of a mover fits every window from 320 by 240, below the toolbar where it lies under it") {
    using Overlay = kinetra::SettingsOverlay;
    const kinetra::InspectorSnapshot snapshot{
        "MOVER 0", {{"MOTION", std::vector<kinetra::InspectorRow>(40, {"SPEED", "0 MM/S"})}}, false};
    const kinetra::InspectorView view;
    for (const auto gif : {kinetra::GifButton::shown, kinetra::GifButton::hidden})
        for (const bool menu_open : {false, true})
            for (const bool frame_times : {false, true})
                for (float width = 320; width <= 1280; width += 15)
                    for (float height = 240; height <= 900; height += 20) {
                        CAPTURE(int(gif));
                        CAPTURE(menu_open);
                        CAPTURE(frame_times);
                        CAPTURE(width);
                        CAPTURE(height);
                        const Vec2 window{width, height};
                        kinetra::DebugMenu menu;
                        menu.visible = menu_open;
                        menu.screen_origin = Overlay::debug_menu_origin;
                        const auto plain_area =
                            kinetra::inspector_area(menu, window, frame_times, kinetra_lab::statistics_space);
                        const auto at_the_top = view.bounds(snapshot, plain_area);
                        const auto layout =
                            layout_below_toolbar(menu, window, view, &snapshot, frame_times, gif);
                        REQUIRE(layout.inspector.has_value() == (at_the_top.min.x < at_the_top.max.x));
                        if (!layout.inspector)
                            continue;
                        const auto box = view.bounds(snapshot, *layout.inspector);
                        REQUIRE(box.min.x < box.max.x);
                        REQUIRE(box.min.x >= 0);
                        REQUIRE(box.max.x <= width);
                        REQUIRE(box.max.y <= height - kinetra_lab::statistics_space);
                        if (box.min.x < run_toolbar(gif, width).edit.right())
                            REQUIRE(box.min.y >= Overlay::toolbar_height);
                        else
                            REQUIRE((box.min == at_the_top.min && box.max == at_the_top.max));
                    }
}

TEST_CASE("a shipped floor that pauses for EDIT and goes on is the run that never paused, at every tick") {
    for (const std::string_view name : {"1680x960+.json", "1680x960-.json"}) {
        CAPTURE(name);
        PausedRun run(catalog / name);
        run.frames(30);
        REQUIRE(run.pause());
        PausedRun straight(catalog / name);
        straight.frames(30);
        const auto generation = straight.controller.blueprint().generation();
        CHECK_FALSE(run.controller.loaded());
        CHECK_FALSE(run.controller.begin_frame(5));
        REQUIRE(run.go_on());
        CHECK(run.controller.simulation().blueprint().name == "MY FLOOR 1");
        for (int frame = 0; frame < 40; ++frame) {
            REQUIRE(run.controller.simulation().ticks() == straight.controller.simulation().ticks());
            REQUIRE(run.controller.simulation().fingerprint() ==
                    straight.controller.simulation().fingerprint());
            run.frames(1);
            straight.frames(1);
        }
        CHECK(run.controller.simulation().floor_changes().empty());
        CHECK(run_report(run.controller.simulation()).floor_changed_at.empty());
        CHECK(run.camera.position == straight.camera.position);
        CHECK(run.camera.pixels_per_unit == straight.camera.pixels_per_unit);
        CHECK(run.controller.blueprint().generation() == generation);
    }
}

TEST_CASE("CONTINUE keeps the speed, the rules, the clock and the disruptions, and counts a changed floor") {
    PausedRun run(plain);
    auto &controller = run.controller;
    run.frames(200);
    REQUIRE(controller.disrupt({DisruptionKind::producer_stop, 0, true}));
    controller.time().slower();
    controller.limit_ticks(2);
    for (const std::string_view label : {"MOTION", "TRAFFIC", "PARKING TRAFFIC"}) {
        CAPTURE(label);
        const auto entries = controller.menu();
        const auto row = std::ranges::find(entries, label, &kinetra::DebugEntry::label);
        REQUIRE(row != entries.end());
        row->action();
    }
    const bool parking = controller.simulation().motion_settings().parking_traffic;
    REQUIRE(parking != MotionSettings{}.parking_traffic);
    controller.run_frame(1.0 / 60, kinetra::SyntheticInput().tap(Key::e).next_frame(), run.camera);
    const auto rate = controller.simulation().updates_per_second();
    REQUIRE(rate == 400);
    const auto before = controller.simulation().ticks();
    const auto generation = controller.blueprint().generation();
    controller.time().set_paused(true);
    REQUIRE(run.pause());
    const auto &draft = run.editor->draft().recorded();
    const auto [columns, rows] = floor_size(draft);
    const auto floor = std::get<Edit>(resize_floor(draft, columns + 1, rows)).floor;
    REQUIRE(controller.continue_with(floor));
    const auto &after = controller.simulation();
    CHECK(controller.blueprint().aside() == nullptr);
    CHECK(after.ticks() == before);
    CHECK(after.running());
    CHECK_FALSE(controller.time().paused());
    CHECK(controller.time().speed() == 0.5);
    CHECK(after.updates_per_second() == rate);
    CHECK(after.motion_settings().parking_traffic == parking);
    CHECK(after.disrupted(DisruptionKind::producer_stop, 0));
    CHECK(after.floor_changes().size() == 1);
    CHECK(controller.blueprint().generation() == generation + 1);
    const auto middle = run.camera.position.x;
    run.frames(1);
    CHECK(after.ticks() > before);
    CHECK_MESSAGE(run.camera.position.x == middle + 120, "the wider floor is fitted in the window");
    CHECK(after.ticks() <= before + 2);
}

TEST_CASE("a refused CONTINUE says why and leaves the paused run as it was") {
    PausedRun run(plain);
    run.frames(200);
    REQUIRE(run.pause());
    const auto aside = run.controller.blueprint().aside();
    const auto fingerprint = aside->fingerprint();
    auto floor = run.editor->draft().recorded();
    const auto &mover = aside->fleet().movers.at(0);
    const auto cell = floor_cell(floor, mover.body.position);
    REQUIRE(cell.has_value());
    const Vec2 corner = cell_center(floor, *cell) - floor.cell_size / 2;
    floor.zones.push_back({"in_the_way", corner, floor.cell_size});
    CHECK_FALSE(run.controller.continue_with(floor));
    CHECK(run.controller.message() == "A mover is there now.");
    CHECK_FALSE(run.controller.loaded());
    CHECK(run.controller.blueprint().aside() == aside);
    floor.zones.pop_back();
    floor.movers.at(1).id = floor.movers.at(0).id;
    CHECK_FALSE(run.controller.continue_with(floor));
    CHECK_FALSE(run.controller.message().empty());
    REQUIRE(run.go_on());
    CHECK(run.controller.message().empty());
    CHECK(run.controller.simulation().fingerprint() == fingerprint);
}

TEST_CASE("only a run that is under way, without a scenario, is set aside, and RUN or leaving drops it") {
    FactoryController controller(42, true, 200);
    kinetra::Camera2D camera{.viewport = desktop};
    CHECK(controller.set_aside() == nullptr);
    REQUIRE(controller.load(scene));
    controller.run_frame(0.5, {}, camera);
    CHECK(controller.set_aside() == nullptr);
    CHECK(controller.loaded());

    auto floor = starting_floor("SHORT");
    floor.time_cap = 1;
    REQUIRE(controller.run(floor));
    CHECK(controller.set_aside() == nullptr);
    for (int frame = 0; frame < 10; ++frame)
        controller.run_frame(1.0 / 60, {}, camera);
    std::weak_ptr<const Simulation> aside = controller.set_aside();
    CHECK_FALSE(aside.expired());
    CHECK_FALSE(controller.run(Blueprint{}));
    CHECK_FALSE(aside.expired());
    REQUIRE(controller.run(floor));
    CHECK(aside.expired());

    for (int frame = 0; frame < 10; ++frame)
        controller.run_frame(1.0 / 60, {}, camera);
    aside = controller.set_aside();
    CHECK_FALSE(aside.expired());
    controller.drop_aside();
    CHECK(aside.expired());
    CHECK_THROWS_AS(controller.continue_with(floor), std::logic_error);

    REQUIRE(controller.run(floor));
    for (int frame = 0; frame < 90; ++frame)
        controller.run_frame(1.0 / 60, {}, camera);
    REQUIRE(controller.simulation().state() == RunState::finished);
    CHECK(controller.set_aside() == nullptr);
}

TEST_CASE("CONTINUE after EDIT goes on where the run was, by mouse and touch at both sizes") {
    for (const Hand hand : {hands.front(), hands.back()}) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        const auto store = memory_store();
        keep_floor(store);
        const auto before = kept_in(store).at(0);
        Screen screen(hand.viewport, store), straight(hand.viewport, store);
        screen.touch = hand.touch;
        run_own(screen);
        run_own(straight);
        Watched paused(*screen.session), never(*straight.session);
        screen.frames(60);
        const auto stopped = paused.tick();
        REQUIRE(stopped > 0);
        screen.click("i4sim.hud.edit");
        REQUIRE(screen.editing());
        CHECK(shows(*screen.session, "i4sim.editor.paused"));
        CHECK(unexplained(*screen.session) == 0);
        screen.click("i4sim.editor.mover");
        CHECK(unexplained(*screen.session) == 0);
        screen.click("i4sim.editor.close");
        screen.frames(100);
        if (!shows(*screen.session, "i4sim.editor.columns"))
            screen.click("i4sim.editor.size");
        screen.click("i4sim.editor.columns", 1);
        screen.click("i4sim.editor.undo");
        CHECK(kept_in(store).at(0).floor->movers == before.floor->movers);
        screen.click("i4sim.editor.continue");
        REQUIRE(screen.session->status() == "MY FLOOR 1 | RUNNING");
        CHECK(unexplained(*screen.session) == 0);
        CHECK(paused.tick() > stopped);
        CHECK_MESSAGE(paused.tick() < stopped + 100, "nothing ran while the floor was edited");
        for (int look = 0; look < 8; ++look) {
            while (never.tick() < paused.tick())
                straight.frames(1);
            while (paused.tick() < never.tick())
                screen.frames(1);
            if (never.tick() == paused.tick())
                REQUIRE(never.places() == paused.places());
            screen.frames(15);
        }
    }
}

TEST_CASE("the report is one line taller after CONTINUE on a changed floor, and as before without a change") {
    for (const Hand hand : {hands.front(), hands.back()}) {
        CAPTURE(hand.viewport.x);
        const auto report_height = [&](bool pause, bool change, bool afresh) {
            const auto store = memory_store();
            keep_floor(store);
            Screen screen(hand.viewport, store);
            screen.touch = hand.touch;
            run_own(screen);
            if (pause) {
                screen.click("i4sim.hud.edit");
                if (change) {
                    if (!shows(*screen.session, "i4sim.editor.columns"))
                        screen.click("i4sim.editor.size");
                    screen.click("i4sim.editor.columns", 1);
                }
                screen.click(afresh ? "i4sim.editor.from_start" : "i4sim.editor.continue");
            }
            screen.click(report_button_card);
            const auto card = rect_of(*screen.session, report_screen_card);
            REQUIRE(card.has_value());
            return card->size.y;
        };
        const float unchanged = report_height(false, false, false);
        CHECK(report_height(true, false, false) == unchanged);
        const float changed = report_height(true, true, false), afresh = report_height(true, true, true);
        CHECK(changed - afresh > 8);
        CHECK(changed - afresh < 24);
    }
}

TEST_CASE("the report gives the moment that the editor showed at the pause, and leaves out a pause without a "
          "change") {
    PausedRun run(plain);
    const auto &simulation = run.controller.simulation();
    const auto report_line = [&] {
        const auto subtitle = end_report_screen(run_report(simulation)).subtitle;
        const auto at = subtitle.find('\n');
        return at == std::string::npos ? std::string() : subtitle.substr(at + 1);
    };
    const auto pause_and_go_on = [&](bool widen) {
        REQUIRE(run.pause());
        const std::string paused = run.editor->paused_text();
        REQUIRE(paused.starts_with("Paused at "));
        auto floor = run.editor->draft().recorded();
        if (widen) {
            const auto [columns, rows] = floor_size(floor);
            floor = std::get<Edit>(resize_floor(floor, columns + 1, rows)).floor;
        }
        REQUIRE(run.controller.continue_with(floor));
        return paused.substr(std::string_view("Paused at ").size());
    };
    run.frames(70);
    pause_and_go_on(false);
    CHECK(report_line().empty());
    run.frames(70);
    const auto first = pause_and_go_on(true);
    CHECK(first == "0:02.");
    CHECK(report_line() == "Floor changed at " + first);
    run.frames(130);
    pause_and_go_on(false);
    CHECK(report_line() == "Floor changed at " + first);
    const auto last = pause_and_go_on(true);
    CHECK(last == "0:04.");
    run.frames(70);
    CHECK(report_line() == "Floor changed 2 times, last at " + last);
    run.controller.restart();
    CHECK(report_line().empty());
}

TEST_CASE("a mover added to a paused run drives after CONTINUE, and the file keeps start places only") {
    for (const Hand hand : {hands.front(), hands.back()}) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        const auto store = memory_store();
        keep_floor(store);
        const auto before = *kept_in(store).at(0).floor;
        Screen screen(hand.viewport, store);
        screen.touch = hand.touch;
        run_own(screen);
        screen.frames(60);
        const auto movers = [&] {
            return std::ranges::count_if(screen.session->explained().entries(), [](const auto &entry) {
                return entry.card == "i4sim.object.mover";
            });
        };
        const auto running = movers();
        screen.click("i4sim.hud.edit");
        screen.click("i4sim.editor.mover");
        screen.click("i4sim.editor.copy");
        const auto kept = *kept_in(store).at(0).floor;
        REQUIRE(kept.movers.size() == before.movers.size() + 1);
        for (std::size_t i = 0; i < before.movers.size(); ++i)
            CHECK(kept.movers[i] == before.movers[i]);
        screen.click("i4sim.editor.continue");
        REQUIRE(screen.session->status() == "MY FLOOR 1 | RUNNING");
        screen.frames(30);
        CHECK(movers() == running + 1);
        screen.click("i4sim.hud.edit");
        REQUIRE(shows(*screen.session, "i4sim.editor.paused"));
        screen.click("i4sim.editor.undo");
        CHECK(kept_in(store).at(0).floor->movers == before.movers);
        screen.click("i4sim.editor.continue");
        screen.frames(3);
        CHECK(movers() == running);
    }
}

TEST_CASE("the box about a deletion has its own explain card, in a paused run only") {
    for (const auto &[viewport, touch] : {hands.front(), hands.back()}) {
        CAPTURE(viewport.x);
        CAPTURE(touch);
        Screen screen(viewport);
        screen.touch = touch;
        screen.open_editor();
        screen.click("i4sim.editor.kuka");
        REQUIRE(shows(*screen.session, "i4sim.editor.delete"));
        CHECK_FALSE(shows(*screen.session, "i4sim.editor.deletion"));
        screen.click("i4sim.editor.run");
        screen.frames(150);
        screen.click("i4sim.hud.edit");
        REQUIRE(screen.session->status().starts_with("Editing"));
        if (!shows(*screen.session, "i4sim.editor.delete"))
            screen.click("i4sim.editor.kuka");
        const auto box = rect_of(*screen.session, "i4sim.editor.deletion");
        const auto card = rect_of(*screen.session, "i4sim.editor.piece");
        REQUIRE(box.has_value());
        REQUIRE(card.has_value());
        CHECK(card->contains(box->center()));
        CHECK(unexplained(*screen.session) == 0);
        screen.press_at(box->center());
        CHECK(shows(*screen.session, "i4sim.editor.deletion"));
        screen.click("i4sim.editor.delete");
        CHECK_FALSE(shows(*screen.session, "i4sim.editor.deletion"));
    }
}

TEST_CASE("a finished run and a run with a scenario offer RUN only") {
    const auto store = memory_store();
    auto floor = starting_floor("ANY");
    floor.time_cap = 1;
    FloorFiles files(store);
    auto file = files.fresh(floor);
    REQUIRE(files.save(file, floor));
    for (const bool scenario : {false, true}) {
        CAPTURE(scenario);
        Screen screen(desktop, store);
        if (scenario)
            run_shipped(screen, scene);
        else {
            run_own(screen);
            screen.frames(120);
            REQUIRE(shows(*screen.session, report_screen_card));
            screen.input.tap(Key::escape);
            screen.frames(3);
        }
        screen.click("i4sim.hud.edit");
        REQUIRE(screen.session->status().starts_with("Editing | "));
        CHECK(shows(*screen.session, "i4sim.editor.stopped"));
        CHECK(shows(*screen.session, "i4sim.editor.run"));
        CHECK_FALSE(shows(*screen.session, "i4sim.editor.continue"));
        screen.click("i4sim.editor.run");
        CHECK(screen.session->status().ends_with(" | RUNNING"));
    }
}

TEST_CASE("a floor opened after a paused run was left knows nothing of that run") {
    const auto store = memory_store();
    keep_floor(store);
    Screen screen(desktop, store);
    run_own(screen);
    screen.click("i4sim.hud.edit");
    REQUIRE(shows(*screen.session, "i4sim.editor.continue"));
    screen.leave_editor();
    screen.open("i4sim.screen.own");
    screen.click("i4sim.floor.edit");
    REQUIRE(screen.editing());
    CHECK_FALSE(shows(*screen.session, "i4sim.editor.continue"));
    CHECK_FALSE(shows(*screen.session, "i4sim.editor.paused"));
    CHECK(shows(*screen.session, "i4sim.editor.run"));
}

TEST_CASE("CONTINUE stays CONTINUE while the floor has problems, and goes on with them") {
    Screen screen(desktop);
    screen.open_editor();
    screen.click("i4sim.editor.run");
    screen.frames(120);
    screen.click("i4sim.hud.edit");
    take_away(screen, "i4sim.editor.viper");
    REQUIRE(shows(*screen.session, "i4sim.editor.problems"));
    screen.click("i4sim.editor.continue");
    CHECK(screen.session->status() == "MY FLOOR 1 | RUNNING");
}

TEST_CASE("EDIT pauses a run whose cells are no round number and whose wall is thicker than one cell") {
    auto floor = starting_floor("ODD CELLS");
    const float side = 200.3f;
    floor.cell_size = {side, side};
    floor.dimension = {1802.7f, 1602.4f};
    floor.zones.push_back({"block", {side * 7, side * 6}, {side * 2 - 1, side * 2 - 1}});
    REQUIRE_NOTHROW(check_blueprint(floor));
    Screen screen(desktop);
    screen.session = create_floor_session({.run = floor}, 42, catalog, 200, screen.memory);
    screen.frames(20);
    REQUIRE(screen.session->status() == "ODD CELLS | RUNNING");
    REQUIRE_NOTHROW(screen.click("i4sim.hud.edit"));
    REQUIRE(screen.editing());
    CHECK(shows(*screen.session, "i4sim.editor.paused"));
    REQUIRE(shows(*screen.session, "i4sim.editor.continue"));
    screen.click("i4sim.editor.continue");
    CHECK(screen.session->status() == "MY FLOOR 1 | RUNNING");
}

TEST_CASE("after CONTINUE without one mover, no trail shows where another mover was") {
    PausedRun run(plain);
    auto &controller = run.controller;
    for (const std::string_view label : {"LAYERS", "AIDS", "TRAIL", "ALL BODIES"}) {
        CAPTURE(label);
        const auto entries = controller.menu();
        const auto row = std::ranges::find(entries, label, &kinetra::DebugEntry::label);
        REQUIRE(row != entries.end());
        if (label == "LAYERS" || !row->active())
            row->action();
    }
    const auto watch = [&](int count) {
        for (int frame = 0; frame < count; ++frame)
            controller.run_frame(1.0 / 60, {}, run.camera, {.debug_mode = true});
    };
    watch(60);
    REQUIRE(controller.trail(1) != nullptr);
    const auto paused_at = controller.simulation().time();
    const auto places = controller.trail(1)->points();
    const std::vector<Vec2> own(places.begin(), places.end());
    REQUIRE(own.size() > 10);
    REQUIRE(run.pause());
    const auto floor =
        std::get<Edit>(delete_piece(run.editor->draft().recorded(), {PieceKind::mover, 0})).floor;
    const auto stays = floor.movers.at(0).id;
    REQUIRE(controller.continue_with(floor));
    REQUIRE(controller.simulation().fleet().movers.at(0).definition.id == stays);
    watch(5);
    const auto *trail = controller.trail(0);
    REQUIRE(trail != nullptr);
    std::size_t strange = 0;
    for (std::size_t i = 0; i < trail->points().size(); ++i)
        if (trail->times()[i] < paused_at - 0.1)
            strange += std::ranges::count(own, trail->points()[i]) == 0 ? std::size_t{1} : std::size_t{0};
    CHECK(strange == 0);
}

TEST_CASE("a run goes on through several pauses, and UNDO reaches back over CONTINUE") {
    PausedRun run(plain);
    auto &controller = run.controller;
    run.frames(60);
    REQUIRE(run.pause());
    FloorDraft draft(run.editor->draft().recorded());
    const auto first = draft.recorded();
    const auto [columns, rows] = floor_size(first);
    std::uint64_t ticks = controller.blueprint().aside()->ticks();
    std::size_t changes = 0;
    const auto go_on = [&](std::size_t expected) {
        REQUIRE(controller.continue_with(draft.recorded()));
        CHECK(controller.simulation().ticks() == ticks);
        CHECK(controller.simulation().floor_changes().size() == expected);
        CHECK(controller.simulation().blueprint().dimension == draft.recorded().dimension);
        run.frames(20);
        CHECK(controller.simulation().ticks() > ticks);
        ticks = controller.simulation().ticks();
        auto held = controller.set_aside();
        REQUIRE(held != nullptr);
        REQUIRE_NOTHROW(draft.edit_run(std::move(held)));
    };
    draft.resize({columns + 1, rows});
    go_on(++changes);
    draft.resize({columns + 2, rows});
    go_on(++changes);
    go_on(changes);
    draft.undo();
    draft.undo();
    REQUIRE(draft.recorded() == first);
    go_on(++changes);
    draft.redo();
    draft.undo();
    go_on(changes);
}

TEST_CASE("a restart after CONTINUE begins the changed floor at 0:00, as FROM 0:00 does") {
    PausedRun run(plain);
    run.frames(60);
    REQUIRE(run.pause());
    const auto &before = run.editor->draft().recorded();
    const auto [columns, rows] = floor_size(before);
    const auto floor = std::get<Edit>(resize_floor(before, columns + 1, rows)).floor;
    REQUIRE(run.controller.continue_with(floor));
    run.frames(10);
    run.controller.restart();
    CHECK(run.controller.simulation().ticks() == 0);
    CHECK(run.controller.simulation().floor_changes().empty());
    run.controller.time().set_paused(false);
    FactoryController fresh{42, true, 200};
    REQUIRE(fresh.run(floor));
    kinetra::Camera2D camera{.viewport = desktop};
    for (int frame = 0; frame < 30; ++frame) {
        run.frames(1);
        fresh.run_frame(1.0 / 60, {}, camera);
        REQUIRE(run.controller.simulation().ticks() == fresh.simulation().ticks());
        REQUIRE(run.controller.simulation().fingerprint() == fresh.simulation().fingerprint());
    }
    CHECK(fresh.simulation().ticks() > 50);
}

TEST_CASE("back to the editor through the settings of a run pauses it as EDIT does") {
    for (const Hand hand : {hands.front(), hands.back()}) {
        CAPTURE(hand.viewport.x);
        Screen screen(hand.viewport);
        screen.touch = hand.touch;
        screen.open_editor();
        screen.click("i4sim.editor.run");
        screen.frames(60);
        Watched watched(*screen.session);
        screen.frames(1);
        const auto ran = watched.tick();
        screen.input.tap(Key::control);
        screen.frames();
        screen.click("i4sim.editor.back");
        REQUIRE(screen.editing());
        CHECK(shows(*screen.session, "i4sim.editor.paused"));
        CHECK_FALSE(shows(*screen.session, "i4sim.settings.panel"));
        const auto stopped = watched.tick();
        CHECK(stopped >= ran);
        screen.frames(100);
        CHECK(watched.tick() == stopped);
        screen.click("i4sim.editor.continue");
        REQUIRE(screen.session->status() == "MY FLOOR 1 | RUNNING");
        screen.frames(10);
        CHECK(watched.tick() > stopped);
        CHECK(watched.tick() < stopped + 100);
    }
}

TEST_CASE("a paused run goes on under the new name when another window changed its floor meanwhile") {
    const auto store = memory_store();
    keep_floor(store);
    Screen screen(desktop, store), other(desktop, store);
    run_own(screen);
    screen.frames(60);
    Watched watched(*screen.session);
    screen.click("i4sim.hud.edit");
    REQUIRE(shows(*screen.session, "i4sim.editor.continue"));
    const auto stopped = watched.tick();
    other.open("i4sim.screen.own");
    other.click("i4sim.floor.edit");
    take_away(other, "i4sim.editor.viper");
    take_away(screen, "i4sim.editor.kuka");
    screen.click("i4sim.editor.continue");
    CHECK(screen.session->status() == "MY FLOOR 2 | RUNNING");
    CHECK(watched.tick() > stopped);
    const auto kept = kept_in(store);
    REQUIRE(kept.size() == 2);
    for (const auto &file : kept) {
        CAPTURE(file.name);
        CHECK(stands(file, Model::kuka) == (file.name == "MY FLOOR 1"));
        CHECK(stands(file, Model::viper) == (file.name == "MY FLOOR 2"));
    }
}

TEST_CASE("trails stay after a pause without a change, and a new run starts without them") {
    PausedRun run(plain);
    auto &controller = run.controller;
    for (const std::string_view label : {"LAYERS", "AIDS", "TRAIL", "ALL BODIES"}) {
        const auto entries = controller.menu();
        const auto row = std::ranges::find(entries, label, &kinetra::DebugEntry::label);
        REQUIRE(row != entries.end());
        if (label == "LAYERS" || !row->active())
            row->action();
    }
    run.frames(60);
    REQUIRE(controller.trail(0) != nullptr);
    const auto seen = controller.trail(0)->points().size();
    REQUIRE(seen > 10);
    REQUIRE(run.pause());
    REQUIRE(run.go_on());
    REQUIRE(controller.trail(0) != nullptr);
    CHECK(controller.trail(0)->points().size() == seen);
    REQUIRE(run.pause());
    REQUIRE(controller.run(run.editor->draft().recorded()));
    CHECK(controller.trail(0) == nullptr);
    run.frames(5);
    REQUIRE(controller.trail(0) != nullptr);
    controller.restart();
    CHECK(controller.trail(0) == nullptr);
}

TEST_CASE("the view stays after CONTINUE when a wall fills the last cell of a floor with uneven cells") {
    auto floor = starting_floor("ODD CELLS");
    floor.cell_size = {200.3f, 200.3f};
    floor.dimension = {1802.7f, 1602.4f};
    FactoryController controller{42, true, 200};
    REQUIRE(controller.run(floor));
    kinetra::Camera2D camera{.viewport = desktop};
    const auto frames = [&](int count) {
        for (int frame = 0; frame < count; ++frame)
            controller.run_frame(1.0 / 60, {}, camera);
    };
    frames(20);
    camera.position += Vec2{100, 50};
    camera.pixels_per_unit *= 2;
    const auto place = camera.position;
    const auto zoom = camera.pixels_per_unit;
    REQUIRE(controller.set_aside() != nullptr);
    REQUIRE(controller.continue_with(std::get<Edit>(place_wall(floor, 71)).floor));
    REQUIRE(controller.simulation().floor_changes().size() == 1);
    frames(5);
    CHECK(camera.position == place);
    CHECK(camera.pixels_per_unit == zoom);
}

namespace {
struct Player {
    static constexpr auto gif = kinetra::GifButton::shown;
    Vec2 window;
    bool touch{};
    FactoryController controller{42, true, 200};
    kinetra::Camera2D camera{.viewport = window};
    kinetra::SyntheticInput input{};
    FloorEditor editor;

    Player(const Hand &hand, const Blueprint &floor)
        : window(hand.viewport), touch(hand.touch), editor(floor) {
        REQUIRE(controller.run(floor));
    }
    const Simulation &run() const { return controller.simulation(); }
    const Blueprint &floor() const { return editor.draft().recorded(); }
    void frames(int count) {
        for (int frame = 0; frame < count; ++frame)
            controller.run_frame(1.0 / 60, {}, camera);
    }
    void edit() {
        auto held = controller.set_aside();
        REQUIRE(held != nullptr);
        editor.hold_run(std::move(held));
    }
    void tap(Vec2 pixel) {
        if (touch)
            input.touch_tap(1, pixel);
        else
            input.move_to(pixel).click();
        for (int frame = 0; frame < 3; ++frame) {
            const auto event = editor.update(input.next_frame(), window, gif, 1.0 / 60);
            if (!event.run && !event.go_on)
                continue;
            REQUIRE((event.run ? controller.run(floor()) : controller.continue_with(floor())));
            editor.let_run_go();
        }
    }
    void push(EditorButton button, std::size_t index = 0) {
        CAPTURE(int(button));
        const auto controls = editor.controls(window, gif);
        const auto found = std::ranges::find_if(controls, [&](const EditorControl &control) {
            return control.button == button && control.index == index;
        });
        REQUIRE(found != controls.end());
        tap(found->rect.center());
    }
    void let_go() {
        if (editor.draft().selected())
            push(EditorButton::close);
    }
    void choose(PieceKind kind, const std::string &id) {
        CAPTURE(id);
        let_go();
        const auto standing = editor.draft().standing();
        const auto index = index_of(standing, kind, id);
        REQUIRE(index.has_value());
        const Vec2 at = kind == PieceKind::mover
                            ? standing.movers[*index].position + mover_spec(Model::apm4220).dimension / 2
                            : standing.producers[*index].position;
        tap(pixel(at));
        REQUIRE(editor.draft().selected() == Piece{kind, *index});
    }
    static std::size_t count_of(const Blueprint &floor, PieceKind kind) {
        return kind == PieceKind::mover ? floor.movers.size() : floor.producers.size();
    }
    static std::optional<std::size_t> index_of(const Blueprint &floor, PieceKind kind,
                                               const std::string &id) {
        for (std::size_t i = 0; i < count_of(floor, kind); ++i)
            if (piece_id(floor, {kind, i}) == id)
                return i;
        return std::nullopt;
    }
    Vec2 pixel(Vec2 place) const { return editor.screen_point(editor.layout(window, gif), place); }
    std::string words() const {
        const auto &note = editor.note();
        return note ? note->title + " " + note->detail : std::string();
    }
    bool open(std::uint64_t order) const {
        return std::ranges::count(run().production().products(), order, &Product::id) > 0;
    }
    std::string station_of(std::uint64_t order) const {
        const auto &orders = run().production().products();
        const auto found = std::ranges::find(orders, order, &Product::id);
        REQUIRE(found != orders.end());
        return found->producer ? run().production().producers()[*found->producer].definition.id : "";
    }
    void take_away(PieceKind kind, const std::string &id) {
        choose(kind, id);
        push(EditorButton::remove);
        REQUIRE_FALSE(index_of(floor(), kind, id).has_value());
    }
    std::string report_line() const {
        const auto subtitle = end_report_screen(run_report(run())).subtitle;
        const auto at = subtitle.find('\n');
        return at == std::string::npos ? std::string() : subtitle.substr(at + 1);
    }
};
}

TEST_CASE("the order of a deleted station goes where the card said, and the next pause counts it there") {
    auto floor = starting_floor("TWO KUKAS");
    floor = std::get<Edit>(resize_floor(floor, 11, 5)).floor;
    floor = std::get<Edit>(place_unit(floor, Model::kuka, floor_cell(floor, {2040, 120}).value())).floor;
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        Player player(hand, floor);
        player.frames(40);
        player.edit();
        player.choose(PieceKind::station, "Kuka_2");
        CHECK(player.words() ==
              "Busy with an order. Delete it and the order waits until a station can take it.");
        player.choose(PieceKind::station, "Kuka_1");
        CHECK(player.words() == "Busy with 2 orders. Delete it: 1 goes to Kuka_2, 1 waits until a station "
                                "can take it.");
        const auto told = player.editor.draft().forecast().value();
        REQUIRE(told.size() == 2);
        player.push(EditorButton::remove);
        player.push(EditorButton::go_on);
        const auto changed = player.report_line();
        player.frames(90);
        for (const auto &order : told) {
            const auto station = player.station_of(order.order);
            CHECK(station == (order.next == OrderNext::goes_to_station ? "Kuka_2" : ""));
        }
        player.edit();
        player.choose(PieceKind::station, "Kuka_2");
        CHECK(player.words() == "Busy with 2 orders. Delete it and both wait until you add a station for "
                                "them.");
        player.push(EditorButton::go_on);
        CHECK(changed == "Floor changed at 0:00.");
        CHECK(player.report_line() == changed);
    }
}

TEST_CASE("a pause in which you read every card, delete and UNDO leaves the run and its report alone") {
    const auto floor = starting_floor("ANY");
    for (const Hand hand : {hands.front(), hands.back()}) {
        CAPTURE(hand.viewport.x);
        Player looks(hand, floor), never(hand, floor);
        for (int pause = 0; pause < 3; ++pause) {
            CAPTURE(pause);
            looks.frames(130);
            never.frames(130);
            looks.edit();
            std::size_t busy = 0;
            for (const auto kind : {PieceKind::mover, PieceKind::station})
                for (std::size_t i = 0; i < Player::count_of(floor, kind); ++i) {
                    looks.choose(kind, piece_id(floor, {kind, i}));
                    busy += looks.editor.note().has_value() ? 1u : 0u;
                }
            CHECK(busy > 0);
            looks.push(EditorButton::remove);
            looks.push(EditorButton::undo);
            looks.push(EditorButton::go_on);
            CHECK(looks.run().fingerprint() == never.run().fingerprint());
        }
        looks.frames(100);
        never.frames(100);
        CHECK(looks.run().fingerprint() == never.run().fingerprint());
        CHECK(looks.report_line().empty());
    }
}

TEST_CASE("a run goes on without any station or mover, and after UNDO in the next pause it finishes its "
          "orders") {
    const auto floor = starting_floor("ANY");
    for (const Hand hand : {hands.front(), hands.back()}) {
        CAPTURE(hand.viewport.x);
        Player player(hand, floor);
        player.frames(150);
        std::vector<std::uint64_t> orders;
        for (const auto &order : player.run().production().products())
            orders.push_back(order.id);
        REQUIRE(orders.size() == 3);
        player.edit();
        for (const auto kind : {PieceKind::mover, PieceKind::station})
            for (std::size_t i = 0; i < Player::count_of(floor, kind); ++i)
                player.take_away(kind, piece_id(floor, {kind, i}));
        player.push(EditorButton::go_on);
        CHECK(player.run().fleet().movers.empty());
        CHECK(player.run().production().producers().empty());
        const auto emptied = player.run().ticks();
        player.frames(200);
        CHECK(player.run().ticks() > emptied);
        CHECK(player.report_line() == "Floor changed at 0:02.");
        for (const auto id : orders)
            CHECK(player.open(id));
        player.edit();
        CHECK(player.editor.status().starts_with(
            "EDITING, PAUSED AT 0:05 0 STATIONS 0 MOVERS 0 ORDERS UNDER WAY"));
        for (std::size_t i = 0; i < floor.movers.size() + floor.producers.size(); ++i)
            player.push(EditorButton::undo);
        REQUIRE(player.floor() == floor);
        player.push(EditorButton::go_on);
        CHECK(player.report_line() == "Floor changed 2 times, last at 0:05.");
        if (hand.touch)
            continue;
        const auto finished = [&] {
            return std::ranges::none_of(orders, [&](std::uint64_t id) { return player.open(id); });
        };
        for (int second = 0; second < 120 && !finished(); ++second)
            player.frames(60);
        CHECK(finished());
    }
}

TEST_CASE("a failed mover that you delete and place again is as failed after CONTINUE as its card said") {
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        Player player(hand, starting_floor("ANY"));
        player.frames(100);
        const auto &movers = player.run().fleet().movers;
        const auto carrier =
            std::ranges::find_if(movers, [](const Mover &mover) { return mover.product.has_value(); });
        REQUIRE(carrier != movers.end());
        const auto id = carrier->definition.id;
        const auto order = carrier->product;
        const auto find = [&]() -> const Mover & {
            return *std::ranges::find(player.run().fleet().movers, id,
                                      [](const Mover &mover) { return mover.definition.id; });
        };
        REQUIRE(player.controller.disrupt(
            {DisruptionKind::mover_failure, std::size_t(carrier - movers.begin()), true}));
        player.frames(10);
        player.edit();
        player.take_away(PieceKind::mover, id);
        player.let_go();
        player.push(EditorButton::tool, std::size_t(FloorTool::mover));
        player.tap(player.pixel({120, 600}));
        REQUIRE(Player::index_of(player.floor(), PieceKind::mover, id).has_value());
        CHECK(player.words() ==
              "Takes over from the deleted mover. Same name, so it gets the order and the counts. It has "
              "failed too. Delete it and another mover takes it over.");
        player.push(EditorButton::go_on);
        CHECK(find().operator_held);
        CHECK(find().product == order);
        CHECK(find().body.position == Vec2{120, 600});
        player.frames(60);
        CHECK(find().body.position == Vec2{120, 600});
        player.edit();
        player.choose(PieceKind::mover, id);
        CHECK(player.words().starts_with("Carries an order. Delete it and "));
        player.push(EditorButton::remove);
        player.push(EditorButton::go_on);
        CHECK(player.report_line() == "Floor changed 2 times, last at 0:02.");
        CHECK(player.run().fleet().movers.size() == 2);
        CHECK(player.open(*order));
    }
}

TEST_CASE("the report that opens at the end tells of the change, and the one of the next RUN does not") {
    for (const Hand hand : {hands.front(), hands.back()}) {
        CAPTURE(hand.viewport.x);
        const auto store = memory_store();
        auto floor = starting_floor("ANY");
        floor.time_cap = 2;
        FloorFiles files(store);
        auto file = files.fresh(floor);
        REQUIRE(files.save(file, floor));
        Screen screen(hand.viewport, store);
        screen.touch = hand.touch;
        const auto height_at_the_end = [&] {
            for (int frame = 0; frame < 200 && !shows(*screen.session, report_screen_card); ++frame)
                screen.frames(1);
            const auto card = rect_of(*screen.session, report_screen_card);
            REQUIRE(card.has_value());
            CHECK(unexplained(*screen.session) == 0);
            screen.frames(30);
            screen.input.tap(Key::escape);
            screen.frames(3);
            REQUIRE_FALSE(shows(*screen.session, report_screen_card));
            return card->size.y;
        };
        run_own(screen);
        screen.click("i4sim.hud.edit");
        if (!shows(*screen.session, "i4sim.editor.columns"))
            screen.click("i4sim.editor.size");
        screen.click("i4sim.editor.columns", 1);
        screen.click("i4sim.editor.continue");
        const float changed = height_at_the_end();
        screen.click("i4sim.hud.edit");
        CHECK(shows(*screen.session, "i4sim.editor.stopped"));
        CHECK_FALSE(shows(*screen.session, "i4sim.editor.paused"));
        CHECK_FALSE(shows(*screen.session, "i4sim.editor.continue"));
        screen.click("i4sim.editor.run");
        const float next = height_at_the_end();
        CHECK(changed - next > 8);
        CHECK(changed - next < 24);
    }
}

namespace {
std::vector<std::string> disruption_lines(const Simulation &run) {
    const auto screen = end_report_screen(run_report(run));
    auto lines = std::get<kinetra::ui::EndNotes>(screen.sections.back()).lines;
    lines.erase(lines.begin());
    return lines;
}
std::string recovery_line(const Simulation &run) {
    const auto lines = recovery_lines(run);
    return lines.size() > 1 ? lines[1] : std::string();
}
}

TEST_CASE("the report and the recovery panel say that a failed mover or a stopped station was deleted") {
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        Player player(hand, starting_floor("ANY"));
        const auto mover = player.run().fleet().movers[0].definition.id;
        const auto station = player.run().production().producers()[0].definition.id;
        player.frames(70);
        REQUIRE(player.controller.disrupt({DisruptionKind::mover_failure, 0, true}));
        player.frames(70);
        player.edit();
        player.take_away(PieceKind::mover, mover);
        player.push(EditorButton::go_on);
        const std::string mover_deleted = "0:00:01  " + mover + " failed, deleted at 0:00:02";
        CHECK(disruption_lines(player.run()) == std::vector{mover_deleted});
        CHECK(recovery_line(player.run()) == mover + " FAILED AT 0:00:01, DELETED AT 0:00:02");
        REQUIRE(player.controller.disrupt({DisruptionKind::producer_stop, 0, true}));
        player.frames(70);
        player.edit();
        player.take_away(PieceKind::station, station);
        player.push(EditorButton::go_on);
        player.frames(70);
        CHECK(disruption_lines(player.run()) ==
              std::vector{"0:00:02  " + station + " stopped, deleted at 0:00:03", mover_deleted});
        CHECK(recovery_line(player.run()) == station + " STOPPED AT 0:00:02, DELETED AT 0:00:03");
    }
}

TEST_CASE("a mover that was repaired before it was deleted still reads as repaired, also when the floor "
          "changed at the repair") {
    for (const bool changed_at_repair : {false, true}) {
        CAPTURE(changed_at_repair);
        const auto floor = starting_floor("ANY");
        Player player(hands.front(), floor);
        const auto mover = player.run().fleet().movers[0].definition.id;
        player.frames(70);
        REQUIRE(player.controller.disrupt({DisruptionKind::mover_failure, 0, true}));
        player.frames(70);
        REQUIRE(player.controller.disrupt({DisruptionKind::mover_failure, 0, false}));
        if (changed_at_repair) {
            REQUIRE(player.controller.set_aside() != nullptr);
            const auto [columns, rows] = floor_size(floor);
            REQUIRE(player.controller.continue_with(
                std::get<Edit>(resize_floor(floor, columns + 1, rows)).floor));
            REQUIRE(player.run().floor_changes().size() == 1);
        }
        player.frames(70);
        const auto held = player.controller.set_aside();
        REQUIRE(held != nullptr);
        auto without = held->blueprint();
        std::erase_if(without.movers, [&](const auto &unit) { return unit.id == mover; });
        REQUIRE(player.controller.continue_with(without));
        CHECK(player.run().disruptions().front().gone == mover);
        CHECK(disruption_lines(player.run()) ==
              std::vector{"0:00:01  " + mover + " failed, repaired at 0:00:02"});
        CHECK(recovery_line(player.run()) == mover + " FAILED AT 0:00:01, REPAIRED AT 0:00:02");
    }
}

TEST_CASE("a failed mover that is deleted and placed again under its name has not ended in the report") {
    Player player(hands.front(), starting_floor("ANY"));
    const auto mover = player.run().fleet().movers[0].definition.id;
    player.frames(70);
    REQUIRE(player.controller.disrupt({DisruptionKind::mover_failure, 0, true}));
    player.frames(10);
    player.edit();
    player.take_away(PieceKind::mover, mover);
    player.let_go();
    player.push(EditorButton::tool, std::size_t(FloorTool::mover));
    player.tap(player.pixel({120, 600}));
    REQUIRE(Player::index_of(player.floor(), PieceKind::mover, mover).has_value());
    player.push(EditorButton::go_on);
    CHECK(disruption_lines(player.run()) == std::vector{"0:00:01  " + mover + " failed"});
    CHECK(recovery_line(player.run()) == mover + " FAILED AT 0:00:01");
}
