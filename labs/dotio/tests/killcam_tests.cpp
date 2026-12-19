#include "dotio/application.h"
#include "dotio/difficulty.h"
#include "dotio/killcam.h"
#include "dotio/round.h"

#include <kinetra/view/camera.h>

#include <doctest/doctest.h>

#include <array>
#include <cstdint>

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

TEST_CASE("the killcam re-runs the run's own last five seconds up to the death tick (#477)") {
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

TEST_CASE("the killcam keeps a bounded ring of snapshots however long the run (#477)") {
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
