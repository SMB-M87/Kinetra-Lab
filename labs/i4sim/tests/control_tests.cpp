#include "i4sim/control.h"
#include "i4sim/simulation/detail/floor_plan.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/simulation/log.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace {

const std::filesystem::path corridor =
    std::filesystem::path(KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR) / "showcase" / "corridor-passing.json";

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

}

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

TEST_CASE(
    "a disrupt command breaks and repairs a mover at a tick boundary, and the same script repeats exactly") {
    const auto script = [](std::uint64_t &fingerprint, std::vector<std::string> &answers) {
        i4sim::ControlledRun run(corridor, 42, 200);
        kinetra::ControlInterpreter control(run.target());
        const auto start = run.controller().simulation().ticks();
        answers = session(run, control,
                          {"pause", "run-to " + std::to_string(start + 40), "disrupt mover APM4220_west",
                           "run-to " + std::to_string(start + 80), "disrupt mover 0 repair",
                           "run-to " + std::to_string(start + 120)});
        const auto &applied = run.controller().simulation().disruptions();
        REQUIRE(applied.size() == 2);
        CHECK(applied[0].disruption == i4sim::Disruption{i4sim::DisruptionKind::mover_failure, 0, true});
        CHECK(applied[0].tick == start + 41);
        CHECK(applied[1].disruption == i4sim::Disruption{i4sim::DisruptionKind::mover_failure, 0, false});
        CHECK(applied[1].tick == start + 81);
        fingerprint = run.controller().simulation().fingerprint();
    };
    std::uint64_t first = 0, second = 0;
    std::vector<std::string> answers, again;
    script(first, answers);
    script(second, again);
    CHECK(first == second);
    CHECK(answers == again);
    for (const auto &answer : answers)
        CHECK(answer.starts_with(R"({"ok":true)"));
}

TEST_CASE("a disrupt command closes and opens an aisle by position or cell, and rushes a product") {
    i4sim::ControlledRun run(corridor, 42, 200);
    kinetra::ControlInterpreter control(run.target());
    const auto &simulation = run.controller().simulation();
    const auto at = simulation.fleet().movers[0].body.position;
    const auto cell = simulation.floor_plan().grid().cell(at);
    const auto start = simulation.ticks();
    const auto answers =
        session(run, control,
                {"pause", "disrupt aisle " + std::to_string(int(at.x)) + "," + std::to_string(int(at.y)),
                 "run-to " + std::to_string(start + 10), "disrupt aisle " + std::to_string(cell) + " repair",
                 "disrupt rush 1", "disrupt rush 1 repair", "disrupt aisle 1e9,0", "disrupt rush first"});
    REQUIRE(answers.size() == 8);
    for (std::size_t i = 0; i < 4; ++i)
        CHECK(answers[i].starts_with(R"({"ok":true)"));
    const auto &applied = simulation.disruptions();
    REQUIRE(applied.size() >= 2);
    CHECK(applied[0].disruption ==
          i4sim::Disruption{i4sim::DisruptionKind::aisle_block, std::size_t(cell), true});
    CHECK(applied[1].disruption ==
          i4sim::Disruption{i4sim::DisruptionKind::aisle_block, std::size_t(cell), false});
    CHECK(answers[5].find("usage: disrupt") != std::string::npos);
    CHECK(answers[6].find("names no aisle on free floor: 1e9,0") != std::string::npos);
    CHECK(answers[7].find("names a product number: first") != std::string::npos);
}

TEST_CASE("a disrupt command opens an aisle by a point in any of its cells, not only where it was closed") {
    i4sim::ControlledRun run(corridor, 42, 200);
    kinetra::ControlInterpreter control(run.target());
    const auto &simulation = run.controller().simulation();
    const auto &floor = simulation.floor_plan();
    const auto origin = floor.grid().cell(simulation.fleet().movers[0].body.position);
    const auto cells = floor.aisle_cells(origin);
    const auto other = std::ranges::find_if(cells, [&](int cell) { return cell != origin; });
    REQUIRE(other != cells.end());
    const auto point = floor.grid().center(*other);
    const auto start = simulation.ticks();
    const auto answers = session(
        run, control,
        {"pause", "disrupt aisle " + std::to_string(origin), "run-to " + std::to_string(start + 10),
         "disrupt aisle " + std::to_string(int(point.x)) + "," + std::to_string(int(point.y)) + " repair",
         "run-to " + std::to_string(start + 20)});
    REQUIRE(answers.size() == 5);
    for (const auto &answer : answers)
        CHECK(answer.starts_with(R"({"ok":true)"));
    const auto &applied = simulation.disruptions();
    REQUIRE(applied.size() == 2);
    CHECK(applied[1].disruption ==
          i4sim::Disruption{i4sim::DisruptionKind::aisle_block, std::size_t(origin), false});
    CHECK(floor.closed_aisles().empty());
}

TEST_CASE("a disrupt command names its usage and refuses a target that does not exist") {
    i4sim::ControlledRun run(corridor, 42, 200);
    kinetra::ControlInterpreter control(run.target());
    const auto answers = session(run, control,
                                 {"disrupt", "disrupt crane 0", "disrupt mover 0 later",
                                  "disrupt mover nobody", "disrupt producer 99", "disrupt mover 7"});
    REQUIRE(answers.size() == 6);
    for (std::size_t i = 0; i < 3; ++i)
        CHECK(answers[i].find("usage: disrupt <mover|producer> <id or index> [repair] | disrupt aisle") !=
              std::string::npos);
    CHECK(answers[3].find("names no mover: nobody") != std::string::npos);
    CHECK(answers[4].find("names no producer: 99") != std::string::npos);
    CHECK(answers[5].find("names no mover: 7") != std::string::npos);
    CHECK(run.controller().simulation().disruptions().empty());
}
