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
    CHECK_THROWS_AS(restored(changed("dotio-state", "dotio-state 2")), std::runtime_error);
    CHECK_THROWS_AS(restored(text.substr(0, text.size() / 2)), std::runtime_error);
    CHECK_THROWS_AS(restored(changed("kinetra-snapshot",
                                     "kinetra-snapshot 1 dotio 1 tick 200 fingerprint 0123456789abcdef")),
                    std::runtime_error);
    CHECK_THROWS_AS(restored(changed("decide", "decide 3 0")), std::runtime_error);
    CHECK_THROWS_AS(restored(changed("arrows", "arrows 666")), std::runtime_error);
    CHECK_THROWS_AS(restored(changed("pursuit.line", "pursuit.line 1 999999")), std::runtime_error);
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
