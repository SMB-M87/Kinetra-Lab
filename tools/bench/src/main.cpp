// kinetra_bench: the harness of the optimization track. `run` reads an experiment file, runs
// its variants × scenarios × seeds on every hardware thread through the lab's adapter, prints
// the summary per variant, writes runs.csv and the lab's summaries with --output, and with
// --events the event logs and recording.csv; it compares with an earlier output with --compare
// or with a committed recording with --recorded, and repeats one run with --variant,
// --scenario and --seed. Outside CTest: an experiment is too slow for every test run. Exit
// codes: 0 done, 1 differences found by --compare or --recorded, 2 invalid input or a run that
// failed.
#include "bench/experiment_file.h"
#include "bench/tables.h"
#include "demo/testing/bench_adapter.h"
#include "dotio/testing/bench_adapter.h"
#include "i4sim/testing/bench_adapter.h"
#include "kinetra_lab/arguments.h"

#include <kinetra/experiment/runner.h>

#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
constexpr std::string_view program = "kinetra_bench";
constexpr std::string_view usage =
    "Usage: kinetra_bench run EXPERIMENT.json [--jobs N] [--output DIR] [--events] [--compare DIR] "
    "[--recorded FILE] [--variant NAME ...] [--scenario NAME ...] [--seed N ...]";

/// What `run` was asked on the command line.
struct RunOptions {
    std::filesystem::path file;
    std::optional<std::filesystem::path> output, compare, recorded;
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
        bench::write_csv_field(out, std::string(program) + " run " + file.string() + " --variant " + variant +
                                        " --scenario " + scenario + " --seed " + std::to_string(run.seed));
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

/// `run` with a lab's adapter: the experiment's runs, its tables and its comparisons.
template <class Adapter>
int run_with(const Adapter &adapter, const bench::ExperimentFile &experiment, const RunOptions &options) {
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
              << std::endl;
    const auto started = std::chrono::steady_clock::now();
    const auto results = kinetra::run_experiment(runs, options.jobs, [&](const kinetra::ExperimentRun &run) {
        std::optional<std::filesystem::path> log;
        if (events)
            log = *events / adapter.event_file(run);
        return adapter.run(run, log);
    });
    const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - started;

    const auto table = runs_table<Adapter>(adapter, experiment, runs,
                                           std::span<const typename Adapter::Result>(results), options.file);
    adapter.report(std::cout, options.output, runs, results);
    std::cout << std::fixed << std::setprecision(1) << "Wall time " << seconds.count() << " s";
    if (experiment.budget_seconds)
        std::cout << " of a budget of " << *experiment.budget_seconds << " s"
                  << (seconds.count() <= *experiment.budget_seconds ? ", within it" : ", over it");
    std::cout << std::defaultfloat << '\n';
    if (options.output)
        write_file(*options.output / "runs.csv", table);
    std::optional<std::string> recording;
    if (events) {
        std::vector<std::filesystem::path> logs;
        for (const auto &file : event_files)
            logs.push_back(*events / file);
        recording = bench::recording(Adapter::columns, table, logs);
        write_file(*options.output / "recording.csv", *recording);
    }
    bool differs = false;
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
    return differs ? 1 : 0;
}

int run_command(int argc, char **argv) {
    const auto options = parse_run_options(argc, argv);
    const auto experiment = bench::load_experiment_file(options.file);
    const auto base = options.file.parent_path();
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
                                             experiment.seconds, base);
        });
        return run_with(adapter, experiment, options);
    }
    if (experiment.lab == "dotio") {
        const auto adapter = in_file([&] {
            return dotio::testing::BenchAdapter(experiment.matrix, experiment.variant_settings,
                                                experiment.seconds);
        });
        return run_with(adapter, experiment, options);
    }
    if (experiment.lab == "demo") {
        const auto adapter = in_file([&] {
            return demo::testing::BenchAdapter(experiment.matrix, experiment.variant_settings,
                                               experiment.seconds);
        });
        return run_with(adapter, experiment, options);
    }
    throw std::runtime_error(options.file.string() + ": Unknown lab " + experiment.lab +
                             "; kinetra_bench knows i4sim, dotio and demo");
}
} // namespace

int main(int argc, char **argv) {
    try {
        if (argc >= 2 && std::string_view(argv[1]) == "run")
            return run_command(argc, argv);
        throw std::invalid_argument(std::string(usage));
    } catch (const std::exception &error) {
        std::cerr << program << ": " << error.what() << '\n';
        return 2;
    }
}
