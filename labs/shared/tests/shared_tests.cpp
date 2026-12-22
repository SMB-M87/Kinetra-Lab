#include "kinetra_lab/arguments.h"
#include "kinetra_lab/debug.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/inspector_trace.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/sound.h"
#include "kinetra_lab/status.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/sound.h>
#include <kinetra/simulation/log.h>
#include <kinetra/view/debug_steer.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace {
kinetra::Input holding(std::initializer_list<kinetra::Key> keys) {
    kinetra::SyntheticInput input;
    for (auto key : keys)
        input.press(key);
    return input.next_frame();
}
}

TEST_CASE("wasd and arrows map to the same world direction") {
    using kinetra::Key;
    CHECK(kinetra_lab::direction(holding({Key::d})).x == 1);
    CHECK(kinetra_lab::direction(holding({Key::right})).x == 1);
    CHECK(kinetra_lab::direction(holding({Key::a})).x == -1);
    CHECK(kinetra_lab::direction(holding({Key::left})).x == -1);
    CHECK(kinetra_lab::direction(holding({Key::w})).y == 1);
    CHECK(kinetra_lab::direction(holding({Key::up})).y == 1);
    CHECK(kinetra_lab::direction(holding({Key::s})).y == -1);
    CHECK(kinetra_lab::direction(holding({Key::down})).y == -1);
}

TEST_CASE("pointer_only drops WASD, the arrows and the gamepad, and keeps every other key, the mouse and "
          "the text") {
    using kinetra::Key;
    kinetra::SyntheticInput input;
    for (const Key key : kinetra_lab::steering_keys)
        input.press(key);
    input.press(Key::space).press(Key::enter).press(Key::escape).move_to({30, 40}).click().type("wasd");
    const auto kept = kinetra_lab::pointer_only(input.next_frame());
    for (const Key key : kinetra_lab::steering_keys) {
        INFO(static_cast<int>(key));
        CHECK_FALSE(kept.down(key));
        CHECK_FALSE(kept.hit(key));
    }
    for (const Key key : {Key::space, Key::enter, Key::escape}) {
        CHECK(kept.down(key));
        CHECK(kept.hit(key));
    }
    CHECK(kept.clicked);
    CHECK(kept.mouse == kinetra::Vec2{30, 40});
    CHECK(kept.text == "wasd");
    CHECK(kinetra_lab::direction(kept) == kinetra::Vec2{});
}

TEST_CASE("opposite keys cancel and diagonals stay unnormalized") {
    using kinetra::Key;
    const auto cancelled = kinetra_lab::direction(holding({Key::a, Key::d, Key::w, Key::down}));
    CHECK(cancelled.x == 0);
    CHECK(cancelled.y == 0);
    const auto diagonal = kinetra_lab::direction(holding({Key::d, Key::up}));
    CHECK(diagonal.x == 1);
    CHECK(diagonal.y == 1);
    CHECK_MESSAGE(kinetra_lab::direction(holding({Key::d, Key::right})).x == 1,
                  "a key and its arrow do not add up");
}

TEST_CASE("the shared actions move as direction() does") {
    using kinetra::Key;
    const std::vector<std::vector<Key>> frames{{},
                                               {Key::d},
                                               {Key::left},
                                               {Key::w, Key::down},
                                               {Key::d, Key::up},
                                               {Key::a, Key::d, Key::s},
                                               {Key::d, Key::right}};
    for (const auto &keys : frames) {
        kinetra::SyntheticInput synthetic;
        for (auto key : keys)
            synthetic.press(key);
        const kinetra::Input input = synthetic.next_frame();
        const kinetra_lab::Actions actions = kinetra_lab::actions(input);
        CHECK(actions.move.x == kinetra_lab::direction(input).x);
        CHECK(actions.move.y == kinetra_lab::direction(input).y);
    }
}

