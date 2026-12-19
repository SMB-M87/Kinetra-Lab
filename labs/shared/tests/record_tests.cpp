#include "kinetra_lab/record.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/control/record.h>
#include <kinetra/simulation/fingerprint.h>
#include <kinetra/view/time_control.h>

#include <doctest/doctest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

struct Counter {
    kinetra::TimeControl clock;
    std::uint64_t count{}, step{1};
    std::uint64_t rule{1};
    bool quit{};

    kinetra::ControlTarget target() {
        return {.rows =
                    [this] {
                        std::vector<kinetra::DebugEntry> rows;
                        rows.push_back({.label = "STEP",
                                        .value = [this] { return std::to_string(step); },
                                        .set = [this](std::uint64_t value) { step = value; },
                                        .id = "counter.world.step"});
                        return rows;
                    },
                .time = &clock,
                .tick = [this] { return count; },
                .quit = [this] { quit = true; }};
    }
    kinetra::TimeControl &time() { return clock; }
    void frame() {
        const auto mode = clock.mode();
        const std::uint64_t ran = mode == kinetra::RunMode::single_tick ? 1
                                  : mode == kinetra::RunMode::running   ? clock.limit(1)
                                                                        : 0;
        for (std::uint64_t i = 0; i < ran; ++i) {
            ++count;
            total += step * rule;
        }
        if (mode == kinetra::RunMode::running)
            clock.ran(ran);
    }
    std::uint64_t ticks() const { return count; }
    std::uint64_t fingerprint() const {
        kinetra::Fingerprint hash;
        hash.add(count);
        hash.add(step);
        hash.add(total);
        return hash.value();
    }
    const bool &quit_flag() const { return quit; }

    std::uint64_t total{};
};

static_assert(kinetra_lab::RecordedRun<Counter>);

kinetra::RunRecord recorded() {
    Counter run;
    run.time().set_paused(true);
    std::ostringstream file;
    kinetra::RunRecorder recorder(file,
                                  kinetra_lab::record_header(run, "counter", 3, 9, {{"mode", "plain"}}));
    kinetra::ControlInterpreter interpreter(kinetra_lab::recorded_target(run, &recorder));
    for (const auto *line : {"set counter.world.step 4", "get counter.world.step", "step 5"})
        interpreter.submit(line);
    for (int frame = 0; frame < 8; ++frame) {
        interpreter.drain();
        kinetra_lab::recorded_frame(run, &recorder);
    }
    recorder.end();
    std::istringstream in(file.str());
    return kinetra::read_run_record(in, "counter");
}

}

TEST_CASE("the record flags parse and refuse what cannot run") {
    kinetra_lab::RecordOptions options;
    CHECK(kinetra_lab::record_argument("--record", "out.run", options));
    CHECK(kinetra_lab::record_argument("--replay", "in.run", options));
    CHECK(kinetra_lab::record_argument("--to", "120", options));
    CHECK_FALSE(kinetra_lab::record_argument("--seed", "1", options));
    CHECK(options.record == "out.run");
    CHECK(options.replay == "in.run");
    CHECK(options.to == 120);
    CHECK_NOTHROW(kinetra_lab::check_record_options(options, false));
    CHECK_THROWS_AS(kinetra_lab::record_argument("--to", "soon", options), std::invalid_argument);
    CHECK_THROWS_AS(kinetra_lab::record_argument("--to", "-1", options), std::invalid_argument);
    CHECK_THROWS_WITH(kinetra_lab::check_record_options(options, true),
                      "--replay runs without --control-port");
    CHECK_THROWS_WITH(kinetra_lab::check_record_options({.to = 5}, false), "--to TICK is for --replay FILE");
    CHECK_THROWS_WITH(kinetra_lab::check_record_options({.record = "out.run"}, false),
                      "--record FILE records a --control-port run or a --replay FILE");
    CHECK_NOTHROW(kinetra_lab::check_record_options({.record = "out.run"}, true));
    CHECK_THROWS_WITH(kinetra_lab::check_record_options({.record = "same.run", .replay = "same.run"}, false),
                      "--record FILE must not be the --replay FILE");
}

TEST_CASE("a run recorded through the shared helpers replays to a tick and re-records the same") {
    const auto record = recorded();
    CHECK(record.commands ==
          std::vector<kinetra::RunCommand>{{0, "set counter.world.step 4"}, {0, "step 5"}});
    CHECK(record.setting("mode") == "plain");
    CHECK(record.frames.back().state.tick == 5);
    Counter again;
    const auto result = kinetra_lab::replay_run(again, record, 3, nullptr);
    CHECK(result.passed());
    CHECK(again.ticks() == 3);
    CHECK(kinetra_lab::replay_exit_code(result, false) == 0);

    Counter fresh;
    std::ostringstream file;
    kinetra::RunRecorder rerecord(
        file, kinetra_lab::record_header(fresh, record.kind, record.version, record.seed, record.config));
    CHECK(kinetra_lab::replay_run(fresh, record, std::nullopt, &rerecord).passed());
    std::istringstream in(file.str());
    CHECK(kinetra::read_run_record(in, "counter") == record);
}

