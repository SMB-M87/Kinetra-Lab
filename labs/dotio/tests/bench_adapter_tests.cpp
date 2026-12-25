#include "dotio/testing/bench_adapter.h"
#include "dotio/testing/worlds.h"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <kinetra/experiment/runner.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

using namespace dotio;
using namespace dotio::testing;

namespace {
BenchAdapter adapter(const std::vector<std::string> &scenarios,
                     const std::vector<std::pair<std::string, std::string>> &variants, double seconds = 2) {
    kinetra::Experiment experiment{.variants = {}, .scenarios = scenarios, .seeds = {1}};
    std::vector<std::string> settings;
    for (const auto &[name, json] : variants) {
        experiment.variants.push_back(name);
        settings.push_back(json);
    }
    return BenchAdapter(experiment, settings, seconds);
}

kinetra::Experiment matrix(const BenchAdapter &bench, std::vector<std::uint32_t> seeds = {1, 2}) {
    kinetra::Experiment experiment{.variants = {}, .scenarios = bench.scenarios(), .seeds = std::move(seeds)};
    for (const auto &variant : bench.variants())
        experiment.variants.push_back(variant.name);
    return experiment;
}

std::string fault(const std::vector<std::string> &scenarios,
                  const std::vector<std::pair<std::string, std::string>> &variants, double seconds = 2) {
    try {
        adapter(scenarios, variants, seconds);
    } catch (const std::runtime_error &e) {
        return e.what();
    }
    return "";
}

std::vector<std::string> fields(const std::string &line) {
    std::vector<std::string> result;
    std::istringstream in(line);
    for (std::string field; std::getline(in, field, ',');)
        result.push_back(field);
    return result;
}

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
}

TEST_CASE("an adapter reads its difficulties and variants as written") {
    const auto bench = adapter(
        {"hard", "easy"},
        {{"zz-first", R"({"wander": "path"})"}, {"plain", "{}"}, {"steer", R"({"wander": "steering"})"}});
    REQUIRE(bench.scenarios() == std::vector<std::string>{"hard", "easy"});
    REQUIRE(bench.settings() ==
            std::vector<BenchScenario>{{.difficulty = Difficulty::hard, .player = PlayerStrategy::walker},
                                       {.difficulty = Difficulty::easy, .player = PlayerStrategy::walker}});
    REQUIRE(bench.variants().size() == 3);
    CHECK(bench.variants()[0].name == "zz-first");
    CHECK(bench.variants()[0].wander == WanderMode::path);
    CHECK(bench.variants()[1].wander == WanderMode::steering);
    CHECK(bench.variants()[2].wander == WanderMode::steering);
    CHECK(bench.event_file({.variant = 0, .scenario = 1, .seed = 7}) ==
          std::filesystem::path("zz-first") / "easy-7.csv");
    for (const auto &variant : bench.variants())
        CHECK(variant.paths == PathSettings{});
    const auto paths = adapter(
        {"easy"}, {{"fillet", R"({"paths": {"pathSmoothing": "fillet", "pathFollowing": "pursuit"}})"},
                   {"none", R"({"paths": {"pathSmoothing": "none", "pathFollowing": "visible"}})"}});
    CHECK(paths.variants()[0].paths.smoothing == kinetra::PathSmoothing::fillet);
    CHECK(paths.variants()[0].paths.pursuit);
    CHECK(paths.variants()[1].paths == cell_by_cell_paths);
    const auto forces = adapter({"easy"}, {{"tuned", R"({"forces": {"pursue": 1.25, "wander": 0}})"}});
    EnemyTuning expected;
    expected.pursue_force = 1.25f;
    expected.wander_force = 0;
    CHECK(forces.variants()[0].forces == expected);
    CHECK(bench.variants()[0].forces == EnemyTuning{});
    const auto game =
        adapter({"hard:mixed", "medium:evader", "easy:kiter", "capture-1", "capture-2", "capture-3"},
                {{"today", R"({"strength": 0})"},
                 {"plain", "{}"},
                 {"level-2", R"({"strength": 2})"},
                 {"methods", R"({"budget": 500, "search": "alpha-beta", "strength": 3})"},
                 {"tree", R"({"strength": 4, "search": "monte-carlo"})"}});
    CHECK(game.settings() ==
          std::vector<BenchScenario>{{.difficulty = Difficulty::hard, .player = PlayerStrategy::mixed},
                                     {.difficulty = Difficulty::medium, .player = PlayerStrategy::evader},
                                     {.difficulty = Difficulty::easy, .player = PlayerStrategy::kiter},
                                     {.capture_pursuers = 1},
                                     {.capture_pursuers = 2},
                                     {.capture_pursuers = 3}});
    CHECK(game.variants()[0].strength == 0);
    CHECK(game.variants()[1].strength == 0);
    CHECK(game.variants()[2].strength == 2);
    CHECK_FALSE(game.variants()[2].level);
    auto methods = strength_levels[3];
    methods.budget = 500;
    methods.monte_carlo_from = 0;
    CHECK(game.variants()[3].strength == 3);
    CHECK(game.variants()[3].level == methods);
    auto tree = strength_levels[4];
    tree.monte_carlo_from = 1;
    CHECK(game.variants()[4].level == tree);
}

