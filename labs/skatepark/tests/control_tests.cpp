#include "skatepark/control.h"

#include "kinetra_lab/record.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/control/record.h>

#include <doctest/doctest.h>

#include <optional>
#include <sstream>
#include <string>

using skatepark::ControlledRun;

static_assert(kinetra_lab::RecordedRun<ControlledRun>);

namespace {

ControlledRun reference_run() {
    return ControlledRun(skatepark::reference_park(), skatepark::reference_start());
}

std::string ask(ControlledRun &run, const std::string &line) {
    kinetra::ControlInterpreter interpreter(run.target());
    return interpreter.execute(line).value_or("");
}

}

TEST_CASE("A command run rides the park and tells how") {
    auto run = reference_run();
    CHECK(ask(run, "observe").find("\"stance\":\"riding\"") != std::string::npos);
    CHECK(ask(run, "observe").find("\"airborne\":false") != std::string::npos);
    const float start = run.rider().state().board.position.y;
    ask(run, "go 0 1");
    for (int i = 0; i < 120; ++i)
        run.frame();
    CHECK(run.ticks() == 120);
    CHECK(run.rider().speed() > 3);
    CHECK(run.rider().state().board.position.y < start - 1);
    ask(run, "go 0 0");
    ask(run, "hold pop");
    for (int i = 0; i < 60; ++i)
        run.frame();
    CHECK(ask(run, "observe").find("\"stance\":\"crouching\"") != std::string::npos);
    ask(run, "release pop");
    for (int i = 0; i < 40; ++i)
        run.frame();
    CHECK(ask(run, "observe").find("\"airborne\":true") != std::string::npos);
    ask(run, "restart");
    run.frame();
    CHECK(run.rider().speed() == 0);
    CHECK(run.rider().state().board.position.y == doctest::Approx(start));
}

TEST_CASE("Commands with wrong words are refused and change nothing") {
    auto run = reference_run();
    const auto before = run.fingerprint();
    for (const char *line : {"go", "go 1", "go 2 0", "go nan 0", "go left up", "hold", "hold jump", "release",
                             "restart now", "observe all"}) {
        CAPTURE(line);
        CHECK(ask(run, line).find("\"ok\":false") != std::string::npos);
    }
    CHECK(run.fingerprint() == before);
}

TEST_CASE("A recorded ride replays exactly, and a changed one is noticed") {
    std::stringstream file;
    {
        auto run = reference_run();
        run.time().set_paused(true);
        kinetra::RunRecorder recorder(
            file, kinetra_lab::record_header(run, skatepark::record_kind, skatepark::record_version, 0, {}));
        kinetra::ControlInterpreter interpreter(kinetra_lab::recorded_target(run, &recorder));
        for (const char *line :
             {"resume", "go 0 1", "hold pop", "release pop", "go -1 0", "go 0.5 1", "restart"}) {
            interpreter.execute(line);
            for (int i = 0; i < 40; ++i)
                kinetra_lab::recorded_frame(run, &recorder);
        }
        recorder.end();
    }
    const auto replayed = [](const std::string &text) {
        std::istringstream in(text);
        const auto record = kinetra::read_run_record(in, skatepark::record_kind);
        auto run = reference_run();
        return kinetra_lab::replay_run(run, record, std::nullopt, nullptr).passed();
    };
    CHECK(replayed(file.str()));
    auto other = file.str();
    const auto at = other.find("go -1 0");
    REQUIRE(at != std::string::npos);
    other.replace(at, 7, "go 1 0");
    CHECK_FALSE(replayed(other));
}
