// Window-free tests for the run log (kinetra_lab/run_log.h): `--log` and `--log-level` as every
// executable reads them, the name of a run's file, and the file and readable lines a RunLog writes.
#include "kinetra_lab/run_log.h"
#include "kinetra_lab/storage.h"

#include <doctest/doctest.h>
#include <kinetra/testing/failure_artifacts.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using kinetra::LogLevel;
using kinetra_lab::log_argument;
using kinetra_lab::LogOptions;
using kinetra_lab::RunLog;

/// A fresh folder under the system's temporary one, removed with the object.
struct TemporaryFolder {
    explicit TemporaryFolder(const std::string &name)
        : path(std::filesystem::temp_directory_path() / ("kinetra-lab-run-log-" + name)) {
        std::filesystem::remove_all(path);
    }
    ~TemporaryFolder() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    TemporaryFolder(const TemporaryFolder &) = delete;
    TemporaryFolder &operator=(const TemporaryFolder &) = delete;
    std::filesystem::path path;
};

std::vector<std::string> lines_of(const std::filesystem::path &file) {
    std::ifstream in(file, std::ios::binary);
    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);)
        lines.push_back(line);
    return lines;
}

} // namespace

TEST_CASE("log_argument reads --log and --log-level and leaves other options") {
    LogOptions options;
    CHECK_FALSE(log_argument("--seed", "4", options));
    CHECK(log_argument("--log", "logs", options));
    REQUIRE(options.folder);
    CHECK(*options.folder == std::filesystem::path("logs"));
    CHECK(log_argument("--log-level", "debug", options));
    CHECK(log_argument("--log-level", "i4sim.events=trace", options));
    REQUIRE(options.levels.size() == 2);
    CHECK(options.levels[0].first.empty());
    CHECK(options.levels[0].second == LogLevel::debug);
    CHECK(options.levels[1].first == "i4sim.events");
    CHECK(options.levels[1].second == LogLevel::trace);
}

TEST_CASE("log_argument names the data folder's logs for --log data") {
    LogOptions options;
    CHECK(log_argument("--log", "data", options));
    REQUIRE(options.folder);
    CHECK(options.folder->filename() == "logs");
    CHECK(options.folder->parent_path() == kinetra_lab::data_folder());
}

TEST_CASE("log_argument refuses an unknown level, a malformed category and an empty folder") {
    LogOptions options;
    CHECK_THROWS_AS(log_argument("--log-level", "loud", options), std::invalid_argument);
    CHECK_THROWS_AS(log_argument("--log-level", "evo=Info", options), std::invalid_argument);
    CHECK_THROWS_AS(log_argument("--log-level", "=info", options), std::invalid_argument);
    CHECK_THROWS_AS(log_argument("--log-level", "evo..world=info", options), std::invalid_argument);
    CHECK_THROWS_AS(log_argument("--log", "", options), std::invalid_argument);
    CHECK(options.levels.empty());
    CHECK_FALSE(options.folder);
}

TEST_CASE("log_file_name holds the lab, the seed and the UTC second") {
    using namespace std::chrono;
    const auto time = sys_days{year{2026} / 12 / 18} + hours{9} + minutes{5} + seconds{7} + milliseconds{900};
    CHECK(kinetra_lab::log_file_name("evo", 42, time) == "evo-42-20261218-090507.jsonl");
    CHECK(kinetra_lab::log_file_name("i4sim", 4294967295U, sys_days{year{1999} / 1 / 2}) ==
          "i4sim-4294967295-19990102-000000.jsonl");
}

TEST_CASE("A RunLog without a folder writes only warnings and errors as readable lines") {
    std::ostringstream errors;
    RunLog run({}, "demo", 7, errors);
    CHECK_FALSE(run.file());
    CHECK(errors.str().empty()); // `started` is info
    run.log().warn("demo.world", "crowded", {{"agents", 300}});
    CHECK(errors.str().find("demo.world") != std::string::npos);
    CHECK(errors.str().find("crowded") != std::string::npos);
}

