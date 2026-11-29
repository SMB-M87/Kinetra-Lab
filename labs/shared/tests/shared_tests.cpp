// Window-free tests for the policy shared by the Lab applications
// (labs/shared/include/kinetra_lab/): input mapping and modal pause (input.h), the debug-menu rows
// every application shows (debug.h), the settings rows (settings.h), the start of a route
// drawn over its own body (route.h), numbers from the command line (arguments.h) and the steps
// of a session's frame (session.h).
#include "kinetra_lab/arguments.h"
#include "kinetra_lab/debug.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/route.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"

#include <doctest/doctest.h>

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace {
kinetra::Input holding(std::initializer_list<kinetra::Key> keys) {
    kinetra::Input input;
    for (auto key : keys)
        input.held[static_cast<std::size_t>(key)] = true;
    return input;
}
} // namespace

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

TEST_CASE("a modal panel pauses and then restores a running application") {
    kinetra_lab::ModalPause pause;
    CHECK_FALSE(pause.update(false, false));
    CHECK(pause.update(true, false));
    CHECK_MESSAGE(pause.update(true, true), "the application stays paused while the panel is open");
    CHECK_FALSE(pause.update(false, true));
}

TEST_CASE("a modal panel keeps an application paused that was paused before") {
    kinetra_lab::ModalPause pause;
    CHECK(pause.update(true, true));
    CHECK(pause.update(false, true));
}

TEST_CASE("without a panel the pause state passes through") {
    kinetra_lab::ModalPause pause;
    CHECK(pause.update(false, true));
    CHECK_FALSE(pause.update(false, false));
}

TEST_CASE("an input without keys keeps the pointer and drops keys and text") {
    kinetra::Input input;
    input.held[std::size_t(kinetra::Key::w)] = input.pressed[std::size_t(kinetra::Key::one)] = true;
    input.text = "1";
    input.mouse = {3, 4};
    input.clicked = true;
    input.wheel = 1;
    const auto stripped = kinetra_lab::without_keys(input);
    CHECK_FALSE(stripped.down(kinetra::Key::w));
    CHECK_FALSE(stripped.hit(kinetra::Key::one));
    CHECK(stripped.text.empty());
    CHECK(stripped.mouse == kinetra::Vec2{3, 4});
    CHECK(stripped.clicked);
    CHECK(stripped.wheel == 1);
}

TEST_CASE("the settings rows come in Lab's order without a zoom row") {
    bool statistics{}, debug{}, frame_times{};
    const auto rows = kinetra_lab::settings_rows(statistics, debug, frame_times, {"MOVE"}, {"TELEPORT"});
    REQUIRE(rows.size() == 5);
    const std::pair<const char *, bool *> toggles[]{
        {"STATISTICS", &statistics}, {"DEBUG MODE", &debug}, {"FRAME TIMES", &frame_times}};
    for (std::size_t i = 0; i < 3; ++i) {
        const auto *toggle = std::get_if<kinetra::ToggleRow>(&rows[i]);
        REQUIRE(toggle);
        CHECK(toggle->label == toggles[i].first);
        CHECK(toggle->value == toggles[i].second);
    }
    const auto &sim = std::get<kinetra::HelpSection>(rows[3]);
    CHECK(sim.label == "SIM CONTROLS");
    CHECK(sim.lines == std::vector<std::string>{"MOVE"});
    const auto &controls = std::get<kinetra::HelpSection>(rows[4]);
    CHECK(controls.label == "DEBUG CONTROLS");
    const std::vector<std::string> expected{kinetra_lab::debug_menu_help, kinetra_lab::wheel_zoom_help,
                                            "TELEPORT"};
    CHECK_MESSAGE(controls.lines == expected, "the shared lines come before the application's");
}