TEST_CASE("space, T and V are the time actions, and none of them moves") {
    using kinetra::Key;
    using kinetra_lab::LabAction;
    static_assert(kinetra::action_count<LabAction> == 3);
    const std::array<std::pair<Key, LabAction>, 3> keys{
        {{Key::space, LabAction::pause}, {Key::t, LabAction::step}, {Key::v, LabAction::slow_motion}}};
    for (const auto &[key, action] : keys) {
        const kinetra_lab::Actions actions = kinetra_lab::actions(holding({key}));
        for (std::size_t i = 0; i < kinetra::action_count<LabAction>; ++i)
            CHECK_MESSAGE(actions[LabAction(i)].started == (LabAction(i) == action),
                          "a time key starts its own action alone");
        CHECK(actions.move.x == 0);
        CHECK(actions.move.y == 0);
    }
    for (const Key key : {Key::escape, Key::tab})
        for (std::size_t i = 0; i < kinetra::action_count<LabAction>; ++i)
            CHECK_FALSE(kinetra_lab::actions(holding({key}))[LabAction(i)].started);
}

TEST_CASE("the time keys pause, step one tick and cycle the speed of a TimeControl") {
    using kinetra::Key;
    using kinetra::RunMode;
    kinetra::TimeControl time;
    kinetra::SyntheticInput synthetic;
    synthetic.press(Key::space);
    kinetra_lab::read_time_keys(synthetic.next_frame(), time, true);
    CHECK(time.paused());
    kinetra_lab::read_time_keys(synthetic.next_frame(), time, true);
    CHECK_MESSAGE(time.paused(), "a held Space toggled again");
    synthetic.release(Key::space);
    kinetra_lab::read_time_keys(synthetic.next_frame(), time, true);
    CHECK(time.mode() == RunMode::paused);

    synthetic.press(Key::t);
    kinetra_lab::read_time_keys(synthetic.next_frame(), time, true);
    CHECK(time.mode() == RunMode::single_tick);
    CHECK(time.mode() == RunMode::paused);
    synthetic.release(Key::t);

    synthetic.press(Key::space);
    kinetra_lab::read_time_keys(synthetic.next_frame(), time, true);
    CHECK(time.mode() == RunMode::running);
    synthetic.release(Key::space);

    for (const double speed : {0.5, 0.25, 0.125, 1.0}) {
        synthetic.press(Key::v);
        kinetra_lab::read_time_keys(synthetic.next_frame(), time, true);
        synthetic.release(Key::v);
        kinetra_lab::read_time_keys(synthetic.next_frame(), time, true);
        CHECK(time.speed() == speed);
    }
    CHECK(time.rate(120) == 120);

    synthetic.press(Key::space);
    synthetic.press(Key::t);
    kinetra_lab::read_time_keys(synthetic.next_frame(), time, true);
    CHECK(time.mode() == RunMode::single_tick);
    CHECK(time.paused());
}

TEST_CASE("the shared actions keep Kinetra's pointer, pan and zoom") {
    kinetra::SyntheticInput synthetic;
    synthetic.move_to({10, 20});
    synthetic.press_button(kinetra::MouseButton::right);
    const kinetra_lab::Actions first = kinetra_lab::actions(synthetic.next_frame());
    synthetic.move_to({14, 17});
    synthetic.scroll(2);
    const kinetra_lab::Actions second = kinetra_lab::actions(synthetic.next_frame(), first);
    CHECK(second.panning);
    CHECK(second.pan.x == 4);
    CHECK(second.pan.y == -3);
    CHECK(second.zoom == 2);
    CHECK(second.device == kinetra::Device::mouse);
}

TEST_CASE("the settings rows come in Lab's order without a zoom row") {
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    const auto rows = kinetra_lab::settings_rows(statistics, debug, frame_times, accessibility, sound,
                                                 {"MOVE"}, {"TELEPORT"});
    REQUIRE(rows.size() == 8);
    const std::pair<const char *, bool *> toggles[]{{"STATISTICS", &statistics},
                                                    {"DEBUG MODE", &debug},
                                                    {"FRAME TIMES", &frame_times},
                                                    {"CALM MODE", &accessibility.calm},
                                                    {"SOUND", &sound.on}};
    for (std::size_t i = 0; i < 5; ++i) {
        const auto *toggle = std::get_if<kinetra::ToggleRow>(&rows[i]);
        REQUIRE(toggle);
        CHECK(toggle->label == toggles[i].first);
        CHECK(toggle->value == toggles[i].second);
    }
    const auto &volume = std::get<kinetra::SliderRow>(rows[5]);
    CHECK(volume.label == "VOLUME");
    CHECK(volume.value == &sound.volume);
    const auto &sim = std::get<kinetra::HelpSection>(rows[6]);
    CHECK(sim.label == "SIM CONTROLS");
    CHECK(sim.lines == std::vector<std::string>{"MOVE"});
    const auto &controls = std::get<kinetra::HelpSection>(rows[7]);
    CHECK(controls.label == "DEBUG CONTROLS");
    std::vector<std::string> expected{kinetra_lab::debug_menu_help, kinetra_lab::wheel_zoom_help};
    expected.insert(expected.end(), kinetra_lab::time_controls_help.begin(),
                    kinetra_lab::time_controls_help.end());
    expected.emplace_back("TELEPORT");
    CHECK_MESSAGE(controls.lines == expected, "the shared lines come before the application's");
}