TEST_CASE("a variant sets the search's weights, and the ones it leaves out keep today's values (#248)") {
    const auto bench = adapter(
        {"hard"},
        {{"all", R"({"strength": 2, "weights": {"territory": 4, "exits": 16, "distance": 1}})"},
         {"one", R"({"strength": 4, "weights": {"exits": 1000}})"},
         {"none", R"({"strength": 3, "weights": {}})"},
         {"budget", R"({"strength": 3, "budget": 500, "weights": {"distance": 0, "territory": 1}})"}});
    const auto expected = [](int strength, const kinetra::PursuitWeights &weights) {
        auto level = strength_levels.at(std::size_t(strength));
        level.set_weights(weights);
        return level;
    };
    CHECK(bench.variants()[0].level == expected(2, {.territory = 4, .exits = 16, .distance = 1}));
    CHECK(bench.variants()[1].level == expected(4, {.territory = 0, .exits = 1000, .distance = 8}));
    CHECK(bench.variants()[2].level == strength_levels[3]);
    auto budget = expected(3, {.territory = 1, .exits = 0, .distance = 0});
    budget.budget = 500;
    CHECK(bench.variants()[3].level == budget);

    const auto refused = [](const std::string &weights, int strength = 2) {
        return fault({"hard"}, {{"a", "{\"strength\": " + std::to_string(strength) +
                                          ", \"weights\": " + weights + "}"}});
    };
    CHECK(refused("[]") == "variants.a.weights must be a JSON object");
    CHECK(refused(R"({"speed": 1})") == "Unknown property in variants.a.weights: speed");
    for (const char *value : {"-1", "1001", "0.5", "\"4\"", "null", "18446744073709551615"}) {
        CAPTURE(value);
        CHECK(refused(std::string("{\"territory\": ") + value + "}") ==
              "variants.a.weights.territory must be a whole number from 0 to 1000");
    }
    CHECK(refused(R"({"distance": 0})") == "variants.a.weights must hold a weight above 0");
    CHECK(refused("{}", 0) == "variants.a: search, budget and weights need a strength of 1 or more");
}

TEST_CASE("a variant sets a difficulty's movement and pursuit cycles, and leaves the others alone (#248)") {
    const auto bench = adapter(
        {"easy"}, {{"plain", "{}"},
                   {"easy", R"({"presets": {"easy": {"movement": 0.9, "pursuitCycles": 8}}})"},
                   {"two", R"({"presets": {"medium": {"pursuitCycles": 9}, "hard": {"movement": 4}}})"}});
    CHECK(bench.variants()[0].presets == difficulty_presets);
    auto easy = difficulty_presets;
    easy[0].movement_multiplier = 0.9f;
    easy[0].pursuit_cycles = 8;
    CHECK(bench.variants()[1].presets == easy);
    auto two = difficulty_presets;
    two[1].pursuit_cycles = 9;
    two[2].movement_multiplier = 4;
    CHECK(bench.variants()[2].presets == two);

    const auto refused = [](const std::string &presets) {
        return fault({"easy"}, {{"a", "{\"presets\": " + presets + "}"}});
    };
    CHECK(refused("1") == "variants.a.presets must be a JSON object");
    CHECK(refused(R"({"nightmare": {}})") == "Unknown property in variants.a.presets: nightmare");
    CHECK(refused(R"({"easy": 1})") == "variants.a.presets.easy must be a JSON object");
    CHECK(refused(R"({"easy": {"prediction": 1}})") ==
          "Unknown property in variants.a.presets.easy: prediction");
    for (const char *value : {"0", "-1", "4.5", "\"fast\""}) {
        CAPTURE(value);
        CHECK(refused(std::string("{\"easy\": {\"movement\": ") + value + "}}") ==
              "variants.a.presets.easy.movement must be a number above 0 and at most 4");
    }
    for (const char *value : {"0", "1001", "2.5", "\"6\""}) {
        CAPTURE(value);
        CHECK(refused(std::string("{\"medium\": {\"pursuitCycles\": ") + value + "}}") ==
              "variants.a.presets.medium.pursuitCycles must be a whole number from 1 to 1000");
    }
}

TEST_CASE("a preset written out plays as none, and a changed one only changes its own difficulty (#248)" *
          doctest::test_suite("long")) {
    const auto bench =
        adapter({"easy", "medium"},
                {{"plain", "{}"},
                 {"written", R"({"presets": {"easy": {"movement": 0.85, "pursuitCycles": 6}}})"},
                 {"cycles", R"({"presets": {"easy": {"pursuitCycles": 1}}})"},
                 {"movement", R"({"presets": {"easy": {"movement": 1.2}}})"}},
                60);
    const auto play = [&](std::size_t variant, std::size_t scenario) {
        return bench.run({.variant = variant, .scenario = scenario, .seed = 2}, std::nullopt).fingerprint;
    };
    CHECK(play(1, 0) == play(0, 0));
    for (const std::size_t changed : {std::size_t{2}, std::size_t{3}}) {
        CAPTURE(changed);
        CHECK(play(changed, 0) != play(0, 0));
        CHECK(play(changed, 1) == play(0, 1));
    }
}

TEST_CASE("today's weights written out play as none, and other weights play another game (#248)" *
          doctest::test_suite("long")) {
    for (const std::string level : {"2", "4"}) {
        CAPTURE(level);
        const auto variant = [&](const std::string &weights) {
            return "{\"strength\": " + level + weights + "}";
        };
        const auto bench =
            adapter({"hard", "hard:mixed", "capture-2", "capture-3"},
                    {{"plain", variant("")},
                     {"written", variant(R"(, "weights": {"territory": 0, "exits": 0, "distance": 8})")},
                     {"scaled", variant(R"(, "weights": {"distance": 32})")},
                     {"territory", variant(R"(, "weights": {"territory": 8})")}},
                    20);
        bool capture_differs = false;
        for (std::size_t scenario = 0; scenario < bench.scenarios().size(); ++scenario) {
            const auto &name = bench.scenarios()[scenario];
            CAPTURE(name);
            const auto play = [&](std::size_t variant_index) {
                return values(bench, bench.run({.variant = variant_index, .scenario = scenario, .seed = 3},
                                               std::nullopt));
            };
            const auto plain = play(0);
            CHECK(play(1) == plain);
            CHECK(play(2) == plain);
            const bool differs = play(3) != plain;
            if (name.starts_with("hard"))
                CHECK(differs);
            else
                capture_differs = capture_differs || differs;
        }
        CHECK(capture_differs);
    }
}

