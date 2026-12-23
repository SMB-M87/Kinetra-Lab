#include "dotio/application.h"
#include "dotio/snapshot.h"

#include <kinetra/simulation/snapshot.h>
#include <kinetra/view/camera.h>

#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace dotio;

namespace {

std::string state_of(const Application &application) {
    std::ostringstream out;
    application.store(out);
    return out.str();
}

std::string snapshot_of(const Application &application, std::uint64_t at = 0) {
    std::ostringstream out;
    store_snapshot(out, application, at);
    return out.str();
}

std::unique_ptr<Application> restored(const std::string &snapshot) {
    std::istringstream in(snapshot);
    return restored_snapshot(in);
}

kinetra::Camera2D camera() {
    kinetra::Camera2D view;
    view.viewport = {1280, 720};
    view.pixels_per_unit = initial_zoom;
    return view;
}

void frame(Application &application, kinetra::Camera2D &view, int at) {
    const float angle = float(at) * 0.01f;
    Commands commands;
    commands.direction = {std::cos(angle), std::sin(angle)};
    commands.shoot = at % 30 < 15;
    commands.aim = view.position + kinetra::Vec2{std::cos(angle * 3), std::sin(angle * 3)} * 10.f;
    application.advance(1.0 / 60, commands, view);
}

std::unique_ptr<Application> busy_run(std::uint32_t seed, int strength) {
    auto application = std::make_unique<Application>(seed);
    auto &world = application->simulation();
    world.set_passing(true);
    world.enemy_tuning().wander = WanderMode::path;
    world.enemy_tuning().paths.pursuit = true;
    world.enemy_tuning().paths.smoothing = kinetra::PathSmoothing::funnel;
    world.enemy_tuning().strength = strength;
    return application;
}

}

TEST_CASE("a dotio snapshot taken at any frame goes on as the run does" * doctest::test_suite("long")) {
    for (const auto &[seed, strength] : std::vector<std::pair<std::uint32_t, int>>{{42, 0}, {7, 3}}) {
        CAPTURE(seed);
        auto run = busy_run(seed, strength);
        auto view = camera();
        for (int at = 0; at < 1800; ++at) {
            frame(*run, view, at);
            if (at % 150 != 149)
                continue;
            CAPTURE(at);
            auto again = restored(snapshot_of(*run, std::uint64_t(at)));
            auto again_view = view;
            REQUIRE(state_of(*again) == state_of(*run));
            for (int i = 1; i <= 150; ++i) {
                frame(*run, view, at + i);
                frame(*again, again_view, at + i);
            }
            at += 150;
            REQUIRE(again->fingerprint() == run->fingerprint());
            REQUIRE(state_of(*again) == state_of(*run));
        }
    }
}

TEST_CASE("a new dotio run stores and restores before its first tick") {
    const auto run = busy_run(5, 1);
    const auto again = restored(snapshot_of(*run));
    CHECK(again->fingerprint() == run->fingerprint());
    CHECK(state_of(*again) == state_of(*run));
}

TEST_CASE("a dotio snapshot restores with every path smoothing the tuning accepts" *
          doctest::test_suite("long")) {
    for (int value = int(kinetra::PathSmoothing::none); value <= int(kinetra::PathSmoothing::fillet);
         ++value) {
        CAPTURE(value);
        auto run = busy_run(3, 1);
        run->simulation().enemy_tuning().paths.smoothing = kinetra::PathSmoothing(value);
        auto view = camera();
        for (int at = 0; at < 60; ++at)
            frame(*run, view, at);
        auto again = restored(snapshot_of(*run, 59));
        CHECK(again->simulation().enemy_tuning().paths.smoothing == kinetra::PathSmoothing(value));
        REQUIRE(state_of(*again) == state_of(*run));
        auto again_view = view;
        for (int at = 60; at < 120; ++at) {
            frame(*run, view, at);
            frame(*again, again_view, at);
        }
        CHECK(again->fingerprint() == run->fingerprint());
        CHECK(state_of(*again) == state_of(*run));
    }
}

namespace {
std::unique_ptr<Application> hunted_run(kinetra::Camera2D &view, int strength = 3) {
    auto run = busy_run(7, strength);
    for (int at = 0; at < 3600; ++at) {
        frame(*run, view, at);
        const auto plan = run->simulation().expected_pursuit();
        if (plan && plan->pursuers.size() >= std::size_t(strength > 1 ? 2 : 1) && plan->player.size() > 1)
            return run;
    }
    return nullptr;
}
}

