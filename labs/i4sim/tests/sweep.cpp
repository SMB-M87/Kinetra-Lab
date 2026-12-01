#include "i4sim/testing/sweep.h"
#include "i4sim/blueprint/scenario.h"
#include "i4sim/testing/showcase.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <exception>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace i4sim::test {
namespace {
/// Keeps an object's keys in the file's order, so the modes run in the order written.
using Json = nlohmann::ordered_json;

/// Most ticks a run of a sweep takes, as for the motion benchmark.
constexpr std::uint64_t most_ticks = 100000000;

/// The columns of runs.csv; the last three differ between two runs of the same sweep.
constexpr std::string_view runs_header =
    "mode,blueprint,seed,completed,contacts,contact_ticks,acceleration_change,waiting_ticks,stuck_movers,"
    "stuck_at_end,passing_plans,passing_cancelled,passing_contacts,contact_episodes,safety_stops,"
    "safety_stop_ticks,ticks,elapsed_ms,ticks_per_second,replay";
constexpr std::size_t compared_columns = 17;

/// The columns of recording.csv: those of runs.csv that two runs of the same sweep share, then
/// the event log's number of events and the fingerprint of its bytes.
constexpr std::string_view recording_header =
    "mode,blueprint,seed,completed,contacts,contact_ticks,acceleration_change,waiting_ticks,stuck_movers,"
    "stuck_at_end,passing_plans,passing_cancelled,passing_contacts,contact_episodes,safety_stops,"
    "safety_stop_ticks,ticks,events,event_log";

bool valid_mode_name(std::string_view name) {
    return !name.empty() && std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
               c == '_';
    });
}

/// The blueprint file a sweep's floor names.
std::filesystem::path floor_path(const std::string &name, const std::filesystem::path &base) {
    if (name.size() > 5 && name.ends_with(".json"))
        return base / name;
    if (name == "test-environment")
        return fixture_blueprint(name);
    return default_blueprint_directory() / (name + ".json");
}

const Json &member(const Json &root, const char *key) {
    if (!root.contains(key))
        throw std::runtime_error(std::string("A sweep needs ") + key);
    return root.at(key);
}

/// Splits one CSV line into its fields, undoing write_csv_field()'s quotes.
std::vector<std::string> csv_fields(std::string_view line) {
    std::vector<std::string> fields(1);
    bool quoted = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quoted) {
            if (c == '"' && i + 1 < line.size() && line[i + 1] == '"') {
                fields.back() += '"';
                ++i;
            } else if (c == '"') {
                quoted = false;
            } else {
                fields.back() += c;
            }
        } else if (c == '"') {
            quoted = true;
        } else if (c == ',') {
            fields.emplace_back();
        } else {
            fields.back() += c;
        }
    }
    return fields;
}

/// The runs of a table under `header` by key (mode, blueprint, seed), in their order; `which`
/// names the table in an error. A line may end in a carriage return, as a checkout on Windows
/// can give a recording.
std::vector<std::pair<std::string, std::vector<std::string>>>
csv_runs(std::string_view text, std::string_view header, const std::string &which) {
    std::vector<std::pair<std::string, std::vector<std::string>>> rows;
    std::istringstream in{std::string(text)};
    std::string line;
    const auto next = [&] {
        if (!std::getline(in, line))
            return false;
        if (line.ends_with('\r'))
            line.pop_back();
        return true;
    };
    if (!next() || line != header)
        throw std::runtime_error("The " + which + " does not start with the sweep's header");
    const auto columns = csv_fields(header).size();
    while (next()) {
        if (line.empty())
            continue;
        auto fields = csv_fields(line);
        if (fields.size() != columns)
            throw std::runtime_error("A line of the " + which + " has " + std::to_string(fields.size()) +
                                     " fields: " + line);
        rows.emplace_back(fields[0] + '/' + fields[1] + '/' + fields[2], std::move(fields));
    }
    return rows;
}

