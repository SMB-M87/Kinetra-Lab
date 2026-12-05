// Tests of Dotio's adapter for kinetra_bench: its difficulties and variants, the faults it
// names, runs on Kinetra's runner that do not depend on the threads, the event log of a run, the
// columns of runs.csv and the statistics per variant and difficulty.
#include "dotio/testing/bench_adapter.h"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <kinetra/experiment/runner.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace dotio;
using namespace dotio::testing;

namespace {
/// An adapter on the difficulties `scenarios` with the named `variants` (name, JSON object).
BenchAdapter adapter(const std::vector<std::string> &scenarios,
                     const std::vector<std::pair<std::string, std::string>> &variants, double seconds = 2) {
    // The adapter reads the variants and scenarios; the seeds are kinetra_bench's.
    kinetra::Experiment experiment{.variants = {}, .scenarios = scenarios, .seeds = {1}};
    std::vector<std::string> settings;
    for (const auto &[name, json] : variants) {
        experiment.variants.push_back(name);
        settings.push_back(json);
    }
    return BenchAdapter(experiment, settings, seconds);
}

/// The experiment of an adapter built by adapter(), for experiment_runs().
kinetra::Experiment matrix(const BenchAdapter &bench, std::vector<std::uint32_t> seeds = {1, 2}) {
    kinetra::Experiment experiment{.variants = {}, .scenarios = bench.scenarios(), .seeds = std::move(seeds)};
    for (const auto &variant : bench.variants())
        experiment.variants.push_back(variant.name);
    return experiment;
}

/// The message of the std::runtime_error that building an adapter throws, or "" when it does not.
std::string fault(const std::vector<std::string> &scenarios,
                  const std::vector<std::pair<std::string, std::string>> &variants, double seconds = 2) {
    try {
        adapter(scenarios, variants, seconds);
    } catch (const std::runtime_error &e) {
        return e.what();
    }
    return "";
}

/// The comma-separated fields of `line`.
std::vector<std::string> fields(const std::string &line) {
    std::vector<std::string> result;
    std::istringstream in(line);
    for (std::string field; std::getline(in, field, ',');)
        result.push_back(field);
    return result;
}

/// The result columns of `result` as runs.csv writes them.
std::string values(const BenchAdapter &bench, const BehaviorRun &result) {
    std::ostringstream out;
    bench.write_values(out, result);
    return out.str();
}

std::string read(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}
} // namespace

TEST_CASE("an adapter reads its difficulties and variants as written") {
    const auto bench = adapter(
        {"hard", "easy"},
        {{"zz-first", R"({"wander": "path"})"}, {"plain", "{}"}, {"steer", R"({"wander": "steering"})"}});
    REQUIRE(bench.scenarios() == std::vector<std::string>{"hard", "easy"});
    REQUIRE(bench.difficulties() == std::vector<Difficulty>{Difficulty::hard, Difficulty::easy});
    REQUIRE(bench.variants().size() == 3);
    CHECK(bench.variants()[0].name == "zz-first");
    CHECK(bench.variants()[0].wander == WanderMode::path);
    CHECK(bench.variants()[1].wander == WanderMode::steering);
    CHECK(bench.variants()[2].wander == WanderMode::steering);
    CHECK(bench.event_file({.variant = 0, .scenario = 1, .seed = 7}) ==
          std::filesystem::path("zz-first") / "easy-7.csv");
    // The path switches of #247 are off unless a variant sets them, as in Demo.
    for (const auto &variant : bench.variants())
        CHECK(variant.paths == PathSettings{});
    const auto paths = adapter(
        {"easy"}, {{"fillet", R"({"paths": {"pathSmoothing": "fillet", "pathFollowing": "pursuit"}})"},
                   {"none", R"({"paths": {"pathSmoothing": "none", "pathFollowing": "visible"}})"}});
    CHECK(paths.variants()[0].paths.smoothing == kinetra::PathSmoothing::fillet);
    CHECK(paths.variants()[0].paths.pursuit);
    CHECK(paths.variants()[1].paths == PathSettings{});
    // The state forces, for kinetra_bench tune (#248): those the object leaves out keep their
    // defaults, and a variant without the object has EnemyTuning's.
    const auto forces = adapter({"easy"}, {{"tuned", R"({"forces": {"pursue": 1.25, "wander": 0}})"}});
    EnemyTuning expected;
    expected.pursue_force = 1.25f;
    expected.wander_force = 0;
    CHECK(forces.variants()[0].forces == expected);
    CHECK(bench.variants()[0].forces == EnemyTuning{});
}