TEST_CASE("a settings row is found by its label, in the order of settings_rows") {
    CHECK(kinetra_lab::settings_row("STATISTICS") == 0);
    CHECK(kinetra_lab::settings_row("DEBUG MODE") == 1);
    CHECK(kinetra_lab::settings_row("FRAME TIMES") == 2);
    CHECK(kinetra_lab::settings_row("CALM MODE") == 3);
    CHECK(kinetra_lab::settings_row("SOUND") == 4);
    CHECK(kinetra_lab::settings_row("VOLUME") == 5);
    CHECK(kinetra_lab::settings_row("SIM CONTROLS") == 6);
    CHECK(kinetra_lab::settings_row("DEBUG CONTROLS") == 7);
    try {
        kinetra_lab::settings_row("ZOOM");
        FAIL("a missing settings label was found");
    } catch (const std::runtime_error &error) {
        CHECK(std::string(error.what()).find("'ZOOM'") != std::string::npos);
    }
}

TEST_CASE("a lab that passes its view gets VIEW as the first row, and every other row one place lower") {
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    std::size_t view = 0;
    const kinetra::ChoiceRow passed{
        "VIEW", {"2D", "2.5D", "3D"}, [&] { return view; }, [&](std::size_t option) { view = option; }};
    const auto rows = kinetra_lab::with_cards(
        kinetra_lab::settings_rows(statistics, debug, frame_times, accessibility, sound, {"MOVE"},
                                   {"TELEPORT"}, {kinetra::ActionRow{"EXPORT", [] {}}}, passed),
        "demo");
    REQUIRE(rows.size() == 10);
    const auto &choice = std::get<kinetra::ChoiceRow>(rows.front());
    CHECK(choice.label == "VIEW");
    CHECK(choice.options == std::vector<std::string>{"2D", "2.5D", "3D"});
    CHECK(choice.card == "demo.settings.view");
    choice.choose(2);
    CHECK(view == 2);
    CHECK(choice.chosen() == 2);
    CHECK(kinetra_lab::settings_row("VIEW", 1, true) == 0);
    for (const auto *label :
         {"STATISTICS", "DEBUG MODE", "FRAME TIMES", "CALM MODE", "SOUND", "VOLUME", "SIM CONTROLS"}) {
        CAPTURE(label);
        CHECK(kinetra_lab::settings_row(label, 1, true) == kinetra_lab::settings_row(label, 1) + 1);
    }
    CHECK_THROWS_AS(kinetra_lab::settings_row("VIEW", 1), std::runtime_error);
}

