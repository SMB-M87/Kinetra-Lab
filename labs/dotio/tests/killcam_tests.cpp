#include "dotio/application.h"
#include "dotio/difficulty.h"
#include "dotio/killcam.h"
#include "dotio/round.h"
#include "dotio/testing/worlds.h"

#include <kinetra/view/camera.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

using namespace dotio;

namespace {

constexpr std::array<double, 3> frame_seconds{1.0 / 60, 1.0 / 30, 1.0 / 120};

kinetra::Camera2D bot_camera() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = 20;
    return camera;
}

Commands bot(Application &application, int frame) {
    constexpr std::array<kinetra::Vec2, 4> route{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};
    constexpr std::array<kinetra::Vec2, 4> aims{{{4, 1}, {-1, 4}, {-4, -1}, {1, -4}}};
    Commands commands;
    commands.direction = route[static_cast<std::size_t>(frame / 60) % route.size()];
    commands.shoot = frame % 40 < 20;
    commands.aim = to_world(application.simulation().get_player().body.position) +
                   aims[static_cast<std::size_t>(frame / 25) % aims.size()];
    return commands;
}

struct Run {
    Application application;
    Killcam killcam;
    kinetra::Camera2D camera = bot_camera();
    int frame{};

    Run(std::uint32_t seed, Difficulty difficulty) : application(seed, difficulty) {
        application.simulation().set_after_death(AfterDeath::wait);
    }

    void step() {
        killcam.before_frame(application);
        application.advance(frame_seconds[static_cast<std::size_t>(frame) % frame_seconds.size()],
                            bot(application, frame), camera);
        killcam.after_frame(application);
        ++frame;
    }

    bool until_death(int limit) {
        while (frame < limit && !application.simulation().round_over())
            step();
        return application.simulation().round_over() != nullptr;
    }
};

std::uint64_t expected_first(std::uint64_t death) {
    return death > Killcam::window_ticks ? death - Killcam::window_ticks : 0;
}

}

TEST_CASE("the killcam re-runs the run's own last five seconds up to the death tick (#477)" *
          doctest::test_suite("long")) {
    bool long_run = false, short_run = false;
    for (const float health : {1.f, 40.f})
        for (const std::uint32_t seed : {3u, 42u, 77u}) {
            CAPTURE(seed);
            CAPTURE(health);
            Run run(seed, health > 1 ? Difficulty::hard : Difficulty::medium);
            run.application.simulation().get_player().health = health;
            REQUIRE(run.until_death(60 * 300));
            const std::uint64_t death = run.application.ticks_total();
            (death > Killcam::window_ticks ? long_run : short_run) = true;
            REQUIRE(run.killcam.start(run.application));
            CHECK(run.killcam.ready());
            CHECK(run.killcam.last_tick() == death);
            CHECK(run.killcam.first_tick() == expected_first(death));
            CHECK(run.killcam.window_seconds() <= killcam_seconds);
            REQUIRE(run.killcam.shown() != nullptr);
            CHECK(run.killcam.shown()->ticks_total() <= run.killcam.first_tick());
            CHECK(run.killcam.shown()->ticks_total() + 2 >= run.killcam.first_tick());
            int frames = 0;
            while (run.killcam.progress() < 1 && frames < 600) {
                run.killcam.advance(1.0 / 60);
                ++frames;
            }
            CHECK(frames >= int(run.killcam.window_seconds() * 60) - 2);
            CHECK(run.killcam.shown()->ticks_total() == death);
            CHECK(run.killcam.shown()->fingerprint() == run.application.fingerprint());
        }
    CHECK_MESSAGE(long_run, "a death after five seconds shows its last five");
    CHECK_MESSAGE(short_run, "a death within five seconds shows the run from its start");
}

namespace {

bool bends_between_cells(std::span<const kinetra::Vec2> route) {
    for (std::size_t i = 2; i + 1 < route.size(); ++i)
        if (kinetra::length(route[i] - route[i - 1]) < 0.75f * Grid::cell_size)
            return true;
    return false;
}

}