TEST_CASE("an adapter plays the experiment's seconds at 60 updates per second, rounded up") {
    CHECK(adapter({"easy"}, {{"a", "{}"}}, 180).ticks() == 10800);
    CHECK(adapter({"easy"}, {{"a", "{}"}}, 10).ticks() == 600);
    CHECK(adapter({"easy"}, {{"a", "{}"}}, 1667).ticks() == 100020);
    CHECK(adapter({"easy"}, {{"a", "{}"}}, 0.01).ticks() == 1);
    CHECK(adapter({"easy"}, {{"a", "{}"}}, 0.1).ticks() == 6);
}

TEST_CASE("an adapter names what is wrong with its experiment") {
    CHECK(fault({"nightmare"}, {{"a", "{}"}}) ==
          "Unknown difficulty nightmare; Dotio knows easy, medium and hard");
    CHECK(fault({"Easy"}, {{"a", "{}"}}) == "Unknown difficulty Easy; Dotio knows easy, medium and hard");
    CHECK(fault({"easy"}, {{"a", "[]"}}) == "variants.a must be a JSON object");
    CHECK(fault({"easy"}, {{"a", R"({"speed": 2})"}}) == "Unknown property in variants.a: speed");
    CHECK(fault({"easy"}, {{"a", R"({"wander": "fly"})"}}) ==
          R"(variants.a.wander must be "steering" or "path")");
    CHECK(fault({"easy"}, {{"a", R"({"wander": 1})"}}) ==
          R"(variants.a.wander must be "steering" or "path")");
    // The path switches (#247): a method by its name, a following policy by its name.
    CHECK(fault({"easy"}, {{"a", R"({"paths": []})"}}) == "variants.a.paths must be a JSON object");
    CHECK(fault({"easy"}, {{"a", R"({"paths": {"method": "fillet"}})"}}) ==
          "Unknown property in variants.a.paths: method");
    CHECK(fault({"easy"}, {{"a", R"({"paths": {"pathSmoothing": "bezier"}})"}})
              .starts_with("variants.a.paths.pathSmoothing must be one of"));
    CHECK(fault({"easy"}, {{"a", R"({"paths": {"pathFollowing": true}})"}}) ==
          R"(variants.a.paths.pathFollowing must be "visible" or "pursuit")");
    // The state forces (#248): by their state's name, each from 0 to max_state_force.
    CHECK(fault({"easy"}, {{"a", R"({"forces": 1})"}}) == "variants.a.forces must be a JSON object");
    CHECK(fault({"easy"}, {{"a", R"({"forces": {"flee": 1}})"}}) ==
          "Unknown property in variants.a.forces: flee");
    CHECK(fault({"easy"}, {{"a", R"({"forces": {"pursue": "fast"}})"}}) ==
          "variants.a.forces.pursue must be a number from 0 to 3");
    CHECK(fault({"easy"}, {{"a", R"({"forces": {"attack": -0.5}})"}}) ==
          "variants.a.forces.attack must be a number from 0 to 3");
    CHECK(fault({"easy"}, {{"a", R"({"forces": {"kamikaze": 3.5}})"}}) ==
          "variants.a.forces.kamikaze must be a number from 0 to 3");
    CHECK(fault({"easy"}, {{"a", R"({"forces": {"recover": 3}})"}}) == "");
    CHECK(fault({"easy"}, {{"a", "{}"}}, 2000000) == "seconds must give 1 to 100000000 ticks");
    CHECK(fault({"easy"}, {{"a", "{}"}}, 0) == "seconds must give 1 to 100000000 ticks");
    CHECK(fault({"easy"}, {{"a", "{}"}}, 180) == "");
}