TEST_CASE("MY DATA's action rows come after VOLUME and before the help sections, in their own order") {
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    int exported = 0, imported = 0;
    const auto rows = kinetra_lab::settings_rows(
        statistics, debug, frame_times, accessibility, sound, {"MOVE"}, {"TELEPORT"},
        {kinetra::ActionRow{"EXPORT", [&exported] { ++exported; }, "TO A FILE"},
         kinetra::ActionRow{"IMPORT", [&imported] { ++imported; }, "FROM A FILE"}});
    REQUIRE(rows.size() == 10);
    CHECK(std::get<kinetra::ToggleRow>(rows[4]).label == "SOUND");
    CHECK(std::get<kinetra::SliderRow>(rows[5]).label == "VOLUME");
    const auto &first = std::get<kinetra::ActionRow>(rows[6]);
    const auto &second = std::get<kinetra::ActionRow>(rows[7]);
    CHECK(first.label == "EXPORT");
    CHECK(first.info == "TO A FILE");
    CHECK(second.label == "IMPORT");
    CHECK(second.info == "FROM A FILE");
    first.on_press();
    CHECK(exported == 1);
    CHECK(imported == 0);
    CHECK(std::get<kinetra::HelpSection>(rows[8]).label == "SIM CONTROLS");
    CHECK(std::get<kinetra::HelpSection>(rows[9]).label == "DEBUG CONTROLS");
    CHECK(kinetra_lab::settings_row("SOUND", 2) == 4);
    CHECK(kinetra_lab::settings_row("VOLUME", 2) == 5);
    CHECK(kinetra_lab::settings_row("SIM CONTROLS", 1) == 7);
    CHECK(kinetra_lab::settings_row("SIM CONTROLS", 2) == 8);
    CHECK(kinetra_lab::settings_row("DEBUG CONTROLS", 2) == 9);
}

TEST_CASE("with_cards names MY DATA's rows' cards after their labels") {
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    const auto rows = kinetra_lab::with_cards(
        kinetra_lab::settings_rows(statistics, debug, frame_times, accessibility, sound, {}, {},
                                   {kinetra::ActionRow{"DATA FOLDER", [] {}, "/somewhere"}}),
        "demo");
    CHECK(std::get<kinetra::SliderRow>(rows[5]).card == "demo.settings.volume");
    CHECK(std::get<kinetra::ActionRow>(rows[6]).card == "demo.settings.data_folder");
}

TEST_CASE("a debug-menu row is found by its label and a missing label names the rows that are there") {
    const std::vector<kinetra::DebugRowLabel> rows{
        {"SIMULATION", 0}, {"RUNNING", 1}, {"ZOOM", 0}, {"RUNNING", 1}};
    CHECK(kinetra_lab::debug_row(rows, "SIMULATION") == 0);
    CHECK(kinetra_lab::debug_row(rows, "ZOOM") == 2);
    CHECK_MESSAGE(kinetra_lab::debug_row(rows, "RUNNING") == 1, "the first row with the label");
    try {
        kinetra_lab::debug_row(rows, "MOTION");
        FAIL("a missing label was found");
    } catch (const std::runtime_error &error) {
        const std::string message = error.what();
        CHECK(message.find("'MOTION'") != std::string::npos);
        CHECK(message.find("SIMULATION, RUNNING, ZOOM, RUNNING") != std::string::npos);
    }
    try {
        kinetra_lab::debug_row({}, "MOTION");
        FAIL("a label was found in an empty menu");
    } catch (const std::runtime_error &error) {
        CHECK(std::string(error.what()).find("none") != std::string::npos);
    }
}

TEST_CASE("debug_row_point is the placed menu's row point, and refuses a row below the window") {
    const std::vector<kinetra::DebugRowLabel> rows{{"SIMULATION", 0}, {"RUNNING", 1}, {"ZOOM", 0}};
    kinetra::DebugMenu menu;
    menu.screen_origin = kinetra::SettingsOverlay::debug_menu_origin;
    const kinetra::Vec2 viewport{1280, 720};
    CHECK(kinetra_lab::debug_row_point(viewport, rows, "ZOOM") == menu.row_point(viewport, 2));
    CHECK(kinetra_lab::debug_row_point(viewport, rows, "RUNNING", 40.f) == menu.row_point(viewport, 1, 40));
    CHECK_THROWS_AS(kinetra_lab::debug_row_point(viewport, rows, "MOTION"), std::runtime_error);
    std::vector<kinetra::DebugRowLabel> long_menu;
    for (int row = 0; row < 80; ++row)
        long_menu.push_back({"ROW " + std::to_string(row), 1});
    std::size_t below = 0;
    while (below < long_menu.size() && menu.row_point(viewport, below).y < viewport.y)
        ++below;
    REQUIRE(below > 0);
    REQUIRE(below < long_menu.size());
    CHECK_NOTHROW(kinetra_lab::debug_row_point(viewport, long_menu, long_menu[below - 1].label));
    try {
        kinetra_lab::debug_row_point(viewport, long_menu, long_menu[below].label);
        FAIL("a row below the window was given a point");
    } catch (const std::runtime_error &error) {
        CHECK(std::string(error.what()).find("below the bottom") != std::string::npos);
    }
}

