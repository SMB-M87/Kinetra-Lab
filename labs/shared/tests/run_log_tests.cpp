// Window-free tests for the run log (kinetra_lab/run_log.h): `--log` and `--log-level` as every
// executable reads them, the name of a run's file, and the file and readable lines a RunLog writes.
#include "kinetra_lab/run_log.h"
#include "kinetra_lab/storage.h"

#include <doctest/doctest.h>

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
