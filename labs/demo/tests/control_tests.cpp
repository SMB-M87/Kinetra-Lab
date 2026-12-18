// A scripted session of the agent channel on Demo (demo/control.h, SMB-M87/Kinetra#425): it
// pauses, steps, sets a row, inspects an agent and runs to a tick, and checks every answer.
#include "demo/control.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/simulation/log.h>

#include <doctest/doctest.h>

#include <array>
#include <charconv>
#include <string>
#include <string_view>
#include <vector>

namespace {

/// The answers to `lines`, run as the channel runs them: queued, with frames between until
/// every answer came (at most `frames`).
std::vector<std::string> session(demo::ControlledRun &run, kinetra::ControlInterpreter &control,
                                 const std::vector<std::string> &lines, int frames = 400) {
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

std::string text(float value) {
    std::array<char, 32> buffer{};
    const auto written = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    return {buffer.data(), written.ptr};
}

} // namespace

TEST_CASE("a scripted Demo session pauses, steps, sets, inspects and runs to a tick") {
    kinetra::Log log(kinetra::LogLevel::info);
    auto &records = log.add_sink<kinetra::RingLogSink>(256);
    demo::ControlledRun run(42, demo::Scenario::terrain, &log);
    kinetra::ControlInterpreter control(run.target());
    const auto home = run.application().simulation().population().agents().front().home();
    const auto agent = text(home.x) + "," + text(home.y);

    const auto answers = session(run, control,
                                 {"pause", "step 3", "get demo.simulation.ups", "set demo.simulation.ups 60",
                                  "set demo.simulation.gravity on", "inspect " + agent, "run-to 10", "list"});
    REQUIRE(answers.size() == 8);
    CHECK(answers[0] == R"({"ok":true,"tick":0,"command":"pause","paused":true})");
    CHECK(answers[1] == R"({"ok":true,"tick":3,"command":"step","ticks":3})");
    CHECK(answers[2] == R"({"ok":true,"tick":3,"command":"get","id":"demo.simulation.ups","label":"UPS",)"
                        R"("kind":"button","value":"120","ops":["set"]})");
    CHECK(answers[3].ends_with(
        R"("id":"demo.simulation.ups","label":"UPS","kind":"button","value":"60","ops":["set"]})"));
    CHECK(
        answers[4].find(R"("id":"demo.simulation.gravity","label":"GRAVITY","kind":"check","active":true)") !=
        std::string::npos);
    CHECK(run.application().gravity());
    CHECK(answers[5].starts_with(R"({"ok":true,"tick":3,"command":"inspect","object":")" + agent +
                                 R"(","title":")"));
    CHECK(answers[5].find(R"("value":)") != std::string::npos);
    CHECK(answers[6] == R"({"ok":true,"tick":10,"command":"run-to"})");
    CHECK(run.ticks() == 10);
    CHECK(answers[7].find(R"("id":"demo.sections.simulation")") != std::string::npos);
    CHECK(run.application().time().paused());

    // Every command is in the log, and the two changes are swap records at their tick.
    int commands = 0, swaps = 0;
    for (const auto &record : records.records()) {
        commands += record.category == "control";
        swaps += record.category == "debug.swap";
    }
    CHECK(commands == 8);
    CHECK(swaps == 2);
}

TEST_CASE("a Demo session names its object as --inspect does, and refuses another") {
    demo::ControlledRun run(42, demo::Scenario::terrain);
    kinetra::ControlInterpreter control(run.target());
    CHECK(control.execute("inspect 12345,67890") ==
          R"({"ok":false,"tick":0,"command":"inspect","error":"no object 12345,67890"})");
    CHECK(control.execute("inspect north") ==
          R"({"ok":false,"tick":0,"command":"inspect","error":"Expected the agent's home coordinates X,Y"})");
    CHECK(control.execute("quit") == R"({"ok":true,"tick":0,"command":"quit"})");
    CHECK(run.quit());
}