TEST_CASE("A RunLog with a folder writes JSON lines by its levels to a new file per run") {
    TemporaryFolder folder("file");
    LogOptions options;
    REQUIRE(log_argument("--log", kinetra_lab::utf8_text(folder.path.u8string()), options));
    REQUIRE(log_argument("--log-level", "i4sim.events=debug", options));
    std::ostringstream errors;
    std::filesystem::path first, second;
    {
        RunLog run(options, "i4sim", 42, errors);
        REQUIRE(run.file());
        first = *run.file();
        CHECK(first.parent_path() == folder.path);
        CHECK(first.filename().string().starts_with("i4sim-42-"));
        run.log().set_time({3, 0});
        run.log().debug("i4sim.events", "contact", {{"movers", "1,2"}});
        run.log().debug("i4sim.goals", "left out: info by default");
        // A second run in the same second gets a file of its own.
        RunLog again(options, "i4sim", 42, errors);
        REQUIRE(again.file());
        second = *again.file();
    }
    CHECK(first != second);
    const auto lines = lines_of(first);
    REQUIRE(lines.size() == 2);
    CHECK(lines[0].starts_with(
        R"({"tick":0,"frame":0,"level":"info","category":"i4sim.run","message":"started")"));
    CHECK(lines[0].find(R"("seed":42)") != std::string::npos);
    CHECK(
        lines[1] ==
        R"({"tick":3,"frame":0,"level":"debug","category":"i4sim.events","message":"contact","fields":{"movers":"1,2"}})");
    CHECK(errors.str().empty());
}

TEST_CASE("A RunLog's default level comes from --log-level without a category") {
    TemporaryFolder folder("default");
    LogOptions options;
    options.folder = folder.path;
    REQUIRE(log_argument("--log-level", "warn", options));
    std::ostringstream errors;
    RunLog run(options, "dotio", 1, errors);
    CHECK_FALSE(run.log().enabled("dotio.run", LogLevel::info));
    CHECK(lines_of(*run.file()).empty());
}

TEST_CASE("A RunLog needs a lab's name") {
    std::ostringstream errors;
    CHECK_THROWS_AS((RunLog{LogOptions{}, "", 1, errors}), std::invalid_argument);
}

// Tests from the tester session of SMB-M87/Kinetra-Lab#1010: what the contract promises past the
// cases above.

TEST_CASE("A later --log-level replaces an earlier one for the same category") {
    LogOptions options;
    REQUIRE(log_argument("--log-level", "debug", options));
    REQUIRE(log_argument("--log-level", "warn", options));
    REQUIRE(log_argument("--log-level", "evo.world=trace", options));
    REQUIRE(log_argument("--log-level", "evo.world=error", options));
    std::ostringstream errors;
    RunLog run(options, "evo", 1, errors);
    CHECK_FALSE(run.log().enabled("evo.run", LogLevel::info));
    CHECK(run.log().level("evo.run") == LogLevel::warn);
    CHECK(run.log().level("evo.world") == LogLevel::error);
}

TEST_CASE("A RunLog applies a category's level and the default level together") {
    TemporaryFolder folder("together");
    LogOptions options;
    options.folder = folder.path;
    REQUIRE(log_argument("--log-level", "warn", options));
    REQUIRE(log_argument("--log-level", "i4sim.events=trace", options));
    std::ostringstream errors;
    std::filesystem::path file;
    {
        RunLog run(options, "i4sim", 3, errors);
        REQUIRE(run.file());
        file = *run.file();
        run.log().trace("i4sim.events", "kept");
        run.log().info("i4sim.goals", "dropped");
    }
    const auto lines = lines_of(file);
    // `started` is info in i4sim.run, below the default warn: only the trace event remains.
    REQUIRE(lines.size() == 1);
    CHECK(lines[0] ==
          R"({"tick":0,"frame":0,"level":"trace","category":"i4sim.events","message":"kept","fields":{}})");
}

