// Dotio's snapshot (SMB-M87/Kinetra#426): a run stored at any frame and restored goes on frame
// for frame as the run does, and a snapshot that is not one is refused.
#include "dotio/application.h"
#include "dotio/snapshot.h"

#include <kinetra/simulation/snapshot.h>
#include <kinetra/view/camera.h>

#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <memory>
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

/// Frame `at` of a scripted run: the player circles, shooting half the time, seen by
/// `view`, which the application moves.
void frame(Application &application, kinetra::Camera2D &view, int at) {
    const float angle = float(at) * 0.01f;
    Commands commands;
    commands.direction = {std::cos(angle), std::sin(angle)};
    commands.shoot = at % 30 < 15;
    commands.aim = view.position + kinetra::Vec2{std::cos(angle * 3), std::sin(angle * 3)} * 10.f;
    application.advance(1.0 / 60, commands, view);
}

/// A run with passing, path wander, the pursuit search and smoothing on, so that every part
/// holds state; `strength` picks the pursuit search's level.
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

} // namespace

TEST_CASE("a dotio snapshot taken at any frame goes on as the run does") {
    // A snapshot every 300 frames, run on 150 frames beside the original, catches the parts in their passing
    // states: enemies streaming in, deciding on another tick than the frame, pursuing in a searched group,
    // recovering, passing each other, and arrows and bolts in flight.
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
    // `text` with the first line that starts with `tag` replaced by `with`.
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
    // Another kind, another version of the world, a state cut short, a fingerprint that does not
    // match, a decision count past its interval, a pool's next slot past its end and a plan
    // outside its window.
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

// The tester's cases (SMB-M87/Kinetra-Lab#1065): edges the scripted run above does not reach.

namespace {

/// The commands of frame `at` with the player walking along a slow circle.
Commands walking(int at) {
    const float angle = float(at) * 0.01f;
    Commands commands;
    commands.direction = {std::cos(angle), std::sin(angle)};
    commands.shoot = at % 30 < 15;
    return commands;
}

/// Runs `run` and `again`, seen by `view`, on `frames` frames beside each other at `elapsed`
/// seconds per frame from frame `from`; each runs as many ticks per frame as the other and
/// they end in the same state.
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

} // namespace

TEST_CASE("a dotio snapshot goes on as the run does at every phase of the decision interval") {
    // The enemies decide on every third tick; a snapshot after 240 to 245 frames of one tick
    // each catches the count to the next decision at each of its values.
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
    // At 45 frames a second a frame is worth one and a third ticks, so the clock owes a part of
    // a tick between frames; a restored run must run its next frames' ticks as the original.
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
    // The last system of the tick off: the fingerprint follows, and the restored run has it off.
    const auto last = GameTick::size - 1;
    run->game_tick().disable(last);
    CHECK(run->fingerprint() != all_on);
    auto again = restored(snapshot_of(*run, 120));
    CHECK(again->systems_off() == run->systems_off());
    CHECK_FALSE(again->game_tick().enabled(last));
    run_on_beside(*run, *again, view, 120, 60, 1.0 / 60);
}

TEST_CASE("storing a dotio run changes nothing in it") {
    // A run stored and fingerprinted on every frame goes on as one that is never stored.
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