TEST_CASE("Lab's zoom row is ZOOM, a row of SIMULATION at depth 1, over the engine's zoom control") {
    kinetra::ZoomControl zoom;
    auto row = kinetra_lab::zoom_entry(zoom);
    CHECK(row.label == "ZOOM");
    CHECK(row.depth == 1);
    CHECK_FALSE(row.rule_above);
    row.increase();
    CHECK_MESSAGE(zoom.take_steps() == 1, "the row's buttons reach the control it was made for");
}

TEST_CASE("the UPS row halves, doubles and takes a typed rate within Lab's limits") {
    std::uint64_t ups = 120;
    auto row = kinetra_lab::ups_entry(ups);
    CHECK(row.label == "UPS");
    CHECK(row.depth == 1);
    CHECK(row.value() == "120");
    row.decrease();
    CHECK(ups == 60);
    row.set(750);
    row.increase();
    CHECK(ups == 1500);
    for (int i = 0; i < 20; ++i)
        row.decrease();
    CHECK(ups == kinetra_lab::slowest_ups);
    row.set(123456789);
    CHECK(ups == kinetra_lab::fastest_ups);
    CHECK(row.value() == "1000000");
}

TEST_CASE("the run rows over a TimeControl write the state that the keys and buttons write") {
    kinetra::TimeControl time;
    std::vector<kinetra::DebugEntry> entries;
    kinetra_lab::add_run_rows(entries, time);
    REQUIRE(entries.size() == 2);
    CHECK(entries[0].label == "RUNNING");
    CHECK(entries[0].kind == kinetra::DebugEntryKind::check);
    CHECK(entries[0].depth == 1);
    CHECK(entries[1].label == "SINGLE TICK");
    CHECK(entries[1].kind == kinetra::DebugEntryKind::button);
    CHECK(entries[1].depth == 1);
    CHECK_MESSAGE(!entries[1].active, "a command has no state");
    CHECK(entries[0].active());
    entries[0].action();
    CHECK_MESSAGE((time.paused() && !entries[0].active()), "RUNNING pauses the TimeControl at once");
    time.toggle_pause();
    CHECK_MESSAGE(entries[0].active(), "RUNNING shows a pause the keys took back");
    entries[1].action();
    CHECK_MESSAGE((time.paused() && time.step_pending()), "SINGLE TICK queues one tick and pauses");
    CHECK(time.mode() == kinetra::RunMode::single_tick);
    CHECK(time.mode() == kinetra::RunMode::paused);
}

TEST_CASE("the time keys act in debug mode only, and are listed under DEBUG CONTROLS (#939)") {
    kinetra::TimeControl time;
    kinetra::SyntheticInput synthetic;
    for (const kinetra::Key key : {kinetra::Key::space, kinetra::Key::t, kinetra::Key::v}) {
        synthetic.tap(key);
        kinetra_lab::read_time_keys(synthetic.next_frame(), time, false);
    }
    CHECK_FALSE(time.paused());
    CHECK_FALSE(time.step_pending());
    CHECK(time.speed() == 1.0);

    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    const auto rows =
        kinetra_lab::settings_rows(statistics, debug, frame_times, accessibility, sound, {"SIM"}, {"OWN"});
    const auto section = [&](std::string_view label) {
        const std::size_t index = kinetra_lab::settings_row(label);
        return std::get<kinetra::HelpSection>(rows[index]).lines;
    };
    CHECK(section("SIM CONTROLS") == std::vector<std::string>{"SIM"});
    std::vector<std::string> debug_lines{kinetra_lab::debug_menu_help, kinetra_lab::wheel_zoom_help};
    debug_lines.insert(debug_lines.end(), kinetra_lab::time_controls_help.begin(),
                       kinetra_lab::time_controls_help.end());
    debug_lines.emplace_back("OWN");
    CHECK(section("DEBUG CONTROLS") == debug_lines);
}