TEST_CASE("a dotio snapshot keeps the expected pursuit, who moves and in which round") {
    auto view = camera();
    const auto run = hunted_run(view);
    REQUIRE(run);
    const auto again = restored(snapshot_of(*run));
    CHECK(again->simulation().expected_pursuit() == run->simulation().expected_pursuit());
    REQUIRE(again->simulation().pursuit_group());
    CHECK(again->simulation().pursuit_group()->slots == run->simulation().pursuit_group()->slots);
    CHECK(again->simulation().pursuit_group()->goals == run->simulation().pursuit_group()->goals);
    CHECK(state_of(*again) == state_of(*run));
}

TEST_CASE("a dotio snapshot restores after the maze moved under a plan") {
    auto view = camera();
    const auto run = hunted_run(view);
    REQUIRE(run);
    auto &world = run->simulation();
    world.get_player().body.position.x += Grid::cell_size * 40;
    REQUIRE(world.stream_around_player() != kinetra::Vec2{});
    CHECK_FALSE(world.expected_pursuit());
    const auto again = restored(snapshot_of(*run));
    CHECK(state_of(*again) == state_of(*run));
}

TEST_CASE("a dotio run restored in a hunt expects the same pursuit as the first run, frame by frame") {
    for (const int strength : {1, 2, 4}) {
        CAPTURE(strength);
        auto view = camera();
        const auto run = hunted_run(view, strength);
        REQUIRE(run);
        const auto again = restored(snapshot_of(*run));
        auto again_view = view;
        int planned = 0;
        for (int at = 0; at < 240; ++at) {
            CAPTURE(at);
            const auto expected = run->simulation().expected_pursuit();
            REQUIRE(again->simulation().expected_pursuit() == expected);
            planned += expected.has_value();
            frame(*run, view, at);
            frame(*again, again_view, at);
        }
        CHECK(planned > 5);
        CHECK(state_of(*again) == state_of(*run));
    }
}

TEST_CASE("a dotio snapshot restores after the player left the plan's window and nobody hunts any more") {
    auto view = camera();
    const auto run = hunted_run(view);
    REQUIRE(run);
    auto &world = run->simulation();
    for (auto &enemy : world.get_enemies())
        enemy.is_active = false;
    const auto from = Grid::cell_of(world.get_player().body.position);
    world.grid().fill(1);
    world.grid().set_cell(from.row, from.column, 0);
    world.plan_pursuits();
    CHECK_FALSE(world.pursuit_group());
    CHECK_FALSE(world.expected_pursuit());
    const auto again = restored(snapshot_of(*run));
    CHECK_FALSE(again->simulation().expected_pursuit());
    CHECK(state_of(*again) == state_of(*run));
}

TEST_CASE("a dotio snapshot refuses a hunting group that its plan does not know") {
    auto view = camera();
    const auto run = hunted_run(view);
    REQUIRE(run);
    const auto text = snapshot_of(*run);
    const auto with_line = [&text](const std::string &tag, const std::string &line) {
        auto changed = text;
        const auto at = changed.find("\n" + tag + " ");
        REQUIRE(at != std::string::npos);
        const auto start = at + 1;
        return changed.replace(start, changed.find('\n', start) - start, line);
    };
    const auto slots = run->simulation().pursuit_group()->slots;
    std::string repeated = "pursuit.group_slots " + std::to_string(slots.size());
    for (std::size_t i = 0; i < slots.size(); ++i)
        repeated += " " + std::to_string(slots.front());
    std::string fewer = "pursuit.group_slots " + std::to_string(slots.size() - 1);
    for (std::size_t i = 1; i < slots.size(); ++i)
        fewer += " " + std::to_string(slots[i]);
    for (const auto &damaged : {repeated, fewer}) {
        CAPTURE(damaged);
        CHECK_THROWS_WITH_AS(restored(with_line("pursuit.group_slots", damaged)),
                             doctest::Contains("a pursuit plan"), std::runtime_error);
    }
}