TEST_CASE("the killcam re-runs a death among enemies on rounded routes (#1273)" *
          doctest::test_suite("long")) {
    for (const auto smoothing : {kinetra::PathSmoothing::chaikin, kinetra::PathSmoothing::fillet}) {
        CAPTURE(int(smoothing));
        Run run(42, Difficulty::hard);
        auto &world = run.application.simulation();
        world.get_player().health = 40;
        world.enemy_tuning().wander = WanderMode::path;
        world.enemy_tuning().paths = {.smoothing = smoothing, .pursuit = true};
        bool rounded = false;
        while (run.frame < 60 * 300 && !world.round_over()) {
            run.step();
            for (const auto &enemy : world.get_enemies())
                rounded = rounded || bends_between_cells(enemy.route.route());
        }
        REQUIRE(world.round_over());
        CHECK(rounded);
        REQUIRE(run.killcam.start(run.application));
        CHECK(run.killcam.shown()->simulation().enemy_tuning().paths.smoothing == smoothing);
        for (int i = 0; i < 600 && run.killcam.progress() < 1; ++i)
            run.killcam.advance(1.0 / 60);
        CHECK(run.killcam.shown()->ticks_total() == run.application.ticks_total());
        CHECK(run.killcam.shown()->fingerprint() == run.application.fingerprint());
    }
}

TEST_CASE("the killcam plays again from its first tick after a short hold at the death (#477)") {
    Run run(42, Difficulty::medium);
    run.application.simulation().get_player().health = 1;
    REQUIRE(run.until_death(60 * 120));
    REQUIRE(run.killcam.start(run.application));
    while (run.killcam.progress() < 1)
        run.killcam.advance(1.0 / 60);
    const std::uint64_t death = run.killcam.last_tick();
    for (int frame = 0; frame < 30; ++frame) {
        run.killcam.advance(1.0 / 60);
        CHECK(run.killcam.shown()->ticks_total() == death);
    }
    run.killcam.advance(Killcam::hold_seconds);
    CHECK(run.killcam.progress() < 0.05);
    CHECK(run.killcam.shown()->ticks_total() <= run.killcam.first_tick());
}

TEST_CASE("the killcam keeps a bounded ring of snapshots however long the run (#477)" *
          doctest::test_suite("long")) {
    Run run(7, Difficulty::medium);
    run.application.debug = true;
    run.application.invulnerable = true;
    for (int frame = 0; frame < 60 * 25; ++frame) {
        run.step();
        CHECK(run.killcam.snapshots() <= Killcam::window_ticks / Killcam::snapshot_ticks + 2);
    }
    CHECK_FALSE(run.application.simulation().round_over());
    CHECK(run.killcam.snapshots() >= Killcam::window_ticks / Killcam::snapshot_ticks);
}

TEST_CASE("a death the re-run cannot reach shows no killcam (#477)") {
    Run run(42, Difficulty::medium);
    for (int frame = 0; frame < 120; ++frame)
        run.step();
    run.application.simulation().end_round(DeathCause::arrow, {-1, 0});
    REQUIRE(run.application.simulation().round_over());
    CHECK_FALSE(run.killcam.start(run.application));
    CHECK_FALSE(run.killcam.ready());
    CHECK(run.killcam.shown() == nullptr);
    CHECK(run.killcam.progress() == 0);
}

TEST_CASE("a cleared killcam, or one that saw no frame, has nothing to show (#477)") {
    Run run(42, Difficulty::medium);
    run.application.simulation().get_player().health = 1;
    Killcam unseen;
    REQUIRE(run.until_death(60 * 120));
    CHECK_FALSE(unseen.start(run.application));
    run.killcam.clear();
    CHECK_FALSE(run.killcam.start(run.application));
    CHECK(run.killcam.snapshots() == 0);
}