TEST_CASE("A RunLog at trace writes only warnings and errors to the standard error") {
    TemporaryFolder folder("stderr");
    LogOptions options;
    options.folder = folder.path;
    REQUIRE(log_argument("--log-level", "trace", options));
    std::ostringstream errors;
    std::filesystem::path file;
    {
        RunLog run(options, "dotio", 5, errors);
        file = *run.file();
        run.log().trace("dotio.inspect", "t-line");
        run.log().debug("dotio.inspect", "d-line");
        run.log().info("dotio.inspect", "i-line");
        run.log().warn("dotio.inspect", "w-line");
        run.log().error("dotio.inspect", "e-line");
    }
    const auto text = errors.str();
    CHECK(text.find("t-line") == std::string::npos);
    CHECK(text.find("d-line") == std::string::npos);
    CHECK(text.find("i-line") == std::string::npos);
    CHECK(text.find("started") == std::string::npos);
    CHECK(text.find("warn dotio.inspect: w-line") != std::string::npos);
    CHECK(text.find("error dotio.inspect: e-line") != std::string::npos);
    // The file has every record: `started` and the five.
    CHECK(lines_of(file).size() == 6);
}

TEST_CASE("Runs in the same second get -2 and -3 before .jsonl") {
    TemporaryFolder folder("numbers");
    LogOptions options;
    options.folder = folder.path;
    std::ostringstream errors;
    // The three runs must start in one second; a run that crosses a second boundary tries again.
    bool checked = false;
    for (int attempt = 0; attempt < 5 && !checked; ++attempt) {
        std::filesystem::remove_all(folder.path);
        RunLog first(options, "demo", 9, errors);
        RunLog second(options, "demo", 9, errors);
        RunLog third(options, "demo", 9, errors);
        const auto name = first.file()->filename().string();
        const auto stem = name.substr(0, name.size() - std::string(".jsonl").size());
        if (second.file()->filename().string().find(stem) != 0 ||
            third.file()->filename().string().find(stem) != 0)
            continue;
        CHECK(name.starts_with("demo-9-"));
        CHECK(second.file()->filename() == stem + "-2.jsonl");
        CHECK(third.file()->filename() == stem + "-3.jsonl");
        checked = true;
    }
    CHECK(checked);
}

TEST_CASE("A RunLog's started record names its seed and its file") {
    TemporaryFolder folder("started");
    // Declared after the folder, so a failure copies the run's file before the folder goes.
    kinetra::testing::FailureArtifacts evidence;
    evidence.seed(4294967295U);
    LogOptions options;
    options.folder = folder.path;
    std::ostringstream errors;
    std::filesystem::path file;
    {
        RunLog run(options, "evo", 4294967295U, errors);
        file = *run.file();
    }
    evidence.copy(file);
    const auto lines = lines_of(file);
    REQUIRE(lines.size() == 1);
    CHECK(
        lines[0] ==
        R"({"tick":0,"frame":0,"level":"info","category":"evo.run","message":"started","fields":{"seed":4294967295,"file":")" +
            kinetra_lab::utf8_text(file.generic_u8string()) + R"("}})");
}

TEST_CASE("A RunLog's error record is in the file before the run ends") {
    TemporaryFolder folder("flush");
    LogOptions options;
    options.folder = folder.path;
    std::ostringstream errors;
    RunLog run(options, "i4sim", 1, errors);
    run.log().error("i4sim.run", "failed", {{"reason", "test"}});
    // Read while the run still holds its file: a crash right after the error keeps it.
    const auto lines = lines_of(*run.file());
    REQUIRE(lines.size() == 2);
    CHECK(lines[1].find(R"("level":"error","category":"i4sim.run","message":"failed")") != std::string::npos);
}

TEST_CASE("A RunLog makes a missing nested folder and refuses a folder that is a file") {
    TemporaryFolder folder("nested");
    std::ostringstream errors;
    {
        LogOptions options;
        options.folder = folder.path / "a" / "b";
        RunLog run(options, "demo", 1, errors);
        REQUIRE(run.file());
        CHECK(std::filesystem::is_regular_file(*run.file()));
        CHECK(run.file()->parent_path() == folder.path / "a" / "b");
    }
    std::filesystem::create_directories(folder.path);
    const auto blocker = folder.path / "file";
    std::ofstream(blocker) << "not a folder";
    LogOptions options;
    options.folder = blocker;
    CHECK_THROWS_AS((RunLog{options, "demo", 1, errors}), std::runtime_error);
}

TEST_CASE("--log ./data names a folder called data, not the data folder's logs") {
    LogOptions options;
    REQUIRE(log_argument("--log", "./data", options));
    REQUIRE(options.folder);
    CHECK(*options.folder == std::filesystem::path("./data"));
}

