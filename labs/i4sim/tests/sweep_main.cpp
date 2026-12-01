// kinetra_i4sim_sweep: runs a sweep file's modes × floors × seeds on all cores, prints the
// summary per mode, writes runs.csv, summary.csv and floors.csv with --output, and with
// --events the event logs and recording.csv, compares with an earlier sweep with --compare or
// with a committed recording with --recorded, and repeats one run with --mode, --floor and
// --seed. Outside CTest: a sweep is too slow for every test run. Exit codes: 0 done,
// 1 differences found by --compare or --recorded, 2 invalid input or a run that failed.
#include "i4sim/testing/sweep.h"
#include "kinetra_lab/arguments.h"

#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

namespace {
constexpr std::string_view usage =
    "Usage: kinetra_i4sim_sweep SWEEP.json [--jobs N] [--output DIR] [--events] [--compare DIR] "
    "[--recorded FILE] "
    "[--mode NAME ...] [--floor NAME ...] [--seed N ...]";

template <typename Number> Number number(std::string_view text, const char *option) {
    return kinetra_lab::number_argument<Number>(text, std::string(option) +
                                                          " needs a whole number: " + std::string(text));
}

std::string read_file(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("Cannot open " + path.string());
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

void write_file(const std::filesystem::path &path, const std::string &text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
    if (!out)
        throw std::runtime_error("Cannot write " + path.string());
}
} // namespace

int main(int argc, char **argv) {
    using namespace i4sim::test;
    try {
        std::optional<std::filesystem::path> file, output, compare, recorded;
        unsigned jobs = std::max(1u, std::thread::hardware_concurrency());
        bool events = false;
        SweepFilter filter;
        for (int i = 1; i < argc; ++i) {
            const std::string_view option = argv[i];
            const auto value = [&]() -> std::string_view {
                if (i + 1 >= argc)
                    throw std::invalid_argument(std::string(option) + " needs a value");
                return argv[++i];
            };
            if (option == "--jobs") {
                jobs = number<unsigned>(value(), "--jobs");
                if (jobs == 0)
                    throw std::invalid_argument("--jobs needs at least 1");
            } else if (option == "--output") {
                output = std::filesystem::path(value());
            } else if (option == "--events") {
                events = true;
            } else if (option == "--compare") {
                compare = std::filesystem::path(value());
            } else if (option == "--recorded") {
                recorded = std::filesystem::path(value());
            } else if (option == "--mode") {
                filter.modes.emplace_back(value());
            } else if (option == "--floor") {
                filter.floors.emplace_back(value());
            } else if (option == "--seed") {
                filter.seeds.push_back(number<std::uint32_t>(value(), "--seed"));
            } else if (!option.starts_with("--") && !file) {
                file = std::filesystem::path(option);
            } else {
                throw std::invalid_argument(std::string(usage));
            }
        }
        if (!file)
            throw std::invalid_argument(std::string(usage));
        if (events && !output)
            throw std::invalid_argument("--events needs --output");
        if (recorded && !events)
            throw std::invalid_argument("--recorded needs --events");
        // Read before the sweep runs, so a missing recording stops it at once.
        std::optional<std::string> recording;
        if (recorded)
            recording = read_file(*recorded);
        // The earlier results are read before this sweep writes its own, and may not be the
        // directory it writes: the comparison would then read what this sweep just wrote.
        std::optional<std::string> earlier;
        if (compare) {
            if (output && std::filesystem::exists(*output) && std::filesystem::exists(*compare) &&
                std::filesystem::equivalent(*output, *compare))
                throw std::invalid_argument("--output and --compare must name different directories");
            earlier = read_file(*compare / "runs.csv");
        }
        const auto sweep = load_sweep(*file);
        const auto runs = sweep_runs(sweep, filter);
        std::optional<std::filesystem::path> event_directory;
        if (output) {
            std::filesystem::create_directories(*output);
            if (events)
                event_directory = *output / "events";
        }
        std::cout << (sweep.description.empty() ? file->string() : sweep.description) << ": " << runs.size()
                  << " runs of " << sweep.seconds << " s on " << jobs << " threads" << std::endl;
        const auto started = std::chrono::steady_clock::now();
        const auto results = run_sweep(sweep, runs, jobs, event_directory);
        const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - started;

        std::ostringstream table;
        write_sweep_runs(table, sweep, runs, results, "kinetra_i4sim_sweep", file->string());
        const auto summaries = summarize_sweep(sweep, runs, results);
        write_sweep_summary_table(std::cout, summaries);
        std::cout << std::fixed << std::setprecision(1) << "Wall time " << seconds.count() << " s";
        if (sweep.budget_seconds)
            std::cout << " of a budget of " << *sweep.budget_seconds << " s"
                      << (seconds.count() <= *sweep.budget_seconds ? ", within it" : ", over it");
        std::cout << std::defaultfloat << '\n';
        if (output) {
            write_file(*output / "runs.csv", table.str());
            std::ostringstream summary;
            write_sweep_summary_csv(summary, summaries);
            write_file(*output / "summary.csv", summary.str());
            std::ostringstream floors;
            write_sweep_summary_csv(floors, summarize_sweep(sweep, runs, results, true), true);
            write_file(*output / "floors.csv", floors.str());
        }
        std::optional<std::string> current_recording;
        if (event_directory) {
            current_recording = sweep_recording(table.str(), sweep, runs, *event_directory);
            write_file(*output / "recording.csv", *current_recording);
        }
        bool differs = false;
        if (recording) {
            const auto differences = compare_sweep_recording(*recording, *current_recording, filter.empty());
            for (const auto &difference : differences)
                std::cout << difference << '\n';
            std::cout << (differences.empty()
                              ? "Every run equals the recording"
                              : std::to_string(differences.size()) + " differences from the recording")
                      << '\n';
            differs = !differences.empty();
        }
        if (compare) {
            auto differences = compare_sweep_runs(*earlier, table.str(), filter.empty());
            if (event_directory && std::filesystem::exists(*compare / "events")) {
                const auto logs = compare_sweep_events(sweep, runs, *compare / "events", *event_directory);
                differences.insert(differences.end(), logs.begin(), logs.end());
            }
            for (const auto &difference : differences)
                std::cout << difference << '\n';
            std::cout << (differences.empty()
                              ? "Every run equals the earlier sweep's, but for the times"
                              : std::to_string(differences.size()) + " differences from the earlier sweep")
                      << '\n';
            differs = differs || !differences.empty();
        }
        return differs ? 1 : 0;
    } catch (const std::exception &error) {
        std::cerr << "kinetra_i4sim_sweep: " << error.what() << '\n';
        return 2;
    }
}