TEST_CASE("a dotio snapshot refuses an expected line that fits no plan") {
    auto view = camera();
    const auto run = hunted_run(view);
    REQUIRE(run);
    const auto text = snapshot_of(*run);
    const auto replaced = [&text](const std::string &from, const std::string &to) {
        auto changed = text;
        const auto at = changed.find(from);
        REQUIRE(at != std::string::npos);
        return changed.replace(at, from.size(), to);
    };
    const auto start = text.find("pursuit.move ");
    REQUIRE(start != std::string::npos);
    const auto first = text.substr(start, text.find('\n', start) - start);
    REQUIRE(first.starts_with("pursuit.move 0 1 "));
    const auto vertex = first.substr(std::string("pursuit.move 0 1 ").size());
    for (const std::string &damaged : {"pursuit.move 9 1 " + vertex, "pursuit.move 0 0 " + vertex,
                                       "pursuit.move 0 7 " + vertex, std::string("pursuit.move 0 1 4000")}) {
        CAPTURE(damaged);
        CHECK_THROWS_WITH_AS(restored(replaced(first, damaged)), doctest::Contains("a pursuit plan"),
                             std::runtime_error);
    }
}

TEST_CASE("a dotio snapshot refuses a path smoothing that does not exist (#1273)") {
    auto run = busy_run(3, 1);
    for (const int value : {-1, int(kinetra::PathSmoothing::fillet) + 1}) {
        CAPTURE(value);
        run->simulation().enemy_tuning().paths.smoothing = kinetra::PathSmoothing(value);
        const auto text = snapshot_of(*run);
        const auto reason = "Unknown choice " + std::to_string(value) + " on state line 'tuning'";
        CHECK_THROWS_WITH_AS(restored(text), doctest::Contains(reason.c_str()), std::runtime_error);
    }
}

TEST_CASE("a dotio snapshot keeps the search's weights, and today's weights leave its text as it was (#248)" *
          doctest::test_suite("long")) {
    const auto words = [](const std::string &text) {
        const auto from = text.find("\npursuit ") + 1;
        std::istringstream line(text.substr(from, text.find('\n', from) - from));
        std::size_t count = 0;
        for (std::string word; line >> word;)
            ++count;
        return count;
    };
    const auto played = [](std::optional<kinetra::PursuitWeights> weights, int frames) {
        auto run = busy_run(7, 3);
        auto level = strength_levels[3];
        if (weights)
            level.set_weights(*weights);
        run->simulation().override_strength_level(level);
        auto view = camera();
        for (int at = 0; at < frames; ++at)
            frame(*run, view, at);
        return run;
    };
    const kinetra::PursuitWeights other{.territory = 4, .exits = 16, .distance = 1};
    CHECK(snapshot_of(*played(pursuit_weights, 600)) == snapshot_of(*played(std::nullopt, 600)));
    CHECK(words(snapshot_of(*played(other, 0))) == words(snapshot_of(*played(std::nullopt, 0))) + 3);
    const auto own = played(other, 600);
    const auto text = snapshot_of(*own, 600);
    auto again = restored(text);
    REQUIRE(state_of(*again) == state_of(*own));
    auto view = camera();
    auto again_view = view;
    for (int at = 600; at < 1200; ++at) {
        frame(*own, view, at);
        frame(*again, again_view, at);
    }
    CHECK(again->fingerprint() == own->fingerprint());
    CHECK(state_of(*again) == state_of(*own));

    for (const std::string damaged : {" 0 0 0", " -1 16 1", " 4 1001 1"}) {
        CAPTURE(damaged);
        auto broken = text;
        broken.replace(broken.find(" 4 16 1", broken.find("\npursuit ")), 7, damaged);
        CHECK_THROWS_WITH_AS(restored(broken), doctest::Contains("pursuit weights"), std::runtime_error);
    }
}

TEST_CASE(
    "a dotio snapshot writes a level without weights of its own as before weights could be set (#248)") {
    const auto line = [](const std::optional<StrengthLevel> &level) {
        auto run = busy_run(5, 2);
        run->simulation().override_strength_level(level);
        const auto text = snapshot_of(*run);
        CHECK(state_of(*restored(text)) == state_of(*run));
        const auto from = text.find("\npursuit ") + 1;
        return text.substr(from, text.find('\n', from) - from);
    };
    auto level = strength_levels[4];
    CHECK(line(std::nullopt).ends_with(" 0 0 0 0"));
    CHECK(line(level).ends_with(" 0 1 4 3000 3 0 0 0 0"));
    level.set_weights({.territory = 0, .exits = 0, .distance = 7});
    CHECK(line(level).ends_with(" 0 2 4 3000 3 0 0 0 0 7 0 0"));
}

