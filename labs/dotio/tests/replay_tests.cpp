#include "dotio/application.h"
#include "dotio/difficulty.h"
#include "dotio/replay.h"
#include "dotio/round.h"

#include <kinetra/view/camera.h>

#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>

using namespace dotio;

namespace {

constexpr std::array<double, 5> frame_seconds{1.0 / 60, 1.0 / 144, 1.0 / 30, 1.0 / 144, 1.0 / 120};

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

struct Live {
    std::uint32_t seed;
    Difficulty difficulty;
    Application application;
    ReplayRecorder recorder;
    kinetra::Camera2D camera;
    int frame{};
    double fixed_seconds{};

    Live(std::uint32_t chosen_seed, Difficulty chosen_difficulty)
        : seed(chosen_seed), difficulty(chosen_difficulty),
          application(chosen_seed, Balance(chosen_difficulty)) {
        application.simulation().set_after_death(AfterDeath::wait);
        camera.viewport = {1280, 800};
        camera.pixels_per_unit = 20;
    }

    void step() {
        if (frame == 300)
            camera.viewport = {900, 1400};
        recorder.before_frame(application, seed, difficulty);
        const auto seconds = fixed_seconds > 0
                                 ? fixed_seconds
                                 : frame_seconds[static_cast<std::size_t>(frame) % frame_seconds.size()];
        application.advance(seconds, bot(application, frame), camera);
        recorder.after_frame(application);
        ++frame;
    }

    void until_death(int limit) {
        while (frame < limit && !application.simulation().round_over())
            step();
    }
};

std::string played_run(std::uint32_t seed, Difficulty difficulty, Live **kept = nullptr) {
    static std::optional<Live> live;
    live.emplace(seed, difficulty);
    live->until_death(60 * 300);
    REQUIRE(live->application.simulation().round_over());
    auto text = live->recorder.finish(live->application, "2026-12-20");
    REQUIRE(text);
    if (kept)
        *kept = &*live;
    return *text;
}

OpenedReplay opened(const std::string &text) {
    auto opening = open_replay(text);
    INFO(opening.refusal);
    REQUIRE(opening.replay);
    return std::move(*opening.replay);
}

void play_to_end(ReplayPlayer &player) {
    player.seek(player.replay().last_tick);
    for (int i = 0; i < 1000 && !player.finished(); ++i)
        player.advance(0);
}

}

TEST_CASE("a recorded run replays to the same end, frame by frame (#477)") {
    for (const std::uint32_t seed : {3u, 42u}) {
        CAPTURE(seed);
        Live *live = nullptr;
        const auto text = played_run(seed, Difficulty::hard, &live);
        auto replay = opened(text);
        CHECK(replay.seed == seed);
        CHECK(replay.difficulty == Difficulty::hard);
        CHECK(replay.date == "2026-12-20");
        CHECK(replay.kills == live->application.simulation().round_kills());
        CHECK(replay.marks == live->recorder.marks());
        CHECK_FALSE(replay.marks.hits.empty());
        CHECK(replay.last_tick == live->application.ticks_total());
        ReplayPlayer player(std::move(replay));
        play_to_end(player);
        CHECK_FALSE(player.divergence());
        CHECK(player.finished());
        CHECK(player.tick() == live->application.ticks_total());
        CHECK(player.shown().fingerprint() == live->application.fingerprint());
        CHECK(player.shown().simulation().round_over());
        CHECK(player.progress() == doctest::Approx(1.0));
    }
}

TEST_CASE("a replay plays the same at any speed and after any seek (#477)") {
    const auto text = played_run(42, Difficulty::hard);
    ReplayPlayer straight(opened(text));
    const auto middle = (straight.replay().first_tick + straight.replay().last_tick) / 2;
    straight.seek(middle);
    while (straight.seeking())
        straight.advance(0);
    const auto at = straight.tick();
    const auto print = straight.shown().fingerprint();
    CHECK(at >= middle);

    ReplayPlayer jumping(opened(text));
    play_to_end(jumping);
    jumping.seek(middle);
    while (jumping.seeking())
        jumping.advance(0);
    CHECK(jumping.tick() == at);
    CHECK(jumping.shown().fingerprint() == print);

    jumping.step();
    const auto next_tick = jumping.tick();
    const auto next_print = jumping.shown().fingerprint();
    CHECK(next_tick > at);
    jumping.step_back();
    CHECK(jumping.tick() == at);
    CHECK(jumping.shown().fingerprint() == print);
    jumping.step();
    CHECK(jumping.tick() == next_tick);
    CHECK(jumping.shown().fingerprint() == next_print);

    ReplayPlayer fast(opened(text));
    fast.set_speed(100);
    CHECK(fast.speed() == 8.0);
    fast.set_speed(0);
    CHECK(fast.speed() == 0.25);
    fast.set_speed(4);
    fast.set_playing(true);
    for (int i = 0; i < 100000 && !fast.finished(); ++i)
        fast.advance(1.0 / 60);
    CHECK_FALSE(fast.divergence());
    CHECK_FALSE(fast.playing());
    play_to_end(straight);
    CHECK(fast.shown().fingerprint() == straight.shown().fingerprint());
}