TEST_CASE("name_rows names every row by its place, keeps an id set before, and the ids are valid") {
    using kinetra::DebugEntry;
    using kinetra::DebugEntryKind;
    std::vector<DebugEntry> rows{
        {.label = "ABOVE", .depth = 1},
        {.label = "SIMULATION", .kind = DebugEntryKind::group},
        {.label = "UPS (1/s)", .depth = 1},
        {.label = "AVOIDANCE", .kind = DebugEntryKind::group, .depth = 1},
        {.label = "RECIPROCAL", .kind = DebugEntryKind::choice, .depth = 2},
        {.label = "PAUSE", .depth = 1, .id = "demo.simulation.running"},
        {.label = "PART", .depth = 2},
        {.label = "LAYERS", .kind = DebugEntryKind::group},
        {.label = "RESET PARAMETERS"},
    };
    kinetra_lab::name_rows(rows, "demo");
    const std::vector<std::string> ids{"demo.menu.above",
                                       "demo.sections.simulation",
                                       "demo.simulation.ups_1_s",
                                       "demo.simulation.avoidance",
                                       "demo.simulation.avoidance.reciprocal",
                                       "demo.simulation.running",
                                       "demo.simulation.running.part",
                                       "demo.sections.layers",
                                       "demo.commands.reset_parameters"};
    REQUIRE(rows.size() == ids.size());
    for (std::size_t row = 0; row < rows.size(); ++row) {
        CHECK(rows[row].id == ids[row]);
        CHECK(kinetra::debug_id_valid(rows[row].id));
    }
    std::vector<DebugEntry> later{{.label = "MOTION", .kind = DebugEntryKind::group},
                                  {.label = "SPEED", .depth = 1}};
    kinetra_lab::name_rows(later, "demo", 1);
    CHECK(later[0].id.empty());
    CHECK(later[1].id == "demo.motion.speed");
}

TEST_CASE("a row that has only its label gets the card of its prefix and label, and a card it names itself "
          "stays (#1277)") {
    std::vector<kinetra::DebugEntry> rows{{.label = "SINGLE TICK", .depth = 1},
                                          {.label = "FIRE LIGHT", .depth = 1, .card = "evo.overlay.light"},
                                          {.label = "UPS (1/s)", .depth = 1}};
    kinetra_lab::name_cards(rows, 0, "lab.menu");
    CHECK(rows[0].card == "lab.menu.single_tick");
    CHECK(rows[1].card == "evo.overlay.light");
    CHECK(rows[2].card == "lab.menu.ups_1_s");
    CHECK(rows[0].id.empty());
    CHECK(rows[0].label == "SINGLE TICK");
}

TEST_CASE(
    "name_cards leaves the rows before its first row alone, and a later call with another prefix leaves "
    "the cards given before (#1277)") {
    std::vector<kinetra::DebugEntry> rows{{.label = "LAYERS"}};
    kinetra_lab::name_cards(rows, rows.size(), "lab.menu");
    CHECK(rows[0].card.empty());
    rows.push_back({.label = "SEPARATION", .depth = 1});
    kinetra_lab::name_cards(rows, 1, "lab.layer");
    CHECK(rows[0].card.empty());
    CHECK(rows[1].card == "lab.layer.separation");
    rows.push_back({.label = "SEPARATION", .depth = 1});
    kinetra_lab::name_cards(rows, 0, "lab.menu");
    CHECK(rows[0].card == "lab.menu.layers");
    CHECK(rows[1].card == "lab.layer.separation");
    CHECK(rows[2].card == "lab.menu.separation");
    std::vector<kinetra::DebugEntry> none;
    kinetra_lab::name_cards(none, 0, "lab.menu");
    CHECK(none.empty());
}

namespace {
class LoggedSession final : public kinetra_lab::Session {
  public:
    using kinetra_lab::Session::log_time;
    using kinetra_lab::Session::logged;
    void advance(double, const kinetra::Input &, kinetra::Camera2D &) override {}
    void render(kinetra::Runtime &) override {}
    std::string title() override { return "LOGGED"; }
    std::string status() override { return {}; }
};
}