TEST_CASE("a dotio snapshot keeps the weights a plan was made with apart from those set since (#248)" *
          doctest::test_suite("long")) {
    auto run = busy_run(7, 3);
    auto planned = strength_levels[3];
    planned.set_weights({.territory = 4, .exits = 16, .distance = 1});
    run->simulation().override_strength_level(planned);
    auto view = camera();
    const std::string weights = " 4 16 1";
    const auto times_stored = [&weights](const std::string &text) {
        const auto start = text.find("\npursuit ") + 1;
        const auto line = text.substr(start, text.find('\n', start) - start);
        int times = 0;
        for (auto at = line.find(weights); at != std::string::npos; at = line.find(weights, at + 1))
            ++times;
        return times;
    };
    int saved = 0;
    while (saved < 600 || (saved < 1200 && times_stored(snapshot_of(*run, std::uint64_t(saved))) < 2))
        frame(*run, view, saved++);
    auto next = planned;
    next.set_weights({.territory = 0, .exits = 0, .distance = 1000});
    for (const auto &level :
         {std::optional<StrengthLevel>{}, std::optional(strength_levels[3]), std::optional(next)}) {
        CAPTURE(level.has_value());
        run->simulation().override_strength_level(level);
        const auto text = snapshot_of(*run, std::uint64_t(saved));
        REQUIRE_MESSAGE(times_stored(text) == 1, "The run has no plan made with the weights to keep");
        auto live = restored(text);
        auto again = restored(snapshot_of(*live, std::uint64_t(saved)));
        CHECK(state_of(*live) == state_of(*run));
        auto live_view = view;
        auto again_view = view;
        for (int at = saved; at < saved + 300; ++at) {
            frame(*live, live_view, at);
            frame(*again, again_view, at);
        }
        CHECK(state_of(*again) == state_of(*live));
    }
    auto unknown = snapshot_of(*run, std::uint64_t(saved));
    const auto at = unknown.find(" 2 3 2000 3 0 0 0 0 1000", unknown.find("\npursuit "));
    REQUIRE(at != std::string::npos);
    unknown.replace(at, 2, " 3");
    CHECK_THROWS_WITH_AS(restored(unknown), doctest::Contains("Unknown choice 3"), std::runtime_error);
}

TEST_CASE("the dotio fingerprint changes with what decides how the run goes on") {
    auto run = busy_run(3, 0);
    auto view = camera();
    frame(*run, view, 0);
    const auto before = run->fingerprint();
    frame(*run, view, 1);
    CHECK(run->fingerprint() != before);
}

TEST_CASE("a dotio snapshot refuses what is not one, and a state that does not fit") {
    auto run = busy_run(9, 2);
    auto view = camera();
    for (int at = 0; at < 200; ++at)
        frame(*run, view, at);
    const auto text = snapshot_of(*run, 200);
    CHECK_NOTHROW(restored(text));
    const auto changed = [&](const std::string &tag, const std::string &with) {
        std::istringstream lines(text);
        std::string result;
        bool done = false;
        for (std::string line; std::getline(lines, line);) {
            const bool match = !done && line.rfind(tag + ' ', 0) == 0;
            result += (match ? with : line) + '\n';
            done = done || match;
        }
        REQUIRE(done);
        return result;
    };
    CHECK_THROWS_AS(restored(changed("kinetra-snapshot",
                                     "kinetra-snapshot 1 demo 1 tick 200 fingerprint 0000000000000000")),
                    std::runtime_error);
    CHECK_THROWS_AS(restored(changed("dotio-state", "dotio-state 999 9 0")), std::runtime_error);
    CHECK_THROWS_AS(restored(text.substr(0, text.size() / 2)), std::runtime_error);
    CHECK_THROWS_WITH_AS(
        restored(changed("kinetra-snapshot", "kinetra-snapshot 1 dotio " + std::to_string(snapshot_version) +
                                                 " tick 200 fingerprint 0123456789abcdef")),
        "Restored dotio state at tick 200 does not match its stored fingerprint", std::runtime_error);
    CHECK_THROWS_AS(restored(changed("decide", "decide 3 0")), std::runtime_error);
    CHECK_THROWS_AS(restored(changed("arrows", "arrows 666")), std::runtime_error);
    CHECK_THROWS_AS(restored(changed("pursuit.line", "pursuit.line 1 999999")), std::runtime_error);
}