TEST_CASE("the killcam shows a gift until the tick the player took it (#478)") {
    Run run(42, Difficulty::medium);
    auto &world = run.application.simulation();
    world.add_gift(
        {.kind = GiftKind::mana, .position = world.get_player().body.position + kinetra::Vec2{90, 0}});
    const auto laid = world.gifts().size();
    while (world.gifts().size() == laid && run.frame < 120)
        run.step();
    REQUIRE(world.gifts().size() + 1 == laid);
    const std::uint64_t taken = run.application.ticks_total();
    REQUIRE(taken > 10);
    while (run.application.ticks_total() < taken + 30)
        run.step();
    REQUIRE(run.killcam.start(run.application));
    REQUIRE(run.killcam.shown() != nullptr);
    CHECK(run.killcam.shown()->simulation().gifts().size() == laid);
    std::uint64_t gone = 0;
    while (run.killcam.progress() < 1) {
        run.killcam.advance(1.0 / 60);
        if (gone == 0 && run.killcam.shown()->simulation().gifts().size() < laid)
            gone = run.killcam.shown()->ticks_total();
    }
    CHECK(gone >= taken);
    CHECK(gone <= taken + 2);
}

TEST_CASE("the killcam runs a dropped gift out again, tick by tick (#478)") {
    Run run(42, Difficulty::medium);
    auto &world = run.application.simulation();
    world.add_gift({.kind = GiftKind::mana,
                    .position = world.get_player().body.position + kinetra::Vec2{0, -700},
                    .lasts = 900,
                    .ticks_left = 200});
    const auto left = [](const Simulation &shown) {
        const auto found =
            std::ranges::find_if(shown.gifts(), [](const Gift &gift) { return gift.runs_out(); });
        return found == shown.gifts().end() ? 0 : found->ticks_left;
    };
    const auto expected = [](const Application &shown) {
        return 200 - int(std::min<std::uint64_t>(shown.ticks_total(), 200));
    };
    while (run.application.ticks_total() < 230) {
        run.step();
        REQUIRE(left(world) == expected(run.application));
    }
    REQUIRE(run.killcam.start(run.application));
    CHECK(left(run.killcam.shown()->simulation()) > 0);
    while (run.killcam.progress() < 1) {
        run.killcam.advance(1.0 / 60);
        auto &shown = *run.killcam.shown();
        REQUIRE(left(shown.simulation()) == expected(shown));
    }
    CHECK(left(run.killcam.shown()->simulation()) == 0);
}

TEST_CASE("the killcam shows the player free an ally again, in the same tick (#480)") {
    Run run(42, Difficulty::medium);
    auto &world = run.application.simulation();
    const auto cage = world.cages().all().front();
    world.get_player().body.position = cage.position;
    std::uint64_t freed = 0;
    while (run.application.ticks_total() < 200) {
        run.step();
        if (!freed && world.ally().is_active)
            freed = run.application.ticks_total();
    }
    REQUIRE(freed > 0);
    REQUIRE(run.killcam.start(run.application));
    CHECK_FALSE(run.killcam.shown()->simulation().cages().all().front().opened);
    std::uint64_t shown_free = 0;
    while (run.killcam.progress() < 1) {
        run.killcam.advance(1.0 / 60);
        const auto &shown = run.killcam.shown()->simulation();
        if (!shown_free && shown.ally().is_active)
            shown_free = run.killcam.shown()->ticks_total();
    }
    CHECK(shown_free >= freed);
    CHECK(shown_free <= freed + 2);
    CHECK(run.killcam.shown()->fingerprint() == run.application.fingerprint());
}

TEST_CASE("the killcam shows the hunter come and the touch that ends the round (#479)") {
    std::optional<Run> run;
    for (std::uint32_t seed = 1; seed < 40; ++seed) {
        run.emplace(seed, Difficulty::hard);
        auto &world = run->application.simulation();
        world.settings().active_spawn_limit = 0;
        world.settings().first_hunter_seconds = 13;
        world.get_player().health = 25;
        if (run->until_death(60 * 60) && world.round_over()->cause == DeathCause::hunter)
            break;
    }
    REQUIRE(run->application.simulation().round_over());
    REQUIRE(run->application.simulation().round_over()->cause == DeathCause::hunter);
    REQUIRE(run->killcam.start(run->application));
    int seen = 0;
    while (run->killcam.progress() < 1) {
        run->killcam.advance(1.0 / 60);
        seen += run->killcam.shown()->simulation().hunter() != nullptr;
    }
    CHECK(seen > 30);
    CHECK(run->killcam.shown()->fingerprint() == run->application.fingerprint());
}