TEST_CASE("the capture game's weights are the pursuers' alone: the evader answers as it does today (#248)" *
          doctest::test_suite("long")) {
    const auto played = [](std::uint32_t seed, std::size_t pursuers, const StrengthLevel &level) {
        const auto run = play_capture(seed, pursuers, 0, level);
        return std::tuple(run.ticks, run.capture_gap, run.uncaptured, run.capture_optimal);
    };
    for (const std::size_t pursuers : {std::size_t{1}, std::size_t{3}})
        for (std::uint32_t seed = 41; seed <= 44; ++seed)
            for (const kinetra::PursuitWeights weights :
                 {kinetra::PursuitWeights{.territory = 1000, .exits = 0, .distance = 0},
                  kinetra::PursuitWeights{.territory = 32, .exits = 256, .distance = 64}}) {
                CAPTURE(pursuers);
                CAPTURE(seed);
                CAPTURE(weights.territory);
                auto level = strength_levels[0];
                level.set_weights(weights);
                CHECK(played(seed, pursuers, level) == played(seed, pursuers, strength_levels[0]));
            }
}

TEST_CASE("the largest weights a variant may set play every kind of scenario (#248)" *
          doctest::test_suite("long")) {
    const auto most = std::to_string(most_pursuit_weight);
    const auto bench = adapter({"hard:mixed", "capture-1", "capture-3"},
                               {{"most", R"({"strength": 4, "weights": {"territory": )" + most +
                                             R"(, "exits": )" + most + R"(, "distance": )" + most + "}}"}},
                               20);
    for (std::size_t scenario = 0; scenario < bench.scenarios().size(); ++scenario) {
        CAPTURE(scenario);
        CHECK(bench.run({.variant = 0, .scenario = scenario, .seed = 41}, std::nullopt).ticks > 0);
    }
}

TEST_CASE("a run with an event log plays its variant's weights and preset too (#248)" *
          doctest::test_suite("long")) {
    const auto bench = adapter(
        {"hard:mixed"},
        {{"weights", R"({"strength": 2, "weights": {"territory": 8}})"},
         {"preset", R"({"strength": 2, "presets": {"hard": {"movement": 1.3, "pursuitCycles": 1}}})"}},
        10);
    const auto directory = std::filesystem::temp_directory_path() / "kinetra_dotio_bench_adapter_variant_log";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    for (std::size_t variant = 0; variant < bench.variants().size(); ++variant) {
        CAPTURE(variant);
        const kinetra::ExperimentRun run{.variant = variant, .scenario = 0, .seed = 41};
        CHECK(bench.run(run, directory / "log.csv").fingerprint == bench.run(run, std::nullopt).fingerprint);
    }
    std::filesystem::remove_all(directory);
}

TEST_CASE("an adapter plays the experiment's seconds at 60 updates per second, rounded up") {
    CHECK(adapter({"easy"}, {{"a", "{}"}}, 180).ticks() == 10800);
    CHECK(adapter({"easy"}, {{"a", "{}"}}, 10).ticks() == 600);
    CHECK(adapter({"easy"}, {{"a", "{}"}}, 1667).ticks() == 100020);
    CHECK(adapter({"easy"}, {{"a", "{}"}}, 0.01).ticks() == 1);
    CHECK(adapter({"easy"}, {{"a", "{}"}}, 0.1).ticks() == 6);
}

TEST_CASE("an adapter names what is wrong with its experiment") {
    const std::string known =
        "; Dotio knows easy, medium, hard and legendary, each with :mixed, :evader or :kiter, and "
        "capture-1, capture-2 and capture-3";
    CHECK(fault({"nightmare"}, {{"a", "{}"}}) == "Unknown scenario nightmare" + known);
    CHECK(fault({"Easy"}, {{"a", "{}"}}) == "Unknown scenario Easy" + known);
    CHECK(fault({"capture-4"}, {{"a", "{}"}}) == "Unknown scenario capture-4" + known);
    CHECK(fault({"hard:runner"}, {{"a", "{}"}}) ==
          "Unknown player runner in scenario hard:runner; Dotio's players are mixed, evader and kiter");
    CHECK(fault({"hard:"}, {{"a", "{}"}}) ==
          "Unknown player  in scenario hard:; Dotio's players are mixed, evader and kiter");
    CHECK(fault({"easy"}, {{"a", R"({"strength": 1})"}}) == "");
    CHECK(fault({"easy"}, {{"a", R"({"strength": 4})"}}) == "");
    CHECK(fault({"easy"}, {{"a", R"({"search": "alpha-beta"})"}}) ==
          "variants.a: search, budget and weights need a strength of 1 or more");
    CHECK(fault({"easy"}, {{"a", R"({"strength": 0, "budget": 10})"}}) ==
          "variants.a: search, budget and weights need a strength of 1 or more");
    CHECK(fault({"easy"}, {{"a", R"({"strength": 3, "search": "minimax"})"}}) ==
          R"(variants.a.search must be "alpha-beta" or "monte-carlo")");
    CHECK(fault({"easy"}, {{"a", R"({"strength": 3, "budget": 0})"}}) ==
          "variants.a.budget must be a whole number from 1 to 1000000");
    CHECK(fault({"easy"}, {{"a", R"({"strength": 3, "budget": 2.5})"}}) ==
          "variants.a.budget must be a whole number from 1 to 1000000");
    CHECK(fault({"easy"}, {{"a", R"({"strength": 3, "budget": 1000001})"}}) ==
          "variants.a.budget must be a whole number from 1 to 1000000");
    CHECK(fault({"easy"}, {{"a", R"({"strength": 5})"}}) ==
          "variants.a.strength must be a level from 0 to 4");
    CHECK(fault({"easy"}, {{"a", R"({"strength": 0.5})"}}) ==
          "variants.a.strength must be a level from 0 to 4");
    CHECK(fault({"easy"}, {{"a", R"({"strength": "2"})"}}) ==
          "variants.a.strength must be a level from 0 to 4");
    CHECK(fault({"easy"}, {{"a", "[]"}}) == "variants.a must be a JSON object");
    CHECK(fault({"easy"}, {{"a", R"({"speed": 2})"}}) == "Unknown property in variants.a: speed");
    CHECK(fault({"easy"}, {{"a", R"({"wander": "fly"})"}}) ==
          R"(variants.a.wander must be "steering" or "path")");
    CHECK(fault({"easy"}, {{"a", R"({"wander": 1})"}}) ==
          R"(variants.a.wander must be "steering" or "path")");
    CHECK(fault({"easy"}, {{"a", R"({"paths": []})"}}) == "variants.a.paths must be a JSON object");
    CHECK(fault({"easy"}, {{"a", R"({"paths": {"method": "fillet"}})"}}) ==
          "Unknown property in variants.a.paths: method");
    CHECK(fault({"easy"}, {{"a", R"({"paths": {"pathSmoothing": "bezier"}})"}})
              .starts_with("variants.a.paths.pathSmoothing must be one of"));
    CHECK(fault({"easy"}, {{"a", R"({"paths": {"pathFollowing": true}})"}}) ==
          R"(variants.a.paths.pathFollowing must be "visible" or "pursuit")");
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

TEST_CASE("runs on Kinetra's runner do not depend on the threads and equal a game played alone" *
          doctest::test_suite("long")) {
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
        const auto direct =
            play_behavior(run.seed, bench.settings()[run.scenario].difficulty, bench.ticks(), variant.wander,
                          variant.paths, nullptr, PlayerStrategy::walker, variant.forces);
        CHECK(values(bench, direct) == values(bench, alone[i]));
        CHECK(alone[i].ticks == 180);
    }
    bool differs = false;
    for (std::size_t i = 0; i < runs.size(); ++i)
        for (std::size_t j = 0; j < runs.size(); ++j)
            differs =
                differs || (runs[i].variant != runs[j].variant && runs[i].scenario == runs[j].scenario &&
                            runs[i].seed == runs[j].seed && alone[i].fingerprint != alone[j].fingerprint);
    CHECK(differs);
}

