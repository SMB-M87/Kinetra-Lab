#include "dotio/control.h"
#include "kinetra_lab/record.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/control/record.h>
#include <kinetra/simulation/log.h>

#include <doctest/doctest.h>

#include <optional>
#include <sstream>
#include <string>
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
}