TEST_CASE("starting and playing the killcam leaves the live run as it was at the death (#477)" *
          doctest::test_suite("long")) {
    Run run(42, Difficulty::medium);
    run.application.simulation().get_player().health = 3;
    REQUIRE(run.until_death(60 * 300));
    const std::uint64_t fingerprint = run.application.fingerprint();
    const std::uint64_t ticks = run.application.ticks_total();
    REQUIRE(run.killcam.start(run.application));
    for (int frame = 0; frame < 60 * 13; ++frame)
        run.killcam.advance(1.0 / 60);
    CHECK(run.application.ticks_total() == ticks);
    CHECK(run.application.fingerprint() == fingerprint);
    CHECK(run.killcam.shown() != &run.application);
}

TEST_CASE("a run with paused frames and frame hitches still re-runs to its own death (#477)") {
    Run run(77, Difficulty::medium);
    run.application.simulation().get_player().health = 3;
    for (int frame = 0; frame < 60 * 300 && !run.application.simulation().round_over(); ++frame) {
        if (frame % 50 == 10)
            run.application.time().set_paused(true);
        if (frame % 50 == 14)
            run.application.time().set_paused(false);
        run.killcam.before_frame(run.application);
        const double elapsed = frame % 37 == 5 ? 0.2 : frame % 11 == 3 ? 0.0 : 1.0 / 60;
        run.application.advance(elapsed, bot(run.application, frame), run.camera);
        run.killcam.after_frame(run.application);
    }
    REQUIRE(run.application.simulation().round_over());
    REQUIRE(run.killcam.start(run.application));
    run.killcam.advance(killcam_seconds + 1);
    CHECK(run.killcam.shown()->ticks_total() == run.application.ticks_total());
    CHECK(run.killcam.shown()->fingerprint() == run.application.fingerprint());
}

TEST_CASE("after a reset the killcam shows only the new round, from where it began (#477)" *
          doctest::test_suite("long")) {
    Run run(42, Difficulty::medium);
    run.application.debug = true;
    run.application.invulnerable = true;
    for (int frame = 0; frame < 60 * 8; ++frame)
        run.step();
    run.application.invulnerable = false;
    run.application.simulation().reset();
    const std::uint64_t reset_at = run.application.ticks_total();
    run.application.simulation().get_player().health = 1;
    REQUIRE(run.until_death(60 * 600));
    const std::uint64_t death = run.application.ticks_total();
    REQUIRE(death < reset_at + Killcam::window_ticks);
    REQUIRE(run.killcam.start(run.application));
    CHECK(run.killcam.first_tick() == reset_at);
    CHECK(run.killcam.window_seconds() < killcam_seconds);
    run.killcam.advance(killcam_seconds + 1);
    CHECK(run.killcam.shown()->fingerprint() == run.application.fingerprint());
}

TEST_CASE("the killcam's progress only grows within one pass and stays between zero and one (#477)" *
          doctest::test_suite("long")) {
    Run run(3, Difficulty::medium);
    run.application.simulation().get_player().health = 3;
    REQUIRE(run.until_death(60 * 300));
    REQUIRE(run.killcam.start(run.application));
    double last = run.killcam.progress();
    CHECK(last >= 0);
    for (int frame = 0; frame < 60 * 6 && run.killcam.progress() < 1; ++frame) {
        run.killcam.advance(frame % 3 == 0 ? 1.0 / 30 : 1.0 / 144);
        const double progress = run.killcam.progress();
        CHECK(progress >= last);
        CHECK(progress <= 1);
        last = progress;
    }
    CHECK(last == 1);
}