TEST_CASE("a run's event log lists the events it counted and does not change the run" *
          doctest::test_suite("long")) {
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

TEST_CASE("a hunter that lives is counted in its own column and changes no other count (#479)" *
          doctest::test_suite("long")) {
    const auto bench = adapter(
        {"legendary:evader"},
        {{"still", R"({"forces": {"wander": 0, "attack": 0, "pursue": 0, "recover": 0, "kamikaze": 0}})"}},
        126);
    const auto directory = std::filesystem::temp_directory_path() / "kinetra_dotio_bench_adapter_hunter";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    const std::vector<kinetra::ExperimentRun> runs{{.variant = 0, .scenario = 0, .seed = 1}};
    const auto log = directory / "still-1.csv";
    const std::vector<BehaviorRun> results{bench.run(runs[0], log)};
    const auto &result = results[0];
    CHECK(result.state_ticks[EnemyStates::index_of<Hunt>] > 300);
    CHECK(std::accumulate(result.state_ticks.begin(), result.state_ticks.end(), std::uint64_t{0}) ==
          result.enemy_ticks);

    std::istringstream events(read(log));
    std::uint64_t spawns = 0;
    for (std::string line; std::getline(events, line);)
        spawns += line.find(",spawn,") != std::string::npos;
    CHECK(result.spawns == spawns);

    std::ostringstream out;
    bench.report(out, directory, runs, results);
    CHECK(out.str().find("| Time in hunt (%) |") != std::string::npos);
    std::istringstream csv(read(directory / "statistics.csv"));
    std::string header, line;
    REQUIRE(std::getline(csv, header));
    REQUIRE(std::getline(csv, line));
    const auto columns = fields(header), shares = fields(line);
    double all = 0;
    for (std::size_t state = 0; state < EnemyStates::size; ++state) {
        const auto column = std::string(name(AiState(state))) + "_percent";
        CAPTURE(column);
        const auto found = std::ranges::find(columns, column);
        REQUIRE(found != columns.end());
        all += std::stod(shares[std::size_t(found - columns.begin())]);
    }
    CHECK(all == doctest::Approx(100).epsilon(0.005));
    std::filesystem::remove_all(directory);
}

TEST_CASE("runs.csv holds a value for every result column, the fingerprint in sixteen digits") {
    const auto bench = adapter({"medium"}, {{"steering", "{}"}}, 5);
    const auto result = bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt);
    const auto row = fields(values(bench, result));
    const auto header = fields(std::string(BenchAdapter::columns));
    REQUIRE(header.size() == 44);
    REQUIRE(row.size() == header.size() - 3);
    REQUIRE(header[6 + EnemyStates::size] == "spawns");
    for (std::size_t state = 0; state < EnemyStates::size; ++state) {
        CHECK(header[6 + state] == std::string(name(AiState(state))) + "_ticks");
        CHECK(row[3 + state] == std::to_string(result.state_ticks[state]));
    }
    CHECK(row.front() == std::to_string(result.ticks));
    CHECK(row[32].size() == 16);
    CHECK(row[32].find_first_not_of("0123456789abcdef") == std::string::npos);
    CHECK(std::stod(row[14]) == result.damage);
    CHECK(std::stod(row[30]) == result.attack_distance);
    CHECK(std::stod(row[33]) == result.turning_per_cell);
    CHECK(std::stod(row[34]) == result.peak_curvature);
    CHECK(std::stod(row[35]) == result.path_length_ratio);
    CHECK(row[36] == std::to_string(result.measured_legs));
    CHECK(row[37] == "0");
    CHECK(std::vector(row.end() - 3, row.end()) == std::vector<std::string>{"0", "0", "0"});
}

TEST_CASE("a run measures how its enemies' paths look (#247)" * doctest::test_suite("long")) {
    const auto bench = adapter({"hard"}, {{"steering", "{}"}}, 60);
    const auto result = bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt);
    CHECK(result.turning_per_cell > 0);
    CHECK(result.peak_curvature > 0);
    CHECK(result.smoothing_fallbacks > 0);
    CHECK(result.measured_legs <= result.pursuit_found + result.pursuit_gave_up);
    if (result.measured_legs > 0)
        CHECK(result.path_length_ratio >= 1);
}

