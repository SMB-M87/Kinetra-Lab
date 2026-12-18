// kinetra_bench: the harness of the optimization track. `run` reads an experiment file, runs
// its variants × scenarios × seeds on every hardware thread through the lab's adapter, prints
// the summary per variant, writes runs.csv, run.json and the lab's summaries with --output, and
// with --events the event logs and recording.csv; it compares with an earlier output with
// --compare or with a committed recording with --recorded, and repeats one run with --variant,
// --scenario and --seed. When the experiment names a `baseline`, `run` compares every other
// variant with it and writes comparison.csv and report.md. `compare` pairs two outputs of the
// same experiment, each variant of the baseline output with the same variant of the candidate
// output, for two builds. `tune` searches a variant's parameters by CMA-ES on an experiment's
// training seeds, choosing the candidate with the best worst seed, writes tuning.csv and the
// tuned variant, and validates it against the baseline on held-out seeds by `run` (#248). Outside
// CTest: an experiment is too slow for every test run.
//
// A lab whose adapter checks invariants fails every run that violated one: `run` names each such
// run, what it violated first and the command that repeats it, after writing every table.
//
// Exit codes: 0 done, every candidate better or equivalent (under the experiment's gates: every
// gate passed, equivalent or, under the rule not_worse, not worse); 1 differences found by
// --compare or --recorded, or a candidate worse (under gates, also better on an equivalence
// gate); 3 a candidate inconclusive; 2 invalid input, a run that failed or a run that violated an
// invariant.
#include "bench/comparison.h"
#include "bench/experiment_file.h"
#include "bench/run_record.h"
#include "bench/tables.h"
#include "bench/tuning.h"
#include "bench_build_info.h"
#include "demo/testing/bench_adapter.h"
#include "dotio/testing/bench_adapter.h"
#include "i4sim/testing/bench_adapter.h"
#include "kinetra_lab/arguments.h"

#include <kinetra/experiment/cma_es.h>
#include <kinetra/experiment/runner.h>
#include <kinetra/simulation/log.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <vector>

namespace {
constexpr std::string_view program = "kinetra_bench";
constexpr std::string_view usage =
    "Usage: kinetra_bench run EXPERIMENT.json [--jobs N] [--output DIR] [--events] [--compare DIR] "
    "[--recorded FILE] [--log DIR] [--variant NAME ...] [--scenario NAME ...] [--seed N ...]\n"
    "       kinetra_bench compare BASELINE_DIR CANDIDATE_DIR [--output DIR]\n"
    "       kinetra_bench tune TUNING.json --output DIR [--jobs N]";

#ifndef KINETRA_BENCH_BUILD_TYPE
#define KINETRA_BENCH_BUILD_TYPE "unknown"
#endif

/// The compiler and its version, for run.json.
std::string compiler() {
#if defined(__clang__)
    return std::string("Clang ") + __clang_version__;
#elif defined(__GNUC__)
    return std::string("GCC ") + __VERSION__;
#elif defined(_MSC_VER)
    return "MSVC " + std::to_string(_MSC_VER);
#else
    return "unknown";
#endif
}

/// Simulated seconds as the experiment file may write them (250, 1.5).
std::string seconds_text(double seconds) {
    std::ostringstream out;
    out << seconds;
    return out.str();
}

/// How a lab's metric pools over scenarios: by its `pooling` (Demo's BenchMetrics), whose
/// enumerators are named as bench::Pooling's, or by its `log_ratio` flag (i4sim's).
template <class LabMetric> bench::Pooling pooling_of(const LabMetric &metric) {
    if constexpr (requires { metric.pooling; }) {
        using Lab = decltype(metric.pooling);
        return metric.pooling == Lab::log_ratio_where_defined ? bench::Pooling::log_ratio_where_defined
               : metric.pooling == Lab::log_ratio             ? bench::Pooling::log_ratio
                                                              : bench::Pooling::difference;
    } else {
        return metric.log_ratio ? bench::Pooling::log_ratio : bench::Pooling::difference;
    }
}

/// A lab's objective, from its metrics type: `metrics` and `objective` (see i4sim's and Demo's
/// BenchMetrics), with the experiment's gates in their order; `seconds`, the simulated seconds
/// of each run, gives a metric's continuity when the lab has one (Demo's `continuity()`).
template <class Metrics> bench::Objective objective_of(std::span<const bench::Gate> gates, double seconds) {
    bench::Objective objective;
    for (const auto &metric : Metrics::metrics) {
        double continuity = 0;
        if constexpr (requires { Metrics::continuity(metric, seconds); })
            continuity = Metrics::continuity(metric, seconds);
        objective.metrics.push_back({.name = std::string(metric.name),
                                     .label = std::string(metric.label),
                                     .direction = metric.lower_is_better ? bench::Direction::lower_is_better
                                                                         : bench::Direction::higher_is_better,
                                     .pooling = pooling_of(metric),
                                     .zero_goal = metric.zero_goal,
                                     .continuity = continuity});
    }
    for (const auto &tier : Metrics::objective) {
        const auto match =
            std::find_if(objective.metrics.begin(), objective.metrics.end(),
                         [&](const bench::Metric &metric) { return metric.name == tier.metric; });
        objective.tiers.push_back(
            {.metric = std::size_t(match - objective.metrics.begin()), .margin = tier.margin});
    }
    for (const auto &gate : gates)
        objective = bench::with_gate(std::move(objective), gate.metric, gate.margin, gate.rule, gate.floor,
                                     gate.limit);
    return objective;
}

/// The objective of `Metrics` with the experiment's gates, for `run`: built before the runs, so a
/// gate that names no metric of the lab stops the tool at once, naming the experiment `file`.
template <class Metrics>
bench::Objective gated_objective(const bench::ExperimentFile &experiment, const std::filesystem::path &file) {
    try {
        return objective_of<Metrics>(experiment.gates, experiment.seconds);
    } catch (const std::invalid_argument &e) {
        throw std::runtime_error(file.string() + ": " + e.what());
    }
}

/// Every run of a runs.csv text under `columns`, with its metrics' values; `which` names the
/// table in an error.
template <class Metrics>
std::vector<bench::RunValues> run_values(const Metrics &metrics, std::string_view columns,
                                         std::string_view runs_csv, const std::string &which) {
    std::vector<bench::RunValues> runs;
    for (const auto &fields : bench::runs_lines(columns, runs_csv, which))
        runs.push_back({.variant = fields[0],
                        .scenario = fields[1],
                        .seed = kinetra_lab::number_argument<std::uint32_t>(fields[2], which + ": bad seed " +
                                                                                           fields[2]),
                        .values = metrics.values(fields),
                        .replay = fields.back()});
    return runs;
}

/// Writes report.md and comparison.csv to `output` when given, and the report to the standard
/// output; returns verdict_status().
int write_comparison(const bench::Objective &objective, std::span<const bench::Pairing> pairings,
                     const bench::ReportContext &context, const std::optional<std::filesystem::path> &output);

/// What `run` was asked on the command line.
struct RunOptions {
    std::filesystem::path file;
    std::optional<std::filesystem::path> output, compare, recorded;
    /// `--log DIR`: each run's log (kinetra/simulation/log.h) as JSON lines in DIR, at info, for a
    /// lab whose adapter takes a log; the cost of a log turned on (SMB-M87/Kinetra#402, D7).
    std::optional<std::filesystem::path> log;
    unsigned jobs = kinetra::default_jobs();
    bool events = false;
    kinetra::ExperimentFilter filter;