TEST_CASE(
    "no time, negative time or not-a-number moves the killcam, and a long step lands on the death (#477)") {
    Run run(42, Difficulty::medium);
    run.application.simulation().get_player().health = 3;
    REQUIRE(run.until_death(60 * 300));
    REQUIRE(run.killcam.start(run.application));
    run.killcam.advance(1.0);
    const std::uint64_t ticks = run.killcam.shown()->ticks_total();
    const double progress = run.killcam.progress();
    for (const double elapsed : {0.0, -1.0, std::nan("")}) {
        run.killcam.advance(elapsed);
        CHECK(run.killcam.shown()->ticks_total() == ticks);
        CHECK(run.killcam.progress() == progress);
    }
    run.killcam.advance(60.0);
    CHECK(run.killcam.progress() == 1);
    CHECK(run.killcam.shown()->ticks_total() == run.killcam.last_tick());
}

TEST_CASE("a long pause adds no frames to the killcam's log, and the death after it still re-runs (#477)") {
    Run run(42, Difficulty::medium);
    run.application.simulation().get_player().health = 3;
    for (int frame = 0; frame < 60 * 3; ++frame)
        run.step();
    const std::size_t before = run.killcam.frames();
    run.application.time().set_paused(true);
    for (int frame = 0; frame < 144 * 60; ++frame) {
        run.killcam.before_frame(run.application);
        Commands commands = bot(run.application, frame);
        commands.aim = commands.aim + kinetra::Vec2{float(frame % 97) * 0.1f, float(frame % 31) * 0.2f};
        run.camera.viewport = {1280.f + float(frame % 7), 800.f};
        run.application.advance(1.0 / 144, commands, run.camera);
        run.killcam.after_frame(run.application);
        CHECK(run.killcam.frames() <= before + 1);
    }
    run.camera = bot_camera();
    run.application.time().set_paused(false);
    REQUIRE(run.until_death(60 * 300));
    REQUIRE(run.killcam.start(run.application));
    run.killcam.advance(killcam_seconds + 1);
    CHECK(run.killcam.shown()->ticks_total() == run.application.ticks_total());
    CHECK(run.killcam.shown()->fingerprint() == run.application.fingerprint());
}

TEST_CASE("an enemy that appeared during the killcam's window appears there again at its own tick" *
          doctest::test_suite("long")) {
    int appeared = 0;
    for (const std::uint32_t seed : {3u, 42u, 77u}) {
        CAPTURE(seed);
        Run run(seed, Difficulty::hard);
        run.application.simulation().get_player().health = 40;
        REQUIRE(run.until_death(60 * 300));
        REQUIRE(run.killcam.start(run.application));
        const auto &live = run.application;
        const double window = run.killcam.window_seconds() - 0.1;
        while (run.killcam.progress() < 1)
            run.killcam.advance(1.0 / 60);
        auto &shown = *run.killcam.shown();
        for (std::size_t slot = 0; slot < shown.simulation().get_enemies().get_size(); ++slot)
            if (const auto passed = live.seconds_since_arrival(slot); passed && *passed < window) {
                REQUIRE(shown.seconds_since_arrival(slot));
                CHECK(std::abs(*shown.seconds_since_arrival(slot) - *passed) < 1.5 / 60);
                ++appeared;
            }
    }
    CHECK(appeared > 0);
}

TEST_CASE("a death after the fall of a hunter that searched its way has its killcam (#479)") {
    Run run(42, Difficulty::medium);
    auto &world = run.application.simulation();
    run.application.debug = run.application.invulnerable = true;
    dotio::testing::call_hunter(world);
    dotio::testing::send_hunter(world, world.place_of(world.hunts().call()->from));
    while (run.frame < 1200 && !world.hunter_search())
        run.step();
    REQUIRE(world.hunter_search());
    world.hunter()->is_active = false;
    world.get_player().health = 1;
    const auto fell = run.application.ticks_total();
    while (run.application.ticks_total() < fell + Killcam::window_ticks + 2 * Killcam::snapshot_ticks)
        run.step();
    run.application.invulnerable = false;
    REQUIRE(run.until_death(60 * 120));
    REQUIRE_FALSE(world.hunts().slot());
    REQUIRE(run.killcam.start(run.application));
    CHECK(run.killcam.first_tick() > fell);
    run.killcam.advance(killcam_seconds + 1);
    CHECK(run.killcam.shown()->fingerprint() == run.application.fingerprint());
}
