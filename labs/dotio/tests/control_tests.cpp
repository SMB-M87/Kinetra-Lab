// A scripted session of the agent channel on Dotio (dotio/control.h, SMB-M87/Kinetra#425): it
// pauses, steps, sets a row, runs to a tick, inspects an enemy, and checks every answer.
#include "dotio/control.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/simulation/log.h>

#include <doctest/doctest.h>

#include <string>
#include <vector>

namespace {

/// The answers to `lines`, run as the channel runs them: queued, with frames between until
/// every answer came (at most `frames`).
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

} // namespace

TEST_CASE("a scripted Dotio session pauses, steps, sets, runs to a tick and inspects an enemy") {
    kinetra::Log log(kinetra::LogLevel::info);
    auto &records = log.add_sink<kinetra::RingLogSink>(256);
    dotio::ControlledRun run(42, dotio::Difficulty::medium, &log);
    kinetra::ControlInterpreter control(run.target());

    // Enemy 0-1 comes at tick 123 on seed 42 (the `--inspect` trace's test, labs/dotio/CMakeLists.txt).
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
        // Refused as text that names no enemy, not looked up as some other enemy.
        CHECK(answer.starts_with(
            R"({"ok":false,"tick":0,"command":"inspect","error":"Invalid numeric argument: )"));
    }
    CHECK(session(run, control, {"step 1"}) ==
          std::vector<std::string>{R"({"ok":true,"tick":1,"command":"step","ticks":1})"});
}