TEST_CASE("runs on Kinetra's runner do not depend on the threads and equal a game played alone") {
    const auto bench = adapter({"easy", "hard"}, {{"steering", "{}"}, {"path", R"({"wander": "path"})"}}, 3);
    const auto runs = kinetra::experiment_runs(matrix(bench));
    const auto play = [&](const kinetra::ExperimentRun &run) { return bench.run(run, std::nullopt); };
    const auto alone = kinetra::run_experiment(runs, 1, play);
    const auto together = kinetra::run_experiment(runs, 4, play);
    REQUIRE(alone.size() == runs.size());
    REQUIRE(together.size() == runs.size());
    for (std::size_t i = 0; i < runs.size(); ++i) {
        CAPTURE(i);
        CHECK(values(bench, alone[i]) == values(bench, together[i]));
        const auto &run = runs[i];
        const auto &variant = bench.variants()[run.variant];
        const auto direct = play_behavior(run.seed, bench.difficulties()[run.scenario], bench.ticks(),
                                          variant.wander, variant.paths, nullptr, variant.forces);
        CHECK(values(bench, direct) == values(bench, alone[i]));
        CHECK(alone[i].ticks == 180);
    }
    // The variant takes effect: path wander plays another game than steering on some run.
    bool differs = false;
    for (std::size_t i = 0; i < runs.size(); ++i)
        for (std::size_t j = 0; j < runs.size(); ++j)
            differs =
                differs || (runs[i].variant != runs[j].variant && runs[i].scenario == runs[j].scenario &&
                            runs[i].seed == runs[j].seed && alone[i].fingerprint != alone[j].fingerprint);
    CHECK(differs);
}

TEST_CASE("a run's event log lists the events it counted and does not change the run") {
    const auto bench = adapter({"hard"}, {{"steering", "{}"}}, 20);
    const auto directory = std::filesystem::temp_directory_path() / "kinetra_dotio_bench_adapter_events";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    const kinetra::ExperimentRun run{.variant = 0, .scenario = 0, .seed = 3};
    const auto log = directory / "hard-3.csv";
    const auto logged = bench.run(run, log);
    const auto quiet = bench.run(run, std::nullopt);
    CHECK(values(bench, logged) == values(bench, quiet));

    std::istringstream text(read(log));
    std::string line;
    REQUIRE(std::getline(text, line));
    CHECK(line == "tick,slot,event,detail");
    std::uint64_t spawns = 0, states = 0, deaths = 0, stuck = 0, contacts = 0, retired = 0, previous = 0;
    while (std::getline(text, line)) {
        const auto field = fields(line + ",");
        REQUIRE(field.size() == 4);
        const auto tick = std::stoull(field[0]);
        CHECK(tick >= previous);
        CHECK(tick < logged.ticks);
        previous = tick;
        spawns += field[2] == "spawn";
        states += field[2] == "state";
        deaths += field[2] == "death";
        stuck += field[2] == "stuck";
        contacts += field[2] == "contact";
        retired += field[2] == "retired";
        CHECK(field[1].empty() == (field[2] == "death"));
    }
    CHECK(spawns == logged.spawns);
    CHECK(deaths == logged.deaths);
    CHECK(stuck == logged.stuck);
    CHECK(contacts == logged.contacts);
    CHECK(retired == logged.retired);
    CHECK(spawns > 0);
    CHECK(states >= logged.pursuits + logged.recoveries + logged.kamikazes + logged.sightings);
    std::filesystem::remove_all(directory);
}

TEST_CASE("runs.csv holds a value for every result column, the fingerprint in sixteen digits") {
    const auto bench = adapter({"medium"}, {{"steering", "{}"}}, 5);
    const auto result = bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt);
    const auto row = fields(values(bench, result));
    const auto header = fields(std::string(BenchAdapter::columns));
    REQUIRE(header.size() == 40);
    REQUIRE(row.size() == header.size() - 3);
    CHECK(row.front() == std::to_string(result.ticks));
    CHECK(row[31].size() == 16);
    CHECK(row[31].find_first_not_of("0123456789abcdef") == std::string::npos);
    // The two distances with 17 digits: their text reads back as the same double.
    CHECK(std::stod(row[13]) == result.damage);
    CHECK(std::stod(row[29]) == result.attack_distance);
    // The path columns of #247 after the fingerprint, the fractions with 17 digits.
    CHECK(std::stod(row[32]) == result.turning_per_cell);
    CHECK(std::stod(row[33]) == result.peak_curvature);
    CHECK(std::stod(row[34]) == result.path_length_ratio);
    CHECK(row[35] == std::to_string(result.measured_legs));
    CHECK(row[36] == "0");
}

