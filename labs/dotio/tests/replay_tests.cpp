#include "dotio/application.h"
#include "dotio/difficulty.h"
#include "dotio/ghost.h"
#include "dotio/navigation/grid.h"
#include "dotio/navigation/route.h"
#include "dotio/replay.h"
#include "dotio/round.h"

#include <kinetra/view/camera.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <limits>
#include <optional>
#include <span>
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

TEST_CASE("a recorded run replays to the same end, frame by frame (#477)" * doctest::test_suite("long")) {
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

TEST_CASE("a replay plays the same at any speed and after any seek (#477)" * doctest::test_suite("long")) {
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
    fast.set_speed(std::numeric_limits<double>::quiet_NaN());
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
    other_version.replace(other_version.find("dotio-replay 3"), 14, "dotio-replay 7");
    CHECK(open_replay(other_version).refusal ==
          "Made by Dotio replay version 7; this Dotio plays version 3.");
    CHECK(replay_refusal_of_version(7) == "Made by Dotio replay version 7; this Dotio plays version 3.");

    for (const std::string older : {"1", "2"}) {
        auto old_rules = text;
        old_rules.replace(old_rules.find("dotio-replay 3"), 14, "dotio-replay " + older);
        CHECK(open_replay(old_rules).refusal ==
              "Made by Dotio replay version " + older + "; this Dotio plays version 3.");
    }

    auto cut = text.substr(0, text.size() / 2);
    CHECK(open_replay(cut).refusal.starts_with("Not a Dotio replay: "));

    auto no_difficulty = text;
    no_difficulty.replace(no_difficulty.find("config difficulty"), 17, "config hardness");
    CHECK(open_replay(no_difficulty).refusal == "Not a Dotio replay: it names no difficulty.");
}

TEST_CASE(
    "a replay whose frame runs too many ticks or views too wide a world is refused before it plays (#477)") {
    const auto text = played_run(3, Difficulty::legendary);
    REQUIRE(open_replay(text).replay);
    const auto damaged = [&text](std::string_view from, std::string_view to) {
        auto changed = text;
        const auto at = changed.find(from);
        REQUIRE(at != std::string::npos);
        changed.replace(at, from.size(), to);
        return open_replay(changed).refusal;
    };
    CHECK(damaged("command 0 steps 1\n", "command 0 steps 4000000000\n") ==
          "Not a Dotio replay: a frame runs more than 600 ticks.");
    CHECK(damaged("command 0 steps 1\n", "command 0 steps 600\n").empty());
    for (const std::string_view view :
         {"7f800000 44480000", "7fc00000 44480000", "44a00000 bf800000", "7149f2ca 44480000"}) {
        CAPTURE(view);
        CHECK(damaged("command 0 view 44a00000 44480000", "command 0 view " + std::string(view)) ==
              "Not a Dotio replay: a view is wider than a screen.");
    }
    CHECK(damaged("command 0 steps 1\n", "command 0 jump 1\n") ==
          "Not a Dotio replay: it holds an unknown command: jump.");
}

TEST_CASE("a replay with a step or an aim no player makes is refused before it plays (#1120)") {
    const auto text = played_run(3, Difficulty::legendary);
    const auto refusal = [&text](std::string_view command, std::size_t number, std::string_view value) {
        auto changed = text;
        const auto at = changed.find(command);
        REQUIRE(at != std::string::npos);
        changed.replace(at + command.size() + number * 9, 8, value);
        return open_replay(changed).refusal;
    };
    for (const std::size_t number : {std::size_t{0}, std::size_t{1}}) {
        CAPTURE(number);
        for (const std::string_view value :
             {"7fc00000", "7f800000", "ff800000", "7f7fffff", "40000000", "c0000000"}) {
            CAPTURE(value);
            CHECK(refusal(" go ", number, value) ==
                  "Not a Dotio replay: a step is longer than a player takes.");
        }
        CHECK(refusal(" go ", number, "bf800000").empty());
        for (const std::string_view value : {"7fc00000", "7f800000", "ff800000"}) {
            CAPTURE(value);
            CHECK(refusal(" shoot ", number, value) == "Not a Dotio replay: a shot aims at no place.");
        }
        CHECK(refusal(" shoot ", number, "7f7fffff").empty());
    }
}

TEST_CASE("a replay whose run no longer plays the same reports where it parted (#477)" *
          doctest::test_suite("long")) {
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

TEST_CASE("an aided run keeps no replay, and a restart starts a new one (#477)" *
          doctest::test_suite("long")) {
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

TEST_CASE("a replay keeps under 60 KB a minute of play at 60 and 144 frames a second (#477)" *
          doctest::test_suite("long")) {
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

TEST_CASE("a run that fetches a gift replays to its end, also after a jump back over the pickup (#478)") {
    Live live(6, Difficulty::easy);
    live.camera.viewport = {1280, 720};
    auto &world = live.application.simulation();
    std::uint64_t taken = 0;
    while (live.application.ticks_total() < taken + 300) {
        const auto from = world.get_player().body.position;
        const auto far = [from](const Gift &gift) { return kinetra::length(gift.position - from); };
        auto route = plan_route(world.grid(), from, std::ranges::min(world.gifts(), {}, far).position);
        REQUIRE_FALSE(route.empty());
        Commands commands;
        commands.direction = kinetra::flip_y(kinetra::normalized(PassWithin{30}(from, route) - from));
        for (const auto &enemy : world.get_enemies())
            if (enemy.is_active && !enemy.frozen &&
                (!commands.shoot || kinetra::length(enemy.body.position - from) <
                                        kinetra::length(from_world(commands.aim) - from))) {
                commands.shoot = true;
                commands.aim = to_world(enemy.body.position);
            }
        live.recorder.before_frame(live.application, live.seed, live.difficulty);
        live.application.advance(1.0 / 60, commands, live.camera);
        live.recorder.after_frame(live.application);
        REQUIRE_FALSE(world.round_over());
        if (taken == 0 && !world.taken_gifts().empty())
            taken = live.application.ticks_total();
    }
    REQUIRE(taken > 0);
    const auto text = live.recorder.finish(live.application, "2026-12-22");
    REQUIRE(text);
    ReplayPlayer player(opened(*text));
    play_to_end(player);
    CHECK_FALSE(player.divergence());
    CHECK(player.finished());
    CHECK(player.shown().simulation().taken_gifts() == world.taken_gifts());
    player.seek(taken - 1);
    while (player.seeking())
        player.advance(0);
    CHECK(player.shown().simulation().taken_gifts().empty());
    play_to_end(player);
    CHECK_FALSE(player.divergence());
    CHECK(player.shown().fingerprint() == live.application.fingerprint());
}

TEST_CASE("the kept replay of a version still plays on this build (#477)") {
    std::ifstream in(DOTIO_TEST_DATA "/replay-v3-seed-42.txt");
    REQUIRE(in);
    std::ostringstream text;
    text << in.rdbuf();
    ReplayPlayer player(opened(text.str()));
    play_to_end(player);
    CHECK_FALSE(player.divergence());
    CHECK(player.finished());
}

TEST_CASE("the debug view draws trails in a replay, outlasts a jump back and changes no tick (#1171)" *
          doctest::test_suite("long")) {
    std::ifstream in(DOTIO_TEST_DATA "/replay-v3-seed-42.txt");
    REQUIRE(in);
    std::ostringstream text;
    text << in.rdbuf();
    ReplayPlayer player(opened(text.str()));
    player.shown().debug = true;
    player.shown().layers = Layers::all();
    const auto trails = [&player] {
        std::size_t count = 0;
        for (std::size_t slot = 0; slot < player.shown().simulation().get_enemies().get_size(); ++slot)
            count += player.shown().trail(slot) != nullptr;
        return count;
    };
    play_to_end(player);
    CHECK(player.finished());
    CHECK_FALSE(player.divergence());
    CHECK(trails() > 0);

    player.seek(player.replay().first_tick + 120);
    for (int i = 0; i < 10; ++i)
        player.advance(0);
    CHECK(player.tick() < player.replay().last_tick);
    CHECK(player.shown().debug);
    CHECK(player.shown().layers == Layers::all());
    play_to_end(player);
    CHECK(player.finished());
    CHECK_FALSE(player.divergence());
}

TEST_CASE("write the kept replay of this version" * doctest::skip()) {
    std::ofstream(DOTIO_TEST_DATA "/replay-v3-seed-42.txt") << played_run(42, Difficulty::hard);
}

TEST_CASE("a recording gives its replay once, and a recorder that saw no frame gives none (#477)") {
    Live fresh(42, Difficulty::hard);
    CHECK_FALSE(fresh.recorder.finish(fresh.application, "2026-12-20"));

    Live *live = nullptr;
    const auto text = played_run(42, Difficulty::hard, &live);
    CHECK_FALSE(text.empty());
    CHECK_FALSE(live->recorder.recording());
    CHECK_FALSE(live->recorder.finish(live->application, "2026-12-20"));
}

TEST_CASE("a replay whose seed, difficulty, kills or marks cannot be read is refused (#477)") {
    const auto text = played_run(42, Difficulty::hard);
    const auto changed = [&text](std::string_view from, std::string_view to) {
        auto copy = text;
        const auto at = copy.find(from);
        REQUIRE(at != std::string::npos);
        copy.replace(at, from.size(), to);
        return copy;
    };
    const auto refused = [](const std::string &damaged) {
        CAPTURE(damaged.substr(0, 160));
        const auto opening = open_replay(damaged);
        CHECK_FALSE(opening.replay);
        CHECK(opening.refusal.starts_with("Not a Dotio replay: "));
    };
    refused(changed("seed 42\n", "seed 4294967338\n"));
    refused(changed("config difficulty hard", "config difficulty impossible"));
    auto no_kills = text;
    const auto kills_at = no_kills.find("config kills ") + 13;
    no_kills.replace(kills_at, no_kills.find('\n', kills_at) - kills_at, "many");
    refused(no_kills);
    refused(changed("config date", "config kill-ticks soon\nconfig date"));
}

TEST_CASE(
    "a seek before the first tick shows the start, and a step back at the first frame stays there (#477)" *
    doctest::test_suite("long")) {
    const auto text = played_run(42, Difficulty::hard);
    ReplayPlayer player(opened(text));
    const auto first = player.replay().first_tick;
    const auto start = player.replay().record.start.fingerprint;
    CHECK(player.tick() == first);
    CHECK(player.frame() == 0);
    player.step_back();
    CHECK(player.frame() == 0);
    CHECK(player.tick() == first);
    CHECK(player.shown().fingerprint() == start);
    CHECK_FALSE(player.finished());

    play_to_end(player);
    REQUIRE(player.finished());
    const auto end_tick = player.tick();
    player.step();
    CHECK(player.tick() == end_tick);

    player.seek(0);
    while (player.seeking())
        player.advance(0);
    CHECK(player.tick() == first);
    CHECK(player.shown().fingerprint() == start);
    CHECK(player.progress() == doctest::Approx(0.0));
    CHECK_FALSE(player.divergence());
}

TEST_CASE("a paused or finished replay does not move on its own (#477)" * doctest::test_suite("long")) {
    ReplayPlayer player(opened(played_run(42, Difficulty::hard)));
    const auto first = player.tick();
    player.advance(5.0);
    CHECK(player.tick() == first);
    player.set_playing(true);
    player.advance(-5.0);
    CHECK(player.tick() == first);
    play_to_end(player);
    REQUIRE(player.finished());
    player.set_playing(true);
    CHECK_FALSE(player.playing());
}

TEST_CASE("a kill or hit mark is a tick of the run, in order, and kills are marked only when there are kills "
          "(#477)" *
          doctest::test_suite("long")) {
    for (const std::uint32_t seed : {3u, 42u, 7u}) {
        CAPTURE(seed);
        Live *live = nullptr;
        const auto replay = opened(played_run(seed, Difficulty::easy, &live));
        const auto in_run = [&replay](const std::vector<std::uint64_t> &ticks) {
            for (std::size_t i = 0; i < ticks.size(); ++i) {
                CHECK(ticks[i] > replay.first_tick);
                CHECK(ticks[i] <= replay.last_tick);
                if (i > 0)
                    CHECK(ticks[i] > ticks[i - 1]);
            }
        };
        in_run(replay.marks.kills);
        in_run(replay.marks.hits);
        CHECK(replay.marks.kills.size() <= static_cast<std::size_t>(replay.kills));
        CHECK(replay.marks.kills.empty() == (replay.kills == 0));
        CHECK_FALSE(replay.marks.hits.empty());
    }
}

TEST_CASE(
    "a replay marks a hit whose loss a health gift gives back in the same frame, and the death (#479)") {
    Live live(42, Difficulty::easy);
    live.step();
    live.step();
    auto &world = live.application.simulation();
    auto &player = world.get_player();
    for (auto &enemy : world.get_enemies())
        enemy.is_active = false;
    const auto arrow = [&] {
        const auto ticks = live.application.ticks_total();
        world.add_arrow(player.body.position - kinetra::Vec2{25, 0}, {15, 0});
        while (live.application.ticks_total() == ticks || world.moments().empty())
            live.step();
        return live.application.ticks_total();
    };
    player.health = 50;
    world.add_gift({.kind = GiftKind::health, .position = player.body.position, .large = true});
    const auto hit = arrow();
    CHECK(player.health > 50);
    player.health = 5;
    const auto death = arrow();
    REQUIRE(world.round_over());
    const auto text = live.recorder.finish(live.application, "2026-12-23");
    REQUIRE(text);
    CHECK(opened(*text).marks.hits == std::vector{hit, death});
}

TEST_CASE(
    "a replay marks an elite's charge once, also when a gift in the same frame gives back more (#479)") {
    Live live(42, Difficulty::easy);
    live.fixed_seconds = 1.0 / 10;
    live.step();
    auto &world = live.application.simulation();
    auto &player = world.get_player();
    for (auto &enemy : world.get_enemies())
        enemy.is_active = false;
    auto &elite = world.get_enemies()[0];
    elite.set_elite(true);
    elite.reset();
    elite.frozen = false;
    elite.body.position = player.body.position + kinetra::Vec2{30, 0};
    elite.enter<Kamikaze>();
    player.health = 50;
    world.add_gift({.kind = GiftKind::health, .position = player.body.position, .large = true});
    live.step();
    REQUIRE_FALSE(elite.is_active);
    CHECK(player.health > 50);
    const auto charged = live.application.ticks_total();
    const auto text = live.recorder.finish(live.application, "2026-12-23");
    REQUIRE(text);
    CHECK(opened(*text).marks.hits == std::vector{charged});
}

TEST_CASE("a run in which an elite falls and leaves its gift replays to its end (#479)") {
    Live live(7, Difficulty::easy);
    live.camera.viewport = {1280, 720};
    auto &world = live.application.simulation();
    const auto large = [](const Simulation &shown) {
        return std::ranges::any_of(shown.gifts(), [](const Gift &gift) { return gift.large; });
    };
    std::uint64_t left = 0;
    while (!left && live.application.ticks_total() < 36000) {
        Commands commands;
        const auto from = world.get_player().body.position;
        float nearest = 900;
        for (const auto &enemy : world.get_enemies())
            if (const float far = kinetra::length(enemy.body.position - from);
                enemy.is_active && !enemy.frozen && far < nearest) {
                nearest = far;
                commands.shoot = enemy.line_of_sight;
                commands.aim = to_world(enemy.body.position);
            }
        live.recorder.before_frame(live.application, live.seed, live.difficulty);
        live.application.advance(1.0 / 60, commands, live.camera);
        live.recorder.after_frame(live.application);
        REQUIRE_FALSE(world.round_over());
        if (large(world))
            left = live.application.ticks_total();
    }
    REQUIRE(left > 0);
    const auto text = live.recorder.finish(live.application, "2026-12-23");
    REQUIRE(text);
    ReplayPlayer player(opened(*text));
    play_to_end(player);
    CHECK_FALSE(player.divergence());
    CHECK(player.shown().fingerprint() == live.application.fingerprint());
    CHECK(large(player.shown().simulation()));
}

TEST_CASE("a run that frees an ally replays to its end, also after a jump back over it, and the ghost of it "
          "shows the player's bolts only (#480)") {
    Live live(6, Difficulty::easy);
    live.camera.viewport = {1280, 720};
    auto &world = live.application.simulation();
    const auto ally_shoots = [](Simulation &shown) {
        return std::ranges::any_of(
            std::span(shown.get_ally_bolts().get_instances(), shown.get_ally_bolts().get_size()),
            &Bolt::is_active);
    };
    std::uint64_t freed = 0, shot = 0;
    while (shot == 0 || live.application.ticks_total() < shot + 5) {
        REQUIRE(live.application.ticks_total() < 14400);
        const auto from = world.get_player().body.position;
        Commands commands;
        if (!freed) {
            const auto far = [from](const Cage &cage) { return kinetra::length(cage.position - from); };
            auto route =
                plan_route(world.grid(), from, std::ranges::min(world.cages().all(), {}, far).position);
            REQUIRE_FALSE(route.empty());
            commands.direction = kinetra::flip_y(kinetra::normalized(PassWithin{30}(from, route) - from));
            commands.shoot = true;
            commands.aim = to_world(from + kinetra::Vec2{100, 0});
            float nearest = 900;
            for (const auto &enemy : world.get_enemies())
                if (const float away = kinetra::length(enemy.body.position - from);
                    enemy.is_active && !enemy.frozen && away < nearest) {
                    nearest = away;
                    commands.aim = to_world(enemy.body.position);
                }
        }
        live.recorder.before_frame(live.application, live.seed, live.difficulty);
        live.application.advance(1.0 / 60, commands, live.camera);
        live.recorder.after_frame(live.application);
        REQUIRE_FALSE(world.round_over());
        if (!freed && world.ally().is_active)
            freed = live.application.ticks_total();
        if (!shot && ally_shoots(world))
            shot = live.application.ticks_total();
    }
    REQUIRE(ally_shoots(world));
    const auto text = live.recorder.finish(live.application, "2026-12-23");
    REQUIRE(text);
    ReplayPlayer player(opened(*text));
    play_to_end(player);
    CHECK_FALSE(player.divergence());
    CHECK(player.finished());
    CHECK(player.shown().simulation().cages().opened() == world.cages().opened());
    CHECK(player.shown().simulation().ally().body.position == world.ally().body.position);
    player.seek(freed - 1);
    while (player.seeking())
        player.advance(0);
    CHECK_FALSE(player.shown().simulation().ally().is_active);
    CHECK(player.shown().simulation().cages().opened().empty());
    play_to_end(player);
    CHECK_FALSE(player.divergence());
    CHECK(player.shown().fingerprint() == live.application.fingerprint());

    Ghost ghost;
    ghost.start(opened(*text));
    Application beside(live.seed, Balance(live.difficulty));
    beside.simulation().set_after_death(AfterDeath::wait);
    auto view = live.camera;
    while (beside.ticks_total() < live.application.ticks_total()) {
        beside.advance(1.0 / 60, {}, view);
        ghost.follow(beside);
    }
    REQUIRE(ghost.shown());
    CHECK(kinetra::length(ghost.position() - world.get_player().body.position - world.world_offset()) < 0.1f);
    const auto own = std::ranges::count_if(
        std::span(world.get_bolts().get_instances(), world.get_bolts().get_size()), &Bolt::is_active);
    CHECK(ghost.bolts().size() == std::size_t(own));
}

TEST_CASE("a run with gifts from kills and emergency aid replays to its end, also from between them (#478)") {
    Live live(6, Difficulty::easy);
    live.camera.viewport = {1280, 720};
    auto &world = live.application.simulation();
    const auto lying = [](const Simulation &shown) {
        return std::ranges::count_if(shown.gifts(), [](const Gift &gift) { return gift.runs_out(); });
    };
    std::uint64_t dropped = 0, gone = 0, aided = 0;
    while (!(gone && aided) && live.application.ticks_total() < 7200) {
        Commands commands;
        commands.shoot = true;
        commands.aim = live.camera.position + kinetra::Vec2{10, 0};
        const auto from = world.get_player().body.position;
        float nearest = 900;
        for (const auto &enemy : world.get_enemies())
            if (const float far = kinetra::length(enemy.body.position - from);
                enemy.is_active && !enemy.frozen && far < nearest) {
                nearest = far;
                commands.aim = to_world(enemy.body.position);
            }
        const auto before = lying(world);
        live.recorder.before_frame(live.application, live.seed, live.difficulty);
        live.application.advance(1.0 / 60, commands, live.camera);
        live.recorder.after_frame(live.application);
        REQUIRE_FALSE(world.round_over());
        if (!dropped && lying(world) > before)
            dropped = live.application.ticks_total();
        if (!gone && lying(world) < before)
            gone = live.application.ticks_total();
        if (!aided && world.pickups().aid_pause() > 0)
            aided = live.application.ticks_total();
    }
    REQUIRE(dropped > 0);
    REQUIRE(gone > dropped);
    REQUIRE(aided > 0);
    const auto text = live.recorder.finish(live.application, "2026-12-22");
    REQUIRE(text);
    ReplayPlayer player(opened(*text));
    play_to_end(player);
    CHECK_FALSE(player.divergence());
    CHECK(player.shown().fingerprint() == live.application.fingerprint());
    player.seek(dropped - 1);
    while (player.seeking())
        player.advance(0);
    CHECK(lying(player.shown().simulation()) == 0);
    player.seek(dropped);
    while (player.seeking())
        player.advance(0);
    CHECK(lying(player.shown().simulation()) == 1);
    play_to_end(player);
    CHECK_FALSE(player.divergence());
    player.seek(gone - 1);
    while (player.seeking())
        player.advance(0);
    CHECK(lying(player.shown().simulation()) > 0);
    play_to_end(player);
    CHECK_FALSE(player.divergence());
}

TEST_CASE("a replay jumps back to after the fall of a hunter that searched its way (#479)") {
    constexpr std::uint64_t fall = replay_snapshot_ticks - 60, last = replay_snapshot_ticks + 60;
    bool searched = false;
    const auto after_frame = [&searched](Application &application) {
        auto &world = application.simulation();
        world.get_player().health = world.get_player().max_health;
        world.settings().first_hunter_seconds = 12;
        searched = searched || world.hunter_search();
        if (application.ticks_total() == fall)
            world.hunter()->is_active = false;
    };
    Live live(16, Difficulty::easy);
    live.fixed_seconds = 1.0 / 60;
    while (live.application.ticks_total() < last) {
        live.step();
        after_frame(live.application);
        REQUIRE_FALSE(live.application.simulation().round_over());
    }
    REQUIRE(searched);
    REQUIRE_FALSE(live.application.simulation().hunter());
    const auto text = live.recorder.finish(live.application, "2026-12-24");
    REQUIRE(text);
    ReplayPlayer player(opened(*text));
    while (!player.finished()) {
        player.step();
        after_frame(player.shown());
    }
    CHECK_FALSE(player.divergence());
    REQUIRE(player.shown().fingerprint() == live.application.fingerprint());
    REQUIRE_NOTHROW(player.seek(last - 30));
    CHECK(player.tick() < last - 30);
    CHECK(player.tick() > fall);
    CHECK_FALSE(player.shown().simulation().hunter());
}

namespace {

struct Beside {
    static constexpr double frame_seconds = 1.0 / 144;
    Application every{42, Balance(Difficulty::easy)}, kept{42, Balance(Difficulty::easy)};
    kinetra::Camera2D camera;

    Beside() {
        both([](Simulation &world) { world.set_after_death(AfterDeath::wait); });
    }

    void both(const auto &change) {
        change(every.simulation());
        change(kept.simulation());
    }

    bool step(const Commands &commands) {
        every.advance(frame_seconds, commands, camera);
        if (every.last_frame().steps == 0)
            return false;
        kept.run_frame(every.last_frame());
        both([](Simulation &world) {
            REQUIRE_FALSE(world.round_over());
            world.get_player().health = world.get_player().max_health;
        });
        return true;
    }
};

}

TEST_CASE("frames that run no tick change nothing for the call of the next hunter (#479)") {
    Beside worlds;
    worlds.camera.viewport = {1280, 720};
    worlds.both([](Simulation &world) {
        world.settings().first_hunter_seconds = 13;
        world.settings().later_hunter_seconds = 14;
    });
    auto &world = worlds.every.simulation();
    std::uint64_t came = 0, fell = 0, called = 0;
    while (!called || worlds.every.ticks_total() < called + 60) {
        REQUIRE(worlds.every.ticks_total() < 2000);
        if (!worlds.step({}))
            continue;
        const auto now = worlds.every.ticks_total();
        CAPTURE(now);
        CAPTURE(fell);
        REQUIRE(worlds.kept.fingerprint() == worlds.every.fingerprint());
        if (!came && world.hunter())
            came = now;
        if (!fell && came && now == came + 30) {
            worlds.both([](Simulation &each) { each.hunter()->is_active = false; });
            fell = now;
        }
        if (fell && !called && world.hunts().call())
            called = now;
    }
    CHECK(called > fell + 60);
}

TEST_CASE("frames that run no tick switch no enemy off behind a player who walks away (#477)") {
    Beside worlds;
    worlds.camera.viewport = {400, 700};
    const float retained = worlds.camera.viewport.x * 6.25f;
    while (!worlds.step({})) {
    }
    worlds.both([](Simulation &world) {
        const auto cell = Grid::cell_of(world.get_player().body.position);
        for (int column = cell.column; column < cell.column + 24; ++column)
            world.grid().set_cell(cell.row, column, 0);
    });
    auto &world = worlds.every.simulation();
    const float start = world.get_player().body.position.x;
    std::size_t entered = 0;
    Commands walk;
    walk.direction = {1, 0};
    while (worlds.every.ticks_total() < 240) {
        if (!worlds.step(walk))
            continue;
        CAPTURE(worlds.every.ticks_total());
        REQUIRE(worlds.kept.fingerprint() == worlds.every.fingerprint());
        worlds.both([&](Simulation &each) {
            auto &last = each.get_enemies()[0];
            last.body.position = each.get_player().body.position - kinetra::Vec2{retained + 1, 0};
            last.is_active = last.frozen = true;
        });
        entered = std::size_t(std::ranges::count_if(
            std::span(world.get_enemies().get_instances(), world.get_enemies().get_size()),
            &Enemy::is_active));
    }
    CHECK(entered > 1);
    CHECK(world.get_player().body.position.x > start + 500);
}
