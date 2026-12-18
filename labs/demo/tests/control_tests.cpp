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

namespace {

kinetra::Vec2 player_position(demo::ControlledRun &run) {
    const auto &bodies = run.application().simulation().bodies();
    return bodies.body(bodies.player()).position;
}

} // namespace

TEST_CASE("a Demo run-to stops on its tick at any rate and stays there") {
    for (const char *ups : {"60", "120", "480"}) {
        CAPTURE(ups);
        demo::ControlledRun run(7, demo::Scenario::terrain);
        kinetra::ControlInterpreter control(run.target());
        const auto answers =
            session(run, control, {std::string("set demo.simulation.ups ") + ups, "run-to 5"});
        REQUIRE(answers.size() == 2);
        CHECK(answers[0].starts_with(R"({"ok":true)"));
        CHECK(answers[1] == R"({"ok":true,"tick":5,"command":"run-to"})");
        CHECK(run.ticks() == 5);
        // Paused at the target: later frames run nothing.
        for (int frame = 0; frame < 30; ++frame)
            run.frame();
        CHECK(run.ticks() == 5);
        CHECK(run.application().time().paused());
    }
}

TEST_CASE("a Demo run-to a tick already passed is refused and runs nothing") {
    demo::ControlledRun run(7, demo::Scenario::terrain);
    kinetra::ControlInterpreter control(run.target());
    const auto answers = session(run, control, {"step 6", "run-to 4", "run-to 6"});
    REQUIRE(answers.size() == 3);
    CHECK(answers[1] == R"({"ok":false,"tick":6,"command":"run-to","error":"tick 4 has passed"})");
    CHECK(answers[2] == R"({"ok":true,"tick":6,"command":"run-to"})");
    for (int frame = 0; frame < 10; ++frame)
        run.frame();
    CHECK(run.ticks() == 6);
}

TEST_CASE("a paused Demo runs on the channel's resume and stops on its pause") {
    demo::ControlledRun run(7, demo::Scenario::terrain);
    kinetra::ControlInterpreter control(run.target());
    // Paused as kinetra_lab::run_controlled starts it.
    run.application().time().set_paused(true);
    for (int frame = 0; frame < 10; ++frame)
        run.frame();
    const auto before = run.ticks();
    CHECK(control.execute("resume").value().starts_with(R"({"ok":true)"));
    for (int frame = 0; frame < 10; ++frame)
        run.frame();
    CHECK(run.ticks() > before);
    CHECK(control.execute("pause").value().starts_with(R"({"ok":true)"));
    const auto paused_at = run.ticks();
    for (int frame = 0; frame < 10; ++frame)
        run.frame();
    CHECK(run.ticks() == paused_at);
}

TEST_CASE("Demo steps and a run-to of several ticks a frame reach the same world from the same seed") {
    demo::ControlledRun stepped(11, demo::Scenario::terrain);
    demo::ControlledRun ran(11, demo::Scenario::terrain);
    kinetra::ControlInterpreter step_control(stepped.target());
    kinetra::ControlInterpreter run_control(ran.target());
    // At 480 UPS a running frame runs four ticks; a step runs one.
    REQUIRE(session(stepped, step_control, {"pause", "set demo.simulation.ups 480", "step 25"}).size() == 3);
    REQUIRE(session(ran, run_control, {"pause", "set demo.simulation.ups 480", "run-to 25"}).size() == 3);
    REQUIRE(stepped.ticks() == 25);
    REQUIRE(ran.ticks() == 25);
    const auto a = stepped.application().simulation().population().agents();
    const auto b = ran.application().simulation().population().agents();
    REQUIRE(a.size() == b.size());
    const auto &bodies_a = stepped.application().simulation().bodies();
    const auto &bodies_b = ran.application().simulation().bodies();
    for (std::size_t i = 0; i < a.size(); ++i) {
        CAPTURE(i);
        CHECK(bodies_a.body(a[i].body()).position == bodies_b.body(b[i].body()).position);
    }
    CHECK(player_position(stepped) == player_position(ran));
}

TEST_CASE("Demo's channel input moves the player as a held key does") {
    demo::ControlledRun still(3, demo::Scenario::terrain);
    demo::ControlledRun moved(3, demo::Scenario::terrain);
    kinetra::ControlInterpreter still_control(still.target());
    kinetra::ControlInterpreter moved_control(moved.target());
    const auto start = player_position(moved);
    REQUIRE(session(still, still_control, {"pause", "step 30"}).size() == 2);
    const auto answers = session(moved, moved_control, {"pause", "input press d", "step 30"});
    REQUIRE(answers.size() == 3);
    CHECK(answers[1] == R"({"ok":true,"tick":0,"command":"input","event":"press d"})");
    // D strafes right; the player without input stays where it was.
    CHECK(player_position(still) == start);
    CHECK(player_position(moved) != start);
}
