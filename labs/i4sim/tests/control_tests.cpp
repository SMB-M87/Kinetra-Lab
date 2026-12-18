// A scripted session of the agent channel on i4sim (i4sim/control.h, SMB-M87/Kinetra#425): it
// pauses, steps, sets a row, runs to a tick, inspects a mover, sends input, and checks every
// answer.
#include "i4sim/control.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/simulation/log.h>

#include <doctest/doctest.h>

#include <filesystem>
#include <string>
#include <vector>

namespace {

const std::filesystem::path corridor =
    std::filesystem::path(KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR) / "showcase" / "corridor-passing.json";

/// The answers to `lines`, run as the channel runs them: queued, with frames between until
/// every answer came (at most `frames`).
std::vector<std::string> session(i4sim::ControlledRun &run, kinetra::ControlInterpreter &control,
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

TEST_CASE("a scripted i4sim session pauses, steps, sets, runs to a tick, inspects a mover and sends input") {
    kinetra::Log log(kinetra::LogLevel::info);
    auto &records = log.add_sink<kinetra::RingLogSink>(256);
    i4sim::ControlledRun run(corridor, 42, 200, &log);
    kinetra::ControlInterpreter control(run.target());
    const auto start = run.controller().simulation().ticks();
    const auto at = [&](std::uint64_t ticks) { return std::to_string(start + ticks); };

    const auto answers =
        session(run, control,
                {"pause", "step 3", "inspect APM4220_west", "inspect 0", "set i4sim.simulation.ups 100",
                 "run-to " + at(20), "input tap one", "inspect nobody"});
    REQUIRE(answers.size() == 8);
    CHECK(answers[0] == R"({"ok":true,"tick":)" + at(0) + R"(,"command":"pause","paused":true})");
    CHECK(answers[1] == R"({"ok":true,"tick":)" + at(3) + R"(,"command":"step","ticks":3})");
    CHECK(answers[2].starts_with(R"({"ok":true,"tick":)" + at(3) +
                                 R"(,"command":"inspect","object":"APM4220_west","title":")"));
    // The same mover by its index: the same details, only the object's words differ.
    CHECK(answers[3].substr(answers[3].find(R"("title")")) ==
          answers[2].substr(answers[2].find(R"("title")")));
    CHECK(answers[4].find(R"("value":"100")") != std::string::npos);
    CHECK(answers[5] == R"({"ok":true,"tick":)" + at(20) + R"(,"command":"run-to"})");
    CHECK(answers[6] == R"({"ok":true,"tick":)" + at(20) + R"(,"command":"input","event":"tap one"})");
    CHECK(answers[7] ==
          R"({"ok":false,"tick":)" + at(20) + R"(,"command":"inspect","error":"Unknown mover ID: nobody"})");
    CHECK(run.controller().time().paused());

    int swaps = 0;
    for (const auto &record : records.records())
        swaps += record.category == "debug.swap";
    CHECK(swaps == 1);
}

TEST_CASE("an i4sim run-to stops on its tick at any rate and the simulation stays paused there") {
    for (const char *ups : {"100", "400"}) {
        CAPTURE(ups);
        i4sim::ControlledRun run(corridor, 42, 200);
        kinetra::ControlInterpreter control(run.target());
        const auto start = run.controller().simulation().ticks();
        const auto target = std::to_string(start + 17);
        const auto answers = session(
            run, control, {"pause", std::string("set i4sim.simulation.ups ") + ups, "run-to " + target});
        REQUIRE(answers.size() == 3);
        CHECK(answers[1].starts_with(R"({"ok":true)"));
        CHECK(answers[2] == R"({"ok":true,"tick":)" + target + R"(,"command":"run-to"})");
        CHECK(run.controller().simulation().ticks() == start + 17);
        for (int frame = 0; frame < 60; ++frame)
            run.frame();
        CHECK(run.controller().simulation().ticks() == start + 17);
        CHECK(run.controller().time().paused());
        // A step after the run-to still runs exactly its ticks.
        CHECK(session(run, control, {"step 2"}).front() ==
              R"({"ok":true,"tick":)" + std::to_string(start + 19) + R"(,"command":"step","ticks":2})");
    }
}

TEST_CASE("an i4sim run-to a tick already passed is refused and runs nothing") {
    i4sim::ControlledRun run(corridor, 42, 200);
    kinetra::ControlInterpreter control(run.target());
    const auto start = run.controller().simulation().ticks();
    const auto now = std::to_string(start + 4);
    const auto answers = session(run, control, {"pause", "step 4", "run-to " + std::to_string(start)});
    REQUIRE(answers.size() == 3);
    CHECK(answers[2] == R"({"ok":false,"tick":)" + now + R"(,"command":"run-to","error":"tick )" +
                            std::to_string(start) + R"( has passed"})");
    for (int frame = 0; frame < 20; ++frame)
        run.frame();
    CHECK(run.controller().simulation().ticks() == start + 4);
}
