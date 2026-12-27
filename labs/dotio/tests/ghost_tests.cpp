#include "dotio/application.h"
#include "dotio/difficulty.h"
#include "dotio/ghost.h"
#include "dotio/replay.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/camera.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <utility>

using namespace dotio;

namespace {

constexpr std::array<double, 5> uneven{1.0 / 60, 1.0 / 144, 1.0 / 30, 1.0 / 144, 1.0 / 120};

Commands walk(Application &application, int frame, bool shooting) {
    constexpr std::array<kinetra::Vec2, 4> route{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};
    auto &world = application.simulation();
    const auto player = world.get_player().body.position;
    auto target = player + kinetra::Vec2{100, 0};
    float nearest = 800;
    for (const auto &enemy : world.get_enemies())
        if (const float away = kinetra::length(enemy.body.position - player);
            enemy.is_active && away < nearest) {
            nearest = away;
            target = enemy.body.position;
        }
    Commands commands;
    commands.direction = route[static_cast<std::size_t>(frame / 60) % route.size()];
    commands.shoot = shooting && frame % 40 < 20;
    commands.aim = to_world(target);
    return commands;
}

struct Round {
    Application application;
    kinetra::Camera2D camera;
    int frame{};

    explicit Round(std::uint32_t seed, Difficulty difficulty = Difficulty::hard)
        : application(seed, Balance(difficulty)) {
        application.simulation().set_after_death(AfterDeath::wait);
        camera.viewport = {1280, 800};
        camera.pixels_per_unit = 20;
    }
    void step(double seconds, const Commands &commands) {
        application.advance(seconds, commands, camera);
        ++frame;
    }
    void idle(double seconds = 1.0 / 60) { step(seconds, {}); }
};

struct Played {
    OpenedReplay replay;
    std::map<std::uint64_t, kinetra::Vec2> places;
    std::map<std::uint64_t, int> kills;

    kinetra::Vec2 at(double tick) const {
        const auto next = places.lower_bound(static_cast<std::uint64_t>(std::ceil(tick - 1e-9)));
        REQUIRE(next != places.end());
        if (next == places.begin())
            return next->second;
        const auto before = std::prev(next);
        const double share = (tick - double(before->first)) / double(next->first - before->first);
        return kinetra::lerp(before->second, next->second, static_cast<float>(share));
    }
};

Played played(std::uint32_t seed, std::uint64_t ticks, bool shooting = true) {
    Round round(seed);
    ReplayRecorder recorder;
    Played result;
    auto &world = round.application.simulation();
    result.places[0] = world.get_player().body.position + world.world_offset();
    result.kills[0] = 0;
    while (round.application.ticks_total() < ticks && !world.round_over()) {
        recorder.before_frame(round.application, seed, Difficulty::hard);
        const auto was = round.application.ticks_total();
        round.step(uneven[static_cast<std::size_t>(round.frame) % uneven.size()],
                   walk(round.application, round.frame, shooting));
        recorder.after_frame(round.application);
        const auto now = round.application.ticks_total();
        if (now == was)
            continue;
        result.places[now - 1] = *round.application.before_tick().front();
        result.places[now] = *round.application.after_tick().front();
        result.kills[now] = world.round_kills();
    }
    const auto text = recorder.finish(round.application, "2026-12-22");
    REQUIRE(text);
    auto opening = open_replay(*text);
    REQUIRE(opening.replay);
    result.replay = std::move(*opening.replay);
    return result;
}

const Played &best() {
    static const Played run = played(42, 700);
    return run;
}

bool near(kinetra::Vec2 a, kinetra::Vec2 b) {
    return kinetra::length(a - b) < 0.05f;
}

double shown_tick(const Application &live) {
    return std::max(0.0, double(live.ticks_total()) - 1 + live.interpolation());
}

}

