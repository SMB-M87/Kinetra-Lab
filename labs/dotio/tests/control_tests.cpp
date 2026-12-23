#include "dotio/control.h"
#include "dotio/testing/worlds.h"
#include "kinetra_lab/record.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/control/record.h>
#include <kinetra/simulation/log.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

std::vector<std::string> session(dotio::ControlledRun &run, kinetra::ControlInterpreter &control,
                                 const std::vector<std::string> &lines, int frames = 600) {
    for (const auto &line : lines)
        control.submit(line);
    std::vector<std::string> answers;
    for (int frame = 0; frame < frames; ++frame) {
        for (auto &answer : control.drain())
            answers.push_back(std::move(answer));
        if (answers.size() == lines.size())
            break;
        run.frame();
    }
    return answers;
}

}

TEST_CASE("a scripted Dotio session pauses, steps, sets, runs to a tick and inspects an enemy") {
    kinetra::Log log(kinetra::LogLevel::info);
    auto &records = log.add_sink<kinetra::RingLogSink>(256);
    dotio::ControlledRun run(42, dotio::Difficulty::medium, &log);
    kinetra::ControlInterpreter control(run.target());

    const auto answers =
        session(run, control,
                {"pause", "inspect 0-1", "step 2", "get dotio.simulation.ups", "set dotio.simulation.ups 30",
                 "set dotio.simulation.ups 60", "run-to 130", "inspect 0-1", "input tap space"});
    REQUIRE(answers.size() == 9);
    CHECK(answers[0] == R"({"ok":true,"tick":0,"command":"pause","paused":true})");
    CHECK(answers[1] == R"({"ok":false,"tick":0,"command":"inspect","error":"no object 0-1"})");
    CHECK(answers[2] == R"({"ok":true,"tick":2,"command":"step","ticks":2})");
    CHECK(answers[3].starts_with(
        R"({"ok":true,"tick":2,"command":"get","id":"dotio.simulation.ups","label":"UPS")"));
    CHECK(answers[4].find(R"("value":"30")") != std::string::npos);
    CHECK(answers[5].find(R"("value":"60")") != std::string::npos);
    CHECK(answers[6] == R"({"ok":true,"tick":130,"command":"run-to"})");
    CHECK(run.ticks() == 130);
    CHECK(answers[7].starts_with(R"({"ok":true,"tick":130,"command":"inspect","object":"0-1","title":")"));
    CHECK(answers[8] == R"({"ok":false,"tick":130,"command":"input","error":"this run takes no input"})");
    CHECK(run.application().time().paused());

    int swaps = 0;
    for (const auto &record : records.records())
        swaps += record.category == "debug.swap";
    CHECK(swaps == 2);
}

TEST_CASE("a Dotio session names its enemy as --inspect does, and refuses another text") {
    dotio::ControlledRun run(42, dotio::Difficulty::medium);
    kinetra::ControlInterpreter control(run.target());
    CHECK(control.execute("inspect nobody") ==
          R"({"ok":false,"tick":0,"command":"inspect","error":"Expected the enemy's slot and generation"})");
    CHECK(control.execute("quit") == R"({"ok":true,"tick":0,"command":"quit"})");
    CHECK(run.quit());
}

TEST_CASE("a Dotio run-to stops on its tick at any rate and stays there") {
    for (const char *ups : {"30", "60", "240"}) {
        CAPTURE(ups);
        dotio::ControlledRun run(7, dotio::Difficulty::medium);
        kinetra::ControlInterpreter control(run.target());
        const auto answers =
            session(run, control, {"pause", std::string("set dotio.simulation.ups ") + ups, "run-to 7"});
        REQUIRE(answers.size() == 3);
        CHECK(answers[1].starts_with(R"({"ok":true)"));
        CHECK(answers[2] == R"({"ok":true,"tick":7,"command":"run-to"})");
        CHECK(run.ticks() == 7);
        for (int frame = 0; frame < 30; ++frame)
            run.frame();
        CHECK(run.ticks() == 7);
        CHECK(run.application().time().paused());
    }
}

TEST_CASE("a Dotio session refuses a malformed enemy without stopping") {
    dotio::ControlledRun run(42, dotio::Difficulty::medium);
    kinetra::ControlInterpreter control(run.target());
    for (const char *object : {"0-", "-1", "0-1-2", "x-1", "0-1x", "0--1"}) {
        CAPTURE(object);
        const auto answer = control.execute(std::string("inspect ") + object).value();
        CHECK(answer.starts_with(
            R"({"ok":false,"tick":0,"command":"inspect","error":"Invalid numeric argument: )"));
    }
    CHECK(session(run, control, {"step 1"}) ==
          std::vector<std::string>{R"({"ok":true,"tick":1,"command":"step","ticks":1})"});
}

TEST_CASE("a Dotio session steers the player with go, shoot, cease and view in decimals") {
    dotio::ControlledRun run(7, dotio::Difficulty::legendary);
    kinetra::ControlInterpreter control(run.target());

    const auto answers =
        session(run, control, {"pause", "view 1280 720", "go 1 -0.5", "shoot 3.25 -2", "cease"});
    REQUIRE(answers.size() == 5);
    CHECK(answers[1] == R"({"ok":true,"tick":0,"command":"view"})");
    CHECK(answers[2] == R"({"ok":true,"tick":0,"command":"go"})");
    CHECK(answers[3] == R"({"ok":true,"tick":0,"command":"shoot"})");
    CHECK(answers[4] == R"({"ok":true,"tick":0,"command":"cease"})");
    CHECK(run.view() == kinetra::Vec2{1280, 720});
    CHECK(run.commands_held().direction == kinetra::Vec2{1, -0.5f});
    CHECK_FALSE(run.commands_held().shoot);
    CHECK(run.commands_held().aim == kinetra::Vec2{});

    session(run, control, {"shoot 3.25 -2"});
    CHECK(run.commands_held().shoot);
    CHECK(run.commands_held().aim == kinetra::Vec2{3.25f, -2});
}

TEST_CASE("a Dotio session refuses a steering command it cannot run, and keeps what it held") {
    dotio::ControlledRun run(7, dotio::Difficulty::medium);
    kinetra::ControlInterpreter control(run.target());
    session(run, control, {"pause", "view 800 600", "go 0.5 0.5", "shoot 1 1"});

    const std::vector<std::string> refused{"go 1.5 0",       "go 0 -1.01",   "go nan 0",      "go inf 0",
                                           "go 1",           "go 1 0 0",     "go 3f800000 0", "go 1,5 0",
                                           "shoot x 0",      "shoot 1e39 0", "cease now",     "view -1 600",
                                           "view 800 65537", "view 800"};
    const auto answers = session(run, control, refused);
    REQUIRE(answers.size() == refused.size());
    for (const auto &answer : answers)
        CHECK(answer.starts_with(R"({"ok":false,"tick":0,)"));
    CHECK(answers[0].find("out of range: 1.5") != std::string::npos);
    CHECK(answers[4].find("usage: go <x> <y>") != std::string::npos);
    CHECK(run.view() == kinetra::Vec2{800, 600});
    CHECK(run.commands_held().direction == kinetra::Vec2{0.5f, 0.5f});
    CHECK(run.commands_held().shoot);
    CHECK(run.commands_held().aim == kinetra::Vec2{1, 1});
}

TEST_CASE("go moves the player the way it points, and a run without steering is as before") {
    const auto player_x = [](const std::vector<std::string> &lines) {
        dotio::ControlledRun run(11, dotio::Difficulty::easy);
        kinetra::ControlInterpreter control(run.target());
        auto all = lines;
        all.insert(all.begin(), "pause");
        all.emplace_back("step 60");
        session(run, control, all);
        CHECK(run.ticks() == 60);
        return run.application().simulation().get_player().body.position.x;
    };
    const auto still = player_x({});
    CHECK(player_x({"go 1 0"}) > still);
    CHECK(player_x({"go -1 0"}) < still);
    CHECK(player_x({"go 0 0"}) == still);

    dotio::ControlledRun plain(11, dotio::Difficulty::easy);
    dotio::ControlledRun held(11, dotio::Difficulty::easy);
    kinetra::ControlInterpreter control(held.target());
    session(held, control, {"go 0 0", "cease"}, 1);
    for (int frame = 0; frame < 30; ++frame) {
        plain.frame();
        held.frame();
    }
    CHECK(plain.fingerprint() == held.fingerprint());
}

TEST_CASE("a steered Dotio run records its commands and replays to the same fingerprints") {
    dotio::ControlledRun live(5, dotio::Difficulty::hard);
    std::ostringstream file;
    kinetra::RunRecorder recorder(
        file, kinetra_lab::record_header(
                  live, dotio::record_kind, dotio::record_version, 5,
                  {{"difficulty", std::string(dotio::difficulty_word(dotio::Difficulty::hard))}}));
    kinetra::ControlInterpreter control(kinetra_lab::recorded_target(live, &recorder));
    for (const auto *line :
         {"pause", "view 1280 720", "go 0.7 0.7", "shoot 4 4", "step 90", "go -1 0", "cease", "step 90"})
        control.submit(line);
    for (int frame = 0; frame < 400 && live.ticks() < 180; ++frame) {
        control.drain();
        kinetra_lab::recorded_frame(live, &recorder);
    }
    control.drain();
    recorder.end();
    REQUIRE(live.ticks() == 180);

    std::istringstream in(file.str());
    const auto record = kinetra::read_run_record(in, dotio::record_kind);
    CHECK(record.commands.size() == 8);
    dotio::ControlledRun again(5, dotio::Difficulty::hard);
    const auto result = kinetra_lab::replay_run(again, record, std::nullopt, nullptr);
    CHECK(result.passed());
    CHECK(again.fingerprint() == live.fingerprint());
    CHECK(again.commands_held().direction == kinetra::Vec2{-1, 0});
}

TEST_CASE("observe answers the player, enemies, arrows and round as data, and is never recorded") {
    dotio::ControlledRun run(7, dotio::Difficulty::legendary);
    std::ostringstream file;
    kinetra::RunRecorder recorder(file,
                                  kinetra_lab::record_header(run, dotio::record_kind, dotio::record_version,
                                                             7, {{"difficulty", "legendary"}}));
    kinetra::ControlInterpreter control(kinetra_lab::recorded_target(run, &recorder));
    run.time().set_paused(true);

    const auto first = kinetra::parse_json(*control.execute("observe"));
    CHECK(first.at("ok").boolean());
    const auto &data = first.at("data");
    CHECK(data.at("player").at("health").number() == doctest::Approx(100));
    CHECK(data.at("round").at("over").boolean() == false);
    const double start_x = data.at("player").at("x").number();

    control.execute("view 1280 720");
    control.execute("go 1 0");
    control.submit("step 120");
    for (int frame = 0; frame < 200 && run.ticks() < 120; ++frame) {
        control.drain();
        kinetra_lab::recorded_frame(run, &recorder);
    }
    control.drain();
    const auto later = kinetra::parse_json(*control.execute("observe")).at("data");
    CHECK(later.at("player").at("x").number() > start_x);
    CHECK(later.at("round").at("seconds").number() > 1.9);
    CHECK_FALSE(later.at("enemies").array().empty());
    for (const auto &enemy : later.at("enemies").array()) {
        CHECK(enemy.at("id").text().find('-') != std::string::npos);
        CHECK_FALSE(enemy.at("state").text().empty());
    }
    CHECK(kinetra::parse_json(*control.execute("observe now")).at("ok").boolean() == false);
    recorder.end();

    std::istringstream in(file.str());
    const auto record = kinetra::read_run_record(in, dotio::record_kind);
    for (const auto &command : record.commands)
        CHECK_FALSE(command.line.starts_with("observe"));
    CHECK(record.commands.size() == 3);
}

TEST_CASE("the outcome stays open while the player lives and names the round once it ends") {
    dotio::ControlledRun run(3, dotio::Difficulty::legendary);
    kinetra::ControlInterpreter control(run.target());
    run.time().set_paused(true);
    const auto open = kinetra::parse_json(*control.execute("outcome"));
    CHECK(open.at("ended").boolean() == false);
    CHECK(open.at("numbers").at("seconds").number() == doctest::Approx(0));

    control.execute("view 1280 720");
    control.execute("resume");
    constexpr std::uint64_t cap = std::uint64_t{20} * 60 * 60;
    while (run.ticks() < cap && !dotio::round_outcome(run.application().simulation()).ended)
        run.frame();
    const auto ended = kinetra::parse_json(*control.execute("outcome"));
    REQUIRE(ended.at("ended").boolean());
    const auto reason = ended.at("reason").text();
    CHECK((reason == "arrow" || reason == "kamikaze"));
    CHECK(ended.at("numbers").at("seconds").number() > 0);
    CHECK(ended.at("numbers").at("counts").number() == doctest::Approx(1));
    const auto seen = kinetra::parse_json(*control.execute("observe")).at("data");
    CHECK(seen.at("round").at("over").boolean());
}

namespace {

kinetra::ControlValue observed(kinetra::ControlInterpreter &control) {
    return kinetra::parse_json(*control.execute("observe")).at("data");
}

void run_to(dotio::ControlledRun &run, kinetra::ControlInterpreter &control, std::uint64_t tick) {
    control.submit("run-to " + std::to_string(tick));
    for (int frame = 0; frame < 4000 && run.ticks() < tick; ++frame) {
        control.drain();
        run.frame();
    }
    control.drain();
}

}

TEST_CASE("go 0 1 moves the observed player up and go 0 -1 down, in the frame observe answers") {
    const auto after = [](const char *go) {
        dotio::ControlledRun run(11, dotio::Difficulty::easy);
        kinetra::ControlInterpreter control(run.target());
        run.time().set_paused(true);
        const double start = observed(control).at("player").at("y").number();
        control.execute(go);
        run_to(run, control, 60);
        const auto player = observed(control).at("player");
        return std::pair{player.at("y").number() - start, player.at("vy").number()};
    };
    const auto [up, up_speed] = after("go 0 1");
    const auto [down, down_speed] = after("go 0 -1");
    CHECK(up > 0);
    CHECK(up_speed > 0);
    CHECK(down < 0);
    CHECK(down_speed < 0);
}

TEST_CASE("shoot aims at a point in the frame observe answers") {
    const auto bolt_heading = [](double dx, double dy) {
        dotio::ControlledRun run(11, dotio::Difficulty::easy);
        kinetra::ControlInterpreter control(run.target());
        run.time().set_paused(true);
        const auto player = observed(control).at("player");
        const double x = player.at("x").number() + dx;
        const double y = player.at("y").number() + dy;
        control.execute("shoot " + std::to_string(x) + " " + std::to_string(y));
        run_to(run, control, 30);
        auto &bolts = run.application().simulation().get_bolts();
        for (std::size_t slot = 0; slot < bolts.get_size(); ++slot) {
            const auto &bolt = bolts.get_instances()[slot];
            if (bolt.is_active)
                return std::optional{dotio::to_world(bolt.body.velocity)};
        }
        return std::optional<kinetra::Vec2>{};
    };
    const auto right = bolt_heading(8, 0);
    const auto up = bolt_heading(0, 8);
    const auto left_down = bolt_heading(-8, -8);
    REQUIRE(right);
    REQUIRE(up);
    REQUIRE(left_down);
    CHECK(right->x > 0);
    CHECK(std::abs(right->y) < right->x * 0.05f);
    CHECK(up->y > 0);
    CHECK(std::abs(up->x) < up->y * 0.05f);
    CHECK(left_down->x < 0);
    CHECK(left_down->y < 0);
}

TEST_CASE("observe and outcome on every frame leave the run as a run without them") {
    dotio::ControlledRun plain(9, dotio::Difficulty::hard);
    dotio::ControlledRun watched(9, dotio::Difficulty::hard);
    kinetra::ControlInterpreter control(watched.target());
    for (int frame = 0; frame < 240; ++frame) {
        const auto tick = watched.ticks();
        CHECK(kinetra::parse_json(*control.execute("observe")).at("ok").boolean());
        CHECK(kinetra::parse_json(*control.execute("outcome")).at("ok").boolean());
        CHECK(watched.ticks() == tick);
        plain.frame();
        watched.frame();
    }
    CHECK(plain.ticks() == watched.ticks());
    CHECK(plain.fingerprint() == watched.fingerprint());
}

TEST_CASE("cease stops firing and keeps the direction go holds") {
    dotio::ControlledRun run(11, dotio::Difficulty::easy);
    kinetra::ControlInterpreter control(run.target());
    run.time().set_paused(true);
    control.execute("go -1 0");
    control.execute("shoot 50 0");
    run_to(run, control, 60);
    const auto shot = run.application().simulation().bolts_shot();
    CHECK(shot > 0);
    control.execute("cease");
    const double x = observed(control).at("player").at("x").number();
    run_to(run, control, 180);
    CHECK(run.application().simulation().bolts_shot() == shot);
    CHECK(observed(control).at("player").at("x").number() < x);
    CHECK(run.commands_held().direction == kinetra::Vec2{-1, 0});
}

TEST_CASE("an enemy id that observe answers is one inspect takes") {
    dotio::ControlledRun run(7, dotio::Difficulty::legendary);
    kinetra::ControlInterpreter control(run.target());
    run.time().set_paused(true);
    control.execute("view 1280 720");
    run_to(run, control, 120);
    const auto enemies = observed(control).at("enemies").array();
    REQUIRE_FALSE(enemies.empty());
    for (const auto &enemy : enemies) {
        const auto id = enemy.at("id").text();
        const auto answer = kinetra::parse_json(*control.execute("inspect " + id));
        CHECK_MESSAGE(answer.at("ok").boolean(), id);
    }
}

TEST_CASE("view takes the bounds of its range and a zero view") {
    dotio::ControlledRun run(7, dotio::Difficulty::medium);
    kinetra::ControlInterpreter control(run.target());
    CHECK(kinetra::parse_json(*control.execute("view 65536 65536")).at("ok").boolean());
    CHECK(run.view() == kinetra::Vec2{65536, 65536});
    CHECK(kinetra::parse_json(*control.execute("view 0 0")).at("ok").boolean());
    CHECK(run.view() == kinetra::Vec2{0, 0});
    CHECK(kinetra::parse_json(*control.execute("go 1 -1")).at("ok").boolean());
    CHECK(run.commands_held().direction == kinetra::Vec2{1, -1});
}

TEST_CASE("the outcome keeps naming the first life after the run restarts and the player dies again") {
    dotio::ControlledRun run(3, dotio::Difficulty::legendary);
    kinetra::ControlInterpreter control(run.target());
    control.execute("view 1280 720");
    auto &world = run.application().simulation();
    REQUIRE(world.after_death() == dotio::AfterDeath::restart);
    constexpr std::uint64_t cap = std::uint64_t{20} * 60 * 60;
    while (run.ticks() < cap && !dotio::round_outcome(world).ended)
        run.frame();
    const auto first = kinetra::parse_json(*control.execute("outcome"));
    REQUIRE(first.at("ended").boolean());
    const auto resets = world.reset_count();
    while (run.ticks() < 2 * cap && world.reset_count() == resets)
        run.frame();
    REQUIRE(world.reset_count() > resets);
    const auto later = kinetra::parse_json(*control.execute("outcome"));
    CHECK(later.at("ended").boolean());
    CHECK(later.at("reason").text() == first.at("reason").text());
    CHECK(later.at("numbers").at("seconds").number() == first.at("numbers").at("seconds").number());
    CHECK(later.at("numbers").at("kills").number() == first.at("numbers").at("kills").number());
}

TEST_CASE("observe answers every length in the frame of its positions") {
    dotio::ControlledRun run(7, dotio::Difficulty::easy);
    kinetra::ControlInterpreter control(run.target());
    const auto player = kinetra::parse_json(*control.execute("observe")).at("data").at("player");
    const auto &body = run.application().simulation().get_player().body;
    CHECK(player.at("radius").number() == doctest::Approx(dotio::world_length(body.radius)));
    CHECK(player.at("radius").number() == doctest::Approx(0.8));
    CHECK(player.at("bolt_speed").number() == doctest::Approx(0.244));
    const auto position = dotio::to_world(body.position + run.application().simulation().world_offset());
    CHECK(player.at("x").number() == doctest::Approx(position.x));
    CHECK(player.at("y").number() == doctest::Approx(position.y));
}

TEST_CASE("observe names the gifts near the player, in the frame of its positions (#478)") {
    dotio::ControlledRun run(7, dotio::Difficulty::easy);
    kinetra::ControlInterpreter control(run.target());
    auto &world = run.application().simulation();
    const auto gifts = [&] {
        return kinetra::parse_json(*control.execute("observe")).at("data").at("gifts").array();
    };
    const auto laid = gifts().size();
    const auto near = [&](const dotio::Gift &gift) {
        return kinetra::length(gift.position - world.get_player().body.position) <= 800;
    };
    CHECK(laid == std::size_t(std::ranges::count_if(world.gifts(), near)));
    CHECK(laid < world.gifts().size());
    world.get_player().body.position.x += 4000;
    REQUIRE(world.stream_around_player().x != 0);
    const auto player = world.get_player().body.position;
    const auto before = gifts().size();
    world.add_gift({.kind = dotio::GiftKind::mana, .position = player + kinetra::Vec2{100, 0}});
    world.add_gift({.kind = dotio::GiftKind::health, .position = player + kinetra::Vec2{0, 799}});
    world.add_gift({.kind = dotio::GiftKind::health, .position = player + kinetra::Vec2{0, 801}});
    const auto seen = gifts();
    REQUIRE(seen.size() == before + 2);
    const auto at = dotio::to_world(player + kinetra::Vec2{100, 0} + world.world_offset());
    CHECK(seen[before].at("kind").text() == "mana");
    CHECK(seen[before].at("x").number() == doctest::Approx(at.x));
    CHECK(seen[before].at("y").number() == doctest::Approx(at.y));
    CHECK(seen[before].at("radius").number() == doctest::Approx(0.92));
    CHECK(seen[before + 1].at("kind").text() == "health");
}

TEST_CASE("observe says which enemies are elites, and the reach of a large gift (#479)") {
    dotio::ControlledRun run(7, dotio::Difficulty::hard);
    kinetra::ControlInterpreter control(run.target());
    auto &world = run.application().simulation();
    for (const std::size_t slot : {0u, 1u}) {
        auto &enemy = world.get_enemies()[slot];
        enemy.set_elite(slot == 1);
        enemy.reset();
    }
    world.add_gift(
        {.kind = dotio::GiftKind::mana, .position = world.get_player().body.position, .large = true});
    const auto seen = kinetra::parse_json(*control.execute("observe")).at("data");
    const auto &enemies = seen.at("enemies").array();
    REQUIRE(enemies.size() == 2);
    CHECK_FALSE(enemies[0].at("elite").boolean());
    CHECK(enemies[0].at("radius").number() == doctest::Approx(0.8));
    CHECK(enemies[1].at("elite").boolean());
    CHECK(enemies[1].at("radius").number() == doctest::Approx(1.12));
    CHECK(seen.at("gifts").array().back().at("radius").number() == doctest::Approx(1.4 * 0.92));
}

TEST_CASE("observe names the ally with its state and health, and the cages near the player (#480)") {
    dotio::ControlledRun run(7, dotio::Difficulty::hard);
    kinetra::ControlInterpreter control(run.target());
    auto &world = run.application().simulation();
    const auto seen = [&] { return kinetra::parse_json(*control.execute("observe")).at("data"); };
    CHECK(seen().at("ally").is_null());
    world.get_player().body.position.x += 4000;
    REQUIRE(world.stream_around_player().x != 0);
    const auto cage = world.cages().all().front();
    const auto at = dotio::to_world(cage.position + world.world_offset());
    for (const float away : {799.f, 801.f}) {
        world.get_player().body.position = cage.position + kinetra::Vec2{0, away};
        const auto cages = seen().at("cages").array();
        CHECK(cages.size() ==
              std::size_t(std::ranges::count_if(world.cages().all(), [&](const dotio::Cage &each) {
                  return kinetra::length(each.position - world.get_player().body.position) <= 800;
              })));
        const auto found = std::ranges::find_if(
            cages, [&](const auto &each) { return each.at("x").number() == doctest::Approx(at.x); });
        REQUIRE((found != cages.end()) == (away < 800));
        if (away > 800)
            continue;
        CHECK(found->at("y").number() == doctest::Approx(at.y));
        CHECK(found->at("radius").number() == doctest::Approx(1.52));
        CHECK_FALSE(found->at("empty").boolean());
    }
    world.get_player().body.position = cage.position;
    world.free_ally(cage);
    world.ally().hit();
    const auto after = seen();
    const auto &ally = after.at("ally");
    CHECK(ally.at("x").number() == doctest::Approx(at.x));
    CHECK(ally.at("y").number() == doctest::Approx(at.y));
    CHECK(ally.at("state").text() == "FOLLOW");
    CHECK(ally.at("health").integer() == dotio::Ally::full_hits - 1);
    CHECK(ally.at("max_health").integer() == dotio::Ally::full_hits);
    CHECK(after.at("cages").array().front().at("empty").boolean());
}

TEST_CASE("observe tells where an announced hunter comes from and in how many seconds, then the hunter "
          "itself (#479)") {
    dotio::ControlledRun run(7, dotio::Difficulty::hard);
    kinetra::ControlInterpreter control(run.target());
    auto &world = run.application().simulation();
    const auto seen = [&] { return kinetra::parse_json(*control.execute("observe")).at("data"); };
    CHECK(seen().at("hunter").is_null());
    world.get_player().body.position.x += 4000;
    REQUIRE(world.stream_around_player().x != 0);
    world.get_player().body.position = world.cages().all().front().position;
    dotio::testing::call_hunter(world);
    const auto from = dotio::to_world(world.place_of(world.hunts().call()->from) + world.world_offset());
    const auto called = seen().at("hunter");
    CHECK(called.at("x").number() == doctest::Approx(from.x));
    CHECK(called.at("y").number() == doctest::Approx(from.y));
    CHECK(called.at("seconds").number() == doctest::Approx(12));
    dotio::testing::send_hunter(world, world.get_player().body.position + kinetra::Vec2{300, 0});
    const auto after = seen();
    CHECK(after.at("hunter").is_null());
    const auto &enemies = after.at("enemies").array();
    const auto hunter = std::ranges::find_if(
        enemies, [](const auto &enemy) { return enemy.at("state").text() == "HUNT"; });
    REQUIRE(hunter != enemies.end());
    CHECK(hunter->at("hits").integer() == 6 * dotio::difficulty_presets[2].enemy_hits);
    CHECK(hunter->at("radius").number() == doctest::Approx(1.08));
}

TEST_CASE("a round that the hunter ends has the reason hunter (#479)") {
    dotio::ControlledRun run(7, dotio::Difficulty::hard);
    auto &world = run.application().simulation();
    world.end_round(dotio::DeathCause::hunter, {1, 0});
    CHECK(dotio::round_outcome(world).reason == "hunter");
}

TEST_CASE("a branch keeps an announced hunter and a living one, and its search plays on as the run's "
          "(#479)") {
    for (const bool lives : {false, true}) {
        CAPTURE(lives);
        dotio::ControlledRun run(42, dotio::Difficulty::hard);
        run.application().debug = run.application().invulnerable = true;
        kinetra::ControlInterpreter control(run.target());
        control.execute("view 1280 720");
        auto &world = run.application().simulation();
        dotio::testing::call_hunter(world);
        if (lives)
            dotio::testing::send_hunter(world, world.place_of(world.hunts().call()->from)).hits_remaining = 4;
        const auto branch = run.branch(77);
        auto &copied = branch->application().simulation();
        CHECK(copied.hunts().call() == world.hunts().call());
        CHECK(copied.hunts().slot() == world.hunts().slot());
        CHECK(bool(copied.hunter()) == lives);
        CHECK(copied.hunter() == (lives ? &copied.get_enemies()[*copied.hunts().slot()] : nullptr));
        world.roll_anew(77);
        for (int frame = 0; frame < 900; ++frame) {
            run.frame();
            branch->frame();
        }
        CHECK(world.hunter());
        CHECK(branch->fingerprint() == run.fingerprint());
    }
}

TEST_CASE("observe and a held shoot stay in one frame when the world recenters under the player") {
    dotio::ControlledRun run(7, dotio::Difficulty::easy);
    run.application().debug = true;
    run.application().invulnerable = true;
    auto &world = run.application().simulation();
    kinetra::ControlInterpreter control(run.target());
    const auto x_now = [&] {
        return kinetra::parse_json(*control.execute("observe")).at("data").at("player").at("x").number();
    };
    run.frame();
    auto &player = world.get_player();
    const auto row =
        kinetra::grid_cell(player.body.position, dotio::Grid::cell_size, dotio::Grid::origin).row;
    std::optional<kinetra::Vec2> beyond;
    for (int column = 110; column < 140 && !beyond; ++column) {
        const kinetra::Vec2 point =
            dotio::Grid::origin + kinetra::Vec2{(float(column) + 0.5f) * dotio::Grid::cell_size,
                                                (float(row) + 0.5f) * dotio::Grid::cell_size};
        if (run.application().teleport_clear(point, player.body.radius))
            beyond = point;
    }
    REQUIRE(beyond);
    player.body.position = *beyond;
    player.body.velocity = {};

    const auto start = world.window_corner();
    const double before = x_now();
    const double before_y =
        kinetra::parse_json(*control.execute("observe")).at("data").at("player").at("y").number();
    control.execute("shoot " + std::to_string(before + 3) + " " + std::to_string(before_y + 4));
    const auto held = run.commands_held().aim;
    run.frame();
    const auto corner = world.window_corner();
    REQUIRE(corner.column != start.column);
    CHECK(corner.row == start.row);
    CHECK(std::abs(x_now() - before) < 1);
    CHECK(run.commands_held().aim == held);

    const auto offset = dotio::to_world(world.world_offset());
    run.frame();
    CHECK(run.application().last_frame().commands.aim == held - offset);
    CHECK(run.application().last_frame().commands.aim != held);
    CHECK_FALSE(dotio::round_outcome(world).ended);

    const auto shot = world.bolts_shot();
    for (int frame = 0; frame < 120 && world.bolts_shot() == shot; ++frame)
        run.frame();
    REQUIRE(world.bolts_shot() > shot);
    std::optional<kinetra::Vec2> flight;
    float nearest = std::numeric_limits<float>::max();
    for (const auto &bolt : world.get_bolts())
        if (const auto distance = kinetra::distance(bolt.body.position, player.body.position);
            bolt.is_active && distance < nearest) {
            nearest = distance;
            flight = kinetra::normalized(dotio::to_world(bolt.body.velocity));
        }
    REQUIRE(flight);
    CHECK(flight->x == doctest::Approx(0.6).epsilon(0.05));
    CHECK(flight->y == doctest::Approx(0.8).epsilon(0.05));
}

TEST_CASE("observe answers the walls a feeler from the player meets within its reach, in the frame of its "
          "positions") {
    dotio::ControlledRun run(7, dotio::Difficulty::easy);
    kinetra::ControlInterpreter control(run.target());
    const auto data = kinetra::parse_json(*control.execute("observe")).at("data");
    const kinetra::Vec2 me{float(data.at("player").at("x").number()),
                           float(data.at("player").at("y").number())};
    const auto &walls = data.at("walls").array();
    CHECK(walls.size() <= 8);
    for (const auto &wall : walls) {
        const kinetra::Vec2 point{float(wall.at("x").number()), float(wall.at("y").number())};
        CHECK(kinetra::distance(me, point) <= dotio::observed_wall_reach + 1e-3f);
    }

    auto &world = run.application().simulation();
    auto &player = world.get_player();
    const auto row =
        kinetra::grid_cell(player.body.position, dotio::Grid::cell_size, dotio::Grid::origin).row;
    std::optional<kinetra::Vec2> by_wall;
    for (int column = 1; column < 200 && !by_wall; ++column) {
        const kinetra::Vec2 point =
            dotio::Grid::origin + kinetra::Vec2{(float(column) + 0.5f) * dotio::Grid::cell_size,
                                                (float(row) + 0.5f) * dotio::Grid::cell_size};
        if (column + 1 < dotio::Grid::columns &&
            run.application().teleport_clear(point, player.body.radius) &&
            world.grid().cell(row, column + 1) != 0)
            by_wall = point;
    }
    REQUIRE(by_wall);
    player.body.position = *by_wall;
    const auto beside = kinetra::parse_json(*control.execute("observe")).at("data");
    const double x = beside.at("player").at("x").number();
    const auto &near = beside.at("walls").array();
    const bool east = std::any_of(near.begin(), near.end(), [&](const kinetra::ControlValue &wall) {
        return wall.at("x").number() > x + 0.5 && wall.at("x").number() < x + 4.5;
    });
    CHECK(east);
}

TEST_CASE("observe answers at most one wall per feeler, east first and then counterclockwise in its frame") {
    dotio::ControlledRun run(7, dotio::Difficulty::easy);
    kinetra::ControlInterpreter control(run.target());
    auto &player = run.application().simulation().get_player();
    const auto diagonal = kinetra::normalized(kinetra::Vec2{1, 1});
    const std::vector<kinetra::Vec2> counterclockwise{{1, 0},  diagonal,  {0, 1},  {-diagonal.x, diagonal.y},
                                                      {-1, 0}, -diagonal, {0, -1}, {diagonal.x, -diagonal.y}};
    std::optional<kinetra::ControlValue> crowded;
    for (int row = 1; row + 1 < dotio::Grid::rows && !crowded; ++row)
        for (int column = 1; column + 1 < dotio::Grid::columns && !crowded; ++column) {
            const kinetra::Vec2 point =
                dotio::Grid::origin + kinetra::Vec2{(float(column) + 0.5f) * dotio::Grid::cell_size,
                                                    (float(row) + 0.5f) * dotio::Grid::cell_size};
            if (!run.application().teleport_clear(point, player.body.radius))
                continue;
            player.body.position = point;
            auto data = kinetra::parse_json(*control.execute("observe")).at("data");
            if (data.at("walls").array().size() >= 4)
                crowded = std::move(data);
        }
    REQUIRE(crowded);
    const kinetra::Vec2 me{float(crowded->at("player").at("x").number()),
                           float(crowded->at("player").at("y").number())};
    int last = -1;
    for (const auto &wall : crowded->at("walls").array()) {
        const kinetra::Vec2 point{float(wall.at("x").number()), float(wall.at("y").number())};
        const auto way = kinetra::normalized(point - me);
        const auto feeler =
            std::find_if(counterclockwise.begin(), counterclockwise.end(),
                         [&way](kinetra::Vec2 each) { return kinetra::dot(way, each) > 0.999f; });
        REQUIRE(feeler != counterclockwise.end());
        const int index = int(feeler - counterclockwise.begin());
        CHECK(index > last);
        last = index;
    }
}

namespace {

kinetra::Vec2 center_of(int row, int column) {
    return dotio::Grid::origin + kinetra::Vec2{(float(column) + 0.5f) * dotio::Grid::cell_size,
                                               (float(row) + 0.5f) * dotio::Grid::cell_size};
}

struct WallBetween {
    kinetra::Vec2 left{}, right{};
};

std::optional<WallBetween> wall_between(dotio::Simulation &world) {
    for (int row = 1; row + 1 < dotio::Grid::rows; ++row)
        for (int column = 1; column + 2 < dotio::Grid::columns; ++column)
            if (world.grid().cell(row, column) == 0 && world.grid().cell(row, column + 1) != 0 &&
                world.grid().cell(row, column + 2) == 0)
                return WallBetween{center_of(row, column), center_of(row, column + 2)};
    return std::nullopt;
}

dotio::Enemy *lone_enemy(dotio::ControlledRun &run) {
    dotio::Enemy *lone = nullptr;
    for (int frame = 0; frame < 600 && !lone; ++frame) {
        run.frame();
        for (auto &enemy : run.application().simulation().get_enemies())
            if (enemy.is_active && !lone)
                lone = &enemy;
    }
    for (auto &enemy : run.application().simulation().get_enemies())
        if (&enemy != lone)
            enemy.is_active = false;
    return lone;
}

}

TEST_CASE("observe answers the player's mana and cooldown, and a shot costs both") {
    dotio::ControlledRun run(7, dotio::Difficulty::easy);
    kinetra::ControlInterpreter control(run.target());
    const auto before = observed(control).at("player");
    CHECK(before.at("mana").number() == doctest::Approx(100));
    CHECK(before.at("max_mana").number() == doctest::Approx(100));
    control.execute("shoot 1000 0");
    double least = 100;
    double longest = 0;
    for (int frame = 0; frame < 60; ++frame) {
        run.frame();
        const auto player = observed(control).at("player");
        least = std::min(least, player.at("mana").number());
        longest = std::max(longest, player.at("cooldown").number());
    }
    CHECK(least < 91);
    CHECK(longest > 10);
    CHECK(longest <= 20);
}

TEST_CASE("observe answers an enemy's hits left, and no sight of it through a wall") {
    dotio::ControlledRun run(7, dotio::Difficulty::legendary);
    kinetra::ControlInterpreter control(run.target());
    auto *enemy = lone_enemy(run);
    REQUIRE(enemy);
    auto &world = run.application().simulation();
    const auto wall = wall_between(world);
    REQUIRE(wall);
    world.get_player().body.position = wall->left;
    enemy->body.position = wall->right;
    enemy->hits_remaining = 3;
    const auto hidden = observed(control).at("enemies").array();
    REQUIRE(hidden.size() == 1);
    CHECK(hidden[0].at("hits").number() == 3);
    CHECK_FALSE(hidden[0].at("sight").boolean());

    enemy->body.position = wall->left + kinetra::Vec2{10, 0};
    CHECK(observed(control).at("enemies").array().at(0).at("sight").boolean());
}

TEST_CASE("observe answers how many enemies see each open spot around the player, frozen ones left out") {
    dotio::ControlledRun run(7, dotio::Difficulty::legendary);
    kinetra::ControlInterpreter control(run.target());
    auto *enemy = lone_enemy(run);
    REQUIRE(enemy);
    auto &world = run.application().simulation();
    const auto wall = wall_between(world);
    REQUIRE(wall);
    world.get_player().body.position = wall->left;
    enemy->body.position = wall->right;
    enemy->frozen = false;
    const auto offset = world.world_offset();
    const auto spots = observed(control).at("spots").array();
    REQUIRE(!spots.empty());
    CHECK(spots.size() <= 8);
    for (const auto &spot : spots) {
        const auto place =
            dotio::from_world({float(spot.at("x").number()), float(spot.at("y").number())}) - offset;
        CHECK(kinetra::distance(place, wall->left) == doctest::Approx(dotio::Grid::cell_size).epsilon(0.001));
        kinetra::Vec2 hit{};
        const bool clear = !world.grid().is_intersecting_any_cell({enemy->body.position, place}, hit);
        CHECK(spot.at("watchers").number() == (clear ? 1 : 0));
        CHECK_FALSE(world.grid().is_intersecting_any_cell({wall->left, place}, hit));
    }
    enemy->body.position = wall->left + kinetra::Vec2{10, 0};
    double seen_by_one = 0;
    const auto open_spots = observed(control).at("spots").array();
    for (const auto &spot : open_spots)
        seen_by_one += spot.at("watchers").number();
    CHECK(seen_by_one > 0);
    enemy->frozen = true;
    const auto unwatched = observed(control).at("spots").array();
    for (const auto &spot : unwatched)
        CHECK(spot.at("watchers").number() == 0);
}

TEST_CASE("observe answers the speed the player settles at, along an axis and in the stick's corner") {
    const std::vector<std::string> sticks{"go 1 0", "go -1 0", "go 1 1", "go -1 -1"};
    for (const auto &stick : sticks) {
        CAPTURE(stick);
        dotio::ControlledRun run(7, dotio::Difficulty::easy);
        kinetra::ControlInterpreter control(run.target());
        const auto start = observed(control).at("player");
        const double top = start.at("top_speed").number();
        const double settle = start.at("settle_ticks").number();
        CHECK(top == doctest::Approx(0.16));
        CHECK(settle == doctest::Approx(4));
        control.execute(stick);
        double fastest = 0;
        for (int frame = 0; frame < 30; ++frame) {
            run.frame();
            const auto player = observed(control).at("player");
            fastest = std::max(fastest, std::hypot(player.at("vx").number(), player.at("vy").number()));
        }
        CHECK(fastest == doctest::Approx(top).epsilon(0.02));
    }
}

namespace {

struct Told {
    std::uint64_t ticks{};
    std::uint64_t fingerprint{};
    std::string seen;
    std::string outcome;
    friend bool operator==(const Told &, const Told &) = default;
};

Told told(dotio::ControlledRun &run, kinetra::ControlInterpreter &control) {
    return {run.ticks(), run.fingerprint(), kinetra::to_json(observed(control)),
            control.execute("outcome").value_or("")};
}

void circle(kinetra::ControlInterpreter &control, int frame) {
    if (frame % 20 == 0)
        control.execute("go " + std::string(frame % 40 == 0 ? "1 0.5" : "-1 0.25"));
    if (frame % 60 == 30)
        control.execute(frame % 120 == 30 ? "shoot 40 -40" : "cease");
}

}

TEST_CASE("a branch with the run's dice sees, plays and ends as the run does, into the next life" *
          doctest::test_suite("long")) {
    bool died_after = false, died_before = false;
    for (const std::uint32_t seed : {3u, 1001u})
        for (const int at : {0, 131, 900}) {
            CAPTURE(seed);
            CAPTURE(at);
            dotio::ControlledRun run(seed, dotio::Difficulty::legendary);
            kinetra::ControlInterpreter control(run.target());
            control.execute("view 1280 720");
            for (int frame = 0; frame < at; ++frame) {
                circle(control, frame);
                run.frame();
            }
            const bool ended = run.target().outcome().ended;
            const auto branch = run.branch(77);
            run.application().simulation().roll_anew(77);
            kinetra::ControlInterpreter branch_control(branch->target());
            REQUIRE(told(*branch, branch_control) == told(run, control));
            for (int frame = at; frame < at + 900; ++frame) {
                circle(control, frame);
                circle(branch_control, frame);
                run.frame();
                branch->frame();
                if (frame % 30 == 0)
                    REQUIRE(told(*branch, branch_control) == told(run, control));
            }
            CHECK(told(*branch, branch_control) == told(run, control));
            died_before = died_before || ended;
            died_after = died_after || (!ended && run.target().outcome().ended);
        }
    CHECK(died_before);
    CHECK(died_after);
}

TEST_CASE("a branch keeps the settings a program changed in the run") {
    for (const std::string setting : {"dotio.simulation.ups 240", "dotio.simulation.ups 30"}) {
        CAPTURE(setting);
        dotio::ControlledRun run(1001, dotio::Difficulty::legendary);
        kinetra::ControlInterpreter control(run.target());
        control.execute("view 1280 720");
        REQUIRE(control.execute("set " + setting).value_or("").starts_with(R"({"ok":true)"));
        const auto branch = run.branch(5);
        run.application().simulation().roll_anew(5);
        kinetra::ControlInterpreter branch_control(branch->target());
        for (int frame = 0; frame < 120; ++frame) {
            run.frame();
            branch->frame();
        }
        CHECK(told(*branch, branch_control) == told(run, control));
    }
}

TEST_CASE("observe shows an ally fall for half a second at no health, and then no ally (#480)") {
    dotio::ControlledRun run(7, dotio::Difficulty::hard);
    kinetra::ControlInterpreter control(run.target());
    auto &world = run.application().simulation();
    const auto seen = [&] { return kinetra::parse_json(*control.execute("observe")).at("data").at("ally"); };
    world.free_ally(world.cages().all().front());
    for (int hit = 0; hit < dotio::Ally::full_hits; ++hit)
        world.ally().hit();
    for (int tick = 0; tick < 30; ++tick) {
        CAPTURE(tick);
        REQUIRE_FALSE(seen().is_null());
        CHECK(seen().at("state").text() == "FALL");
        CHECK(seen().at("health").integer() == 0);
        world.ally().update(1);
    }
    CHECK(seen().is_null());
}

TEST_CASE("a branch keeps the gifts, the crates, the elites, the ally, the cages, the wait for aid and the "
          "dice, and plays on as the run") {
    dotio::ControlledRun run(42, dotio::Difficulty::hard);
    kinetra::ControlInterpreter control(run.target());
    control.execute("view 1280 720");
    auto &world = run.application().simulation();
    world.settings().kill_gift_chance = 0.5f;
    world.settings().first_elite_share = world.settings().later_elite_share = 0.5f;
    const auto home = world.get_player().body.position;
    const auto laid = std::ranges::find_if(
        world.gifts(), [](const dotio::Gift &gift) { return gift.kind == dotio::GiftKind::health; });
    REQUIRE(laid != world.gifts().end());
    world.get_player().body.position = laid->position;
    world.get_player().health = 10;
    world.take_gifts();
    REQUIRE(world.taken_gifts().size() == 1);
    world.get_player().body.position = home;
    const auto strike = [&](std::size_t crate) {
        world.add_bolt(world.get_objects()[crate].body.position - kinetra::Vec2{40, 0}, {30, 0});
        world.update_bolts(1);
    };
    const auto whole = [&] {
        const auto &crates = world.get_objects();
        const auto found = std::ranges::find_if(
            crates, [](const auto &crate) { return crate.gift.has_value() && crate.hits == 0; });
        REQUIRE(found != crates.end());
        return std::size_t(found - crates.begin());
    };
    const auto broken = whole();
    strike(broken);
    strike(broken);
    REQUIRE(world.crates().broken().size() == 1);
    const auto cracked = whole();
    strike(cracked);
    REQUIRE(world.get_objects()[cracked].hits == 1);
    for (int tick = 0; tick < 700; ++tick) {
        world.get_player().mana = 0;
        world.take_gifts();
    }
    REQUIRE(world.pickups().aid_pause() > 0);
    REQUIRE(world.pickups().low_mana_ticks() > 0);
    world.add_gift({.kind = dotio::GiftKind::mana,
                    .position = home + kinetra::Vec2{100, 0},
                    .lasts = 900,
                    .ticks_left = 600,
                    .large = true});
    auto &elite = world.get_enemies()[0];
    elite.set_elite(true);
    elite.reset();
    elite.hits_remaining = 2;
    auto &ally = world.ally();
    world.free_ally(world.cages().all().front());
    ally.free(home + kinetra::Vec2{0, 40});
    ally.hit();
    ally.enter<dotio::Fight>();
    ally.shoot(elite);

    const auto branch = run.branch(77);
    kinetra::ControlInterpreter branch_control(branch->target());
    auto &copied = branch->application().simulation();
    CHECK(kinetra::to_json(observed(branch_control)) == kinetra::to_json(observed(control)));
    CHECK(copied.taken_gifts() == world.taken_gifts());
    CHECK(copied.crates().broken() == world.crates().broken());
    CHECK(copied.get_objects()[cracked].hits == 1);
    CHECK(copied.pickups().aid_pause() == world.pickups().aid_pause());
    CHECK(copied.pickups().low_mana_ticks() == world.pickups().low_mana_ticks());
    CHECK(copied.gifts().back().large);
    CHECK(copied.get_enemies()[0].elite());
    CHECK(copied.get_enemies()[0].body.radius == elite.body.radius);
    CHECK(copied.get_enemies()[0].full_hits() == elite.full_hits());
    CHECK(copied.get_enemies()[0].hits_remaining == 2);
    const auto seen = observed(branch_control);
    CHECK(seen.at("ally").at("state").text() == "FIGHT");
    CHECK(seen.at("ally").at("health").integer() == dotio::Ally::full_hits - 1);
    CHECK(copied.cages().opened() == world.cages().opened());
    CHECK(copied.ally().shot_wait() == dotio::Ally::ticks_per_shot);
    CHECK(copied.ally().gift_wait() == ally.gift_wait());
    const auto &bolts = copied.get_ally_bolts();
    CHECK(std::ranges::count_if(std::span(bolts.get_instances(), bolts.get_size()),
                                &dotio::Bolt::is_active) == 1);
    world.roll_anew(77);
    const auto state = [](dotio::ControlledRun &each) {
        std::ostringstream out;
        each.application().store(out);
        return out.str();
    };
    CHECK(state(*branch) == state(run));

    for (int frame = 0; frame < 600; ++frame) {
        circle(control, frame);
        circle(branch_control, frame);
        for (auto *each : {&run, branch.get()}) {
            auto &played = each->application().simulation();
            played.get_player().mana = std::min(played.get_player().mana, 5.f);
            if (frame % 20 == 0) {
                auto &enemy = played.get_enemies()[0];
                enemy.is_active = true;
                enemy.hits_remaining = 1;
                enemy.body.position = played.get_player().body.position + kinetra::Vec2{200, 0};
                played.add_bolt(enemy.body.position - kinetra::Vec2{60, 0}, {60, 0});
                played.update_bolts(1);
            }
            each->frame();
        }
        if (frame % 60 == 0)
            REQUIRE(told(*branch, branch_control) == told(run, control));
    }
    CHECK(world.round_kills() > 0);
    CHECK(state(*branch) == state(run));

    const auto before = state(run);
    copied.reset();
    CHECK(copied.taken_gifts().empty());
    CHECK(copied.crates().broken().empty());
    CHECK(copied.cages().opened().empty());
    CHECK_FALSE(copied.ally().is_active);
    CHECK(state(run) == before);
}

TEST_CASE("a branch of a round that cannot be lost cannot be lost either") {
    dotio::ControlledRun run(1001, dotio::Difficulty::legendary);
    run.application().debug = true;
    run.application().invulnerable = true;
    run.frame();
    const auto branch = run.branch(5);
    run.application().simulation().roll_anew(5);
    for (auto *each : {&run, branch.get()}) {
        auto &world = each->application().simulation();
        world.get_player().health = 1;
        for (int arrow = 0; arrow < 3; ++arrow)
            world.add_arrow(world.get_player().body.position, {});
        for (int frame = 0; frame < 5; ++frame)
            each->frame();
    }
    CHECK_FALSE(run.target().outcome().ended);
    CHECK_FALSE(branch->target().outcome().ended);
}

TEST_CASE("a new enemy has the hits left its difficulty gives it, and a bolt takes one") {
    for (const auto difficulty : {dotio::Difficulty::easy, dotio::Difficulty::medium, dotio::Difficulty::hard,
                                  dotio::Difficulty::legendary}) {
        CAPTURE(dotio::difficulty_word(difficulty));
        dotio::ControlledRun run(7, difficulty);
        kinetra::ControlInterpreter control(run.target());
        auto *enemy = lone_enemy(run);
        REQUIRE(enemy);
        auto &world = run.application().simulation();
        const int full = world.difficulty_settings().enemy_hits;
        CHECK(observed(control).at("enemies").array().at(0).at("hits").number() == full);
        world.add_bolt(enemy->body.position, {});
        world.update_bolts(1);
        const auto left = observed(control).at("enemies").array();
        if (full == 1) {
            CHECK(left.empty());
        } else {
            REQUIRE(left.size() == 1);
            CHECK(left[0].at("hits").number() == full - 1);
        }
    }
}