    bool filtered() const {
        return !filter.variants.empty() || !filter.scenarios.empty() || !filter.seeds.empty();
    }
};

template <typename Number> Number number(std::string_view text, const char *option) {
    return kinetra_lab::number_argument<Number>(text, std::string(option) +
                                                          " needs a whole number: " + std::string(text));
}

RunOptions parse_run_options(int argc, char **argv) {
    RunOptions options;
    bool have_file = false;
    for (int i = 2; i < argc; ++i) {
        const std::string_view option = argv[i];
        const auto value = [&]() -> std::string_view {
            if (i + 1 >= argc)
                throw std::invalid_argument(std::string(option) + " needs a value");
            return argv[++i];
        };
        if (option == "--jobs") {
            options.jobs = number<unsigned>(value(), "--jobs");
            if (options.jobs == 0)
                throw std::invalid_argument("--jobs needs at least 1");
        } else if (option == "--output") {
            options.output = std::filesystem::path(value());
        } else if (option == "--events") {
            options.events = true;
        } else if (option == "--compare") {
            options.compare = std::filesystem::path(value());
        } else if (option == "--recorded") {
            options.recorded = std::filesystem::path(value());
        } else if (option == "--log") {
            options.log = std::filesystem::path(value());
        } else if (option == "--variant") {
            options.filter.variants.emplace_back(value());
        } else if (option == "--scenario") {
            options.filter.scenarios.emplace_back(value());
        } else if (option == "--seed") {
            options.filter.seeds.push_back(number<std::uint32_t>(value(), "--seed"));
        } else if (!option.starts_with("--") && !have_file) {
            options.file = std::filesystem::path(option);
            have_file = true;
        } else {
            throw std::invalid_argument(std::string(usage));
        }
    }
    if (!have_file)
        throw std::invalid_argument(std::string(usage));
    if (options.events && !options.output)
        throw std::invalid_argument("--events needs --output");
    if (options.recorded && !options.events)
        throw std::invalid_argument("--recorded needs --events");
    return options;
}

void write_file(const std::filesystem::path &path, const std::string &text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
    if (!out)
        throw std::runtime_error("Cannot write " + path.string());
}

/// The command that repeats one run of the experiment `file` alone.
std::string replay_command(const std::filesystem::path &file, const std::string &variant,
                           const std::string &scenario, std::uint32_t seed) {
    return std::string(program) + " run " + file.string() + " --variant " + variant + " --scenario " +
           scenario + " --seed " + std::to_string(seed);
}

/// runs.csv: the lab's columns of each run, its wall time and the command that repeats it alone.
template <class Adapter>
std::string runs_table(const Adapter &adapter, const bench::ExperimentFile &experiment,
                       std::span<const kinetra::ExperimentRun> runs,
                       std::span<const typename Adapter::Result> results, const std::filesystem::path &file) {
    std::ostringstream out;
    out << bench::runs_header(Adapter::columns) << '\n';
    for (std::size_t i = 0; i < runs.size(); ++i) {
        const auto &run = runs[i];
        const auto &result = results[i];
        const auto &variant = experiment.matrix.variants[run.variant];
        const auto &scenario = experiment.matrix.scenarios[run.scenario];
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::duration<double>(result.seconds))
                                 .count();
        const long long ticks_per_second =
            result.seconds > 0 ? std::llround(double(result.ticks) / result.seconds) : 0;
        bench::write_csv_field(out, variant);
        out << ',';
        bench::write_csv_field(out, scenario);
        out << ',' << run.seed << ',';
        adapter.write_values(out, result);
        out << ',' << elapsed << ',' << ticks_per_second << ',';
        bench::write_csv_field(out, replay_command(file, variant, scenario, run.seed));
        out << '\n';
    }
    return out.str();
}

/// Prints `differences` and the line that sums them up; true when there are any.
bool report_differences(const std::vector<std::string> &differences, std::string_view equal,
                        std::string_view what) {
    for (const auto &difference : differences)
        std::cout << difference << '\n';
    if (differences.empty())
        std::cout << equal << '\n';
    else
        std::cout << differences.size() << " differences from " << what << '\n';
    return !differences.empty();
}