TEST_CASE("a lab session writes a switch through its menu at the tick and frame of its log time") {
    kinetra::Log log(kinetra::LogLevel::trace);
    const auto &ring = log.add_sink<kinetra::RingLogSink>(10);
    LoggedSession session;
    bool on = true;
    std::vector<kinetra::DebugEntry> rows{kinetra::debug_check("SWITCH", on)};
    rows[0].depth = 1;
    kinetra_lab::name_rows(rows, "lab");
    session.log_time(3);
    session.logged(rows).front().action();
    CHECK_FALSE(on);
    CHECK(session.log() == nullptr);
    session.attach_log(&log);
    CHECK(session.log() == &log);
    session.log_time(7);
    auto logged = session.logged(rows);
    logged.front().action();
    CHECK(on);
    REQUIRE(ring.records().size() == 1);
    const auto &record = ring.records().back();
    CHECK(record.category == kinetra::swap_category);
    CHECK(record.time == kinetra::LogTime{7, 1});
    REQUIRE_FALSE(record.fields.empty());
    CHECK(record.fields[0] == kinetra::LogField("id", std::string("lab.menu.switch")));
}

TEST_CASE("an inspector trace record names the systems that are off, and has no such field otherwise") {
    std::ostringstream on, off;
    kinetra_lab::write_inspector_tick(on, 3, "MOVER 1", nullptr);
    CHECK(on.str() == R"({"groups":null,"id":"MOVER 1","tick":3})"
                      "\n");
    const std::array<std::string_view, 2> labels{"DECIDE", "MOVE ENEMIES"};
    kinetra_lab::write_inspector_tick(off, 3, "MOVER 1", nullptr, labels);
    CHECK(off.str() == R"({"groups":null,"id":"MOVER 1","systems off":["DECIDE","MOVE ENEMIES"],"tick":3})"
                       "\n");
}

TEST_CASE("a number argument is the whole text, within its limits") {
    using kinetra_lab::number_argument;
    const std::vector<std::string> texts{"0", "42", "4294967295", "-7", "100000"};
    CHECK(number_argument<std::uint32_t>(texts[0], "bad") == 0u);
    CHECK(number_argument<int>(texts[1], "bad") == 42);
    CHECK(number_argument<std::uint32_t>(texts[2], "bad") == 4294967295u);
    CHECK(number_argument<int>(texts[3], "bad", -10, 10) == -7);
    CHECK_MESSAGE(number_argument<int>(texts[4], "bad", 1, 100000) == 100000, "the limits are inclusive");
    CHECK(number_argument<std::uint64_t>(texts[2], "bad") == 4294967295ull);
    CHECK(number_argument<float>("2.5", "bad") == doctest::Approx(2.5f));
}

TEST_CASE("a number argument refuses every other text with the caller's message") {
    using kinetra_lab::number_argument;
    const auto message_of = [](auto parse) {
        try {
            parse();
        } catch (const std::invalid_argument &error) {
            return std::string(error.what());
        }
        return std::string("accepted");
    };
    for (const std::string text : {"", "abc", "+5", " 5", "5 ", "5x", "0x10", "1e3", "5.0", "--5"}) {
        CAPTURE(text);
        CHECK(message_of([&] { number_argument<int>(text, "Invalid frame limit"); }) ==
              "Invalid frame limit");
    }
    for (const std::string text : {"-1", "-4294967295", "4294967296", "99999999999999999999999"}) {
        CAPTURE(text);
        CHECK_MESSAGE(message_of([&] { number_argument<std::uint32_t>(text, "Invalid seed"); }) ==
                          "Invalid seed",
                      "an unsigned number neither wraps a minus sign nor overflows");
    }
    for (const std::string text : {"0", "100001", "-3", "2147483648"}) {
        CAPTURE(text);
        CHECK(message_of([&] { number_argument<int>(text, "Invalid frame limit", 1, 100000); }) ==
              "Invalid frame limit");
    }
}

TEST_CASE("sound cues keep a lab's game cues while its UI sounds are off") {
    auto settings = std::make_shared<kinetra::SoundSettings>();
    settings->ui = false;
    kinetra_lab::SoundCues cues(settings);
    cues.click_if(true);
    cues.play(kinetra::sounds::hit(), 0.5f);
    cues.click_if(true);
    REQUIRE(cues.pending().size() == 1);
    CHECK(cues.pending()[0].effect.tones[0].start_hz == kinetra::sounds::hit().tones[0].start_hz);
    CHECK(cues.pending()[0].gain == doctest::Approx(0.5f));
    settings->ui = true;
    cues.click_if(true);
    settings->ui = false;
    cues.click_if(true);
    CHECK(cues.pending().size() == 2);
}