TEST_CASE("a replay of a changed run fails, and re-recording it writes the new fingerprints") {
    const auto record = recorded();
    Counter changed;
    changed.rule = 2;
    const auto result = kinetra_lab::replay_run(changed, record, std::nullopt, nullptr);
    REQUIRE(result.divergence);
    CHECK(kinetra_lab::replay_exit_code(result, false) == 1);

    Counter again;
    again.rule = 2;
    std::ostringstream file;
    kinetra::RunRecorder rerecord(
        file, kinetra_lab::record_header(again, record.kind, record.version, record.seed, record.config));
    const auto kept = kinetra_lab::replay_run(again, record, std::nullopt, &rerecord);
    CHECK(kept.divergence);
    CHECK(kinetra_lab::replay_exit_code(kept, true) == 0);
    std::istringstream in(file.str());
    const auto fresh = kinetra::read_run_record(in, "counter");
    CHECK(fresh.commands == record.commands);
    CHECK(fresh.frames != record.frames);
    Counter third;
    third.rule = 2;
    CHECK(kinetra_lab::replay_run(third, fresh, std::nullopt, nullptr).passed());
}

TEST_CASE("a record file of another lab or version is refused with its reason") {
    const auto path = std::filesystem::temp_directory_path() / "kinetra_lab_record_tests.run";
    {
        std::ofstream out(path, std::ios::binary);
        kinetra::write_run_record(out, recorded());
    }
    CHECK(kinetra_lab::read_record(path, "counter", 3).frames.size() == recorded().frames.size());
    CHECK_THROWS_WITH(kinetra_lab::read_record(path, "counter", 4),
                      "Run record version 3 of counter is not supported, only 4");
    CHECK_THROWS_AS(kinetra_lab::read_record(path, "demo", 3), std::runtime_error);
    std::filesystem::remove(path);
    CHECK_THROWS_AS(kinetra_lab::read_record(path, "counter", 3), std::runtime_error);
    kinetra::RunRecord big;
    big.seed = 1ULL << 40;
    CHECK_THROWS_AS(kinetra_lab::record_seed(big), std::runtime_error);
    CHECK_THROWS_WITH(kinetra_lab::record_setting(big, "scenario"), "Run record has no config scenario");
}

TEST_CASE("the record file must not be the replay file under another spelling") {
    CHECK_THROWS_WITH(kinetra_lab::check_record_options(
                          {.record = "./records/same.run", .replay = "records/same.run"}, false),
                      "--record FILE must not be the --replay FILE");
    CHECK_THROWS_WITH(
        kinetra_lab::check_record_options({.record = "records/../same.run", .replay = "same.run"}, false),
        "--record FILE must not be the --replay FILE");
}

TEST_CASE("a seed is taken from a record up to the largest 32-bit seed and no further") {
    kinetra::RunRecord record;
    record.seed = std::numeric_limits<std::uint32_t>::max();
    CHECK(kinetra_lab::record_seed(record) == std::numeric_limits<std::uint32_t>::max());
    record.seed += 1;
    CHECK_THROWS_AS(kinetra_lab::record_seed(record), std::runtime_error);
}

TEST_CASE("a replay to a tick re-recorded to a file ends there, reports one line and replays on its own") {
    const auto record = recorded();
    const auto path = std::filesystem::temp_directory_path() / "kinetra_lab_record_tests_rerecord.run";
    Counter run;
    std::ostringstream out;
    CHECK(kinetra_lab::replay_and_report(run, record, 3, path, out) == 0);
    CHECK(out.str().starts_with("{\"replay\":\"passed\""));
    CHECK(out.str().find("\"to\":3") != std::string::npos);
    CHECK(out.str().find('\n') == out.str().size() - 1);
    const auto fresh = kinetra_lab::read_record(path, "counter", 3);
    std::filesystem::remove(path);
    CHECK(fresh.end);
    REQUIRE_FALSE(fresh.frames.empty());
    CHECK(fresh.frames.back().state.tick == 3);
    CHECK(fresh.seed == record.seed);
    CHECK(fresh.config == record.config);
    CHECK(fresh.start == record.start);
    CHECK(fresh.commands == record.commands);
    Counter again;
    CHECK(kinetra_lab::replay_run(again, fresh, std::nullopt, nullptr).passed());
    CHECK(again.ticks() == 3);
}

TEST_CASE("a replay past the end of its record reports short and exits with failure") {
    const auto record = recorded();
    Counter run;
    std::ostringstream out;
    CHECK(kinetra_lab::replay_and_report(run, record, 50, std::nullopt, out) == 1);
    CHECK(out.str().starts_with("{\"replay\":\"short\""));
}