/// Prints every run whose result violated an invariant of the lab, with what it violated and
/// the command that repeats it; true when there is one. A lab whose adapter has no
/// `violation()` checks none.
template <class Adapter>
bool report_violations(const Adapter &adapter, const bench::ExperimentFile &experiment,
                       std::span<const kinetra::ExperimentRun> runs,
                       std::span<const typename Adapter::Result> results, const std::filesystem::path &file) {
    if constexpr (requires(const Adapter &a, const typename Adapter::Result &r) { a.violation(r); }) {
        std::size_t failed = 0;
        for (std::size_t i = 0; i < runs.size(); ++i) {
            const auto violation = adapter.violation(results[i]);
            if (!violation)
                continue;
            const auto &variant = experiment.matrix.variants[runs[i].variant];
            const auto &scenario = experiment.matrix.scenarios[runs[i].scenario];
            std::cout << "Invariant violated: " << variant << '/' << scenario << '/' << runs[i].seed << ": "
                      << *violation << "\n  replay: " << replay_command(file, variant, scenario, runs[i].seed)
                      << '\n';
            ++failed;
        }
        if (failed > 0)
            std::cout << failed << " runs violated an invariant\n";
        return failed > 0;
    }
    return false;
}

/// Names the lab's columns that an earlier table (`what`) does not have, which are therefore not
/// compared with it.
void report_unrecorded(std::string_view columns, std::string_view earlier, std::string_view what) {
    const auto missing = bench::unrecorded_columns(columns, earlier);
    if (missing.empty())
        return;
    std::cout << "Not in " << what << ", so not compared:";
    for (const auto &name : missing)
        std::cout << ' ' << name;
    std::cout << '\n';
}

/// A lab without metrics for the comparison.
struct NoMetrics {};

/// `run` with a lab's adapter: the experiment's runs, its tables and its comparisons; with the
/// lab's `metrics` and `objective`, the comparison with the experiment's baseline.
template <class Adapter, class Metrics = NoMetrics>
int run_with(const Adapter &adapter, const bench::ExperimentFile &experiment, const RunOptions &options,
             const Metrics *metrics = nullptr, const bench::Objective *objective = nullptr) {
    const auto text = bench::read_file(options.file);
    // Read before the runs, so a missing recording stops them at once.
    std::optional<std::string> recorded;
    if (options.recorded)
        recorded = bench::read_file(*options.recorded);
    // The earlier results are read before this run writes its own, and may not be the directory
    // it writes: the comparison would then read what this run just wrote.
    std::optional<std::string> earlier;
    if (options.compare) {
        if (options.output && std::filesystem::exists(*options.output) &&
            std::filesystem::exists(*options.compare) &&
            std::filesystem::equivalent(*options.output, *options.compare))
            throw std::invalid_argument("--output and --compare must name different directories");
        earlier = bench::read_file(*options.compare / "runs.csv");
    }
    const auto runs = kinetra::experiment_runs(experiment.matrix, options.filter);
    std::optional<std::filesystem::path> events;
    std::vector<std::filesystem::path> event_files;
    if (options.output) {
        std::filesystem::create_directories(*options.output);
        if (options.events) {
            events = *options.output / "events";
            for (const auto &run : runs) {
                event_files.push_back(adapter.event_file(run));
                std::filesystem::create_directories((*events / event_files.back()).parent_path());
            }
        }
    }
    std::cout << (experiment.description.empty() ? options.file.string() : experiment.description) << ": "
              << runs.size() << " runs of " << experiment.seconds << " s on " << options.jobs << " threads"
              << '\n'
              << std::flush; // shown before the runs start
    const auto started_at = bench::utc_now();
    const auto started = std::chrono::steady_clock::now();
    constexpr bool takes_log = requires(const kinetra::ExperimentRun &run, kinetra::Log *log) {
        adapter.run(run, std::optional<std::filesystem::path>{}, log);
    };
    if (options.log) {
        if (!takes_log)
            throw std::invalid_argument("--log: " + experiment.lab + " writes no run log yet");
        for (const auto &run : runs)
            std::filesystem::create_directories((*options.log / adapter.event_file(run)).parent_path());
    }
    const auto results = kinetra::run_experiment(runs, options.jobs, [&](const kinetra::ExperimentRun &run) {
        std::optional<std::filesystem::path> log;
        if (events)
            log = *events / adapter.event_file(run);
        if constexpr (takes_log) {
            if (options.log) {
                // A log of the run's own, so the threads share nothing.
                const auto path = *options.log / adapter.event_file(run).replace_extension(".jsonl");
                std::ofstream file(path, std::ios::binary);
                // A log that cannot be written would make the log look free.
                if (!file)
                    throw std::runtime_error("Cannot write the run log " + path.string());
                kinetra::Log run_log;
                run_log.add_sink<kinetra::JsonLinesLogSink>(file);
                run_log.info("bench.run", "started",
                             {{"variant", run.variant}, {"scenario", run.scenario}, {"seed", run.seed}});
                return adapter.run(run, log, &run_log);
            }
        }
        return adapter.run(run, log);
    });
    const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - started;

    const std::span<const typename Adapter::Result> result_span(results);
    const auto table = runs_table<Adapter>(adapter, experiment, runs, result_span, options.file);
    adapter.report(std::cout, options.output, runs, results);
    std::cout << std::fixed << std::setprecision(1) << "Wall time " << seconds.count() << " s";
    if (experiment.budget_seconds)
        std::cout << " of a budget of " << *experiment.budget_seconds << " s"
                  << (seconds.count() <= *experiment.budget_seconds ? ", within it" : ", over it");
    std::cout << std::defaultfloat << '\n';
    if (options.output) {
        write_file(*options.output / "runs.csv", table);
        write_file(*options.output / "run.json",
                   bench::run_json({.experiment_file = options.file.string(),
                                    .experiment_fingerprint = bench::fingerprint(text),
                                    .experiment_text = text,
                                    .lab_commit = bench::build::lab_commit,
                                    .kinetra_commit = bench::build::kinetra_commit,
                                    .build_type = KINETRA_BENCH_BUILD_TYPE,
                                    .compiler = compiler(),
                                    .jobs = options.jobs,
                                    .hardware_threads = kinetra::default_jobs(),
                                    .started = started_at,
                                    .wall_seconds = seconds.count(),
                                    .budget_seconds = experiment.budget_seconds,
                                    .runs = runs.size()}));
    }
    int verdict = 0;
    if constexpr (!std::is_same_v<Metrics, NoMetrics>) {
        if (metrics && objective && experiment.baseline) {
            const auto &baseline = experiment.matrix.variants[*experiment.baseline];
            const auto values = run_values(*metrics, Adapter::columns, table, "runs.csv");
            const auto pairings =
                std::any_of(values.begin(), values.end(),
                            [&](const bench::RunValues &run) { return run.variant == baseline; })
                    ? bench::pair_variants(values, baseline)
                    : std::vector<bench::Pairing>{};
            if (pairings.empty()) {
                std::cout << "No comparison: the runs hold no candidate and baseline " << baseline << '\n';
            } else {
                bench::ReportContext context;
                context.title =
                    experiment.description.empty() ? options.file.string() : experiment.description;
                context.facts.push_back("Experiment `" + options.file.generic_string() + "` (fingerprint " +
                                        bench::fingerprint(text) + "), " + std::to_string(runs.size()) +
                                        " runs of " + seconds_text(experiment.seconds) +
                                        " simulated seconds; baseline `" + baseline + "`.");
                context.facts.push_back(std::string("Build: Lab ") + bench::build::lab_commit + ", Kinetra " +
                                        bench::build::kinetra_commit + ", " + KINETRA_BENCH_BUILD_TYPE +
                                        ", " + compiler() + ".");
                verdict = write_comparison(*objective, pairings, context, options.output);
            }
        }
    }
    std::optional<std::string> recording;
    if (events) {
        std::vector<std::filesystem::path> logs;
        for (const auto &file : event_files)
            logs.push_back(*events / file);
        recording = bench::recording(Adapter::columns, table, logs);
        write_file(*options.output / "recording.csv", *recording);
    }
    const bool violated = report_violations(adapter, experiment, runs, result_span, options.file);
    bool differs = false;
    if (recorded)
        report_unrecorded(Adapter::columns, *recorded, "the recording");
    if (earlier)
        report_unrecorded(Adapter::columns, *earlier, "the earlier output");
    if (recorded)
        differs = report_differences(
            bench::compare_recordings(Adapter::columns, *recorded, *recording, !options.filtered()),
            "Every run equals the recording", "the recording");
    if (earlier) {
        auto differences = bench::compare_runs(Adapter::columns, *earlier, table, !options.filtered());
        if (events && std::filesystem::exists(*options.compare / "events")) {
            const auto logs = bench::compare_event_logs(event_files, *options.compare / "events", *events);
            differences.insert(differences.end(), logs.begin(), logs.end());
        }
        differs = report_differences(differences, "Every run equals the earlier output's, but for the times",
                                     "the earlier output") ||
                  differs;
    }
    return violated ? 2 : differs ? 1 : verdict;
}