TEST_CASE("a variant's state forces take effect, and the defaults written out play as none (#248)" *
          doctest::test_suite("long")) {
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

TEST_CASE("smoothed routes turn less than the cell-by-cell ones, which count no fallback (#247)" *
          doctest::test_suite("long")) {
    const auto bench =
        adapter({"hard"},
                {{"plain", "{}"},
                 {"old", R"({"paths": {"pathSmoothing": "none", "pathFollowing": "visible"}})"},
                 {"smoothed", R"({"paths": {"pathSmoothing": "fillet", "pathFollowing": "pursuit"}})"}},
                60);
    const auto plain = bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt);
    const auto old = bench.run({.variant = 1, .scenario = 0, .seed = 1}, std::nullopt);
    const auto smoothed = bench.run({.variant = 2, .scenario = 0, .seed = 1}, std::nullopt);
    CHECK(values(bench, plain) == values(bench, smoothed));
    CHECK(old.smoothing_fallbacks == 0);
    CHECK(smoothed.fingerprint != old.fingerprint);
    CHECK(smoothed.turning_per_cell < old.turning_per_cell);
    CHECK(smoothed.overlap_ticks == 0);
}

TEST_CASE("the metrics that are zero without data, where less is better, do not count that zero as none") {
    std::vector<std::string_view> not_measured;
    for (const auto &metric : BenchMetrics::metrics)
        if (metric.lower_is_better && metric.zero == BenchMetrics::Zero::not_measured)
            not_measured.push_back(metric.name);
    CHECK(not_measured == std::vector<std::string_view>{"pursuit_s", "turning_per_cell", "peak_curvature",
                                                        "path_length_ratio"});
}

TEST_CASE("a capture gap of zero is perfect play in a capture game, and no data outside one (#248)") {
    const auto gap = std::find_if(BenchMetrics::metrics.begin(), BenchMetrics::metrics.end(),
                                  [](const auto &metric) { return metric.name == "capture_gap"; });
    REQUIRE(gap != BenchMetrics::metrics.end());
    CHECK(gap->zero == BenchMetrics::Zero::none);
    const auto bench = adapter({"easy", "capture-1", "capture-3"}, {{"level-2", R"({"strength": 2})"}}, 0.5);
    const BenchMetrics metrics;
    const auto line = [&](const BehaviorRun &result) {
        return fields("level-2,x,1," + values(bench, result) + ",900,12000,kinetra_bench run x.json");
    };
    const auto play = [&](std::size_t scenario) {
        return line(bench.run({.variant = 0, .scenario = scenario, .seed = 1}, std::nullopt));
    };
    const auto at = std::size_t(gap - BenchMetrics::metrics.begin());
    const auto pursuit = play(0), perfect = play(1), three = play(2);
    CHECK(metrics.values(pursuit).at(at) == 0);
    CHECK_FALSE(metrics.has_data("capture_gap", pursuit));
    CHECK(metrics.has_data("overlap_ticks", pursuit));
    CHECK(metrics.values(perfect).at(at) == 0);
    CHECK(metrics.has_data("capture_gap", perfect));
    CHECK(metrics.has_data("capture_gap", three));
}

TEST_CASE("the comparison's metrics are read from a line of runs.csv") {
    const auto bench = adapter({"hard"}, {{"steering", "{}"}});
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
                             .smoothing_fallbacks = 3,
                             .capture_gap = 5,
                             .capture_optimal = 9,
                             .uncaptured = 1};
    auto line = fields("steering,hard,1," + values(bench, result) + ",900,12000,kinetra_bench run x.json");
    const BenchMetrics metrics;
    const auto read = metrics.values(line);
    REQUIRE(read.size() == BenchMetrics::metrics.size());
    const std::vector<double> expected{7, 2, 40, 10.0 / 16, 16.0 / 16, 0.75, 2.5, 1.125, 3, 12000, 5, 1};
    for (std::size_t m = 0; m < expected.size(); ++m) {
        CAPTURE(BenchMetrics::metrics[m].name);
        CHECK(read[m] == doctest::Approx(expected[m]));
    }
    CHECK(BenchMetrics::objective.empty());
    CHECK_FALSE(BenchMetrics::metrics[3].lower_is_better);
    CHECK(BenchMetrics::metrics[5].pooling == BenchMetrics::Pooling::log_ratio);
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
        const auto &first = results[2 * s], &second = results[2 * s + 1];
        const auto &total = totals[0][s];
        CHECK(total.runs == 2);
        CHECK(total.sum.ticks == first.ticks + second.ticks);
        CHECK(total.sum.spawns == first.spawns + second.spawns);
        CHECK(total.sum.damage == first.damage + second.damage);
        CHECK(total.sum.slowest_decision == std::max(first.slowest_decision, second.slowest_decision));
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
    CHECK(header.ends_with(
        ",capture_gap_rounds,capture_optimal_rounds,uncaptured_percent,tick_us,slowest_tick_ms,"
        "slowest_decision_ms,fingerprint"));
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
        for (const auto &gate : json.value("gates", nlohmann::json::array()))
            CHECK(std::any_of(BenchMetrics::metrics.begin(), BenchMetrics::metrics.end(),
                              [&](const BenchMetrics::Metric &metric) {
                                  return metric.name == gate.at("metric").get<std::string>();
                              }));
        ++files;
    }
    CHECK(files == 24);
}

namespace {
nlohmann::json bundled(const std::string &name) {
    std::ifstream in(std::filesystem::path(KINETRA_DOTIO_EXPERIMENT_DIR) / (name + ".json"));
    REQUIRE(in);
    return nlohmann::json::parse(in);
}

bool holds_seed(const nlohmann::json &seeds, std::uint32_t first, std::uint32_t last) {
    const auto from = seeds.at("from").get<std::uint32_t>();
    return from <= last && first < from + seeds.at("count").get<std::uint32_t>();
}
}

