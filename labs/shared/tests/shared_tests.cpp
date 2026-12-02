// Window-free tests for the policy shared by the Lab applications
// (labs/shared/include/kinetra_lab/): the key binding (input.h), the labels and limits of the
// debug-menu rows every application shows (debug.h), the settings rows (settings.h) and
// numbers from the command line (arguments.h). The mechanisms these rows and bindings use
// are Kinetra's and are tested there.
#include "kinetra_lab/arguments.h"
#include "kinetra_lab/debug.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"

#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace {
/// The frame in which `keys` go down together, and are held.
kinetra::Input holding(std::initializer_list<kinetra::Key> keys) {
    kinetra::SyntheticInput input;
    for (auto key : keys)
        input.press(key);
    return input.next_frame();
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

TEST_CASE("Lab's zoom row is ZOOM at depth 0 below a rule, over the engine's zoom control") {
    kinetra::ZoomControl zoom;
    auto row = kinetra_lab::zoom_entry(zoom);
    CHECK(row.label == "ZOOM");
    CHECK(row.depth == 0);
    CHECK(row.rule_above);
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