/// `run` of the experiment file `options.file`, whose lab reads files (i4sim's floors) relative
/// to `base`; returns run_with()'s status.
int run_experiment_file(const RunOptions &options, const std::filesystem::path &base) {
    const auto experiment = bench::load_experiment_file(options.file);
    // What the lab finds wrong in the file names the file, as the file's own faults do.
    const auto in_file = [&](auto make) {
        try {
            return make();
        } catch (const std::runtime_error &e) {
            throw std::runtime_error(options.file.string() + ": " + e.what());
        }
    };
    if (experiment.lab == "i4sim") {
        const auto adapter = in_file([&] {
            return i4sim::test::BenchAdapter(experiment.matrix, experiment.variant_settings,
                                             experiment.seconds, base, experiment.warmup_seconds);
        });
        const i4sim::test::BenchMetrics metrics(experiment.matrix.variants, experiment.variant_settings);
        const auto objective = gated_objective<i4sim::test::BenchMetrics>(experiment, options.file);
        return run_with(adapter, experiment, options, &metrics, &objective);
    }
    if (experiment.lab == "dotio") {
        if (experiment.warmup_seconds > 0)
            throw std::runtime_error(options.file.string() +
                                     ": Dotio measures no warm-up; leave out warmupSeconds");
        const auto adapter = in_file([&] {
            return dotio::testing::BenchAdapter(experiment.matrix, experiment.variant_settings,
                                                experiment.seconds);
        });
        // Dotio has no tiers of its own: it compares only under an experiment's gates (#247).
        if (experiment.gates.empty())
            return run_with(adapter, experiment, options);
        const dotio::testing::BenchMetrics metrics;
        const auto objective = gated_objective<dotio::testing::BenchMetrics>(experiment, options.file);
        return run_with(adapter, experiment, options, &metrics, &objective);
    }
    if (experiment.lab == "demo") {
        if (experiment.warmup_seconds > 0)
            throw std::runtime_error(options.file.string() +
                                     ": Demo measures no warm-up; leave out warmupSeconds");
        const auto adapter = in_file([&] {
            return demo::testing::BenchAdapter(experiment.matrix, experiment.variant_settings,
                                               experiment.seconds);
        });
        const demo::testing::BenchMetrics metrics;
        const auto objective = gated_objective<demo::testing::BenchMetrics>(experiment, options.file);
        return run_with(adapter, experiment, options, &metrics, &objective);
    }
    throw std::runtime_error(options.file.string() + ": Unknown lab " + experiment.lab +
                             "; kinetra_bench knows i4sim, dotio and demo");
}

int run_command(int argc, char **argv) {
    const auto options = parse_run_options(argc, argv);
    return run_experiment_file(options, options.file.parent_path());
}