TEST_CASE("a dotio snapshot without both the full-table flag and the hunting group is refused by its version "
          "(#1411)") {
    const Application run(9);
    const auto text = snapshot_of(run);
    const auto as_version = [&](std::uint32_t older, const std::string &tag) {
        const auto version = text.find(tag);
        REQUIRE(version != std::string::npos);
        const auto from = version + tag.size();
        return text.substr(0, from) + std::to_string(older) + text.substr(text.find(' ', from));
    };
    CHECK_NOTHROW(restored(text));
    REQUIRE(snapshot_version == 3);
    for (const std::uint32_t older : {1u, 2u}) {
        CAPTURE(older);
        const auto refusal = "version " + std::to_string(older) + " is not supported, only 3";
        CHECK_THROWS_WITH_AS(restored(as_version(older, "kinetra-snapshot 1 dotio ")),
                             doctest::Contains(("Dotio snapshot " + refusal).c_str()), std::runtime_error);
        CHECK_THROWS_WITH_AS(restored(as_version(older, "dotio-state ")),
                             doctest::Contains(("Invalid dotio state: " + refusal).c_str()),
                             std::runtime_error);
    }
}

namespace {

Commands walking(int at) {
    const float angle = float(at) * 0.01f;
    Commands commands;
    commands.direction = {std::cos(angle), std::sin(angle)};
    commands.shoot = at % 30 < 15;
    return commands;
}

void run_on_beside(Application &run, Application &again, const kinetra::Camera2D &view, int from, int frames,
                   double elapsed) {
    auto view_run = view;
    auto view_again = view;
    for (int i = 1; i <= frames; ++i) {
        CAPTURE(i);
        run.advance(elapsed, walking(from + i), view_run);
        again.advance(elapsed, walking(from + i), view_again);
        REQUIRE(again.ticks_run() == run.ticks_run());
    }
    REQUIRE(again.fingerprint() == run.fingerprint());
    REQUIRE(state_of(again) == state_of(run));
}

}

TEST_CASE("a dotio snapshot goes on as the run does at every phase of the decision interval" *
          doctest::test_suite("long")) {
    for (int at = 240; at < 246; ++at) {
        CAPTURE(at);
        auto run = busy_run(42, 1);
        auto view = camera();
        for (int i = 0; i < at; ++i)
            run->advance(1.0 / 60, walking(i), view);
        auto again = restored(snapshot_of(*run, std::uint64_t(at)));
        run_on_beside(*run, *again, view, at, 20, 1.0 / 60);
    }
}

TEST_CASE("a dotio snapshot keeps the run clock's fraction of a tick at an uneven frame time") {
    for (int at = 60; at < 63; ++at) {
        CAPTURE(at);
        auto run = busy_run(11, 0);
        auto view = camera();
        for (int i = 0; i < at; ++i)
            run->advance(1.0 / 45, walking(i), view);
        auto again = restored(snapshot_of(*run, std::uint64_t(at)));
        run_on_beside(*run, *again, view, at, 30, 1.0 / 45);
    }
}

TEST_CASE("a dotio snapshot of a run on the old routes goes on with them, not with the default (#247)") {
    auto run = std::make_unique<Application>(5, Difficulty::hard);
    run->simulation().enemy_tuning().paths = cell_by_cell_paths;
    auto smoothed = std::make_unique<Application>(5, Difficulty::hard);
    auto view = camera(), smoothed_view = camera();
    for (int at = 0; at < 600; ++at) {
        frame(*run, view, at);
        frame(*smoothed, smoothed_view, at);
    }
    REQUIRE(state_of(*run) != state_of(*smoothed));
    auto again = restored(snapshot_of(*run, 600));
    auto smoothed_again = restored(snapshot_of(*smoothed, 600));
    CHECK(again->simulation().enemy_tuning().paths == cell_by_cell_paths);
    CHECK(smoothed_again->simulation().enemy_tuning().paths == PathSettings{});
    auto again_view = view, smoothed_again_view = smoothed_view;
    for (int at = 600; at < 900; ++at) {
        frame(*run, view, at);
        frame(*again, again_view, at);
        frame(*smoothed, smoothed_view, at);
        frame(*smoothed_again, smoothed_again_view, at);
    }
    CHECK(state_of(*again) == state_of(*run));
    CHECK(state_of(*smoothed_again) == state_of(*smoothed));
}