/// The differences between two tables of runs under `header`, in their columns from the fourth
/// up to `columns`: one line per column that differs, per run of `now` that `before` lacks, and,
/// when `whole`, per run of `before` that `now` lacks. `earlier` names `before` in those lines.
std::vector<std::string>
compare_runs(const std::vector<std::pair<std::string, std::vector<std::string>>> &before,
             const std::vector<std::pair<std::string, std::vector<std::string>>> &now,
             std::string_view header, std::size_t columns, bool whole, const std::string &earlier) {
    const auto names = csv_fields(header);
    std::vector<std::string> differences;
    for (const auto &[key, fields] : now) {
        const auto match =
            std::find_if(before.begin(), before.end(), [&](const auto &row) { return row.first == key; });
        if (match == before.end()) {
            differences.push_back(key + ": not in the " + earlier);
            continue;
        }
        for (std::size_t c = 3; c < columns; ++c)
            if (match->second[c] != fields[c])
                differences.push_back(key + ": " + names[c] + " " + match->second[c] + " -> " + fields[c]);
    }
    if (whole)
        for (const auto &[key, fields] : before)
            if (std::none_of(now.begin(), now.end(), [&](const auto &row) { return row.first == key; }))
                differences.push_back(key + ": not run in this sweep");
    return differences;
}

std::string read_file(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("Cannot open " + path.string());
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
} // namespace