int write_comparison(const bench::Objective &objective, std::span<const bench::Pairing> pairings,
                     const bench::ReportContext &context,
                     const std::optional<std::filesystem::path> &output) {
    const auto results = bench::compare(objective, pairings);
    const auto report = bench::report_markdown(objective, results, context);
    if (output) {
        std::filesystem::create_directories(*output);
        write_file(*output / "comparison.csv", bench::comparison_csv(objective, results));
        write_file(*output / "report.md", report);
    }
    std::cout << '\n' << report << '\n';
    for (const auto &result : results) {
        std::cout << result.candidate << " against " << result.baseline << ": "
                  << bench::verdict_name(result.verdict);
        // Under gates, each gate that did not pass, the deciding one first.
        for (const auto t : result.failed_gates) {
            const auto &row = result.rows.at(objective.tiers[t].metric);
            std::cout << "; gate " << objective.metrics[objective.tiers[t].metric].name << ": "
                      << (row.verdict ? bench::verdict_name(*row.verdict) : "left out");
        }
        for (const auto t : result.findings) {
            const auto &row = result.rows.at(objective.tiers[t].metric);
            std::cout << "; finding: " << bench::verdict_name(*row.verdict) << " on tier " << t + 1 << " ("
                      << objective.metrics[objective.tiers[t].metric].name << ')';
        }
        std::cout << '\n';
    }
    return bench::verdict_status(results);
}

/// An output directory's run.json and runs.csv.
struct Output {
    bench::RunRecord record;
    std::string runs;
};

Output read_output(const std::filesystem::path &directory) {
    try {
        return {bench::parse_run_json(bench::read_file(directory / "run.json")),
                bench::read_file(directory / "runs.csv")};
    } catch (const std::runtime_error &e) {
        throw std::runtime_error(directory.string() + ": " + e.what());
    }
}

/// A line of report.md on the build of one side.
std::string build_fact(std::string_view side, const std::filesystem::path &directory,
                       const bench::RunRecord &record) {
    return std::string(side) + ": `" + directory.generic_string() + "`, Lab " + record.lab_commit +
           ", Kinetra " + record.kinetra_commit + ", " + record.build_type + ", " + record.compiler +
           ", started " + record.started + ".";
}

/// The comparison of two outputs of `experiment` (`directories`: the baseline's, then the
/// candidate's) by the metrics of the lab whose adapter is `Adapter`; returns
/// write_comparison()'s status.
template <class Adapter, class Metrics>
int compare_outputs(const Metrics &metrics, const bench::ExperimentFile &experiment, const Output &baseline,
                    const Output &candidate, const std::vector<std::filesystem::path> &directories,
                    const bench::ReportContext &context, const std::optional<std::filesystem::path> &output) {
    const auto pairings = bench::pair_outputs(
        run_values(metrics, Adapter::columns, baseline.runs, directories[0].string() + "/runs.csv"),
        run_values(metrics, Adapter::columns, candidate.runs, directories[1].string() + "/runs.csv"),
        "the baseline output");
    return write_comparison(objective_of<Metrics>(experiment.gates, experiment.seconds), pairings, context,
                            output);
}

/// `compare`: two outputs of the same experiment, each variant against itself.
int compare_command(int argc, char **argv) {
    std::vector<std::filesystem::path> directories;
    std::optional<std::filesystem::path> output;
    for (int i = 2; i < argc; ++i) {
        const std::string_view option = argv[i];
        if (option == "--output" && i + 1 < argc)
            output = std::filesystem::path(argv[++i]);
        else if (!option.starts_with("--") && directories.size() < 2)
            directories.emplace_back(option);
        else
            throw std::invalid_argument(std::string(usage));
    }
    if (directories.size() != 2)
        throw std::invalid_argument(std::string(usage));
    const auto baseline = read_output(directories[0]), candidate = read_output(directories[1]);
    if (baseline.record.experiment_fingerprint != candidate.record.experiment_fingerprint)
        throw std::runtime_error(
            "The two outputs ran different experiments: " + baseline.record.experiment_file + " (" +
            baseline.record.experiment_fingerprint + ") and " + candidate.record.experiment_file + " (" +
            candidate.record.experiment_fingerprint + ")");
    const auto experiment = bench::parse_experiment_file(candidate.record.experiment_text);
    bench::ReportContext context;
    context.title =
        experiment.description.empty() ? candidate.record.experiment_file : experiment.description;
    context.facts.push_back(
        "Experiment `" + candidate.record.experiment_file + "` (fingerprint " +
        candidate.record.experiment_fingerprint + "), " + std::to_string(candidate.record.runs) +
        " runs of " + seconds_text(experiment.seconds) +
        " simulated seconds on each side; each variant against itself in the baseline output.");
    context.facts.push_back(build_fact("Baseline", directories[0], baseline.record));
    context.facts.push_back(build_fact("Candidate", directories[1], candidate.record));
    if (experiment.lab == "i4sim") {
        const i4sim::test::BenchMetrics metrics(experiment.matrix.variants, experiment.variant_settings);
        return compare_outputs<i4sim::test::BenchAdapter>(metrics, experiment, baseline, candidate,
                                                          directories, context, output);
    }
    if (experiment.lab == "demo")
        return compare_outputs<demo::testing::BenchAdapter>(
            demo::testing::BenchMetrics{}, experiment, baseline, candidate, directories, context, output);
    if (experiment.lab == "dotio" && !experiment.gates.empty())
        return compare_outputs<dotio::testing::BenchAdapter>(
            dotio::testing::BenchMetrics{}, experiment, baseline, candidate, directories, context, output);
    throw std::runtime_error("Lab " + experiment.lab +
                             " has no metrics to compare; kinetra_bench compares i4sim's and Demo's outputs, "
                             "and Dotio's under gates");
}

/// What `tune` was asked on the command line.
struct TuneOptions {
    std::filesystem::path file, output;
    unsigned jobs = kinetra::default_jobs();
};

TuneOptions parse_tune_options(int argc, char **argv) {
    TuneOptions options;
    bool have_file = false, have_output = false;
    for (int i = 2; i < argc; ++i) {
        const std::string_view option = argv[i];
        if (option == "--jobs" && i + 1 < argc) {
            options.jobs = number<unsigned>(argv[++i], "--jobs");
            if (options.jobs == 0)
                throw std::invalid_argument("--jobs needs at least 1");
        } else if (option == "--output" && i + 1 < argc) {
            options.output = std::filesystem::path(argv[++i]);
            have_output = true;
        } else if (!option.starts_with("--") && !have_file) {
            options.file = std::filesystem::path(option);
            have_file = true;
        } else {
            throw std::invalid_argument(std::string(usage));
        }
    }
    if (!have_file || !have_output)
        throw std::invalid_argument(std::string(usage));
    return options;
}