TEST_CASE("the zoom row collects the steps of its buttons and shows the observed zoom") {
    kinetra_lab::ZoomControl zoom;
    auto row = zoom.entry();
    CHECK(row.label == "ZOOM");
    CHECK(row.depth == 0);
    CHECK(row.rule_above);
    CHECK_MESSAGE(!row.action, "the row itself is not a command");
    CHECK(zoom.take_steps() == 0);
    row.increase();
    row.increase();
    row.decrease();
    CHECK(zoom.take_steps() == 1);
    CHECK_MESSAGE(zoom.take_steps() == 0, "steps are handed out once");
    kinetra::Camera2D camera;
    camera.pixels_per_unit = 17;
    zoom.observe(camera);
    CHECK(row.value() == "17");
    camera.pixels_per_unit = 0.25f;
    zoom.observe(camera);
    CHECK(row.value() == "0.25");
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

TEST_CASE("a layer row flips its borrowed flag and shows the layer's color") {
    bool shown = false;
    const kinetra::Color color{0.25f, 0.5f, 0.75f, 1};
    auto row = kinetra_lab::layer_row("PATHS", shown, color);
    CHECK(row.label == "PATHS");
    CHECK(row.kind == kinetra::DebugEntryKind::check);
    CHECK(row.depth == 1);
    REQUIRE(row.swatch);
    CHECK((row.swatch->r == color.r && row.swatch->g == color.g && row.swatch->b == color.b));
    CHECK_FALSE(row.active());
    row.action();
    CHECK(shown);
    CHECK(row.active());
    CHECK_MESSAGE(kinetra_lab::layer_row("SEEK", shown, color, 2).depth == 2, "a part sits one level deeper");
}

TEST_CASE("the run rows are RUNNING and SINGLE TICK over the application's own controls") {
    bool running = true;
    int toggles = 0, ticks = 0;
    std::vector<kinetra::DebugEntry> entries;
    kinetra_lab::add_run_rows(entries, {.running = [&] { return running; },
                                        .toggle =
                                            [&] {
                                                running = !running;
                                                ++toggles;
                                            },
                                        .single_tick = [&] { ++ticks; }});
    REQUIRE(entries.size() == 2);
    CHECK(entries[0].label == "RUNNING");
    CHECK(entries[0].kind == kinetra::DebugEntryKind::check);
    CHECK(entries[0].depth == 1);
    CHECK(entries[0].active());
    entries[0].action();
    CHECK_MESSAGE((!entries[0].active() && toggles == 1),
                  "RUNNING shows and toggles the application's state");
    CHECK(entries[1].label == "SINGLE TICK");
    CHECK(entries[1].kind == kinetra::DebugEntryKind::button);
    CHECK(entries[1].depth == 1);
    CHECK_MESSAGE(!entries[1].active, "a command has no state");
    entries[1].action();
    CHECK_MESSAGE((ticks == 1 && toggles == 1), "SINGLE TICK runs only its own control");
}

TEST_CASE("sections list every heading in order and the rows of the open one below it") {
    kinetra::DebugFolds folds("LAYERS");
    const auto labels = [&] {
        std::vector<kinetra::DebugEntry> entries;
        kinetra_lab::add_sections(
            entries, folds,
            {{"SIMULATION", [](auto &rows) { rows.push_back({.label = "RUNNING", .depth = 1}); }},
             {"LAYERS",
              [](auto &rows) {
                  rows.push_back({.label = "PATHS", .depth = 1});
                  rows.push_back({.label = "VECTORS", .depth = 1});
              }},
             {"MOTION", [](auto &rows) { rows.push_back({.label = "SPEED", .depth = 1}); }}});
        std::vector<std::string> result;
        for (const auto &entry : entries)
            result.push_back(entry.label);
        return std::pair{result, std::move(entries)};
    };
    auto [open_layers, entries] = labels();
    CHECK(open_layers == std::vector<std::string>{"SIMULATION", "LAYERS", "PATHS", "VECTORS", "MOTION"});
    CHECK(entries[0].kind == kinetra::DebugEntryKind::group);
    CHECK(entries[0].depth == 0);
    CHECK_MESSAGE((entries[1].active() && !entries[0].active()), "only the open section is marked");

    entries[4].action();
    CHECK(labels().first == std::vector<std::string>{"SIMULATION", "LAYERS", "MOTION", "SPEED"});
    folds.section("MOTION").action();
    CHECK_MESSAGE((labels().first == std::vector<std::string>{"SIMULATION", "LAYERS", "MOTION"}),
                  "with every section closed only the headings remain");
}

TEST_CASE("a number argument is the whole text, within its limits") {
    using kinetra_lab::number_argument;
    // Through a run-time value, so the compiler cannot fold the parse.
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
    // What std::stoi and std::stoull let through or answer with their own name.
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

TEST_CASE("a hidden debug menu gets no rows, and builds none") {
    kinetra::DebugMenu menu;
    int built = 0;
    const auto rows = [&] {
        ++built;
        return std::vector<kinetra::DebugEntry>{{.label = "RUNNING"}, {.label = "ZOOM"}};
    };
    menu.visible = false;
    CHECK(kinetra_lab::rows_while_shown(menu, rows).empty());
    CHECK_MESSAGE(built == 0, "a hidden menu takes no click, so its rows are not even built");
    menu.visible = true;
    const auto shown = kinetra_lab::rows_while_shown(menu, rows);
    REQUIRE(shown.size() == 2);
    CHECK(shown[1].label == "ZOOM");
    CHECK(built == 1);
}

TEST_CASE("timed ticks run a frame's ticks once and tell the budget what they cost") {
    kinetra::TickBudget budget(8);
    int runs = 0;
    CHECK(budget.ticks(1) == 8);
    const auto ran = kinetra_lab::timed_ticks(budget, [&] {
        ++runs;
        // Long enough for any clock to see, so the recorded cost is not zero.
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(2);
        while (std::chrono::steady_clock::now() < until) {
        }
        return std::uint64_t{4};
    });
    CHECK(ran == 4);
    CHECK(runs == 1);
    // Four ticks took at least two milliseconds: at least half a millisecond each.
    CHECK(budget.cost() >= 0.0005);
    CHECK_MESSAGE(budget.ticks(0.01) <= 20, "the next frame's ticks follow the measured cost");

    kinetra::TickBudget idle(8);
    CHECK(kinetra_lab::timed_ticks(idle, [] { return std::uint64_t{0}; }) == 0);
    CHECK_MESSAGE(idle.ticks(1) == 8, "a frame without ticks measures nothing");
}

TEST_CASE("a route's start ends where the route first leaves its body") {
    using kinetra::Vec2;
    const std::vector<Vec2> route{{0.25f, 0}, {0.25f, 3}, {5, 3}};
    const auto points = kinetra_lab::route_start({0, 0}, route, 1);
    REQUIRE(points.size() == 3);
    CHECK(points[0].x == 0);
    CHECK(points[0].y == 0);
    CHECK(points[1].x == 0.25f);
    CHECK(points[1].y == 0);
    // On the circle of radius 1: x stays 0.25, y = sqrt(1 - 0.25^2).
    CHECK(points[2].x == doctest::Approx(0.25f));
    CHECK(points[2].y == doctest::Approx(std::sqrt(1 - 0.0625f)));
}

TEST_CASE("a route's start keeps a route that stays inside its body") {
    using kinetra::Vec2;
    const std::vector<Vec2> inside{{2.5f, 2}, {2, 2.5f}};
    const auto points = kinetra_lab::route_start({2, 2}, inside, 1);
    REQUIRE(points.size() == 3);
    CHECK(points.back().x == 2);
    CHECK(points.back().y == 2.5f);
}

TEST_CASE("a route's start stops at the first exit of a route that comes back") {
    using kinetra::Vec2;
    const std::vector<Vec2> out_and_back{{3, 0}, {0, 0.2f}};
    const auto points = kinetra_lab::route_start({0, 0}, out_and_back, 1);
    REQUIRE(points.size() == 2);
    CHECK(points[1].x == doctest::Approx(1));
    CHECK(points[1].y == doctest::Approx(0));
}

TEST_CASE("a route's start ends at a waypoint on its body's edge without repeating it") {
    using kinetra::Vec2;
    const std::vector<Vec2> route{{0, -1}, {0, -4}};
    const auto points = kinetra_lab::route_start({0, 0}, route, 1);
    REQUIRE(points.size() == 2);
    CHECK(points[1].x == 0);
    CHECK(points[1].y == -1);
}

TEST_CASE("a route's start is only its first point without a route or a body") {
    using kinetra::Vec2;
    CHECK(kinetra_lab::route_start({1, 1}, {}, 1).size() == 1);
    CHECK(kinetra_lab::route_start({1, 1}, std::vector<Vec2>{{1.1f, 1}}, 0).size() == 1);
}