// Cases from the tester session (SMB-M87/Kinetra-Lab#1029). The failing case uses
// expected_failures(1): its one deliberate failed check makes the evidence be written, and every
// check after it still counts.

namespace {

std::string bytes_of(const std::filesystem::path &file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

} // namespace

TEST_CASE("A failed case keeps its RunLog files under their own names, a same-second -2 one too" *
          doctest::expected_failures(1)) {
    TemporaryFolder runs("evidence-runs");
    TemporaryFolder root("evidence-root");
    LogOptions options;
    options.folder = runs.path;
    std::ostringstream errors;
    std::filesystem::path first, second;
    {
        kinetra::testing::FailureArtifacts evidence(root.path, "case");
        evidence.seed(4294967295U);
        {
            RunLog one(options, "evo", 4294967295U, errors);
            RunLog two(options, "evo", 4294967295U, errors);
            two.log().error("evo.run", "failed", {{"reason", "test"}});
            first = *one.file();
            second = *two.file();
        }
        evidence.copy(first);
        evidence.copy(second);
        CHECK_MESSAGE(false, "fails on purpose: the one expected failure");
    }
    const auto folder = root.path / "case";
    REQUIRE(first.filename() != second.filename());
    for (const auto &file : {first, second}) {
        CAPTURE(file);
        REQUIRE(std::filesystem::is_regular_file(folder / file.filename()));
        CHECK(bytes_of(folder / file.filename()) == bytes_of(file));
    }
    CHECK(bytes_of(folder / "seed.txt") == "4294967295\n");
    CHECK(bytes_of(folder / "evidence.json").find(R"("seed":4294967295)") != std::string::npos);
}

namespace {
/// A state for the fault tests: a number whose snapshot is one line.
struct Counter {
    int value{};
    void store(std::ostream &out) const { out << "counter " << value << '\n'; }
};
} // namespace

TEST_CASE("A RunLog writes a fault's ring and snapshot next to the run's file") {
    TemporaryFolder folder("fault");
    LogOptions options;
    REQUIRE(log_argument("--log", kinetra_lab::utf8_text(folder.path.u8string()), options));
    std::ostringstream errors;
    RunLog run(options, "evo", 7, errors);
    REQUIRE(run.file());
    run.log().set_time({12, 0});
    run.log().info("evo.world", "tick");
    const Counter counter{41};
    const auto snapshot = run.write_fault("bad \"tick\"", [&](std::ostream &out) { counter.store(out); });
    REQUIRE(snapshot);
    auto stem = *run.file();
    stem.replace_extension();
    auto expected = stem;
    expected += ".snapshot.txt";
    CHECK(*snapshot == expected);
    CHECK(lines_of(*snapshot) == std::vector<std::string>{"counter 41"});
    const auto records = lines_of(std::filesystem::path(stem) += ".fault.jsonl");
    REQUIRE(records.size() == 3);
    CHECK(records[0].find(R"("message":"started")") != std::string::npos);
    CHECK(records[1].find(R"("message":"tick")") != std::string::npos);
    CHECK(
        records[2] ==
        R"({"tick":12,"frame":0,"level":"error","category":"simulation.fault","message":"bad \"tick\"","fields":{}})");
    // The run's own log says where the fault went, on the errors stream too.
    CHECK(run.ring().records().back().message == "fault");
    CHECK(errors.str().find("evo.run: fault") != std::string::npos);
}