TEST_CASE("a dotio snapshot keeps the systems that are switched off") {
    auto run = busy_run(3, 0);
    auto view = camera();
    for (int at = 0; at < 120; ++at)
        run->advance(1.0 / 60, walking(at), view);
    const auto all_on = run->fingerprint();
    const auto last = GameTick::size - 1;
    run->game_tick().disable(last);
    CHECK(run->fingerprint() != all_on);
    auto again = restored(snapshot_of(*run, 120));
    CHECK(again->systems_off() == run->systems_off());
    CHECK_FALSE(again->game_tick().enabled(last));
    run_on_beside(*run, *again, view, 120, 60, 1.0 / 60);
}

TEST_CASE("storing a dotio run changes nothing in it" * doctest::test_suite("long")) {
    auto stored = busy_run(42, 3);
    auto plain = busy_run(42, 3);
    auto view_stored = camera();
    auto view_plain = camera();
    for (int at = 0; at < 400; ++at) {
        stored->advance(1.0 / 60, walking(at), view_stored);
        plain->advance(1.0 / 60, walking(at), view_plain);
        (void)snapshot_of(*stored, std::uint64_t(at));
    }
    CHECK(stored->fingerprint() == plain->fingerprint());
    CHECK(state_of(*stored) == state_of(*plain));
}

TEST_CASE("a dotio snapshot after a restart keeps the new seed and difficulty") {
    auto run = busy_run(1, 0);
    auto view = camera();
    for (int at = 0; at < 90; ++at)
        run->advance(1.0 / 60, walking(at), view);
    run->restart(1234, Balance(Difficulty::hard));
    for (int at = 0; at < 150; ++at)
        run->advance(1.0 / 60, walking(at), view);
    auto again = restored(snapshot_of(*run, 150));
    CHECK(again->simulation().seed() == 1234);
    CHECK(again->simulation().difficulty_settings().name == "HARD");
    run_on_beside(*run, *again, view, 150, 150, 1.0 / 60);
}

TEST_CASE("a copy of a dotio run goes on as the run does, and still does when the run is gone" *
          doctest::test_suite("long")) {
    for (const int strength : {0, 2})
        for (const int at : {0, 91, 240}) {
            CAPTURE(strength);
            CAPTURE(at);
            auto run = busy_run(42, strength);
            auto view = camera();
            for (int i = 0; i < at; ++i)
                frame(*run, view, i);
            auto copy = run->copy();
            auto copy_view = view;
            CHECK(state_of(*copy) == state_of(*run));
            for (int i = at; i < at + 60; ++i) {
                frame(*run, view, i);
                frame(*copy, copy_view, i);
            }
            CHECK(state_of(*copy) == state_of(*run));
            auto second = copy->copy();
            auto second_view = copy_view;
            for (int i = at + 60; i < at + 120; ++i)
                frame(*run, view, i);
            const auto expected = state_of(*run);
            run.reset();
            copy.reset();
            for (int i = at + 60; i < at + 120; ++i)
                frame(*second, second_view, i);
            CHECK(state_of(*second) == expected);
        }
}

TEST_CASE("what happens in a copy of a dotio run leaves the run alone") {
    auto run = busy_run(7, 2);
    auto view = camera();
    for (int i = 0; i < 120; ++i)
        frame(*run, view, i);
    const auto before = state_of(*run);
    auto copy = run->copy();
    auto copy_view = view;
    for (int i = 120; i < 240; ++i)
        frame(*copy, copy_view, i);
    CHECK(state_of(*copy) != before);
    CHECK(state_of(*run) == before);
}

TEST_CASE("a copy that rolls its dice anew plays another future in the same maze") {
    auto run = busy_run(7, 0);
    auto view = camera();
    for (int i = 0; i < 60; ++i)
        frame(*run, view, i);
    const auto future = [&](std::uint32_t dice) {
        auto copy = run->copy();
        copy->simulation().roll_anew(dice);
        CHECK(copy->simulation().seed() == run->simulation().seed());
        CHECK(copy->simulation().terrain_cell(40, 40) == run->simulation().terrain_cell(40, 40));
        auto copy_view = view;
        for (int i = 60; i < 240; ++i)
            frame(*copy, copy_view, i);
        return copy->fingerprint();
    };
    CHECK(future(1) == future(1));
    CHECK(future(1) != future(2));
}