TEST_CASE("the ghost stands where the best run stood at the live round's own tick (#1120)") {
    Round live(42);
    Ghost ghost;
    CHECK_FALSE(ghost.shown());
    ghost.start(best().replay);
    CHECK(ghost.best_seconds() == doctest::Approx(double(best().replay.last_tick) / 60));
    for (int frame = 0; frame < 700; ++frame) {
        live.idle(uneven[static_cast<std::size_t>(frame * 3 + 1) % uneven.size()]);
        if (live.application.ticks_total() + 1 >= best().replay.last_tick)
            break;
        ghost.follow(live.application);
        CAPTURE(live.application.ticks_total());
        REQUIRE(ghost.shown());
        REQUIRE(near(ghost.position(), best().at(shown_tick(live.application))));
    }
    CHECK(live.application.ticks_total() > 200);
    CHECK(ghost.trail().points().size() > 10);
    CHECK(near(ghost.trail().points().back(), ghost.position()));
}

TEST_CASE("the ghost stands still in pause, takes one tick with a step and slows with the round (#1120)") {
    Round live(42);
    Ghost ghost;
    ghost.start(best().replay);
    const auto follow = [&] {
        live.idle();
        ghost.follow(live.application);
    };
    for (int frame = 0; frame < 90; ++frame)
        follow();
    auto &time = live.application.time();
    time.set_paused(true);
    follow();
    const auto held = live.application.ticks_total();
    const auto place = ghost.position();
    CHECK(near(place, best().at(double(held))));
    for (int frame = 0; frame < 30; ++frame)
        follow();
    CHECK(live.application.ticks_total() == held);
    CHECK(ghost.position() == place);

    time.request_step();
    follow();
    CHECK(live.application.ticks_total() == held + 1);
    CHECK(near(ghost.position(), best().at(double(held + 1))));

    time.set_paused(false);
    live.application.ups = 15;
    for (int frame = 0; frame < 60; ++frame) {
        follow();
        CAPTURE(frame);
        REQUIRE(ghost.shown());
        REQUIRE(near(ghost.position(), best().at(shown_tick(live.application))));
    }
    CHECK(live.application.ticks_total() < held + 20);
}

TEST_CASE("a ghost that starts late or whose round goes back catches up unseen, a few frames at a time "
          "(#1120)") {
    Round live(42);
    for (int frame = 0; frame < 300; ++frame)
        live.idle();
    const auto late = live.application.ticks_total();
    Ghost ghost;
    ghost.start(best().replay);
    int hidden = 0;
    live.application.time().set_paused(true);
    for (; hidden < 100 && !ghost.shown(); ++hidden) {
        ghost.follow(live.application);
        CHECK(ghost.trail().points().size() <= 1);
    }
    CHECK(ghost.shown());
    CHECK(hidden >= int(late / (Ghost::most_frames * 2)));
    CHECK(near(ghost.position(), best().at(double(late))));

    live.application.restart(42, Balance(Difficulty::hard));
    live.application.time().set_paused(false);
    for (int frame = 0; frame < 30; ++frame)
        live.idle();
    REQUIRE(live.application.ticks_total() < late);
    for (int frame = 0; frame < 30; ++frame)
        ghost.follow(live.application);
    CHECK(ghost.shown());
    CHECK(near(ghost.position(), best().at(shown_tick(live.application))));
}

TEST_CASE("the ghost's bolts are the best run's (#1120)") {
    Round live(42);
    Ghost ghost;
    ghost.start(best().replay);
    ReplayPlayer same(best().replay);
    std::size_t most = 0;
    for (int frame = 0; frame < 300; ++frame) {
        live.idle();
        live.application.time().set_paused(true);
        ghost.follow(live.application);
        live.application.time().set_paused(false);
        while (same.tick() < live.application.ticks_total())
            same.step();
        most = std::max(most, ghost.bolts().size());
        if (same.tick() != live.application.ticks_total())
            continue;
        auto &world = same.shown().simulation();
        std::size_t index = 0;
        for (const auto &bolt : world.get_bolts()) {
            if (!bolt.is_active)
                continue;
            REQUIRE(index < ghost.bolts().size());
            CHECK(near(ghost.bolts()[index++], bolt.body.position + world.world_offset()));
        }
        CHECK(index == ghost.bolts().size());
    }
    CHECK(most > 0);
    CHECK(live.application.simulation().get_bolts().get_size() > 0);
}