TEST_CASE(
    "the search tunings set one level each, by valid variants, on seeds no verdict is given on (#248)") {
    for (const int level : {2, 3, 4}) {
        CAPTURE(level);
        const auto tuning = bundled("tuning/level-" + std::to_string(level));
        REQUIRE(tuning.at("experiment") == "../search-tuning.json");
        const auto experiment = bundled("search-tuning");
        const auto &baseline = experiment.at("variants").at(tuning.at("baseline").get<std::string>());
        CHECK(baseline.at("strength") == (level == 2 ? 0 : 2));
        CHECK(baseline.at("paths") ==
              nlohmann::json::parse(R"({"pathSmoothing": "fillet", "pathFollowing": "pursuit"})"));
        const auto &parameters = tuning.at("parameters");
        REQUIRE(parameters.size() == 4);
        for (std::size_t corner = 0; corner < (std::size_t{1} << parameters.size()); ++corner) {
            auto variant = baseline;
            for (std::size_t i = 0; i < parameters.size(); ++i) {
                const auto &parameter = parameters[i];
                CHECK(parameter.at("integer") == true);
                const double end = parameter.at((corner >> i) & 1 ? "max" : "min").get<double>();
                variant[nlohmann::json::json_pointer(parameter.at("path").get<std::string>())] = int(end);
            }
            CAPTURE(variant.dump());
            const auto bench = adapter(tuning.at("scenarios").get<std::vector<std::string>>(),
                                       {{"candidate", variant.dump()}});
            CHECK(bench.variants()[0].strength == level);
            CHECK(valid_weights(bench.variants()[0].level.value().weights()));
        }
        for (const char *seeds : {"seeds", "validationSeeds"}) {
            CAPTURE(seeds);
            CHECK_FALSE(holds_seed(tuning.at(seeds), 1, 30));
            CHECK_FALSE(holds_seed(tuning.at(seeds), 101, 500));
        }
    }
    CHECK_FALSE(holds_seed(bundled("search-tuning").at("seeds"), 1, 500));
    CHECK_FALSE(holds_seed(bundled("presets-sweep").at("seeds"), 1, 500));
}

TEST_CASE("the verdict files name one variant per level, on the seeds held out for them (#248)") {
    std::vector<std::pair<std::string, nlohmann::json>> levels;
    for (const char *name :
         {"search-tuning", "presets-sweep", "verdict-hard", "verdict-pursuits", "verdict-capture",
          "verdict-band", "verdict-paths", "verdict-speed", "verdict-strength", "verdict-strength-agreed"}) {
        CAPTURE(name);
        const auto experiment = bundled(name);
        for (const auto &[variant, settings] : experiment.at("variants").items()) {
            CAPTURE(variant);
            if (!variant.starts_with("level-"))
                continue;
            CHECK(settings.at("strength").get<int>() == variant.back() - '0');
            const auto same = std::find_if(levels.begin(), levels.end(),
                                           [&](const auto &level) { return level.first == variant; });
            if (same == levels.end())
                levels.emplace_back(variant, settings);
            else
                CHECK(settings == same->second);
        }
        if (!std::string(name).starts_with("verdict-"))
            continue;
        const auto &seeds = experiment.at("seeds");
        const bool many = std::string(name) == "verdict-capture" || std::string(name) == "verdict-pursuits";
        CHECK(seeds.at("from") == (std::string(name) == "verdict-strength-agreed" ? 1 : many ? 301 : 101));
        CHECK(seeds.at("count") == (many ? 200 : 30));
    }
    CHECK(levels.size() == 4);
}

TEST_CASE(
    "the verdict on smoothed routes changes only the paths, on the same fresh seeds in both files (#247)") {
    const auto routes = bundled("verdict-routes");
    const auto band = bundled("verdict-routes-band");
    CHECK(routes.at("variants") == band.at("variants"));
    CHECK(routes.at("seeds") == band.at("seeds"));
    CHECK(routes.at("seconds") == band.at("seconds"));
    CHECK(routes.at("baseline") == band.at("baseline"));
    CHECK(routes.at("seeds").at("from") == 9001);
    CHECK(routes.at("seeds").at("count") == 200);
    auto smoothed = routes.at("variants").at("smoothed"), today = routes.at("variants").at("today");
    CHECK(smoothed.erase("paths") == 1);
    CHECK(today.erase("paths") == 1);
    CHECK(smoothed == today);
}

TEST_CASE("a variant that names no paths plays the smoothed ones, and the old ones can be named (#247)" *
          doctest::test_suite("long")) {
    const auto bench =
        adapter({"easy", "medium", "hard", "legendary", "hard:mixed"},
                {{"plain", "{}"},
                 {"smoothed", R"({"paths": {"pathSmoothing": "fillet", "pathFollowing": "pursuit"}})"},
                 {"cell-by-cell", R"({"paths": {"pathSmoothing": "none", "pathFollowing": "visible"}})"}},
                60);
    CHECK(bench.variants()[2].paths == cell_by_cell_paths);
    for (std::size_t scenario = 0; scenario < bench.scenarios().size(); ++scenario) {
        CAPTURE(bench.scenarios()[scenario]);
        const auto play = [&](std::size_t variant) {
            return bench.run({.variant = variant, .scenario = scenario, .seed = 2}, std::nullopt);
        };
        const auto plain = play(0), old = play(2);
        CHECK(values(bench, plain) == values(bench, play(1)));
        CHECK(plain.fingerprint != old.fingerprint);
        CHECK(plain.smoothing_fallbacks > 0);
        CHECK(old.smoothing_fallbacks == 0);
    }
}