TEST_CASE("sound cues queue clicks the interface took and keep as many as the mixer sounds") {
    auto settings = std::make_shared<kinetra::SoundSettings>();
    kinetra_lab::SoundCues cues(settings);
    CHECK(&cues.settings() == settings.get());
    CHECK(cues.pending().empty());
    REQUIRE_MESSAGE(settings->ui, "UI sounds are on by default (SoundSettings::ui)");
    cues.click_if(false);
    CHECK_MESSAGE(cues.pending().empty(), "a click on the world plays nothing");
    cues.click_if(true);
    REQUIRE(cues.pending().size() == 1);
    CHECK(cues.pending()[0].effect.count == kinetra::sounds::ui::click().count);
    CHECK(cues.pending()[0].effect.tones[0].start_hz == kinetra::sounds::ui::click().tones[0].start_hz);
    CHECK(cues.pending()[0].gain == 1.0f);
    constexpr std::size_t capacity = kinetra_lab::SoundCues::capacity;
    CHECK(capacity == kinetra::SoundMixer::max_voices);
    for (std::size_t i = 0; i < capacity + 2; ++i)
        cues.play(kinetra::sounds::hit(), 0.01f * static_cast<float>(i));
    REQUIRE(cues.pending().size() == capacity);
    CHECK_MESSAGE(cues.pending().front().gain == doctest::Approx(0.02f), "the oldest cues went first");
    CHECK(cues.pending().back().gain == doctest::Approx(0.01f * static_cast<float>(capacity + 1)));
}

TEST_CASE("sound cues click with the UI kit's click, on with Kinetra's default settings") {
    auto settings = std::make_shared<kinetra::SoundSettings>();
    kinetra_lab::SoundCues cues(settings);
    cues.click_if(true);
    REQUIRE_MESSAGE(cues.pending().size() == 1, "UI sounds are on by default (SoundSettings::ui)");
    const kinetra::SoundEffect expected = kinetra::sounds::ui::click();
    const kinetra::SoundEffect &queued = cues.pending()[0].effect;
    REQUIRE(queued.count == expected.count);
    for (std::size_t i = 0; i < expected.count; ++i) {
        CAPTURE(i);
        CHECK(queued.tones[i].wave == expected.tones[i].wave);
        CHECK(queued.tones[i].start_hz == expected.tones[i].start_hz);
        CHECK(queued.tones[i].end_hz == expected.tones[i].end_hz);
        CHECK(queued.tones[i].release == expected.tones[i].release);
    }
}

TEST_CASE("the UPS item shows the reached and the set rate and meters the share reached") {
    const auto item = kinetra_lab::ups_item(139.6, 1000);
    CHECK(item.name == "UPS");
    CHECK(item.value == "140 / 1000");
    CHECK(item.meter.value() == doctest::Approx(0.1396));
    CHECK(kinetra_lab::ups_item(5, 0).meter.value() == 0);
}

TEST_CASE("text all in capitals reads in sentence case, and other text stays as it is") {
    CHECK(kinetra_lab::sentence_case("GOAL REJECTED") == "Goal rejected");
    CHECK(kinetra_lab::sentence_case("12 AGENTS") == "12 Agents");
    CHECK(kinetra_lab::sentence_case("My Scene") == "My Scene");
    CHECK(kinetra_lab::sentence_case("").empty());
}

TEST_CASE("the running item's dot is lit while the simulation runs and dim while it is paused") {
    const auto theme = kinetra::ui::default_theme();
    const auto same = [](kinetra::Color a, kinetra::Color b) {
        return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
    };
    REQUIRE_FALSE(same(theme.colors.on, theme.colors.dim));
    const auto running = kinetra_lab::running_item(theme, true);
    const auto paused = kinetra_lab::running_item(theme, false);
    CHECK(running.name.empty());
    CHECK(running.value == "Running");
    CHECK(same(running.dot.value(), theme.colors.on));
    CHECK(paused.value == "Paused");
    CHECK(same(paused.dot.value(), theme.colors.dim));
}