/// The runs of one evaluation, with their metrics' values, and per variant whether a run broke
/// an invariant of the lab.
struct Evaluation {
    std::vector<bench::RunValues> runs;
    std::vector<bool> violated;
};

/// Runs every run of `experiment` on `jobs` threads, without event logs, through the adapter
/// `make_adapter` builds for it, and reads each run's metrics as `run` writes them to runs.csv.
template <class Adapter, class MakeAdapter, class MakeMetrics>
Evaluation evaluate(const bench::ExperimentFile &experiment, unsigned jobs, const std::filesystem::path &file,
                    const MakeAdapter &make_adapter, const MakeMetrics &make_metrics) {
    const Adapter adapter = make_adapter(experiment);
    const auto metrics = make_metrics(experiment);
    const auto runs = kinetra::experiment_runs(experiment.matrix, {});
    const auto results = kinetra::run_experiment(
        runs, jobs, [&](const kinetra::ExperimentRun &run) { return adapter.run(run, std::nullopt); });
    const std::span<const typename Adapter::Result> result_span(results);
    Evaluation evaluation;
    evaluation.runs =
        run_values(metrics, Adapter::columns,
                   runs_table<Adapter>(adapter, experiment, runs, result_span, file), "runs.csv");
    evaluation.violated.assign(experiment.matrix.variants.size(), false);
    if constexpr (requires(const typename Adapter::Result &r) { adapter.violation(r); }) {
        for (std::size_t i = 0; i < runs.size(); ++i)
            if (adapter.violation(results[i]))
                evaluation.violated[runs[i].variant] = true;
    }
    return evaluation;
}

/// The runs of `variant` among `runs`, renamed `as`.
std::vector<bench::RunValues> runs_of(std::span<const bench::RunValues> runs, std::string_view variant,
                                      std::string_view as) {
    std::vector<bench::RunValues> selected;
    for (const auto &run : runs)
        if (run.variant == variant) {
            selected.push_back(run);
            selected.back().variant = std::string(as);
        }
    return selected;
}

std::string_view stop_name(kinetra::CmaEsStop stop) {
    switch (stop) {
    case kinetra::CmaEsStop::degenerate:
        return "a degenerate covariance";
    case kinetra::CmaEsStop::step_size:
        return "its step size";
    case kinetra::CmaEsStop::values:
        return "values that no longer differ";
    case kinetra::CmaEsStop::generations:
        return "its generations";
    case kinetra::CmaEsStop::evaluations:
        return "its evaluations";
    }
    return "an unknown reason";
}

/// The index and definition of the tuned metric among the lab's `Metrics::metrics`.
template <class Metrics> std::pair<std::size_t, bench::Metric> tuned_metric(const std::string &name) {
    std::string known;
    for (std::size_t i = 0; i < Metrics::metrics.size(); ++i) {
        const auto &metric = Metrics::metrics[i];
        if (metric.name == name)
            return {i,
                    {.name = std::string(metric.name),
                     .label = std::string(metric.label),
                     .direction = metric.lower_is_better ? bench::Direction::lower_is_better
                                                         : bench::Direction::higher_is_better}};
        known += (known.empty() ? "" : ", ") + std::string(metric.name);
    }
    throw std::runtime_error("The lab has no metric " + name + "; it has " + known);
}