Sweep parse_sweep(std::string_view text, const std::filesystem::path &base) {
    Json root;
    try {
        root = Json::parse(text);
    } catch (const nlohmann::json::exception &e) {
        throw std::runtime_error(std::string("Not a JSON sweep: ") + e.what());
    }
    if (!root.is_object())
        throw std::runtime_error("A sweep must be a JSON object");
    for (auto it = root.begin(); it != root.end(); ++it)
        if (it.key() != "description" && it.key() != "seconds" && it.key() != "budgetSeconds" &&
            it.key() != "blueprints" && it.key() != "seeds" && it.key() != "modes")
            throw std::runtime_error("Unknown property in the sweep: " + it.key());
    Sweep sweep;
    if (root.contains("description")) {
        if (!root.at("description").is_string())
            throw std::runtime_error("description must be a string");
        sweep.description = root.at("description").get<std::string>();
    }
    const auto &seconds = member(root, "seconds");
    if (!seconds.is_number() || !std::isfinite(seconds.get<double>()) || seconds.get<double>() <= 0)
        throw std::runtime_error("seconds must be a positive number");
    sweep.seconds = seconds.get<double>();
    if (root.contains("budgetSeconds")) {
        const auto &budget = root.at("budgetSeconds");
        if (!budget.is_number() || !std::isfinite(budget.get<double>()) || budget.get<double>() <= 0)
            throw std::runtime_error("budgetSeconds must be a positive number");
        sweep.budget_seconds = budget.get<double>();
    }
    const auto &floors = member(root, "blueprints");
    if (!floors.is_array() || floors.empty())
        throw std::runtime_error("blueprints must be a list of at least one floor");
    std::set<std::string> stems;
    for (const auto &entry : floors) {
        if (!entry.is_string() || entry.get<std::string>().empty())
            throw std::runtime_error("Every blueprint must be a name or a path");
        const auto name = entry.get<std::string>();
        const auto path = floor_path(name, base);
        // Event logs are named by the floor's stem, so two floors may not share one, in any
        // case: a file system that ignores case would make the two logs one file.
        std::string stem;
        for (const char c : path.stem().string())
            stem += char(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        if (!stems.insert(stem).second)
            throw std::runtime_error("Duplicate blueprint: " + name);
        try {
            sweep.floors.push_back({name, path, load_blueprint(path)});
        } catch (const std::exception &e) {
            throw std::runtime_error("Blueprint " + name + ": " + e.what());
        }
    }
    const auto &seeds = member(root, "seeds");
    if (!seeds.is_array() || seeds.empty())
        throw std::runtime_error("seeds must be a list of at least one seed");
    for (const auto &entry : seeds) {
        if (!entry.is_number_unsigned() ||
            entry.get<std::uint64_t>() > std::numeric_limits<std::uint32_t>::max())
            throw std::runtime_error("Every seed must be a whole number from 0 to 4294967295");
        const auto seed = entry.get<std::uint32_t>();
        if (std::find(sweep.seeds.begin(), sweep.seeds.end(), seed) != sweep.seeds.end())
            throw std::runtime_error("Duplicate seed: " + std::to_string(seed));
        sweep.seeds.push_back(seed);
    }
    const auto &modes = member(root, "modes");
    if (!modes.is_object() || modes.empty())
        throw std::runtime_error("modes must be an object of at least one named mode");
    // Mode names that differ only in case would name the same mode to a reader.
    std::set<std::string> lowered;
    for (auto it = modes.begin(); it != modes.end(); ++it) {
        if (!valid_mode_name(it.key()))
            throw std::runtime_error("Mode names use letters, digits, - and _: " + it.key());
        std::string lower;
        for (const char c : it.key())
            lower += char(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        if (!lowered.insert(lower).second)
            throw std::runtime_error("Duplicate mode: " + it.key());
        sweep.modes.push_back({it.key(), parse_motion_settings(it.value().dump(), "modes." + it.key())});
        if (sweep.seconds * sweep.modes.back().settings.steps_per_second > double(most_ticks))
            throw std::runtime_error("seconds give mode " + it.key() + " more than 100000000 ticks");
    }
    return sweep;
}

std::uint64_t sweep_ticks(const Sweep &sweep, const SweepMode &mode) {
    // Rounded up, so a run lasts at least the seconds asked; the tolerance keeps 250 s at 200
    // steps per second at 50,000 ticks.
    const double ticks = sweep.seconds * mode.settings.steps_per_second;
    return std::max<std::uint64_t>(1, std::uint64_t(std::ceil(ticks - 1e-9 * ticks)));
}

Sweep load_sweep(const std::filesystem::path &path) {
    try {
        return parse_sweep(read_file(path), path.parent_path());
    } catch (const std::exception &e) {
        throw std::runtime_error(path.string() + ": " + e.what());
    }
}

std::vector<SweepRun> sweep_runs(const Sweep &sweep, const SweepFilter &filter) {
    for (const auto &mode : filter.modes)
        if (std::none_of(sweep.modes.begin(), sweep.modes.end(),
                         [&](const SweepMode &m) { return m.name == mode; }))
            throw std::runtime_error("The sweep has no mode " + mode);
    for (const auto &floor : filter.floors)
        if (std::none_of(sweep.floors.begin(), sweep.floors.end(),
                         [&](const SweepFloor &f) { return f.name == floor; }))
            throw std::runtime_error("The sweep has no blueprint " + floor);
    for (const auto seed : filter.seeds)
        if (std::find(sweep.seeds.begin(), sweep.seeds.end(), seed) == sweep.seeds.end())
            throw std::runtime_error("The sweep has no seed " + std::to_string(seed));
    const auto chosen = [](const auto &list, const auto &value) {
        return list.empty() || std::find(list.begin(), list.end(), value) != list.end();
    };
    std::vector<SweepRun> runs;
    for (std::size_t m = 0; m < sweep.modes.size(); ++m)
        for (std::size_t f = 0; f < sweep.floors.size(); ++f)
            for (const auto seed : sweep.seeds)
                if (chosen(filter.modes, sweep.modes[m].name) &&
                    chosen(filter.floors, sweep.floors[f].name) && chosen(filter.seeds, seed))
                    runs.push_back({m, f, seed});
    return runs;
}

std::filesystem::path sweep_event_file(const Sweep &sweep, const SweepRun &run) {
    return std::filesystem::path(sweep.modes[run.mode].name) /
           (sweep.floors[run.floor].path.stem().string() + '-' + std::to_string(run.seed) + ".csv");
}

std::vector<MotionRun> run_sweep(const Sweep &sweep, std::span<const SweepRun> runs, unsigned jobs,
                                 const std::optional<std::filesystem::path> &events) {
    if (events)
        for (const auto &mode : sweep.modes)
            std::filesystem::create_directories(*events / mode.name);
    std::vector<MotionRun> results(runs.size());
    std::vector<std::exception_ptr> errors(runs.size());
    // Each thread takes the next run of the list and fills that run's slot, so the results
    // keep the list's order. A run shares nothing with another: its Simulation is its own.
    std::atomic<std::size_t> next{0};
    std::atomic<bool> failed{false};
    const auto work = [&] {
        for (std::size_t i = next++; i < runs.size() && !failed; i = next++) {
            const auto &run = runs[i];
            try {
                results[i] =
                    run_motion(sweep.floors[run.floor].blueprint, run.seed, sweep.modes[run.mode].settings,
                               sweep_ticks(sweep, sweep.modes[run.mode]), events.has_value());
                if (events) {
                    write_events(*events / sweep_event_file(sweep, run), results[i].events);
                    results[i].events = {};
                }
            } catch (...) {
                errors[i] = std::current_exception();
                failed = true;
            }
        }
    };
    const unsigned threads =
        std::max(1u, std::min<unsigned>(jobs, unsigned(std::max<std::size_t>(runs.size(), 1))));
    std::vector<std::thread> pool;
    try {
        for (unsigned t = 1; t < threads; ++t)
            pool.emplace_back(work);
    } catch (...) {
        // A thread that cannot start leaves the others to finish: stop them at their next
        // run and join them, since a joinable thread that is destroyed ends the program.
        failed = true;
        for (auto &thread : pool)
            thread.join();
        throw;
    }
    work();
    for (auto &thread : pool)
        thread.join();
    for (const auto &error : errors)
        if (error)
            std::rethrow_exception(error);
    return results;
}

void write_sweep_runs(std::ostream &out, const Sweep &sweep, std::span<const SweepRun> runs,
                      std::span<const MotionRun> results, std::string_view program,
                      std::string_view sweep_file) {
    out << runs_header << '\n';
    for (std::size_t i = 0; i < runs.size(); ++i) {
        const auto &run = runs[i];
        const auto &result = results[i];
        const auto &mode = sweep.modes[run.mode].name;
        const auto &floor = sweep.floors[run.floor].name;
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::duration<double>(result.seconds))
                                 .count();
        write_csv_field(out, mode);
        out << ',';
        write_csv_field(out, floor);
        out << ',' << run.seed << ',' << result.completed << ',' << result.contacts << ','
            << result.contact_ticks << ',' << std::setprecision(17) << result.acceleration_change
            << std::setprecision(6) << ',' << result.waiting_ticks << ',' << result.stuck_movers << ','
            << result.stuck_at_end << ',' << result.passing_plans << ',' << result.passing_cancelled << ','
            << result.passing_contacts << ',' << result.contact_episodes << ',' << result.safety_stops << ','
            << result.safety_stop_ticks << ',' << result.ticks << ',' << elapsed << ','
            << ticks_per_second(result) << ',';
        write_csv_field(out, std::string(program) + ' ' + std::string(sweep_file) + " --mode " + mode +
                                 " --floor " + floor + " --seed " + std::to_string(run.seed));
        out << '\n';
    }
}

std::vector<ModeSummary> summarize_sweep(const Sweep &sweep, std::span<const SweepRun> runs,
                                         std::span<const MotionRun> results, bool per_floor) {
    std::vector<ModeSummary> summaries;
    for (std::size_t m = 0; m < sweep.modes.size(); ++m) {
        // Without `per_floor`, one summary takes the runs of every floor.
        const std::size_t floors = per_floor ? sweep.floors.size() : 1;
        for (std::size_t f = 0; f < floors; ++f) {
            ModeSummary summary{.mode = sweep.modes[m].name,
                                .blueprint = per_floor ? sweep.floors[f].name : std::string{}};
            // The counters in ticks become seconds at this mode's step.
            const double rate = sweep.modes[m].settings.steps_per_second;
            double completed = 0;
            for (std::size_t i = 0; i < runs.size(); ++i) {
                if (runs[i].mode != m || (per_floor && runs[i].floor != f))
                    continue;
                const auto &result = results[i];
                summary.completed_min =
                    summary.runs == 0 ? result.completed : std::min(summary.completed_min, result.completed);
                summary.completed_max = std::max(summary.completed_max, result.completed);
                ++summary.runs;
                completed += double(result.completed);
                summary.contacts += result.contacts;
                summary.contact_episodes += result.contact_episodes;
                summary.safety_stops += result.safety_stops;
                summary.runs_with_contacts += result.contacts > 0 ? 1 : 0;
                summary.stuck_at_end += result.stuck_at_end;
                summary.safety_stop_seconds += double(result.safety_stop_ticks) / rate;
                summary.contact_seconds += double(result.contact_ticks) / rate;
                summary.waiting_seconds += double(result.waiting_ticks) / rate;
                summary.ticks += result.ticks;
                summary.run_seconds += result.seconds;
            }
            if (summary.runs == 0)
                continue;
            summary.completed_mean = completed / double(summary.runs);
            summaries.push_back(std::move(summary));
        }
    }
    return summaries;
}

void write_sweep_summary_csv(std::ostream &out, std::span<const ModeSummary> summaries, bool per_floor) {
    out << (per_floor ? "mode,blueprint," : "mode,")
        << "runs,completed_mean,completed_min,completed_max,contacts,contact_episodes,runs_with_contacts,"
           "safety_stops,stuck_at_end,safety_stop_seconds,contact_seconds,waiting_seconds,ticks,run_"
           "seconds\n";
    for (const auto &s : summaries) {
        write_csv_field(out, s.mode);
        if (per_floor) {
            out << ',';
            write_csv_field(out, s.blueprint);
        }
        out << ',' << s.runs << ',' << std::fixed << std::setprecision(2) << s.completed_mean
            << std::defaultfloat << ',' << s.completed_min << ',' << s.completed_max << ',' << s.contacts
            << ',' << s.contact_episodes << ',' << s.runs_with_contacts << ',' << s.safety_stops << ','
            << s.stuck_at_end << ',' << std::fixed << std::setprecision(3) << s.safety_stop_seconds << ','
            << s.contact_seconds << ',' << s.waiting_seconds << std::defaultfloat << ',' << s.ticks << ','
            << std::fixed << std::setprecision(1) << s.run_seconds << std::defaultfloat << '\n';
    }
}

void write_sweep_summary_table(std::ostream &out, std::span<const ModeSummary> summaries) {
    std::size_t width = 4;
    for (const auto &s : summaries)
        width = std::max(width, s.mode.size());
    out << std::left << std::setw(int(width)) << "mode" << std::right << std::setw(6) << "runs"
        << std::setw(26) << "products mean (min-max)" << std::setw(10) << "contacts" << std::setw(10)
        << "episodes" << std::setw(12) << "touch runs" << std::setw(8) << "stops" << std::setw(9) << "stop s"
        << std::setw(8) << "stuck" << '\n';
    for (const auto &s : summaries) {
        std::ostringstream products;
        products << std::fixed << std::setprecision(1) << s.completed_mean << " (" << s.completed_min << '-'
                 << s.completed_max << ')';
        out << std::left << std::setw(int(width)) << s.mode << std::right << std::setw(6) << s.runs
            << std::setw(26) << products.str() << std::setw(10) << s.contacts << std::setw(10)
            << s.contact_episodes << std::setw(12) << s.runs_with_contacts << std::setw(8) << s.safety_stops
            << std::fixed << std::setprecision(1) << std::setw(9) << s.safety_stop_seconds
            << std::defaultfloat << std::setw(8) << s.stuck_at_end << '\n';
    }
}

std::vector<std::string> compare_sweep_runs(std::string_view earlier, std::string_view current, bool whole) {
    return compare_runs(csv_runs(earlier, runs_header, "earlier runs.csv"),
                        csv_runs(current, runs_header, "current runs.csv"), runs_header, compared_columns,
                        whole, "earlier sweep");
}

std::string sweep_recording(std::string_view runs_csv, const Sweep &sweep, std::span<const SweepRun> runs,
                            const std::filesystem::path &events) {
    const auto rows = csv_runs(runs_csv, runs_header, "runs.csv");
    if (rows.size() != runs.size())
        throw std::runtime_error("runs.csv has " + std::to_string(rows.size()) + " runs, the sweep " +
                                 std::to_string(runs.size()));
    std::ostringstream out;
    out << recording_header << '\n';
    for (std::size_t i = 0; i < runs.size(); ++i) {
        for (std::size_t c = 0; c < compared_columns; ++c) {
            write_csv_field(out, rows[i].second[c]);
            out << ',';
        }
        // FNV-1a over the log's bytes, and its lines but the header. Carriage returns are left
        // out, so a log written on Windows gives the same two values.
        std::uint64_t hash = 0xcbf29ce484222325, lines = 0;
        for (const char c : read_file(events / sweep_event_file(sweep, runs[i]))) {
            if (c == '\r')
                continue;
            hash = (hash ^ std::uint8_t(c)) * 0x100000001b3;
            lines += c == '\n';
        }
        out << (lines > 0 ? lines - 1 : 0) << ',' << std::hex << std::setw(16) << std::setfill('0') << hash
            << std::dec << std::setfill(' ') << '\n';
    }
    return out.str();
}

std::vector<std::string> compare_sweep_recording(std::string_view recorded, std::string_view current,
                                                 bool whole) {
    return compare_runs(csv_runs(recorded, recording_header, "recording"),
                        csv_runs(current, recording_header, "current recording"), recording_header,
                        csv_fields(recording_header).size(), whole, "recording");
}

std::vector<std::string> compare_sweep_events(const Sweep &sweep, std::span<const SweepRun> runs,
                                              const std::filesystem::path &earlier,
                                              const std::filesystem::path &current) {
    std::vector<std::string> differences;
    for (const auto &run : runs) {
        const auto file = sweep_event_file(sweep, run);
        const auto before = earlier / file, now = current / file;
        if (!std::filesystem::exists(before)) {
            differences.push_back(file.generic_string() + ": no event log in the earlier sweep");
            continue;
        }
        if (!std::filesystem::exists(now)) {
            differences.push_back(file.generic_string() + ": no event log in this sweep");
            continue;
        }
        if (read_file(before) != read_file(now))
            differences.push_back(file.generic_string() + ": the event logs differ");
    }
    return differences;
}
} // namespace i4sim::test