TEST_CASE("guarded_tick writes the fault only when the tick throws, and rethrows") {
    TemporaryFolder folder("guarded");
    LogOptions options;
    REQUIRE(log_argument("--log", kinetra_lab::utf8_text(folder.path.u8string()), options));
    std::ostringstream errors;
    RunLog run(options, "i4sim", 3, errors);
    Counter counter{1};
    CHECK(kinetra_lab::guarded_tick(
              &run, [&](std::ostream &out) { counter.store(out); }, [&] { return ++counter.value; }) == 2);
    auto stem = *run.file();
    stem.replace_extension();
    const auto snapshot = std::filesystem::path(stem) += ".snapshot.txt";
    CHECK_FALSE(std::filesystem::exists(snapshot));
    CHECK_THROWS_WITH_AS(kinetra_lab::guarded_tick(
                             &run, [&](std::ostream &out) { counter.store(out); },
                             [&] {
                                 counter.value = 9;
                                 throw std::logic_error("broken");
                             }),
                         "broken", std::logic_error);
    CHECK(lines_of(snapshot) == std::vector<std::string>{"counter 9"});
    // Without a run log the exception passes as it is and nothing is written.
    CHECK_THROWS_AS(kinetra_lab::guarded_tick(
                        static_cast<RunLog *>(nullptr), [](std::ostream &) {},
                        [] { throw std::runtime_error("no log"); }),
                    std::runtime_error);
}

TEST_CASE("A RunLog reports a fault it cannot write and does not throw") {
    TemporaryFolder folder("unwritable");
    LogOptions options;
    REQUIRE(log_argument("--log", kinetra_lab::utf8_text(folder.path.u8string()), options));
    std::ostringstream errors;
    RunLog run(options, "dotio", 5, errors);
    CHECK_FALSE(run.write_fault("store fails", [](std::ostream &) { throw std::runtime_error("no store"); }));
    CHECK(errors.str().find("fault not written") != std::string::npos);
    CHECK(errors.str().find("no store") != std::string::npos);
}

TEST_CASE("A RunLog's ring keeps the last fault_records records its levels let through, oldest first") {
    std::ostringstream errors;
    RunLog run({}, "evo", 2, errors);
    // `started` and these 1100: the ring keeps the last fault_records, 100 to 1099.
    for (int i = 0; i < 1100; ++i)
        run.log().info("evo.world", std::to_string(i));
    run.log().debug("evo.world", "below the level");
    const auto &records = run.ring().records();
    REQUIRE(records.size() == kinetra_lab::fault_records);
    CHECK(records.front().message == "100");
    CHECK(records.back().message == "1099");

    LogOptions debug;
    REQUIRE(log_argument("--log-level", "debug", debug));
    RunLog verbose(debug, "evo", 2, errors);
    verbose.log().debug("evo.world", "let through");
    CHECK(verbose.ring().records().back().message == "let through");
}

TEST_CASE("A fault's records are the ring's last fault_records records and the error, not the whole run") {
    TemporaryFolder folder("fault-ring");
    LogOptions options;
    REQUIRE(log_argument("--log", kinetra_lab::utf8_text(folder.path.u8string()), options));
    std::ostringstream errors;
    RunLog run(options, "i4sim", 4, errors);
    for (int i = 0; i < 1500; ++i)
        run.log().info("i4sim.world", std::to_string(i));
    REQUIRE(run.write_fault("late", [](std::ostream &out) { out << "state\n"; }));
    auto records_path = *run.file();
    records_path.replace_extension();
    records_path += ".fault.jsonl";
    const auto records = lines_of(records_path);
    REQUIRE(records.size() == kinetra_lab::fault_records + 1);
    CHECK(records.front().find(R"("message":"500")") != std::string::npos);
    CHECK(records[records.size() - 2].find(R"("message":"1499")") != std::string::npos);
    CHECK(records.back().find(R"("message":"late")") != std::string::npos);
}

TEST_CASE("guarded_tick returns the tick's reference, and lets an exception that is no std::exception pass "
          "unwritten") {
    TemporaryFolder folder("guarded-other");
    LogOptions options;
    REQUIRE(log_argument("--log", kinetra_lab::utf8_text(folder.path.u8string()), options));
    std::ostringstream errors;
    RunLog run(options, "evo", 6, errors);
    int value = 1;
    int &same = kinetra_lab::guarded_tick(&run, [](std::ostream &) {}, [&value]() -> int & { return value; });
    same = 5;
    CHECK(value == 5);
    CHECK_THROWS_AS(
        kinetra_lab::guarded_tick(&run, [](std::ostream &out) { out << "state\n"; }, [] { throw 7; }), int);
    auto snapshot = *run.file();
    snapshot.replace_extension();
    snapshot += ".snapshot.txt";
    CHECK_FALSE(std::filesystem::exists(snapshot));
}