/// `tune` with one lab: CMA-ES over the tuning's parameters, each candidate run on the training
/// seeds and scored by its worst seed, then the best validated on the held-out seeds by `run`.
/// `make_adapter` and `make_metrics` build the lab's adapter and metrics for an experiment.
template <class Adapter, class Metrics, class MakeAdapter, class MakeMetrics> class Tuner {
  public:
    Tuner(const TuneOptions &options, const bench::TuningFile &tuning, const bench::ExperimentFile &training,
          std::filesystem::path experiment_path, const MakeAdapter &make_adapter,
          const MakeMetrics &make_metrics)
        : options_(options), tuning_(tuning), training_(training),
          experiment_path_(std::move(experiment_path)), make_adapter_(make_adapter),
          make_metrics_(make_metrics) {
        try {
            std::tie(metric_, tuned_) = tuned_metric<Metrics>(tuning.metric);
            constraints_ = objective_of<Metrics>(tuning.constraints, training.seconds);
        } catch (const std::exception &e) {
            throw std::runtime_error(options.file.string() + ": " + e.what());
        }
    }

    /// Runs the search, writes every output and returns the tuning's exit status.
    int tune() {
        const auto start = first_mean();
        std::filesystem::create_directories(options_.output);
        std::cout << (tuning_.description.empty() ? options_.file.string() : tuning_.description) << ": "
                  << training_.matrix.scenarios.size() * training_.matrix.seeds.size() << " runs of "
                  << training_.seconds << " s per candidate on " << options_.jobs << " threads\n"
                  << std::flush;
        std::vector<bench::TuningRow> rows{baseline_row()};
        std::cout << "Baseline " << baseline_name() << ": score " << rows[0].score.score << '\n';
        kinetra::CmaEs search({.dimension = tuning_.parameters.size(),
                               .initial_mean = start,
                               .initial_step = tuning_.initial_step,
                               .population = tuning_.population,
                               .seed = tuning_.seed,
                               .max_generations = tuning_.generations,
                               .max_evaluations = tuning_.evaluations});
        while (!search.stopped()) {
            const auto told = generation(search.ask(), search.generation() + 1);
            std::vector<double> values;
            for (const auto &row : told)
                values.push_back(row.ranking);
            rows.insert(rows.end(), told.begin(), told.end());
            search.tell(values);
        }
        const auto &best = rows[bench::best_row(rows)];
        std::vector<double> best_values;
        for (const auto &value : best.values)
            best_values.push_back(*value);
        const auto tuned_settings = bench::variant_with(training_, tuning_.parameters, best_values);
        write_file(options_.output / "tuning.csv", bench::tuning_csv(tuning_.parameters, rows));
        write_file(options_.output / "tuned.json", bench::readable_variant(tuned_settings));

        std::vector<std::string> constraint_names;
        for (const auto &gate : tuning_.constraints)
            constraint_names.push_back("`" + gate.metric + "`");
        bench::TuningReport report{.title = "Tuning: " + (tuning_.description.empty()
                                                              ? options_.file.generic_string()
                                                              : tuning_.description),
                                   .tuning_file = options_.file.generic_string(),
                                   .experiment_file = tuning_.experiment,
                                   .baseline = baseline_name(),
                                   .metric = tuned_,
                                   .parameters = tuning_.parameters,
                                   .constraints = constraint_names,
                                   .stop = std::string(stop_name(*search.stopped())),
                                   .generations = search.generation(),
                                   .evaluations = search.evaluations(),
                                   .baseline_row = &rows[0],
                                   .best = &best,
                                   .tuned_settings = tuned_settings,
                                   .validation_seeds = tuning_.validation_seeds,
                                   .validation_baseline = {},
                                   .validation_tuned = {},
                                   .gate_status = std::nullopt,
                                   .validation_report = "validation/report.md"};
        const int validation_status = validate(report);
        const auto markdown = bench::tuning_markdown(report);
        write_file(options_.output / "report.md", markdown);
        std::cout << '\n' << markdown;
        return validation_status == 2 ? 2 : bench::tuning_status(report);
    }

  private:
    const std::string &baseline_name() const { return training_.matrix.variants[0]; }
    const std::string &baseline_settings() const { return training_.variant_settings[0]; }

    /// The first mean in the unit cube: each parameter's start, else the baseline's value at its
    /// path, else the middle of its range. A variant there is built before any run, so a
    /// parameter the lab does not read stops the tool at once.
    std::vector<double> first_mean() const {
        std::vector<double> start, values;
        for (const auto &parameter : tuning_.parameters) {
            const auto value =
                parameter.start ? parameter.start : bench::value_at(baseline_settings(), parameter.path);
            start.push_back(value ? parameter.unit(*value) : 0.5);
            values.push_back(parameter.value(start.back()));
        }
        auto probe = training_;
        probe.matrix.variants.emplace_back("candidate-start");
        probe.variant_settings.push_back(bench::variant_with(training_, tuning_.parameters, values));
        (void)make_adapter_(probe);
        return start;
    }

    /// The baseline's runs on the training seeds, kept for every candidate's score, and its row.
    bench::TuningRow baseline_row() {
        const auto baseline =
            evaluate<Adapter>(training_, options_.jobs, options_.file, make_adapter_, make_metrics_);
        baseline_runs_ = runs_of(baseline.runs, baseline_name(), "baseline");
        bench::TuningRow row;
        row.score = bench::score_runs(baseline_runs_, baseline_runs_, metric_, tuned_.direction);
        for (const auto &parameter : tuning_.parameters)
            row.values.push_back(bench::value_at(baseline_settings(), parameter.path));
        if (baseline.violated[0])
            row.failed.emplace_back("invariants");
        return row;
    }

    /// Runs one generation's `candidates` (points of the unit cube) and returns their rows, with
    /// what CMA-ES is told in each `ranking`.
    std::vector<bench::TuningRow> generation(const std::vector<std::vector<double>> &candidates,
                                             std::size_t number) {
        auto experiment = training_;
        experiment.matrix.variants.clear();
        experiment.variant_settings.clear();
        experiment.baseline.reset();
        std::vector<bench::TuningRow> rows;
        for (std::size_t c = 0; c < candidates.size(); ++c) {
            bench::TuningRow row;
            row.generation = number;
            row.candidate = c + 1;
            std::vector<double> values;
            for (std::size_t i = 0; i < tuning_.parameters.size(); ++i) {
                values.push_back(tuning_.parameters[i].value(candidates[c][i]));
                row.values.emplace_back(values.back());
            }
            experiment.matrix.variants.push_back("candidate-" + std::to_string(c + 1));
            experiment.variant_settings.push_back(bench::variant_with(training_, tuning_.parameters, values));
            rows.push_back(std::move(row));
        }
        const auto evaluation =
            evaluate<Adapter>(experiment, options_.jobs, options_.file, make_adapter_, make_metrics_);
        std::size_t best = 0, failing = 0;
        for (std::size_t c = 0; c < rows.size(); ++c) {
            const auto &name = experiment.matrix.variants[c];
            const auto runs = runs_of(evaluation.runs, name, name);
            rows[c].score = bench::score_runs(baseline_runs_, runs, metric_, tuned_.direction);
            rows[c].failed = failed_constraints(runs);
            if (evaluation.violated[c])
                rows[c].failed.emplace_back("invariants");
            rows[c].ranking =
                bench::ranking_value(rows[c].score.score, tuned_.direction, rows[c].failed.size());
            failing += !rows[c].failed.empty();
            if (rows[c].ranking < rows[best].ranking)
                best = c;
        }
        std::cout << "Generation " << number << ": best candidate " << best + 1 << ", score "
                  << rows[best].score.score << "; " << failing << " of " << rows.size()
                  << " fail a constraint\n"
                  << std::flush;
        return rows;
    }

    /// The constraints a candidate's `runs` fail against the baseline's, by their metric's name.
    /// Each candidate is judged on its own, so that its verdict does not depend on how many
    /// others its generation holds, as Holm's correction over candidates would make it.
    std::vector<std::string> failed_constraints(std::span<const bench::RunValues> runs) const {
        std::vector<std::string> failed;
        if (tuning_.constraints.empty())
            return failed;
        auto both = baseline_runs_;
        both.insert(both.end(), runs.begin(), runs.end());
        const auto results = bench::compare(constraints_, bench::pair_variants(both, "baseline"));
        for (const auto t : results.at(0).failed_gates)
            failed.push_back(constraints_.metrics[constraints_.tiers[t].metric].name);
        return failed;
    }

    /// The validation: `run` of the tuned variant against the baseline on the held-out seeds,
    /// from a file of its own, so each run's replay command repeats it. Fills the report's
    /// worst held-out seeds and the comparison's status; returns `run`'s status.
    int validate(bench::TuningReport &report) const {
        const auto file = options_.output / "validation.json";
        const auto output = options_.output / "validation";
        write_file(file, bench::validation_experiment(tuning_, training_, bench::read_file(experiment_path_),
                                                      report.tuned_settings));
        for (const auto *name : {"report.md", "comparison.csv"})
            std::filesystem::remove(output / name);
        std::cout << "\nValidation on " << tuning_.validation_seeds.size() << " held-out seeds\n";
        RunOptions run;
        run.file = file;
        run.output = output;
        run.jobs = options_.jobs;
        const int status = run_experiment_file(run, experiment_path_.parent_path());
        const auto held_out = run_values(make_metrics_(bench::load_experiment_file(file)), Adapter::columns,
                                         bench::read_file(output / "runs.csv"), "validation/runs.csv");
        const auto baseline = runs_of(held_out, baseline_name(), "baseline");
        report.validation_baseline = bench::score_runs(baseline, baseline, metric_, tuned_.direction);
        report.validation_tuned =
            bench::score_runs(baseline, runs_of(held_out, "tuned", "tuned"), metric_, tuned_.direction);
        if (std::filesystem::exists(output / "report.md") && status != 2)
            report.gate_status = status;
        return status;
    }

    const TuneOptions &options_;
    const bench::TuningFile &tuning_;
    const bench::ExperimentFile &training_;
    std::filesystem::path experiment_path_;
    const MakeAdapter &make_adapter_;
    const MakeMetrics &make_metrics_;
    /// The tuned metric's index among the lab's metrics, and its definition.
    std::size_t metric_{};
    bench::Metric tuned_;
    /// The lab's objective with the tuning's constraints as its gates.
    bench::Objective constraints_;
    std::vector<bench::RunValues> baseline_runs_;
};