TEST_CASE("every experiment against the routes of its day names them, so the default cannot move it (#247)") {
    const auto old = nlohmann::json::parse(R"({"pathSmoothing": "none", "pathFollowing": "visible"})");
    for (const char *name : {"game-band", "game-hard", "paths", "paths-methods", "presets-sweep",
                             "strength-hard", "verdict-band", "verdict-hard", "verdict-paths",
                             "verdict-pursuits", "verdict-routes", "verdict-routes-band"}) {
        CAPTURE(name);
        const auto experiment = bundled(name);
        CHECK(experiment.at("variants").at(experiment.at("baseline").get<std::string>()).at("paths") == old);
    }
    for (const auto &entry : std::filesystem::directory_iterator(KINETRA_DOTIO_EXPERIMENT_DIR)) {
        if (entry.path().extension() != ".json")
            continue;
        CAPTURE(entry.path().string());
        const auto experiment = bundled(entry.path().stem().string());
        const auto &scenarios = experiment.at("scenarios");
        const bool plays = std::any_of(scenarios.begin(), scenarios.end(), [](const auto &scenario) {
            return !scenario.template get<std::string>().starts_with("capture-");
        });
        if (!plays || !experiment.contains("gates"))
            continue;
        for (const auto &[variant, settings] : experiment.at("variants").items()) {
            CAPTURE(variant);
            REQUIRE(settings.contains("paths"));
            CHECK(settings.at("paths").contains("pathSmoothing"));
            CHECK(settings.at("paths").contains("pathFollowing"));
        }
    }
}

TEST_CASE("a game run times its slowest decision, and the variant at strength 0 plays as today (#248)" *
          doctest::test_suite("long")) {
    const auto bench = adapter({"hard"}, {{"plain", "{}"}, {"today", R"({"strength": 0})"}}, 20);
    const auto plain = bench.run({.variant = 0, .scenario = 0, .seed = 2}, std::nullopt);
    const auto today = bench.run({.variant = 1, .scenario = 0, .seed = 2}, std::nullopt);
    CHECK(values(bench, today) == values(bench, plain));
    CHECK(plain.slowest_decision > 0);
    CHECK(plain.slowest_decision <= plain.slowest_tick);
}

TEST_CASE("the strengths 1 to 4 play other games, the same on one and four threads (#248)" *
          doctest::test_suite("long")) {
    const auto bench = adapter({"hard", "hard:mixed"},
                               {{"today", R"({"strength": 0})"},
                                {"level-1", R"({"strength": 1})"},
                                {"level-2", R"({"strength": 2})"},
                                {"level-3", R"({"strength": 3})"},
                                {"level-4", R"({"strength": 4})"}},
                               20);
    const auto runs = kinetra::experiment_runs(matrix(bench));
    const auto play = [&](const kinetra::ExperimentRun &run) { return bench.run(run, std::nullopt); };
    const auto alone = kinetra::run_experiment(runs, 1, play);
    const auto together = kinetra::run_experiment(runs, 4, play);
    REQUIRE(alone.size() == runs.size());
    for (std::size_t i = 0; i < runs.size(); ++i) {
        CAPTURE(i);
        CHECK(values(bench, alone[i]) == values(bench, together[i]));
    }
    for (std::size_t level = 1; level <= 4; ++level) {
        CAPTURE(level);
        bool differs = false;
        for (std::size_t i = 0; i < runs.size(); ++i)
            for (std::size_t j = 0; j < runs.size(); ++j)
                differs = differs || (runs[i].variant == 0 && runs[j].variant == level &&
                                      runs[i].scenario == runs[j].scenario && runs[i].seed == runs[j].seed &&
                                      alone[i].fingerprint != alone[j].fingerprint);
        CHECK(differs);
    }
    CHECK_THROWS_AS(play_behavior(1, Difficulty::hard, 60, WanderMode::steering, {}, nullptr,
                                  PlayerStrategy::walker, {}, 5),
                    std::invalid_argument);
}

TEST_CASE("the mixed player draws each strategy, and plays the one it drew (#248)" *
          doctest::test_suite("long")) {
    std::vector<std::uint32_t> seeds(3);
    std::vector<bool> drawn(3, false);
    for (std::uint32_t seed = 1; seed <= 30; ++seed) {
        const auto strategy = mixed_strategy(seed);
        REQUIRE(strategy != PlayerStrategy::mixed);
        const auto index = std::size_t(strategy);
        if (!drawn[index])
            seeds[index] = seed;
        drawn[index] = true;
        CHECK(mixed_strategy(seed) == strategy);
    }
    REQUIRE(std::all_of(drawn.begin(), drawn.end(), [](bool d) { return d; }));
    std::vector<std::uint64_t> fingerprints;
    for (std::size_t index = 0; index < 3; ++index) {
        CAPTURE(index);
        const auto strategy = PlayerStrategy(index);
        const auto seed = seeds[index];
        const auto mixed = play_behavior(seed, Difficulty::hard, 1200, WanderMode::steering, {}, nullptr,
                                         PlayerStrategy::mixed);
        const auto alone =
            play_behavior(seed, Difficulty::hard, 1200, WanderMode::steering, {}, nullptr, strategy);
        CHECK(mixed.fingerprint == alone.fingerprint);
        const auto walker = play_behavior(seed, Difficulty::hard, 1200, WanderMode::steering);
        CHECK((strategy == PlayerStrategy::walker) == (alone.fingerprint == walker.fingerprint));
        fingerprints.push_back(alone.fingerprint);
    }
    const auto evader = play_behavior(seeds[1], Difficulty::hard, 3600, WanderMode::steering, {}, nullptr,
                                      PlayerStrategy::evader);
    CHECK(evader.kills == 0);
    CHECK(evader.pursuits > 0);
    const auto kiter = play_behavior(seeds[2], Difficulty::hard, 3600, WanderMode::steering, {}, nullptr,
                                     PlayerStrategy::kiter);
    CHECK(kiter.kills > 0);
}