TEST_CASE("the kills ahead are the live round's less the best run's at the same tick (#1120)" *
          doctest::test_suite("long")) {
    constexpr std::uint32_t seed = 2;
    const auto killer = played(seed, 3000);
    const auto idler = played(seed, 3000, false);
    REQUIRE_MESSAGE(killer.kills.rbegin()->second > 0, "the shooting run must kill");
    int behind = 0, ahead = 0;
    {
        Round live(seed);
        Ghost ghost;
        ghost.start(killer.replay);
        while (live.application.ticks_total() + 2 < killer.replay.last_tick) {
            live.idle();
            ghost.follow(live.application);
            REQUIRE(ghost.shown());
            const auto at = std::prev(killer.kills.upper_bound(live.application.ticks_total()));
            CHECK(ghost.kills_ahead() == live.application.simulation().round_kills() - at->second);
            behind = std::min(behind, ghost.kills_ahead());
        }
    }
    {
        Round live(seed);
        Ghost ghost;
        ghost.start(idler.replay);
        while (live.application.ticks_total() + 2 < idler.replay.last_tick) {
            live.step(uneven[static_cast<std::size_t>(live.frame) % uneven.size()],
                      walk(live.application, live.frame, true));
            ghost.follow(live.application);
            ahead = std::max(ahead, ghost.kills_ahead());
        }
    }
    CHECK(behind < 0);
    CHECK(ahead > 0);
}

TEST_CASE("the ghost goes when its replay ends (#1120)") {
    Round live(42);
    Ghost ghost;
    const auto run = played(42, 120);
    ghost.start(run.replay);
    while (live.application.ticks_total() < run.replay.last_tick) {
        live.idle();
        ghost.follow(live.application);
        if (live.application.ticks_total() <= run.replay.last_tick)
            CHECK(ghost.shown());
    }
    live.idle();
    live.idle();
    ghost.follow(live.application);
    CHECK_FALSE(ghost.shown());
    CHECK_FALSE(ghost.running());
    CHECK(ghost.bolts().empty());
    CHECK(ghost.trail().points().empty());
}

TEST_CASE("the ghost goes when it no longer plays its own record (#1120)") {
    auto replay = best().replay;
    auto &frames = replay.record.frames;
    REQUIRE(frames.size() > 4);
    auto &wrong = frames[2];
    wrong.state.fingerprint ^= 1;
    const auto parted = wrong.state.tick;
    Round live(42);
    Ghost ghost;
    ghost.start(std::move(replay));
    while (live.application.ticks_total() + 3 < parted) {
        live.idle();
        ghost.follow(live.application);
        CHECK(ghost.shown());
    }
    for (int frame = 0; frame < 6; ++frame) {
        live.idle();
        ghost.follow(live.application);
        if (live.application.ticks_total() >= parted)
            CHECK_FALSE(ghost.shown());
    }
    CHECK_FALSE(ghost.shown());
    CHECK_FALSE(ghost.running());
}

TEST_CASE("the live round is the same with and without its ghost (#1120)") {
    Round with(42), without(42);
    Ghost ghost;
    ghost.start(best().replay);
    for (int frame = 0; frame < 500; ++frame) {
        const auto seconds = uneven[static_cast<std::size_t>(frame) % uneven.size()];
        with.step(seconds, walk(with.application, frame + 90, true));
        ghost.follow(with.application);
        without.step(seconds, walk(without.application, frame + 90, true));
        CAPTURE(frame);
        REQUIRE(with.application.fingerprint() == without.application.fingerprint());
    }
    CHECK(ghost.shown());
}

TEST_CASE("the ghost keeps its place and its trail when the round goes on after a pause (#1120)") {
    for (const double seconds : {1.0 / 60, 1.0 / 144, 1.0 / 240}) {
        CAPTURE(seconds);
        Round live(42);
        Ghost ghost;
        ghost.start(best().replay);
        const auto follow = [&] {
            live.idle(seconds);
            ghost.follow(live.application);
        };
        const auto moves = [&] {
            const auto tick = live.application.ticks_total();
            return kinetra::length(best().at(double(tick)) - best().at(double(tick) - 1)) > 2;
        };
        while (live.application.ticks_total() < 40 || !moves())
            follow();
        const auto tick = live.application.ticks_total();
        live.application.time().set_paused(true);
        follow();
        REQUIRE(near(ghost.position(), best().at(double(tick))));
        const auto place = ghost.position();
        const auto trail = ghost.trail().points().size();
        REQUIRE(trail > 10);
        live.application.time().set_paused(false);
        follow();
        CHECK(ghost.shown());
        CHECK(ghost.trail().points().size() >= trail);
        if (live.application.ticks_total() == tick)
            CHECK(near(ghost.position(), place));
    }
}