/// `tune` with a lab; see Tuner.
template <class Adapter, class Metrics, class MakeAdapter, class MakeMetrics>
int tune_with(const TuneOptions &options, const bench::TuningFile &tuning,
              const bench::ExperimentFile &training, const std::filesystem::path &experiment_path,
              const MakeAdapter &make_adapter, const MakeMetrics &make_metrics) {
    return Tuner<Adapter, Metrics, MakeAdapter, MakeMetrics>(options, tuning, training, experiment_path,
                                                             make_adapter, make_metrics)
        .tune();
}

/// `tune`: reads the tuning file and its experiment and dispatches on the lab.
int tune_command(int argc, char **argv) {
    const auto options = parse_tune_options(argc, argv);
    const auto tuning = bench::load_tuning_file(options.file);
    const auto experiment_path = options.file.parent_path() / tuning.experiment;
    const auto experiment = bench::load_experiment_file(experiment_path);
    const auto training = [&] {
        try {
            return bench::training_experiment(tuning, experiment);
        } catch (const std::runtime_error &e) {
            throw std::runtime_error(options.file.string() + ": " + e.what());
        }
    }();
    if (experiment.lab != "i4sim" && experiment.warmup_seconds > 0)
        throw std::runtime_error(experiment_path.string() + ": " + experiment.lab +
                                 " measures no warm-up; leave out warmupSeconds");
    const auto base = experiment_path.parent_path();
    // What the lab finds wrong in a candidate names the tuning file, as the file's own faults do.
    const auto in_file = [&](auto make) {
        try {
            return make();
        } catch (const std::runtime_error &e) {
            throw std::runtime_error(options.file.string() + ": " + e.what());
        }
    };
    if (experiment.lab == "i4sim")
        return tune_with<i4sim::test::BenchAdapter, i4sim::test::BenchMetrics>(
            options, tuning, training, experiment_path,
            [&](const bench::ExperimentFile &e) {
                return in_file([&] {
                    return i4sim::test::BenchAdapter(e.matrix, e.variant_settings, e.seconds, base,
                                                     e.warmup_seconds);
                });
            },
            [](const bench::ExperimentFile &e) {
                return i4sim::test::BenchMetrics(e.matrix.variants, e.variant_settings);
            });
    if (experiment.lab == "dotio")
        return tune_with<dotio::testing::BenchAdapter, dotio::testing::BenchMetrics>(
            options, tuning, training, experiment_path,
            [&](const bench::ExperimentFile &e) {
                return in_file(
                    [&] { return dotio::testing::BenchAdapter(e.matrix, e.variant_settings, e.seconds); });
            },
            [](const bench::ExperimentFile &) { return dotio::testing::BenchMetrics{}; });
    if (experiment.lab == "demo")
        return tune_with<demo::testing::BenchAdapter, demo::testing::BenchMetrics>(
            options, tuning, training, experiment_path,
            [&](const bench::ExperimentFile &e) {
                return in_file(
                    [&] { return demo::testing::BenchAdapter(e.matrix, e.variant_settings, e.seconds); });
            },
            [](const bench::ExperimentFile &) { return demo::testing::BenchMetrics{}; });
    throw std::runtime_error(experiment_path.string() + ": Unknown lab " + experiment.lab +
                             "; kinetra_bench knows i4sim, dotio and demo");
}
} // namespace

int main(int argc, char **argv) {
    try {
        if (argc >= 2 && std::string_view(argv[1]) == "run")
            return run_command(argc, argv);
        if (argc >= 2 && std::string_view(argv[1]) == "compare")
            return compare_command(argc, argv);
        if (argc >= 2 && std::string_view(argv[1]) == "tune")
            return tune_command(argc, argv);
        throw std::invalid_argument(std::string(usage));
    } catch (const std::exception &error) {
        std::cerr << program << ": " << error.what() << '\n';
        return 2;
    }
}
