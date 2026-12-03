#pragma once
// run.json: where an output of kinetra_bench comes from. `compare` reads it to pair two outputs
// only when they ran the same experiment, and report.md names the builds it compares.
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace bench {
/// What run.json records about one `run`.
struct RunRecord {
    /// The experiment file as given on the command line, the fingerprint() of its text and the
    /// text itself.
    std::string experiment_file, experiment_fingerprint, experiment_text;
    /// The commits of Lab and Kinetra the tool was built from (a `-dirty` suffix for local
    /// changes, `unknown` without Git), its build type and compiler.
    std::string lab_commit, kinetra_commit, build_type, compiler;
    /// Threads the runs used, and the machine's hardware threads.
    unsigned jobs{}, hardware_threads{};
    /// Start time in UTC, ISO 8601, and wall time of the runs in seconds.
    std::string started;
    double wall_seconds{};
    std::optional<double> budget_seconds;
    /// Runs made.
    std::size_t runs{};
};

/// The text of run.json for `record`.
std::string run_json(const RunRecord &record);

/// Reads a run.json text. Throws std::runtime_error when it is not JSON or lacks the experiment's
/// file, fingerprint or text, or a field has the wrong type.
RunRecord parse_run_json(std::string_view text);

/// The current time in UTC, ISO 8601 to the second.
std::string utc_now();
} // namespace bench