TEST_CASE("a run measures how its enemies' paths look (#247)") {
    const auto bench = adapter({"hard"}, {{"steering", "{}"}}, 60);
    const auto result = bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt);
    CHECK(result.turning_per_cell > 0);
    CHECK(result.peak_curvature > 0);
    CHECK(result.smoothing_fallbacks == 0);
    // A measured pursuit is one that found the player or gave up, and ends no shorter than its
    // straight line.
    CHECK(result.measured_legs <= result.pursuit_found + result.pursuit_gave_up);
    if (result.measured_legs > 0)
        CHECK(result.path_length_ratio >= 1);
}

TEST_CASE("a variant's state forces take effect, and the defaults written out play as none (#248)") {
    const auto bench =
        adapter({"hard"},
                {{"plain", "{}"},
                 {"defaults", R"({"forces": {"pursue": 0.85, "attack": 0.85, "kamikaze": 1.3}})"},
                 {"eager", R"({"forces": {"pursue": 1.6}})"}},
                20);
    const auto play = [&](std::size_t variant) {
        return bench.run({.variant = variant, .scenario = 0, .seed = 1}, std::nullopt).fingerprint;
    };
    CHECK(play(1) == play(0));
    CHECK(play(2) != play(0));
}

TEST_CASE("path smoothing off plays as before, and on smooths the routes it counts (#247)") {
    const auto bench =
        adapter({"hard"},
                {{"plain", "{}"},
                 {"none", R"({"paths": {"pathSmoothing": "none"}})"},
                 {"smoothed", R"({"paths": {"pathSmoothing": "fillet", "pathFollowing": "pursuit"}})"}},
                60);
    const auto plain = bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt);
    const auto none = bench.run({.variant = 1, .scenario = 0, .seed = 1}, std::nullopt);
    const auto smoothed = bench.run({.variant = 2, .scenario = 0, .seed = 1}, std::nullopt);
    CHECK(none.fingerprint == plain.fingerprint);
    CHECK(none.smoothing_fallbacks == 0);
    CHECK(smoothed.fingerprint != plain.fingerprint);
    CHECK(smoothed.turning_per_cell < plain.turning_per_cell);
    CHECK(smoothed.overlap_ticks == 0);
}

TEST_CASE("the comparison's metrics are read from a line of runs.csv") {
    const auto bench = adapter({"hard"}, {{"steering", "{}"}});
    // Three minutes: 7 wall-overlap ticks, 2 stuck episodes, 40 routeless ticks, 10 pursuits
    // found and 6 given up in 960 ticks, and the path columns; then elapsed_ms,
    // ticks_per_second and replay.
    const BehaviorRun result{.ticks = 10800,
                             .pursuit_found = 10,
                             .pursuit_gave_up = 6,
                             .pursuit_ticks = 960,
                             .routeless_ticks = 40,
                             .stuck = 2,
                             .overlap_ticks = 7,
                             .turning_per_cell = 0.75,
                             .peak_curvature = 2.5,
                             .path_length_ratio = 1.125,
                             .measured_legs = 16,
                             .smoothing_fallbacks = 3};
    auto line = fields("steering,hard,1," + values(bench, result) + ",900,12000,kinetra_bench run x.json");
    const BenchMetrics metrics;
    const auto read = metrics.values(line);
    REQUIRE(read.size() == BenchMetrics::metrics.size());
    const std::vector<double> expected{7, 2, 40, 10.0 / 16, 16.0 / 16, 0.75, 2.5, 1.125, 3, 12000};
    for (std::size_t m = 0; m < expected.size(); ++m) {
        CAPTURE(BenchMetrics::metrics[m].name);
        CHECK(read[m] == doctest::Approx(expected[m]));
    }
    // Dotio has no tiers: only an experiment's gates decide.
    CHECK(BenchMetrics::objective.empty());
    CHECK_FALSE(BenchMetrics::metrics[3].lower_is_better);
    CHECK(BenchMetrics::metrics[5].pooling == BenchMetrics::Pooling::log_ratio);
    // Without an ended pursuit, success and duration are zero.
    const BehaviorRun none{.ticks = 10800};
    const auto quiet = metrics.values(fields("steering,hard,1," + values(bench, none) + ",900,12000,x"));
    CHECK(quiet[3] == 0);
    CHECK(quiet[4] == 0);
    line.pop_back();
    CHECK_THROWS_AS(metrics.values(line), std::runtime_error);
}