TEST_CASE("a capture arena is a connected maze cut from the terrain, with the grid's sight (#248)") {
    for (std::uint32_t seed = 1; seed <= 5; ++seed) {
        CAPTURE(seed);
        const auto arena = capture_arena(seed);
        const auto n = arena.cells.size();
        CHECK(n >= 64);
        CHECK(n <= 256);
        REQUIRE(arena.sight.size() == n * n);
        std::vector<std::vector<std::size_t>> next(n);
        for (const auto &link : arena.links) {
            REQUIRE(link.from < link.to);
            REQUIRE(link.to < n);
            const auto [r0, c0] = arena.cells[link.from];
            const auto [r1, c1] = arena.cells[link.to];
            CHECK(std::max(std::abs(r0 - r1), std::abs(c0 - c1)) == 1);
            next[link.from].push_back(link.to);
            next[link.to].push_back(link.from);
            CHECK(arena.sight[link.from * n + link.to] == 1);
        }
        std::vector<bool> reached(n, false);
        std::vector<std::size_t> open{0};
        reached[0] = true;
        while (!open.empty()) {
            const auto v = open.back();
            open.pop_back();
            for (const auto w : next[v])
                if (!reached[w]) {
                    reached[w] = true;
                    open.push_back(w);
                }
        }
        CHECK(std::all_of(reached.begin(), reached.end(), [](bool r) { return r; }));
        for (std::size_t a = 0; a < n; ++a) {
            CHECK(arena.sight[a * n + a] == 1);
            for (std::size_t b = 0; b < a; ++b)
                REQUIRE(arena.sight[a * n + b] == arena.sight[b * n + a]);
        }
        const auto again = capture_arena(seed);
        CHECK(again.cells == arena.cells);
        CHECK(again.sight == arena.sight);
    }
}

TEST_CASE("a capture run takes no fewer rounds than the exact value, and is the same per seed (#248)" *
          doctest::test_suite("long")) {
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        CAPTURE(seed);
        const auto run = play_capture(seed, 1);
        CHECK(run.capture_starts == 1);
        CHECK(run.capture_optimal >= 4);
        CHECK(run.capture_gap <= 3 * run.capture_optimal + 20);
        if (run.uncaptured != 0)
            CHECK(run.capture_gap == 3 * run.capture_optimal + 20);
        CHECK(run.ticks <= 2 * (run.capture_optimal + run.capture_gap));
        CHECK(run.ticks > 2 * (run.capture_optimal + run.capture_gap) - 2);
        const auto again = play_capture(seed, 1);
        CHECK(std::tuple(again.capture_gap, again.capture_optimal, again.uncaptured, again.ticks) ==
              std::tuple(run.capture_gap, run.capture_optimal, run.uncaptured, run.ticks));
    }
    CHECK_THROWS_AS(play_capture(1, 0), std::invalid_argument);
    CHECK_THROWS_AS(play_capture(1, 1, 5), std::invalid_argument);
    const auto bench = adapter({"capture-2"}, {{"today", R"({"strength": 0})"}});
    const auto directory = std::filesystem::temp_directory_path() / "kinetra_dotio_bench_adapter_capture";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    const auto run = bench.run({.variant = 0, .scenario = 0, .seed = 1}, directory / "capture-2-1.csv");
    CHECK(read(directory / "capture-2-1.csv") == "tick,slot,event,detail\n");
    CHECK(run.capture_optimal >= 4);
    CHECK(run.capture_gap <= 3 * run.capture_optimal + 20);
    CHECK(run.ticks <= 3 * (run.capture_optimal + run.capture_gap));
    CHECK(run.fingerprint == BehaviorRun{}.fingerprint);
    std::filesystem::remove_all(directory);
}

TEST_CASE(
    "three pursuers chase an evader that searches, the same per seed, and the tree search plays (#248)" *
    doctest::test_suite("long")) {
    for (std::uint32_t seed = 1; seed <= 3; ++seed) {
        CAPTURE(seed);
        for (const int strength : {0, 2, 3}) {
            CAPTURE(strength);
            const auto run = play_capture(seed, 3, strength);
            CHECK(run.capture_starts == 1);
            CHECK(run.capture_optimal == 0);
            CHECK(run.capture_gap >= 1);
            CHECK(run.capture_gap <= 60);
            CHECK((run.uncaptured == 1) == (run.capture_gap == 60));
            const auto again = play_capture(seed, 3, strength);
            CHECK(std::tuple(again.capture_gap, again.uncaptured, again.ticks) ==
                  std::tuple(run.capture_gap, run.uncaptured, run.ticks));
        }
    }
    auto alpha_beta = strength_levels[3];
    alpha_beta.monte_carlo_from = 0;
    bool differs = false;
    for (std::uint32_t seed = 1; seed <= 6 && !differs; ++seed)
        differs = play_capture(seed, 3, 3).ticks != play_capture(seed, 3, 3, alpha_beta).ticks;
    CHECK(differs);
    CHECK_THROWS_AS(play_capture(1, 4, 3), std::invalid_argument);
}

TEST_CASE("the searching levels never beat the exact value, are the same per seed, and level 2 captures "
          "sooner (#248)" *
          doctest::test_suite("long")) {
    std::uint64_t today = 0, searched = 0;
    const std::vector<std::pair<std::size_t, std::uint32_t>> games{{1, 1}, {1, 2}, {1, 3}, {1, 4},
                                                                   {1, 5}, {1, 6}, {2, 1}, {2, 3}};
    for (const auto &[pursuers, seed] : games) {
        CAPTURE(pursuers);
        CAPTURE(seed);
        const auto base = play_capture(seed, pursuers, 0);
        today += base.capture_gap;
        for (const int strength : {1, 2}) {
            CAPTURE(strength);
            const auto run = play_capture(seed, pursuers, strength);
            CHECK(run.capture_optimal == base.capture_optimal);
            CHECK(run.capture_gap <= 3 * run.capture_optimal + 20);
            CHECK(run.ticks <= (pursuers + 1) * (run.capture_optimal + run.capture_gap));
            if (strength == 2)
                searched += run.capture_gap;
            if (pursuers == 1) {
                const auto again = play_capture(seed, pursuers, strength);
                CHECK(std::tuple(again.capture_gap, again.uncaptured, again.ticks) ==
                      std::tuple(run.capture_gap, run.uncaptured, run.ticks));
            }
        }
    }
    CAPTURE(today);
    CHECK(searched < today);
}