TEST_CASE("a replay of another kind, version or a damaged one is refused with its reason (#477)") {
    const auto text = played_run(3, Difficulty::legendary);
    CHECK(open_replay("").refusal.starts_with("Not a Dotio replay: "));
    CHECK(open_replay("hello\n").refusal.starts_with("Not a Dotio replay: "));

    auto other_kind = text;
    other_kind.replace(other_kind.find("dotio-replay"), 12, "dotio");
    CHECK(open_replay(other_kind).refusal.starts_with("Not a Dotio replay: "));

    auto other_version = text;
    other_version.replace(other_version.find("dotio-replay 1"), 14, "dotio-replay 7");
    CHECK(open_replay(other_version).refusal ==
          "Made by Dotio replay version 7; this Dotio plays version 1.");
    CHECK(replay_refusal_of_version(7) == "Made by Dotio replay version 7; this Dotio plays version 1.");

    auto cut = text.substr(0, text.size() / 2);
    CHECK(open_replay(cut).refusal.starts_with("Not a Dotio replay: "));

    auto no_difficulty = text;
    no_difficulty.replace(no_difficulty.find("config difficulty"), 17, "config hardness");
    CHECK(open_replay(no_difficulty).refusal == "Not a Dotio replay: it names no difficulty.");
}

TEST_CASE("a replay whose run no longer plays the same reports where it parted (#477)") {
    auto replay = opened(played_run(42, Difficulty::hard));
    auto &frames = replay.record.frames;
    REQUIRE(frames.size() > 4);
    frames[frames.size() / 2].state.fingerprint ^= 1;
    ReplayPlayer player(std::move(replay));
    play_to_end(player);
    REQUIRE(player.divergence());
    CHECK(player.divergence()->frame);
    CHECK(player.finished());
    CHECK(player.tick() < player.replay().last_tick);
}

TEST_CASE("an aided run keeps no replay, and a restart starts a new one (#477)") {
    Live live(42, Difficulty::legendary);
    for (int i = 0; i < 120; ++i)
        live.step();
    CHECK(live.recorder.recording());
    live.application.debug = true;
    live.step();
    live.application.debug = false;
    CHECK_FALSE(live.recorder.recording());
    CHECK(live.recorder.why_dropped() == "No replay: the debug menu was on.");
    live.until_death(60 * 300);
    CHECK_FALSE(live.recorder.finish(live.application, "2026-12-20"));

    live.application.restart(42, Balance(Difficulty::legendary));
    live.frame = 0;
    live.until_death(60 * 300);
    CHECK(live.recorder.why_dropped().empty());
    const auto text = live.recorder.finish(live.application, "2026-12-20");
    REQUIRE(text);
    ReplayPlayer player(opened(*text));
    play_to_end(player);
    CHECK_FALSE(player.divergence());
    CHECK(player.shown().fingerprint() == live.application.fingerprint());
}

TEST_CASE("a frame that runs no tick is kept only when the view changes with it (#477)") {
    Live live(7, Difficulty::legendary);
    for (int i = 0; i < 30; ++i)
        live.step();
    const auto seconds = 1.0 / 1000;
    for (int i = 0; i < 6; ++i) {
        live.recorder.before_frame(live.application, live.seed, live.difficulty);
        if (i == 3)
            live.camera.viewport = {640, 2000};
        live.application.advance(seconds, bot(live.application, live.frame), live.camera);
        live.recorder.after_frame(live.application);
    }
    live.until_death(60 * 300);
    const auto text = live.recorder.finish(live.application, "");
    REQUIRE(text);
    std::size_t views = 0;
    for (auto at = text->find(" view "); at != std::string::npos; at = text->find(" view ", at + 1))
        ++views;
    CHECK(views == 3);
    ReplayPlayer player(opened(*text));
    play_to_end(player);
    CHECK_FALSE(player.divergence());
    CHECK(player.shown().fingerprint() == live.application.fingerprint());
}

TEST_CASE("a replay keeps under 60 KB a minute of play at 60 and 144 frames a second (#477)") {
    for (const double seconds : {1.0 / 60, 1.0 / 144})
        for (const std::uint32_t seed : {3u, 7u, 42u}) {
            CAPTURE(seconds);
            CAPTURE(seed);
            Live live(seed, Difficulty::easy);
            live.fixed_seconds = seconds;
            live.until_death(60 * 60 * 2 * 3);
            const auto text = live.recorder.finish(live.application, "2026-12-20");
            REQUIRE(text);
            const double minutes = double(live.application.ticks_total()) / (60.0 * 60.0);
            INFO("bytes a minute: ", double(text->size()) / minutes);
            CHECK(double(text->size()) < 60'000 * minutes);
        }
}

TEST_CASE("the kept replay of a version still plays on this build (#477)") {
    std::ifstream in(DOTIO_TEST_DATA "/replay-v1-seed-42.txt");
    REQUIRE(in);
    std::ostringstream text;
    text << in.rdbuf();
    ReplayPlayer player(opened(text.str()));
    play_to_end(player);
    CHECK_FALSE(player.divergence());
    CHECK(player.finished());
}

TEST_CASE("write the kept replay of this version" * doctest::skip()) {
    std::ofstream(DOTIO_TEST_DATA "/replay-v1-seed-42.txt") << played_run(42, Difficulty::hard);
}