TEST_CASE("the ghost keeps its trail over a hitch of half a second (#1120)") {
    Round live(42);
    Ghost ghost;
    ghost.start(best().replay);
    for (int frame = 0; frame < 60; ++frame) {
        live.idle();
        ghost.follow(live.application);
    }
    const auto trail = ghost.trail().points().size();
    REQUIRE(trail > 30);
    live.application.tick_limit = 60;
    const auto before = live.application.ticks_total();
    live.idle(0.5);
    ghost.follow(live.application);
    REQUIRE(live.application.ticks_total() >= before + 29);
    CHECK(ghost.shown());
    CHECK(ghost.trail().points().size() > trail);
}

TEST_CASE("a kill of the best run counts at its own tick, also in a run of long frames (#1120)") {
    constexpr std::uint32_t seed = 7;
    Round run(seed);
    ReplayRecorder recorder;
    while (recorder.marks().kills.empty() && run.application.ticks_total() < 900) {
        recorder.before_frame(run.application, seed, Difficulty::hard);
        run.step(1.0 / 15, walk(run.application, run.frame * 4, true));
        recorder.after_frame(run.application);
    }
    REQUIRE_FALSE(recorder.marks().kills.empty());
    const auto killed = recorder.marks().kills.front();
    const auto text = recorder.finish(run.application, "2026-12-22");
    REQUIRE(text);
    const auto opening = open_replay(*text);
    REQUIRE(opening.replay);
    Round live(seed);
    Ghost ghost;
    ghost.start(*opening.replay);
    while (live.application.ticks_total() < killed) {
        live.idle();
        ghost.follow(live.application);
        const auto tick = live.application.ticks_total();
        CAPTURE(tick);
        CAPTURE(killed);
        REQUIRE(ghost.shown());
        const int best_kills = tick < killed ? 0 : run.application.simulation().round_kills();
        CHECK(ghost.kills_ahead() == live.application.simulation().round_kills() - best_kills);
    }
}

TEST_CASE("the ghost runs on without a jump where the best run's window of the world moved (#1120)") {
    constexpr std::uint32_t seed = 7;
    constexpr kinetra::Vec2 out{-0.4f, -1}, aside{-1, -0.4f};
    Round run(seed, Difficulty::easy);
    ReplayRecorder recorder;
    std::map<std::uint64_t, kinetra::Vec2> places;
    auto &world = run.application.simulation();
    while (run.application.ticks_total() < 1400 && !world.round_over()) {
        recorder.before_frame(run.application, seed, Difficulty::easy);
        run.step(1.0 / 60, {.direction = run.frame / 90 % 3 == 1 ? aside : out});
        recorder.after_frame(run.application);
        places[run.application.ticks_total()] = world.get_player().body.position + world.world_offset();
    }
    REQUIRE(kinetra::length(world.world_offset()) > 0);
    const auto text = recorder.finish(run.application, "2026-12-22");
    REQUIRE(text);
    const auto opening = open_replay(*text);
    REQUIRE(opening.replay);
    Round live(seed, Difficulty::easy);
    live.application.time().set_paused(true);
    Ghost ghost;
    ghost.start(*opening.replay);
    while (live.application.ticks_total() < opening.replay->last_tick) {
        live.application.time().request_step();
        live.idle();
        ghost.follow(live.application);
        const auto tick = live.application.ticks_total();
        CAPTURE(tick);
        REQUIRE(ghost.shown());
        REQUIRE(near(ghost.position(), places.at(tick)));
    }
    CHECK(kinetra::length(live.application.simulation().world_offset()) == 0);
}