TEST_CASE("the statistics sum the seeds of each variant and difficulty, and combine their fingerprints") {
    const auto bench = adapter({"easy", "medium"}, {{"steering", "{}"}}, 2);
    const auto runs = kinetra::experiment_runs(matrix(bench, {4, 5}));
    const auto results = kinetra::run_experiment(
        runs, 2, [&](const kinetra::ExperimentRun &run) { return bench.run(run, {}); });
    const auto totals = total_runs(bench, runs, results);
    REQUIRE(totals.size() == 1);
    REQUIRE(totals[0].size() == 2);
    for (std::size_t s = 0; s < 2; ++s) {
        CAPTURE(s);
        // Runs are in matrix order: scenario, then seed.
        const auto &first = results[2 * s], &second = results[2 * s + 1];
        const auto &total = totals[0][s];
        CHECK(total.runs == 2);
        CHECK(total.sum.ticks == first.ticks + second.ticks);
        CHECK(total.sum.spawns == first.spawns + second.spawns);
        CHECK(total.sum.damage == first.damage + second.damage);
        CHECK(total.sum.fingerprint ==
              (1469598103934665603ull * 31 + first.fingerprint) * 31 + second.fingerprint);
    }

    const auto directory = std::filesystem::temp_directory_path() / "kinetra_dotio_bench_adapter_report";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    std::ostringstream out;
    bench.report(out, directory, runs, results);
    CHECK(out.str().find("Variant steering, 2 seeds per difficulty") != std::string::npos);
    CHECK(out.str().find("| Statistic | easy | medium |") != std::string::npos);
    CHECK(out.str().find("| Pursuits that find the player (%) |") != std::string::npos);
    std::istringstream csv(read(directory / "statistics.csv"));
    std::string header, line;
    REQUIRE(std::getline(csv, header));
    CHECK(header.starts_with("variant,scenario,runs,simulated_enemies,resident_enemies,spawns_per_min,"));
    CHECK(header.ends_with(",tick_us,slowest_tick_ms,fingerprint"));
    std::size_t lines = 0;
    while (std::getline(csv, line)) {
        CHECK(fields(line).size() == fields(header).size());
        ++lines;
    }
    CHECK(lines == 2);
    std::filesystem::remove_all(directory);
}

TEST_CASE("every bundled Dotio experiment builds an adapter") {
    std::size_t files = 0;
    for (const auto &entry : std::filesystem::directory_iterator(KINETRA_DOTIO_EXPERIMENT_DIR)) {
        if (entry.path().extension() != ".json")
            continue;
        CAPTURE(entry.path().string());
        std::ifstream in(entry.path());
        const auto json = nlohmann::json::parse(in);
        CHECK(json.at("lab") == "dotio");
        kinetra::Experiment experiment{
            .variants = {}, .scenarios = json.at("scenarios").get<std::vector<std::string>>(), .seeds = {1}};
        std::vector<std::string> settings;
        for (const auto &[name, variant] : json.at("variants").items()) {
            experiment.variants.push_back(name);
            settings.push_back(variant.dump());
        }
        CHECK_NOTHROW(BenchAdapter(experiment, settings, json.at("seconds").get<double>()));
        // A gate names one of Dotio's metrics.
        for (const auto &gate : json.value("gates", nlohmann::json::array()))
            CHECK(std::any_of(BenchMetrics::metrics.begin(), BenchMetrics::metrics.end(),
                              [&](const BenchMetrics::Metric &metric) {
                                  return metric.name == gate.at("metric").get<std::string>();
                              }));
        ++files;
    }
    CHECK(files == 6);
}
