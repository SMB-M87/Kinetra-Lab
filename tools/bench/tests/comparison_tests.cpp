#include "bench/comparison.h"
#include "bench/run_record.h"
#include "bench/tables.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
bench::Objective objective() {
    using bench::Direction;
    using bench::Pooling;
    return {
        .metrics = {{"cuts", "cuts", Direction::lower_is_better, Pooling::difference, true},
                    {"products_per_hour", "products", Direction::higher_is_better, Pooling::log_ratio, false},
                    {"waiting_s", "waiting", Direction::lower_is_better, Pooling::difference, false},
                    {"speed", "speed", Direction::higher_is_better, Pooling::log_ratio, false}},
        .tiers = {{0, 0}, {1, 0.01}, {2, 0.05}},
        .gates = {}};
}

using Values = std::function<std::vector<double>(std::size_t scenario, std::uint32_t seed)>;

std::vector<bench::RunValues> runs(const std::string &variant, const Values &values,
                                   std::uint32_t seeds = 12) {
    std::vector<bench::RunValues> list;
    for (std::size_t s = 0; s < 2; ++s)
        for (std::uint32_t seed = 1; seed <= seeds; ++seed)
            list.push_back(
                {.variant = variant,
                 .scenario = s == 0 ? "small" : "large",
                 .seed = seed,
                 .values = values(s, seed),
                 .replay = "replay " + variant + ' ' + std::to_string(s) + ' ' + std::to_string(seed)});
    return list;
}

std::vector<double> baseline_values(std::size_t scenario, std::uint32_t seed) {
    const double scale = scenario == 0 ? 1 : 100;
    return {double(seed % 3), scale * (100 + double(seed % 5)), scale * (10 + double(seed % 4)), 1000};
}

Values changed(const std::function<void(std::vector<double> &, std::size_t, std::uint32_t)> &change) {
    return [change](std::size_t scenario, std::uint32_t seed) {
        auto values = baseline_values(scenario, seed);
        change(values, scenario, seed);
        return values;
    };
}

std::vector<bench::CandidateResult>
compare_with_baseline(const std::vector<std::vector<bench::RunValues>> &outputs) {
    std::vector<bench::RunValues> all;
    for (const auto &output : outputs)
        all.insert(all.end(), output.begin(), output.end());
    return bench::compare(objective(), bench::pair_variants(all, "base"));
}

const bench::ComparisonRow &pooled(const bench::CandidateResult &result, std::size_t metric) {
    return result.rows.at(metric);
}
}

TEST_CASE("a tier is better wholly past minus the margin, worse above zero and past the margin, "
          "equivalent within it, otherwise inconclusive") {
    using bench::Verdict;
    using kinetra::Interval;
    CHECK(bench::judge(Interval{-3, -1}, 0) == Verdict::better);
    CHECK(bench::judge(Interval{-3, -1.5}, 1) == Verdict::better);
    CHECK(bench::judge(Interval{-0.058, -0.0002}, 0) == Verdict::better);
    CHECK(bench::judge(Interval{-0.5, -0.1}, 1) == Verdict::equivalent);
    CHECK(bench::judge(Interval{-0.058, -0.0002}, 0.05) == Verdict::inconclusive);
    CHECK(bench::judge(Interval{-1.5, -1}, 1) == Verdict::inconclusive);
    CHECK(bench::judge(Interval{2, 3}, 1) == Verdict::worse);
    CHECK(bench::judge(Interval{0.5, 1.5}, 1) == Verdict::worse);
    CHECK(bench::judge(Interval{0.1, 0.5}, 0) == Verdict::worse);
    CHECK(bench::judge(Interval{-0.5, 1.5}, 1) == Verdict::inconclusive);
    CHECK(bench::judge(Interval{-1, 0.5}, 0) == Verdict::inconclusive);
    CHECK(bench::judge(Interval{-0.034, 0.058}, 0) == Verdict::inconclusive);
    CHECK(bench::judge(Interval{-1, 1}, 1) == Verdict::equivalent);
    CHECK(bench::judge(Interval{0.2, 0.8}, 1) == Verdict::equivalent);
    CHECK(bench::judge(Interval{0, 0}, 0) == Verdict::equivalent);
    CHECK(bench::judge(Interval{-2, 0.5}, 1) == Verdict::inconclusive);
    CHECK(bench::judge(Interval{-2, 0}, 1) == Verdict::inconclusive);
    CHECK(bench::judge(std::nullopt, 1) == Verdict::inconclusive);
}

TEST_CASE("a baseline against itself gives zero differences and is equivalent on every tier") {
    const auto results =
        compare_with_baseline({runs("base", baseline_values), runs("again", baseline_values)});
    REQUIRE(results.size() == 1);
    const auto &result = results[0];
    CHECK(result.candidate == "again");
    CHECK(result.baseline == "base");
    CHECK(result.verdict == bench::Verdict::equivalent);
    CHECK_FALSE(result.deciding_tier);
    CHECK(result.rows.size() == 4 + 4 * 2);
    for (const auto &row : result.rows) {
        CAPTURE(row.metric);
        CAPTURE(row.scenario);
        CHECK(row.estimate == 0);
        REQUIRE(row.interval);
        CHECK(row.interval->low == 0);
        CHECK(row.interval->high == 0);
        CHECK(row.wins == 0);
        CHECK(row.losses == 0);
        CHECK(row.ties == (row.scenario.empty() ? 24 : 12));
    }
    CHECK(bench::verdict_status(results) == 0);
}

TEST_CASE("a candidate worse on throughput alone is worse on that tier") {
    const auto fewer = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[1] *= 0.98; });
    const auto results = compare_with_baseline({runs("base", baseline_values), runs("fewer", fewer)});
    const auto &result = results.at(0);
    CHECK(result.verdict == bench::Verdict::worse);
    CHECK(result.deciding_tier == 1);
    CHECK(pooled(result, 0).verdict == bench::Verdict::equivalent);
    const auto &throughput = pooled(result, 1);
    CHECK(throughput.statistic == bench::Pooling::log_ratio);
    CHECK(throughput.relative_change == doctest::Approx(-0.02));
    CHECK(throughput.losses == 24);
    CHECK(bench::verdict_status(results) == 1);

    const auto more = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[1] *= 1.02; });
    const auto better = compare_with_baseline({runs("base", baseline_values), runs("more", more)});
    CHECK(better.at(0).verdict == bench::Verdict::better);
    CHECK(better.at(0).deciding_tier == 1);
    CHECK(pooled(better.at(0), 1).wins == 24);
}

TEST_CASE("a higher tier decides before a lower one, and a change within the margin passes to the next") {
    const auto cuts = changed([](std::vector<double> &v, std::size_t, std::uint32_t) {
        v[0] += 2;
        v[1] *= 1.1;
    });
    const auto waiting = changed([](std::vector<double> &v, std::size_t, std::uint32_t) {
        v[1] *= 0.995;
        v[2] *= 0.5;
    });
    const auto results =
        compare_with_baseline({runs("base", baseline_values), runs("cuts", cuts), runs("waiting", waiting)});
    REQUIRE(results.size() == 2);
    CHECK(results[0].verdict == bench::Verdict::worse);
    CHECK(results[0].deciding_tier == 0);
    CHECK(pooled(results[0], 1).verdict == bench::Verdict::better);
    CHECK(results[1].verdict == bench::Verdict::better);
    CHECK(results[1].deciding_tier == 2);
    CHECK(pooled(results[1], 1).verdict == bench::Verdict::equivalent);
    CHECK(pooled(results[1], 1).relative_change == doctest::Approx(-0.005));
    CHECK(pooled(results[1], 2).margin == doctest::Approx(0.05 * pooled(results[1], 2).baseline_mean));
}

TEST_CASE("a tier whose interval straddles zero passes to the next, which decides") {
    const auto cuts = [](std::vector<double> &v, std::uint32_t seed) { v[0] += seed % 2 == 0 ? 1 : -1; };
    const auto less_waiting = changed([&](std::vector<double> &v, std::size_t, std::uint32_t seed) {
        cuts(v, seed);
        v[0] = std::max(v[0], 0.0);
        v[2] *= 0.5;
    });
    const auto alone = changed([&](std::vector<double> &v, std::size_t, std::uint32_t seed) {
        cuts(v, seed);
        v[0] = std::max(v[0], 0.0);
    });
    const auto results = compare_with_baseline(
        {runs("base", baseline_values), runs("less-waiting", less_waiting), runs("alone", alone)});
    REQUIRE(results.size() == 2);
    for (const auto &result : results) {
        CAPTURE(result.candidate);
        REQUIRE(pooled(result, 0).interval);
        CHECK(pooled(result, 0).interval->low < 0);
        CHECK(pooled(result, 0).interval->high > 0);
        CHECK(pooled(result, 0).verdict == bench::Verdict::inconclusive);
        CHECK(pooled(result, 1).verdict == bench::Verdict::equivalent);
    }
    CHECK(results[0].verdict == bench::Verdict::better);
    CHECK(results[0].deciding_tier == 2);
    CHECK(results[1].verdict == bench::Verdict::inconclusive);
    CHECK(results[1].deciding_tier == 0);
    CHECK(bench::verdict_status(results) == 3);
}

TEST_CASE("several candidates get Holm-corrected intervals on the tiers, and 95 % elsewhere") {
    const auto fewer = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[1] *= 0.98; });
    const auto same = baseline_values;
    const auto results =
        compare_with_baseline({runs("base", baseline_values), runs("fewer", fewer), runs("same", same)});
    CHECK(pooled(results[0], 1).confidence == doctest::Approx(1 - 0.05 / 2));
    CHECK(pooled(results[1], 1).confidence == doctest::Approx(0.95));
    CHECK(pooled(results[0], 3).confidence == doctest::Approx(0.95));
    CHECK(results[0].rows.back().confidence == doctest::Approx(0.95));
}

TEST_CASE("too few pairs give no interval and an inconclusive verdict") {
    const auto results =
        compare_with_baseline({runs("base", baseline_values, 5), runs("again", baseline_values, 5)});
    const auto &result = results.at(0);
    CHECK(result.verdict == bench::Verdict::inconclusive);
    CHECK(result.deciding_tier == 0);
    CHECK_FALSE(pooled(result, 0).interval);
    CHECK(pooled(result, 0).estimate == 0);
    CHECK(bench::verdict_status(results) == 3);
}

TEST_CASE("a rate with a zero is pooled by difference, and each row knows its worst seed") {
    const auto candidate = changed([](std::vector<double> &v, std::size_t scenario, std::uint32_t seed) {
        if (scenario == 0 && seed == 3)
            v[1] = 0;
        if (seed == 7)
            v[2] = 1e6;
    });
    const auto result = compare_with_baseline({runs("base", baseline_values), runs("zero", candidate)}).at(0);
    CHECK(pooled(result, 1).statistic == bench::Pooling::difference);
    for (const auto &row : result.rows) {
        if (row.scenario.empty()) {
            CHECK_FALSE(row.worst_seed);
            continue;
        }
        CAPTURE(row.metric);
        REQUIRE(row.worst_seed);
        if (row.metric == 2) {
            CHECK(*row.worst_seed == 7);
            CHECK(row.worst_value == 1e6);
            CHECK(row.worst_replay.starts_with("replay zero"));
        }
        if (row.metric == 1 && row.scenario == "small")
            CHECK(*row.worst_seed == 3);
    }
}

namespace {
bench::Objective legs_objective(bench::Pooling legs) {
    using bench::Direction;
    using bench::Pooling;
    return {.metrics = {{"overlaps", "overlaps", Direction::lower_is_better, Pooling::difference, true},
                        {"legs_per_min", "legs", Direction::higher_is_better, legs, false, 0.5},
                        {"waiting_s", "waiting", Direction::lower_is_better, Pooling::difference, false}},
            .tiers = {{0, 0}, {1, 0.01}, {2, 0.05}},
            .gates = {}};
}

constexpr std::array<std::pair<const char *, double>, 4> legs_scenarios{
    {{"maze", 23}, {"fleet", 1976}, {"swarm", 3300}, {"terrain", 0}}};

std::vector<bench::RunValues> legs_runs(const std::string &variant,
                                        const std::function<double(std::size_t, std::uint32_t)> &legs) {
    std::vector<bench::RunValues> list;
    for (std::size_t s = 0; s < legs_scenarios.size(); ++s)
        for (std::uint32_t seed = 1; seed <= 12; ++seed)
            list.push_back({.variant = variant,
                            .scenario = legs_scenarios[s].first,
                            .seed = seed,
                            .values = {0, legs(s, seed), 1 + double(seed % 3)},
                            .replay = "replay " + variant});
    return list;
}

double baseline_legs(std::size_t scenario, std::uint32_t seed) {
    return legs_scenarios[scenario].second * (1 + 0.01 * double(seed % 4));
}

std::vector<bench::CandidateResult> compare_legs(bench::Pooling legs,
                                                 const std::vector<std::vector<bench::RunValues>> &outputs) {
    std::vector<bench::RunValues> all;
    for (const auto &output : outputs)
        all.insert(all.end(), output.begin(), output.end());
    return bench::compare(legs_objective(legs), bench::pair_variants(all, "base"));
}
}

TEST_CASE("legs per minute pooled where defined: a loss in Maze alone is worse, Terrain left out") {
    const auto fewer = [](std::size_t scenario, std::uint32_t seed) {
        return baseline_legs(scenario, seed) * (scenario == 0 ? 0.9 : 1);
    };
    const std::vector<std::vector<bench::RunValues>> outputs{legs_runs("base", baseline_legs),
                                                             legs_runs("maze-loses", fewer)};

    const auto fallback = compare_legs(bench::Pooling::log_ratio, outputs).at(0);
    CHECK(pooled(fallback, 1).statistic == bench::Pooling::difference);
    CHECK(pooled(fallback, 1).verdict == bench::Verdict::equivalent);
    CHECK(fallback.verdict == bench::Verdict::equivalent);

    const auto results = compare_legs(bench::Pooling::log_ratio_where_defined, outputs);
    const auto &result = results.at(0);
    const auto &legs = pooled(result, 1);
    CHECK(legs.statistic == bench::Pooling::log_ratio);
    CHECK(legs.left_out == std::vector<std::string>{"terrain"});
    CHECK(legs.corrected == 0);
    CHECK(legs.pairs == 36);
    CHECK(legs.losses == 12);
    CHECK(legs.relative_change == doctest::Approx(std::pow(0.9, 1.0 / 3) - 1));
    CHECK(legs.verdict == bench::Verdict::worse);
    CHECK(result.verdict == bench::Verdict::worse);
    CHECK(result.deciding_tier == 1);
    CHECK(bench::verdict_status(results) == 1);
    const auto terrain = std::find_if(result.rows.begin(), result.rows.end(), [](const auto &row) {
        return row.metric == 1 && row.scenario == "terrain";
    });
    REQUIRE(terrain != result.rows.end());
    CHECK(terrain->pairs == 12);
    CHECK(terrain->estimate == 0);
    const auto report = bench::report_markdown(legs_objective(bench::Pooling::log_ratio_where_defined),
                                               results, {.title = "legs", .facts = {}});
    CHECK(report.find("Tier 2 leaves out terrain: a run there has `legs_per_min` zero on both sides") !=
          std::string::npos);
    CHECK(report.find("| 1 % |") != std::string::npos);
}

TEST_CASE("legs per minute pooled where defined: an A/A comparison with Terrain is equivalent") {
    const auto results = compare_legs(bench::Pooling::log_ratio_where_defined,
                                      {legs_runs("base", baseline_legs), legs_runs("again", baseline_legs)});
    const auto &result = results.at(0);
    CHECK(result.verdict == bench::Verdict::equivalent);
    CHECK_FALSE(result.deciding_tier);
    const auto &legs = pooled(result, 1);
    CHECK(legs.left_out == std::vector<std::string>{"terrain"});
    REQUIRE(legs.interval);
    CHECK(legs.interval->low == 0);
    CHECK(legs.interval->high == 0);
    CHECK(legs.verdict == bench::Verdict::equivalent);
}

TEST_CASE("legs per minute pooled where defined: zero on one side only takes the continuity, and no "
          "scenario with legs no verdict") {
    const auto slower = [](std::size_t scenario, std::uint32_t seed) {
        return baseline_legs(scenario, seed) * (scenario == 0 ? 0.99 : 1);
    };
    const auto stuck = [&](std::size_t scenario, std::uint32_t seed) {
        return scenario == 0 && seed == 5 ? 0.0 : slower(scenario, seed);
    };
    const auto results = compare_legs(
        bench::Pooling::log_ratio_where_defined,
        {legs_runs("base", baseline_legs), legs_runs("slower", slower), legs_runs("stuck", stuck)});
    REQUIRE(results.size() == 2);
    CHECK(pooled(results[0], 1).corrected == 0);
    CHECK(pooled(results[0], 1).verdict == bench::Verdict::equivalent);
    CHECK(results[0].verdict == bench::Verdict::equivalent);
    const auto &result = results[1];
    const auto &legs = pooled(result, 1);
    CHECK(legs.statistic == bench::Pooling::log_ratio);
    CHECK(legs.corrected == 1);
    CHECK(legs.left_out == std::vector<std::string>{"terrain"});
    const double stuck_ratio = std::log(0.5 / (baseline_legs(0, 5) + 0.5));
    CHECK(legs.estimate == doctest::Approx((11 * std::log(0.99) + stuck_ratio) / 12 / 3));
    REQUIRE(legs.interval);
    CHECK(legs.verdict == bench::Verdict::worse);
    CHECK(result.verdict == bench::Verdict::worse);
    CHECK(result.deciding_tier == 1);
    const auto report = bench::report_markdown(legs_objective(bench::Pooling::log_ratio_where_defined),
                                               results, {.title = "legs", .facts = {}});
    CHECK(report.find("Tier 2 adds 0.5 to both sides of 1 pair with `legs_per_min` zero on one side only") !=
          std::string::npos);

    auto objective = legs_objective(bench::Pooling::log_ratio_where_defined);
    objective.metrics[1].continuity = 0;
    std::vector<bench::RunValues> both = legs_runs("base", baseline_legs);
    const auto stuck_runs = legs_runs("stuck", stuck);
    both.insert(both.end(), stuck_runs.begin(), stuck_runs.end());
    CHECK_THROWS_AS(bench::compare(objective, bench::pair_variants(both, "base")), std::invalid_argument);

    std::vector<bench::RunValues> all;
    for (const auto &output : {legs_runs("base", baseline_legs), legs_runs("waits", baseline_legs)})
        for (const auto &run : output)
            if (run.scenario == "terrain") {
                all.push_back(run);
                if (run.variant == "waits")
                    all.back().values[2] *= 2;
            }
    objective = legs_objective(bench::Pooling::log_ratio_where_defined);
    const auto terrain = bench::compare(objective, bench::pair_variants(all, "base")).at(0);
    CHECK(pooled(terrain, 1).pairs == 0);
    CHECK_FALSE(pooled(terrain, 1).verdict);
    CHECK(terrain.verdict == bench::Verdict::worse);
    CHECK(terrain.deciding_tier == 2);
    const auto gated =
        bench::compare(bench::with_gate(objective, "legs_per_min", 0.01), bench::pair_variants(all, "base"))
            .at(0);
    CHECK(gated.verdict == bench::Verdict::inconclusive);
    CHECK(gated.findings == std::vector<std::size_t>{2});
}

TEST_CASE("runs pair by scenario and seed, within an output or across two") {
    const auto base = runs("base", baseline_values);
    auto two = runs("two", baseline_values);
    const auto pairings = bench::pair_variants(two, "two");
    CHECK(pairings.empty());
    two.pop_back();
    std::vector<bench::RunValues> all = base;
    all.insert(all.end(), two.begin(), two.end());
    CHECK_THROWS_AS(bench::pair_variants(all, "base"), std::runtime_error);
    CHECK_THROWS_AS(bench::pair_variants(base, "none"), std::runtime_error);

    auto other = runs("base", baseline_values);
    const auto across = bench::pair_outputs(base, other, "main");
    REQUIRE(across.size() == 1);
    CHECK(across[0].candidate == "base");
    CHECK(across[0].baseline == "base in main");
    CHECK(across[0].scenarios == std::vector<std::string>{"small", "large"});
    CHECK(across[0].pairs[1].size() == 12);
    other.back().seed = 99;
    CHECK_THROWS_AS(bench::pair_outputs(base, other, "main"), std::runtime_error);
    CHECK_THROWS_AS(bench::pair_outputs(base, runs("renamed", baseline_values), "main"), std::runtime_error);
}

TEST_CASE("an objective that names no metric, or runs with too few values, are refused") {
    auto bad = objective();
    bad.tiers.push_back({9, 0});
    const auto pairings = bench::pair_outputs(runs("a", baseline_values), runs("a", baseline_values), "x");
    CHECK_THROWS_AS(bench::compare(bad, pairings), std::invalid_argument);
    auto negative = objective();
    negative.tiers[1].margin = -0.01;
    CHECK_THROWS_AS(bench::compare(negative, pairings), std::invalid_argument);
    const auto short_runs = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v.pop_back(); });
    CHECK_THROWS_AS(
        bench::compare(objective(), bench::pair_outputs(runs("a", short_runs), runs("a", short_runs), "x")),
        std::invalid_argument);
}

TEST_CASE("comparison.csv has a pooled row and a row per scenario of each metric, and report.md the "
          "verdict and its evidence") {
    const auto fewer = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[1] *= 0.98; });
    const auto results = compare_with_baseline({runs("base", baseline_values), runs("fewer", fewer)});
    const auto csv = bench::comparison_csv(objective(), results);
    std::vector<std::string> lines;
    for (std::size_t start = 0, end; (end = csv.find('\n', start)) != std::string::npos; start = end + 1)
        lines.push_back(csv.substr(start, end - start));
    REQUIRE(lines.size() == 1 + 4 + 4 * 2);
    const auto header = bench::csv_fields(lines[0]);
    for (const auto &line : lines)
        CHECK(bench::csv_fields(line).size() == header.size());
    const auto throughput = bench::csv_fields(lines[2]);
    CHECK(throughput[0] == "fewer");
    CHECK(throughput[2] == "products_per_hour");
    CHECK(throughput[3] == "*");
    CHECK(throughput[4] == "2");
    CHECK(throughput[8] == "log_ratio");
    CHECK(throughput[23] == "worse");
    CHECK(bench::csv_fields(lines[5])[3] == "small");

    const auto report = bench::report_markdown(objective(), results, {"Test", {"A fact."}});
    CHECK(report.starts_with("# Comparison: Test\n\n- A fact.\n"));
    CHECK(report.find("| fewer | base | **worse** | tier 2, products |") != std::string::npos);
    CHECK(report.find("| 2 | products (`products_per_hour`) | higher | 1 % | ") != std::string::npos);
    CHECK(report.find("-2.0 %") != std::string::npos);
    CHECK(report.find("| `cuts` | 16 of 24 |") != std::string::npos);
    CHECK(report.find("`replay fewer 0 ") != std::string::npos);
    CHECK(report.find("| speed (`speed`) | higher |") != std::string::npos);
}

TEST_CASE("a gate names one tier, which alone decides and asks for equivalence") {
    const auto gated = bench::with_gate(objective(), "products_per_hour", 0.02);
    CHECK(gated.gates == std::vector<std::size_t>{1});
    CHECK(gated.tiers[1].margin == 0.02);
    CHECK(gated.tiers[0].margin == 0);
    CHECK_THROWS_WITH_AS(
        bench::with_gate(objective(), "flow", 0.01),
        "The gate flow names no metric of the lab; the tiers are cuts, products_per_hour, waiting_s",
        std::invalid_argument);
    CHECK_THROWS_AS(bench::with_gate(objective(), "products_per_hour", -0.01), std::invalid_argument);
    CHECK_THROWS_WITH_AS(bench::with_gate(gated, "products_per_hour", 0.01),
                         "The gate products_per_hour is given twice", std::invalid_argument);
    auto beyond = objective();
    beyond.gates = {3};
    CHECK_THROWS_AS(bench::compare(beyond, {}), std::invalid_argument);
    auto twice = objective();
    twice.gates = {1, 1};
    CHECK_THROWS_AS(bench::compare(twice, {}), std::invalid_argument);
}

TEST_CASE("a gate on a metric that is no tier is judged as a tier after the lab's") {
    const auto gated = bench::with_gate(objective(), "speed", 0.01);
    REQUIRE(gated.tiers.size() == 4);
    CHECK(gated.tiers[3].metric == 3u);
    CHECK(gated.tiers[3].margin == 0.01);
    CHECK(gated.gates == std::vector<std::size_t>{3});
    auto all = runs("base", baseline_values);
    const auto slower = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[3] *= 0.9; });
    const auto candidate = runs("slower", slower);
    all.insert(all.end(), candidate.begin(), candidate.end());
    const auto results = bench::compare(gated, bench::pair_variants(all, "base"));
    CHECK(results.at(0).verdict == bench::Verdict::worse);
    CHECK(results.at(0).deciding_tier == 3u);
    CHECK(results.at(0).failed_gates == std::vector<std::size_t>{3});
    const auto report = bench::report_markdown(gated, results, {"Test", {}});
    CHECK(report.find("| slower | base | **worse** | tier 4, speed, a gate |") != std::string::npos);
    CHECK(report.find("| 4 | speed (`speed`) | higher | 1 % |") != std::string::npos);
    CHECK(report.find("Descriptive") == std::string::npos);
}

TEST_CASE("several gates: each must be equivalent, the first that is not decides") {
    auto gated = bench::with_gate(objective(), "cuts", 0);
    gated = bench::with_gate(std::move(gated), "products_per_hour", 0.01);
    gated = bench::with_gate(std::move(gated), "waiting_s", 0.2);
    CHECK(gated.gates == std::vector<std::size_t>{0, 1, 2});
    const auto compare_gated = [&](const Values &values) {
        auto all = runs("base", baseline_values);
        const auto candidate = runs("candidate", values);
        all.insert(all.end(), candidate.begin(), candidate.end());
        return bench::compare(gated, bench::pair_variants(all, "base"));
    };
    const auto same = compare_gated(baseline_values);
    CHECK(same.at(0).verdict == bench::Verdict::equivalent);
    CHECK_FALSE(same.at(0).deciding_tier);
    CHECK(same.at(0).failed_gates.empty());
    CHECK(bench::verdict_status(same) == 0);
    CHECK(bench::report_markdown(gated, same, {"Test", {}})
              .find("| candidate | base | **equivalent** | every gate equivalent |") != std::string::npos);
    const auto cuts_and_waiting = changed([](std::vector<double> &v, std::size_t, std::uint32_t) {
        v[0] += 2;
        v[2] *= 0.5;
    });
    const auto both = compare_gated(cuts_and_waiting);
    CHECK(both.at(0).verdict == bench::Verdict::worse);
    CHECK(both.at(0).deciding_tier == 0u);
    CHECK(both.at(0).failed_gates == std::vector<std::size_t>{0, 2});
    CHECK(pooled(both.at(0), 2).verdict == bench::Verdict::better);
    CHECK(both.at(0).findings.empty());
    CHECK(bench::verdict_status(both) == 1);
    CHECK(
        bench::report_markdown(gated, both, {"Test", {}})
            .find(
                "| candidate | base | **worse** | tier 1, cuts, a gate; also not equivalent: tier 3, waiting "
                "(better) |") != std::string::npos);
    const auto waiting = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[2] *= 0.5; });
    const auto later = compare_gated(waiting);
    CHECK(later.at(0).verdict == bench::Verdict::better);
    CHECK(later.at(0).deciding_tier == 2u);
    CHECK(bench::verdict_status(later) == 1);
    const auto one_cut = changed([](std::vector<double> &v, std::size_t, std::uint32_t seed) {
        if (seed == 1)
            v[0] += 1;
    });
    const auto open = compare_gated(one_cut);
    CHECK(open.at(0).verdict == bench::Verdict::inconclusive);
    CHECK(open.at(0).deciding_tier == 0u);
    CHECK(bench::verdict_status(open) == 3);
}

TEST_CASE("a gate under the rule not_worse passes below max(floor, relative share of the baseline)") {
    using bench::Verdict;
    using kinetra::Interval;
    CHECK(bench::judge_not_worse(Interval{-0.02, 0.04}, 0.05) == Verdict::not_worse);
    CHECK(bench::judge_not_worse(Interval{-30, -20}, 0.05) == Verdict::not_worse);
    CHECK(bench::judge_not_worse(Interval{0, 0}, 0.05) == Verdict::not_worse);
    CHECK(bench::judge_not_worse(Interval{0.01, 0.05}, 0.05) == Verdict::worse);
    CHECK(bench::judge_not_worse(Interval{0.06, 0.06}, 0.05) == Verdict::worse);
    CHECK(bench::judge_not_worse(Interval{-0.01, 0.06}, 0.05) == Verdict::inconclusive);
    CHECK(bench::judge_not_worse(std::nullopt, 0.05) == Verdict::inconclusive);
    CHECK(bench::verdict_name(Verdict::not_worse) == "not worse");

    const auto gated = [](double floor, double relative) {
        return bench::with_gate(objective(), "cuts", relative, bench::Rule::not_worse, floor);
    };
    const auto compare_gated = [](const bench::Objective &objective, const Values &values) {
        auto all = runs("base", baseline_values);
        const auto candidate = runs("candidate", values);
        all.insert(all.end(), candidate.begin(), candidate.end());
        return bench::compare(objective, bench::pair_variants(all, "base"));
    };
    const auto shifted = [](double cuts) {
        return changed([cuts](std::vector<double> &v, std::size_t, std::uint32_t) { v[0] += cuts; });
    };
    const auto convergence = gated(0.05, 0.1);
    CHECK(convergence.gates == std::vector<std::size_t>{0});
    CHECK(convergence.tiers[0].rule == bench::Rule::not_worse);
    CHECK(convergence.tiers[0].floor == 0.05);
    CHECK(convergence.tiers[0].margin == 0.1);

    const auto same = compare_gated(convergence, baseline_values);
    CHECK(pooled(same.at(0), 0).verdict == Verdict::not_worse);
    CHECK(pooled(same.at(0), 0).margin == doctest::Approx(0.1));
    CHECK(same.at(0).verdict == Verdict::equivalent);
    CHECK(same.at(0).failed_gates.empty());
    CHECK(bench::verdict_status(same) == 0);
    const auto report = bench::report_markdown(convergence, same, {"Test", {}});
    CHECK(report.find("| candidate | base | **equivalent** | every gate passes |") != std::string::npos);
    CHECK(report.find("| 1 | cuts (`cuts`) | lower | not worse: below max(0.05 per run, 10 % of the "
                      "baseline) |") != std::string::npos);
    CHECK(report.find("| not worse, a gate |") != std::string::npos);
    CHECK(report.find("A gate whose margin reads *not worse* asks only that") != std::string::npos);

    const auto none = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[0] = 0; });
    const auto fewer = compare_gated(convergence, none);
    CHECK(pooled(fewer.at(0), 0).verdict == Verdict::not_worse);
    CHECK(fewer.at(0).failed_gates.empty());
    CHECK(bench::verdict_status(fewer) == 0);
    const auto two_sided = compare_gated(bench::with_gate(objective(), "cuts", 0), none);
    CHECK(two_sided.at(0).verdict == Verdict::better);
    CHECK(bench::verdict_status(two_sided) == 1);

    const auto floor_only = gated(0.05, 0.01);
    const auto below = compare_gated(floor_only, shifted(0.04));
    CHECK(pooled(below.at(0), 0).margin == doctest::Approx(0.05));
    CHECK(pooled(below.at(0), 0).verdict == Verdict::not_worse);
    CHECK(bench::verdict_status(below) == 0);
    const auto above = compare_gated(floor_only, shifted(0.06));
    CHECK(pooled(above.at(0), 0).verdict == Verdict::worse);
    CHECK(above.at(0).verdict == Verdict::worse);
    CHECK(above.at(0).failed_gates == std::vector<std::size_t>{0});
    CHECK(bench::verdict_status(above) == 1);
    CHECK(bench::report_markdown(floor_only, above, {"Test", {}})
              .find("| candidate | base | **worse** | tier 1, cuts, a gate |") != std::string::npos);

    const auto relative_wins = compare_gated(convergence, shifted(0.08));
    CHECK(pooled(relative_wins.at(0), 0).margin == doctest::Approx(0.1));
    CHECK(pooled(relative_wins.at(0), 0).verdict == Verdict::not_worse);
    CHECK(pooled(compare_gated(convergence, shifted(0.12)).at(0), 0).verdict == Verdict::worse);
    const auto large_floor = gated(0.2, 0.1);
    const auto floor_wins = compare_gated(large_floor, shifted(0.15));
    CHECK(pooled(floor_wins.at(0), 0).margin == doctest::Approx(0.2));
    CHECK(pooled(floor_wins.at(0), 0).verdict == Verdict::not_worse);
    CHECK(pooled(compare_gated(large_floor, shifted(0.25)).at(0), 0).verdict == Verdict::worse);

    const auto products = bench::with_gate(objective(), "products_per_hour", 0.01, bench::Rule::not_worse, 0);
    const auto scaled = [](double factor) {
        return changed([factor](std::vector<double> &v, std::size_t, std::uint32_t) { v[1] *= factor; });
    };
    CHECK(pooled(compare_gated(products, scaled(0.98)).at(0), 1).verdict == Verdict::worse);
    CHECK(pooled(compare_gated(products, scaled(0.995)).at(0), 1).verdict == Verdict::not_worse);
    CHECK(pooled(compare_gated(products, scaled(1.5)).at(0), 1).verdict == Verdict::not_worse);

    CHECK_THROWS_WITH_AS(
        bench::with_gate(objective(), "cuts", 0, bench::Rule::not_worse, 0),
        "The gate cuts under the rule not_worse needs a floor or a relative bound above zero",
        std::invalid_argument);
    CHECK_THROWS_WITH_AS(bench::with_gate(objective(), "cuts", 0, bench::Rule::equivalent, 0.05),
                         "The gate cuts has a floor, which only the rule not_worse takes",
                         std::invalid_argument);
    CHECK_THROWS_WITH_AS(bench::with_gate(objective(), "cuts", 0.1, bench::Rule::not_worse, -0.05),
                         "A gate's floor must be a number of zero or more", std::invalid_argument);
    auto direct = objective();
    direct.tiers[0].rule = bench::Rule::not_worse;
    CHECK_THROWS_WITH_AS(bench::compare(direct, {}),
                         "A tier under the rule not_worse needs a floor or a relative bound above zero",
                         std::invalid_argument);
    direct.tiers[0].rule = bench::Rule::equivalent;
    direct.tiers[0].floor = 0.05;
    CHECK_THROWS_WITH_AS(bench::compare(direct, {}), "Only a tier under the rule not_worse has a floor",
                         std::invalid_argument);
}

TEST_CASE("a gate under the rule at_most passes only when every run of the candidate is within its limit") {
    using bench::Verdict;
    CHECK(bench::judge_at_most(0, 0) == Verdict::within_limit);
    CHECK(bench::judge_at_most(-1, 0) == Verdict::within_limit);
    CHECK(bench::judge_at_most(1, 0) == Verdict::worse);
    CHECK(bench::judge_at_most(2, 2.5) == Verdict::within_limit);
    CHECK(bench::verdict_name(Verdict::within_limit) == "within the limit");

    const auto guarantee = bench::with_gate(objective(), "cuts", 0, bench::Rule::at_most, 0, 0);
    CHECK(guarantee.gates == std::vector<std::size_t>{0});
    CHECK(guarantee.tiers[0].rule == bench::Rule::at_most);
    CHECK(guarantee.tiers[0].limit == 0);
    const auto compare_gated = [](const bench::Objective &objective, const Values &values) {
        auto all = runs("base", baseline_values);
        const auto candidate = runs("candidate", values);
        all.insert(all.end(), candidate.begin(), candidate.end());
        return bench::compare(objective, bench::pair_variants(all, "base"));
    };
    const auto none = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[0] = 0; });
    const auto passed = compare_gated(guarantee, none);
    CHECK(pooled(passed.at(0), 0).verdict == Verdict::within_limit);
    CHECK(passed.at(0).verdict == Verdict::equivalent);
    CHECK(passed.at(0).failed_gates.empty());
    CHECK(bench::verdict_status(passed) == 0);
    const auto report = bench::report_markdown(guarantee, passed, {"Test", {}});
    CHECK(report.find("| candidate | base | **equivalent** | every gate passes |") != std::string::npos);
    CHECK(report.find("| 1 | cuts (`cuts`) | lower | at most 0 in every run |") != std::string::npos);
    CHECK(report.find("| within the limit, a gate |") != std::string::npos);
    CHECK(report.find("A gate whose margin reads *at most* is absolute") != std::string::npos);

    const auto one_cut = changed([](std::vector<double> &v, std::size_t scenario, std::uint32_t seed) {
        v[0] = scenario == 1 && seed == 7 ? 1 : 0;
    });
    const auto failed = compare_gated(guarantee, one_cut);
    CHECK(pooled(failed.at(0), 0).verdict == Verdict::worse);
    CHECK(failed.at(0).verdict == Verdict::worse);
    CHECK(failed.at(0).failed_gates == std::vector<std::size_t>{0});
    CHECK(bench::verdict_status(failed) == 1);
    const auto one = bench::with_gate(objective(), "cuts", 0, bench::Rule::at_most, 0, 1);
    CHECK(pooled(compare_gated(one, one_cut).at(0), 0).verdict == Verdict::within_limit);

    CHECK_THROWS_WITH_AS(bench::with_gate(objective(), "cuts", 0.1, bench::Rule::at_most, 0, 0),
                         "The gate cuts under the rule at_most takes a limit, no margin or floor",
                         std::invalid_argument);
    CHECK_THROWS_WITH_AS(bench::with_gate(objective(), "cuts", 0, bench::Rule::equivalent, 0, 1),
                         "The gate cuts: only the rule at_most takes a limit, and it must be finite",
                         std::invalid_argument);
    auto direct = objective();
    direct.tiers[0].limit = 1;
    CHECK_THROWS_WITH_AS(bench::compare(direct, {}),
                         "Only a tier under the rule at_most has a limit, and it is finite",
                         std::invalid_argument);
}

TEST_CASE("a gate under the rule better passes only when the candidate is better beyond its margin") {
    using bench::Verdict;
    CHECK(bench::verdict_name(Verdict::not_better) == "not better");
    const auto gain = bench::with_gate(objective(), "products_per_hour", 0.1, bench::Rule::better);
    CHECK(gain.gates == std::vector<std::size_t>{1});
    CHECK(gain.tiers[1].rule == bench::Rule::better);
    const auto compare_gated = [&](const Values &values) {
        auto all = runs("base", baseline_values);
        const auto candidate = runs("candidate", values);
        all.insert(all.end(), candidate.begin(), candidate.end());
        return bench::compare(gain, bench::pair_variants(all, "base"));
    };
    const auto same = compare_gated(baseline_values);
    CHECK(pooled(same.at(0), 1).verdict == Verdict::not_better);
    CHECK(same.at(0).verdict == Verdict::not_better);
    CHECK(same.at(0).deciding_tier == std::optional<std::size_t>{1});
    CHECK(same.at(0).failed_gates == std::vector<std::size_t>{1});
    CHECK(bench::verdict_status(same) == 1);
    const auto report = bench::report_markdown(gain, same, {"Test", {}});
    CHECK(report.find("| candidate | base | **not better** |") != std::string::npos);
    CHECK(report.find("better beyond 10 %") != std::string::npos);
    CHECK(report.find("A gate whose margin reads *better beyond* asks for a gain") != std::string::npos);
    const auto little = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[1] *= 1.05; });
    CHECK(pooled(compare_gated(little).at(0), 1).verdict == Verdict::not_better);
    const auto much = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[1] *= 1.2; });
    const auto passed = compare_gated(much);
    CHECK(pooled(passed.at(0), 1).verdict == Verdict::better);
    CHECK(passed.at(0).verdict == Verdict::equivalent);
    CHECK_FALSE(passed.at(0).deciding_tier);
    CHECK(passed.at(0).failed_gates.empty());
    CHECK(bench::verdict_status(passed) == 0);
    CHECK(bench::report_markdown(gain, passed, {"Test", {}}).find("every gate passes") != std::string::npos);
    const auto fewer = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[1] *= 0.8; });
    const auto lost = compare_gated(fewer);
    CHECK(pooled(lost.at(0), 1).verdict == Verdict::worse);
    CHECK(lost.at(0).verdict == Verdict::worse);
    CHECK(bench::verdict_status(lost) == 1);
    CHECK_THROWS_WITH_AS(bench::with_gate(objective(), "products_per_hour", 0.1, bench::Rule::better, 1),
                         "The gate products_per_hour has a floor, which only the rule not_worse takes",
                         std::invalid_argument);
}

TEST_CASE("under a gate, a difference on another tier is a finding and not the verdict") {
    const auto objective_with_gate = bench::with_gate(objective(), "products_per_hour", 0.01);
    const auto compare_gated = [&](const std::vector<bench::RunValues> &candidate) {
        auto all = runs("base", baseline_values);
        all.insert(all.end(), candidate.begin(), candidate.end());
        return bench::compare(objective_with_gate, bench::pair_variants(all, "base"));
    };
    const auto cuts = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[0] += 2; });
    CHECK(compare_with_baseline({runs("base", baseline_values), runs("cuts", cuts)}).at(0).verdict ==
          bench::Verdict::worse);
    const auto results = compare_gated(runs("cuts", cuts));
    const auto &result = results.at(0);
    CHECK(result.gated);
    CHECK(result.verdict == bench::Verdict::equivalent);
    CHECK_FALSE(result.deciding_tier);
    CHECK(result.failed_gates.empty());
    CHECK(pooled(result, 0).verdict == bench::Verdict::worse);
    CHECK(result.findings == std::vector<std::size_t>{0});
    CHECK(bench::verdict_status(results) == 0);
    const auto report = bench::report_markdown(objective_with_gate, results, {"Test", {}});
    CHECK(report.find("| cuts | base | **equivalent** | every gate equivalent |") != std::string::npos);
    CHECK(report.find("| equivalent, a gate |") != std::string::npos);
    CHECK(report.find("| worse, reported |") != std::string::npos);
    CHECK(report.find("Finding, not the verdict: tier 1, cuts (`cuts`), is **worse**") != std::string::npos);
    CHECK(report.find("`replay cuts 1 ") != std::string::npos);

    const auto more = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[1] *= 1.02; });
    const auto better = compare_gated(runs("more", more));
    CHECK(better.at(0).verdict == bench::Verdict::better);
    CHECK(better.at(0).findings.empty());
    CHECK(bench::verdict_status(better) == 1);
    CHECK(bench::verdict_status(compare_with_baseline({runs("base", baseline_values), runs("more", more)})) ==
          0);
}

TEST_CASE("the rule of three bounds a count no run shows") {
    const auto none = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[0] = 0; });
    const auto results = compare_with_baseline({runs("base", baseline_values), runs("none", none)});
    const auto report = bench::report_markdown(objective(), results, {"Test", {}});
    CHECK(report.find("| `cuts` | 0 of 24 | below 12.5 % of runs (rule of three) |") != std::string::npos);
}

TEST_CASE("run.json keeps the experiment and the builds, and names what it lacks") {
    const bench::RunRecord record{.experiment_file = "a.json",
                                  .experiment_fingerprint = bench::fingerprint("{}"),
                                  .experiment_text = "{\"lab\": \"i4sim\"}\n",
                                  .lab_commit = "abc",
                                  .kinetra_commit = "def-dirty",
                                  .build_type = "Release",
                                  .compiler = "GCC 13",
                                  .jobs = 4,
                                  .hardware_threads = 8,
                                  .started = "2026-12-03T10:00:00Z",
                                  .wall_seconds = 1.5,
                                  .budget_seconds = 60,
                                  .runs = 20};
    const auto read = bench::parse_run_json(bench::run_json(record));
    CHECK(read.experiment_file == record.experiment_file);
    CHECK(read.experiment_fingerprint == record.experiment_fingerprint);
    CHECK(read.experiment_text == record.experiment_text);
    CHECK(read.lab_commit == "abc");
    CHECK(read.kinetra_commit == "def-dirty");
    CHECK(read.build_type == "Release");
    CHECK(read.compiler == "GCC 13");
    CHECK(read.jobs == 4);
    CHECK(read.hardware_threads == 8);
    CHECK(read.started == record.started);
    CHECK(read.wall_seconds == 1.5);
    CHECK(read.budget_seconds == 60);
    CHECK(read.runs == 20);
    CHECK_THROWS_AS(bench::parse_run_json("not json"), std::runtime_error);
    CHECK_THROWS_AS(bench::parse_run_json(R"({"experiment": {"file": "a.json", "text": "{}"}})"),
                    std::runtime_error);
    CHECK(bench::fingerprint("a\r\nb\r\n") == bench::fingerprint("a\nb\n"));
    CHECK(bench::fingerprint("a\nb\n") != bench::fingerprint("a\nc\n"));
}

TEST_CASE("a gate per scenario fails on one scenario's loss that the pooled gate lets through") {
    using bench::Verdict;
    auto all = runs("base", baseline_values);
    const auto candidate =
        runs("candidate", changed([](std::vector<double> &v, std::size_t scenario, std::uint32_t) {
                 v[1] *= scenario == 0 ? 0.83 : 1.3;
             }));
    all.insert(all.end(), candidate.begin(), candidate.end());
    const auto pairings = bench::pair_variants(all, "base");
    const auto pooled_gate =
        bench::with_gate(objective(), "products_per_hour", 0.05, bench::Rule::not_worse, 0);
    CHECK(bench::verdict_status(bench::compare(pooled_gate, pairings)) == 0);

    const auto both =
        bench::with_scenario_gate(pooled_gate, "products_per_hour", 0.05, bench::Rule::not_worse);
    const auto results = bench::compare(both, pairings);
    CHECK(results.at(0).failed_gates.empty());
    CHECK(results.at(0).verdict == Verdict::worse);
    CHECK(results.at(0).deciding_scenario_gate == 0);
    CHECK(bench::verdict_status(results) == 1);
    const auto failing = bench::failing_scenarios(both.scenario_gates.at(0), results.at(0));
    REQUIRE(failing.size() == 1);
    CHECK(failing[0]->scenario == "small");

    const auto large_only = bench::with_scenario_gate(pooled_gate, "products_per_hour", 0.05,
                                                      bench::Rule::not_worse, 0, {"large"});
    CHECK(bench::verdict_status(bench::compare(large_only, pairings)) == 0);
}

TEST_CASE(
    "a gate per scenario leaves out a scenario that made nothing in every run, and needs one to judge") {
    using bench::Verdict;
    const auto no_products_in = [](std::size_t first) {
        return changed([first](std::vector<double> &v, std::size_t scenario, std::uint32_t) {
            if (scenario >= first)
                v[1] = 0;
        });
    };
    const auto gated =
        bench::with_scenario_gate(objective(), "products_per_hour", 0.1, bench::Rule::not_worse);
    const auto judged = [&](std::size_t first) {
        auto all = runs("base", no_products_in(first));
        const auto candidate = runs("candidate", no_products_in(first));
        all.insert(all.end(), candidate.begin(), candidate.end());
        return bench::compare(gated, bench::pair_variants(all, "base"));
    };
    const auto small_only = judged(1);
    CHECK(bench::verdict_status(small_only) == 0);
    CHECK(small_only.at(0).gated);
    CHECK(small_only.at(0).scenario_gate_verdicts.at(0) == Verdict::not_worse);
    const auto report = bench::report_markdown(gated, small_only, {"Test", {}});
    CHECK(report.find("\nGate per scenario, products (`products_per_hour`), higher is better, margin not "
                      "worse: below max(0 per "
                      "run, 10 % of the baseline):\n") != std::string::npos);
    CHECK(report.find("| left out, zero in every run |") != std::string::npos);

    const auto none = judged(0);
    CHECK(none.at(0).verdict == Verdict::inconclusive);
    CHECK_FALSE(none.at(0).scenario_gate_verdicts.at(0));
    CHECK(none.at(0).failed_scenario_gates == std::vector<std::size_t>{0});
    CHECK(bench::failing_scenarios(gated.scenario_gates.at(0), none.at(0)).empty());
    CHECK(bench::verdict_status(none) == 3);
    CHECK(bench::report_markdown(gated, none, {"Test", {}})
              .find("products per scenario, a gate: no scenario to judge") != std::string::npos);
}

TEST_CASE("a gate per scenario orders several candidates by the scenario that is hardest to call") {
    const auto split = changed([](std::vector<double> &v, std::size_t scenario, std::uint32_t seed) {
        v[1] *= scenario == 0 ? 1.3 : seed % 2 == 0 ? 1.02 : 0.98;
    });
    const auto steady = changed([](std::vector<double> &v, std::size_t, std::uint32_t seed) {
        v[1] *= seed % 6 == 0 ? 0.985 : 1.02;
    });
    auto all = runs("base", baseline_values);
    for (const auto &candidate : {runs("split", split), runs("steady", steady)})
        all.insert(all.end(), candidate.begin(), candidate.end());
    const auto gated =
        bench::with_scenario_gate(objective(), "products_per_hour", 0.05, bench::Rule::not_worse);
    const auto results = bench::compare(gated, bench::pair_variants(all, "base"));
    REQUIRE(results.size() == 2);
    const auto row = [&](std::size_t candidate, std::string_view scenario, std::size_t metric) {
        const auto &rows = results[candidate].rows;
        return *std::find_if(rows.begin(), rows.end(), [&](const bench::ComparisonRow &entry) {
            return entry.scenario == scenario && entry.metric == metric;
        });
    };
    CHECK(row(0, "small", 1).p_value < row(1, "small", 1).p_value);
    CHECK(row(1, "small", 1).p_value < row(0, "large", 1).p_value);
    for (const std::string scenario : {"small", "large"}) {
        CAPTURE(scenario);
        CHECK(row(0, scenario, 1).confidence == doctest::Approx(0.95));
        CHECK(row(1, scenario, 1).confidence == doctest::Approx(0.975));
        CHECK(row(1, scenario, 2).confidence == doctest::Approx(0.95));
    }
    CHECK(bench::verdict_status(results) == 0);
    const auto report = bench::report_markdown(gated, results, {"Test", {}});
    CHECK(report.find("A gate *per scenario* judges each of its scenarios by itself") != std::string::npos);
    CHECK(report.find(" at 97.5 % |") != std::string::npos);
}

TEST_CASE("a clear loss under one gate per scenario decides before an open one, and both are named") {
    using bench::Verdict;
    const auto candidate = changed([](std::vector<double> &v, std::size_t scenario, std::uint32_t seed) {
        v[0] += seed % 2 == 0 ? 1 : -1;
        if (scenario == 1)
            v[1] *= 0.8;
    });
    auto all = runs("base", baseline_values);
    const auto changed_runs = runs("candidate", candidate);
    all.insert(all.end(), changed_runs.begin(), changed_runs.end());
    const auto gated = bench::with_scenario_gate(
        bench::with_scenario_gate(objective(), "cuts", 0.01, bench::Rule::not_worse), "products_per_hour",
        0.05, bench::Rule::not_worse);
    const auto results = bench::compare(gated, bench::pair_variants(all, "base"));
    const auto &result = results.at(0);
    CHECK(result.scenario_gate_verdicts.at(0) == Verdict::inconclusive);
    CHECK(result.scenario_gate_verdicts.at(1) == Verdict::worse);
    CHECK(result.verdict == Verdict::worse);
    CHECK(result.deciding_scenario_gate == 1);
    CHECK(result.failed_scenario_gates == std::vector<std::size_t>{0, 1});
    CHECK(bench::verdict_status(results) == 1);
    const auto report = bench::report_markdown(gated, results, {"Test", {}});
    CHECK(
        report.find("products per scenario, a gate: large (worse, -20.0 %); also cuts per scenario, a gate: "
                    "small (inconclusive") != std::string::npos);
    CHECK(report.find("worst seed per scenario in `products_per_hour`") != std::string::npos);

    const auto csv = bench::comparison_csv(gated, results);
    CHECK(csv.find(",509.583333333,worse,") != std::string::npos);
}

TEST_CASE("a gate per scenario is refused twice on a metric, under at_most and on an unknown metric") {
    const auto once = bench::with_scenario_gate(objective(), "cuts", 0.1);
    CHECK_THROWS_WITH_AS(bench::with_scenario_gate(once, "cuts", 0.2),
                         "The gate cuts per scenario is given twice", std::invalid_argument);
    CHECK_THROWS_WITH_AS(
        bench::with_scenario_gate(objective(), "cuts", 0, bench::Rule::at_most),
        "The gate cuts under the rule at_most already holds in every run, so not per scenario",
        std::invalid_argument);
    CHECK_THROWS_AS(bench::with_scenario_gate(objective(), "absent", 0.1), std::invalid_argument);
    CHECK_THROWS_AS(bench::with_scenario_gate(objective(), "cuts", -0.1), std::invalid_argument);
    CHECK(bench::with_gate(once, "cuts", 0.1).has_gates());
}

namespace {
std::vector<bench::Pairing> paired(const Values &baseline, const std::vector<Values> &candidates,
                                   std::uint32_t seeds = 12) {
    auto all = runs("base", baseline, seeds);
    for (std::size_t c = 0; c < candidates.size(); ++c) {
        const auto list = runs("candidate-" + std::to_string(c + 1), candidates[c], seeds);
        all.insert(all.end(), list.begin(), list.end());
    }
    return bench::pair_variants(all, "base");
}

std::vector<std::string> failing_names(const bench::Objective &objective,
                                       const bench::CandidateResult &result) {
    std::vector<std::string> names;
    for (const auto *row : bench::failing_scenarios(objective.scenario_gates.at(0), result))
        names.push_back(row->scenario);
    return names;
}

const bench::ComparisonRow &scenario_row_of(const bench::CandidateResult &result, std::string_view scenario,
                                            std::size_t metric) {
    return *std::find_if(result.rows.begin(), result.rows.end(), [&](const bench::ComparisonRow &row) {
        return row.scenario == scenario && row.metric == metric;
    });
}
}

TEST_CASE("a gate per scenario judges each scenario as if it were the experiment's only one") {
    const auto gated =
        bench::with_scenario_gate(objective(), "products_per_hour", 0.05, bench::Rule::not_worse);
    const auto pairings = paired(
        baseline_values, {changed([](std::vector<double> &v, std::size_t scenario, std::uint32_t seed) {
            v[1] *= scenario == 0 ? (seed % 4 == 0 ? 0.90 : 1.01) : (seed % 3 == 0 ? 0.97 : 1.04);
        })});
    const auto together = bench::compare(gated, pairings);
    for (std::size_t s = 0; s < 2; ++s) {
        auto alone = pairings;
        alone[0].scenarios = {pairings[0].scenarios[s]};
        alone[0].pairs = {pairings[0].pairs[s]};
        const auto single = bench::compare(gated, alone);
        const auto &expected = scenario_row_of(single.at(0), alone[0].scenarios[0], 1);
        const auto &row = scenario_row_of(together.at(0), alone[0].scenarios[0], 1);
        CAPTURE(row.scenario);
        CHECK(row.confidence == doctest::Approx(0.95));
        CHECK(row.verdict == expected.verdict);
        REQUIRE(row.interval);
        REQUIRE(expected.interval);
        CHECK(row.interval->low == expected.interval->low);
        CHECK(row.interval->high == expected.interval->high);
    }
}

TEST_CASE("a gate per scenario leaves nothing out when only one side is zero in every run") {
    using bench::Verdict;
    const auto nothing_made_in_small =
        changed([](std::vector<double> &v, std::size_t scenario, std::uint32_t) {
            if (scenario == 0)
                v[1] = 0;
        });
    const auto products =
        bench::with_scenario_gate(objective(), "products_per_hour", 0.05, bench::Rule::not_worse);
    const auto lost = bench::compare(products, paired(baseline_values, {nothing_made_in_small}));
    CHECK(lost.at(0).verdict == Verdict::worse);
    CHECK(failing_names(products, lost.at(0)) == std::vector<std::string>{"small"});
    const auto gained = bench::compare(products, paired(nothing_made_in_small, {baseline_values}));
    CHECK(bench::verdict_status(gained) == 0);
    CHECK(scenario_row_of(gained.at(0), "small", 1).verdict == Verdict::not_worse);

    const auto cuts_in_small = [](double cuts) {
        return changed([cuts](std::vector<double> &v, std::size_t scenario, std::uint32_t) {
            if (scenario == 0)
                v[0] = cuts;
        });
    };
    const auto cuts = bench::with_scenario_gate(objective(), "cuts", 0.05, bench::Rule::not_worse);
    const auto first_cuts = bench::compare(cuts, paired(cuts_in_small(0), {cuts_in_small(1)}));
    CHECK(first_cuts.at(0).verdict == Verdict::worse);
    CHECK(failing_names(cuts, first_cuts.at(0)) == std::vector<std::string>{"small"});
}

TEST_CASE("a scenario left out of a gate does not weigh in the correction for several candidates") {
    const auto cuts_in_large = [](const std::function<double(std::uint32_t)> &more) {
        return changed([more](std::vector<double> &v, std::size_t scenario, std::uint32_t seed) {
            v[0] = scenario == 0 ? 0 : 5 + more(seed);
        });
    };
    const auto base = cuts_in_large([](std::uint32_t) { return 0.0; });
    const auto unclear = cuts_in_large([](std::uint32_t seed) { return seed % 2 == 0 ? 0.1 : -0.1; });
    const auto clear = cuts_in_large([](std::uint32_t seed) { return seed % 2 == 0 ? -1.0 : -1.1; });
    const auto gated = bench::with_scenario_gate(objective(), "cuts", 0.1, bench::Rule::not_worse);
    const auto results = bench::compare(gated, paired(base, {unclear, clear}));
    CHECK(scenario_row_of(results.at(0), "large", 0).confidence == doctest::Approx(0.95));
    CHECK(scenario_row_of(results.at(1), "large", 0).confidence == doctest::Approx(0.975));
}

TEST_CASE("a gate per scenario takes its bound from each scenario's own baseline") {
    const auto losing = [](double small, double large) {
        return std::vector<Values>{
            changed([small, large](std::vector<double> &v, std::size_t scenario, std::uint32_t) {
                v[1] *= 1 - (scenario == 0 ? small : large);
            })};
    };
    const auto failing = [&](double floor, double small, double large) {
        const auto gated =
            bench::with_scenario_gate(objective(), "products_per_hour", 0.05, bench::Rule::not_worse, floor);
        return failing_names(gated,
                             bench::compare(gated, paired(baseline_values, losing(small, large))).at(0));
    };
    using Names = std::vector<std::string>;
    CHECK(failing(0, 0.04, 0.04).empty());
    CHECK(failing(0, 0.06, 0.04) == Names{"small"});
    CHECK(failing(0, 0.04, 0.06) == Names{"large"});
    CHECK(failing(0, 0.06, 0.06) == Names{"small", "large"});
    CHECK(failing(10, 0.08, 0.04).empty());
    CHECK(failing(10, 0.08, 0.08) == Names{"large"});
    CHECK(failing(10, 0.12, 0.04) == Names{"small"});
}

TEST_CASE("a gate per scenario under better or equivalent needs it in every scenario") {
    using bench::Verdict;
    const auto gaining = [](double small, double large) {
        return std::vector<Values>{
            changed([small, large](std::vector<double> &v, std::size_t scenario, std::uint32_t) {
                v[1] *= 1 + (scenario == 0 ? small : large);
            })};
    };
    const auto verdict = [&](bench::Rule rule, double small, double large) {
        const auto gated = bench::with_scenario_gate(objective(), "products_per_hour", 0.05, rule);
        const auto results = bench::compare(gated, paired(baseline_values, gaining(small, large)));
        CHECK(bench::verdict_status(results) == (results.at(0).failed_scenario_gates.empty() ? 0 : 1));
        return results.at(0).verdict;
    };
    CHECK(verdict(bench::Rule::better, 0.1, 0.1) == Verdict::equivalent);
    CHECK(verdict(bench::Rule::better, 0.1, 0.04) == Verdict::not_better);
    CHECK(verdict(bench::Rule::better, 0.04, 0.1) == Verdict::not_better);
    CHECK(verdict(bench::Rule::better, 0.1, -0.1) == Verdict::worse);
    CHECK(verdict(bench::Rule::equivalent, 0.04, -0.04) == Verdict::equivalent);
    CHECK(verdict(bench::Rule::equivalent, 0.1, 0) == Verdict::better);
    CHECK(verdict(bench::Rule::equivalent, 0.1, -0.1) == Verdict::worse);
}

TEST_CASE("a gate per scenario needs ten pairs in a scenario to pass") {
    const auto gated =
        bench::with_scenario_gate(objective(), "products_per_hour", 0.05, bench::Rule::not_worse);
    const auto few = bench::compare(gated, paired(baseline_values, {baseline_values}, 9));
    CHECK(few.at(0).verdict == bench::Verdict::inconclusive);
    CHECK(failing_names(gated, few.at(0)) == std::vector<std::string>{"small", "large"});
    CHECK(bench::verdict_status(few) == 3);
    const auto enough = bench::compare(gated, paired(baseline_values, {baseline_values}, 10));
    CHECK(bench::verdict_status(enough) == 0);
}

TEST_CASE("a pooled gate keeps its judgement beside a gate per scenario on the same metric") {
    const auto pairings =
        paired(baseline_values, {changed([](std::vector<double> &v, std::size_t, std::uint32_t seed) {
                   v[1] *= seed % 2 == 0 ? 0.97 : 0.98;
               })});
    const auto pooled_gate =
        bench::with_gate(objective(), "products_per_hour", 0.01, bench::Rule::not_worse, 0);
    const auto both =
        bench::with_scenario_gate(pooled_gate, "products_per_hour", 0.05, bench::Rule::not_worse);
    const auto before = bench::compare(pooled_gate, pairings), after = bench::compare(both, pairings);
    const auto &expected = pooled(before.at(0), 1), &row = pooled(after.at(0), 1);
    CHECK(row.verdict == expected.verdict);
    CHECK(row.margin == expected.margin);
    REQUIRE(row.interval);
    REQUIRE(expected.interval);
    CHECK(row.interval->low == expected.interval->low);
    CHECK(row.interval->high == expected.interval->high);
    CHECK(after.at(0).verdict == bench::Verdict::worse);
    CHECK(after.at(0).failed_gates == std::vector<std::size_t>{1});
    CHECK(after.at(0).failed_scenario_gates.empty());
    CHECK(bench::verdict_status(after) == 1);
}

TEST_CASE("pooled gates and gates per scenario are read in the order the experiment gives them") {
    using bench::Verdict;
    const auto pairings =
        paired(baseline_values, {changed([](std::vector<double> &v, std::size_t scenario, std::uint32_t) {
                   if (scenario == 0)
                       v[1] *= 0.8;
                   v[2] *= 0.5;
               })});
    const auto waiting_first = bench::with_scenario_gate(bench::with_gate(objective(), "waiting_s", 0.2),
                                                         "products_per_hour", 0.05, bench::Rule::not_worse);
    CHECK(bench::compare(waiting_first, pairings).at(0).verdict == Verdict::better);
    const auto products_first = bench::with_gate(
        bench::with_scenario_gate(objective(), "products_per_hour", 0.05, bench::Rule::not_worse),
        "waiting_s", 0.2);
    CHECK(bench::compare(products_first, pairings).at(0).verdict == Verdict::worse);
}

TEST_CASE("the verdict, the report and the exit code name the first gate that decides, of either kind") {
    using bench::Verdict;
    const auto pairings = paired(
        baseline_values, {changed([](std::vector<double> &v, std::size_t scenario, std::uint32_t seed) {
            v[0] += seed % 2 == 0 ? 1 : -1;
            if (scenario == 0)
                v[1] *= 0.8;
            v[2] *= 0.5;
        })});
    const auto each = [](bench::Objective gated, std::string_view metric) {
        return bench::with_scenario_gate(std::move(gated), metric, 0.05, bench::Rule::not_worse);
    };
    const auto products_first = bench::with_gate(each(objective(), "products_per_hour"), "waiting_s", 0.2);
    const auto loss = bench::compare(products_first, pairings);
    CHECK(loss.at(0).deciding_scenario_gate == 0);
    CHECK_FALSE(loss.at(0).deciding_tier);
    CHECK(loss.at(0).failed_gates == std::vector<std::size_t>{2});
    CHECK(bench::verdict_status(loss) == 1);
    const auto report = bench::report_markdown(products_first, loss, {"Test", {}});
    CHECK(report.find("| **worse** | products per scenario, a gate: small (worse, -20.0 %); also not "
                      "equivalent: tier 3, waiting (better) |") != std::string::npos);
    CHECK(report.find("worst seed per scenario in `products_per_hour`") != std::string::npos);

    const auto open_first = bench::with_gate(each(objective(), "cuts"), "speed", 0.01);
    const auto open = bench::compare(open_first, pairings);
    CHECK(open.at(0).verdict == Verdict::inconclusive);
    CHECK(open.at(0).deciding_scenario_gate == 0);
    CHECK(bench::verdict_status(open) == 3);

    const auto two_open =
        each(bench::with_gate(each(objective(), "cuts"), "cuts", 0.05, bench::Rule::not_worse), "speed");
    const auto scenario_open = bench::compare(two_open, pairings);
    CHECK(scenario_open.at(0).deciding_scenario_gate == 0);
    CHECK_FALSE(scenario_open.at(0).deciding_tier);
    CHECK(scenario_open.at(0).failed_gates == std::vector<std::size_t>{0});
    const auto pooled_open = bench::compare(
        each(bench::with_gate(objective(), "cuts", 0.05, bench::Rule::not_worse), "cuts"), pairings);
    CHECK(pooled_open.at(0).deciding_tier == 0);
    CHECK_FALSE(pooled_open.at(0).deciding_scenario_gate);
}

namespace {
std::vector<bench::CandidateResult> cuts_judged(const bench::Objective &gated, const Values &before,
                                                const Values &after, std::uint32_t seeds = 12) {
    return bench::compare(gated, paired(before, {after}, seeds));
}

Values cuts_in_small(const std::function<double(std::uint32_t)> &cuts) {
    return changed([cuts](std::vector<double> &v, std::size_t scenario, std::uint32_t seed) {
        v[0] = scenario == 0 ? cuts(seed) : 5;
    });
}

Values cuts_everywhere(const std::function<double(std::uint32_t)> &cuts) {
    return changed([cuts](std::vector<double> &v, std::size_t, std::uint32_t seed) { v[0] = cuts(seed); });
}

double none(std::uint32_t) {
    return 0;
}
double one_each(std::uint32_t) {
    return 1;
}
double one_in_a_single_run(std::uint32_t seed) {
    return seed == 1 ? 1 : 0;
}

struct CountGate {
    bench::Rule rule;
    double margin, floor;
};
constexpr CountGate relative{bench::Rule::not_worse, 0.1, 0}, with_floor{bench::Rule::not_worse, 0, 1.5},
    same{bench::Rule::equivalent, 0.1, 0}, gain{bench::Rule::better, 0.1, 0};
}

TEST_CASE("a count that is best at zero and stays zero passes not worse and equivalent, never better") {
    using bench::Verdict;
    const auto verdicts = [](const CountGate &gate, const Values &before, const Values &after) {
        const auto each =
            bench::with_scenario_gate(objective(), "cuts", gate.margin, gate.rule, gate.floor, {"small"});
        const auto pooled_gate = bench::with_gate(objective(), "cuts", gate.margin, gate.rule, gate.floor);
        const auto by_scenario = cuts_judged(each, before, after);
        const auto together = cuts_judged(pooled_gate, before, after);
        CHECK(bench::verdict_status(by_scenario) == bench::verdict_status(together));
        const auto verdict = scenario_row_of(by_scenario.at(0), "small", 0).verdict;
        CHECK(verdict == pooled(together.at(0), 0).verdict);
        return std::pair{verdict, bench::verdict_status(by_scenario)};
    };
    using Judged = std::pair<std::optional<Verdict>, int>;
    const auto clean = cuts_everywhere(none), each_run = cuts_everywhere(one_each),
               single = cuts_everywhere(one_in_a_single_run);
    CHECK(verdicts(relative, clean, clean) == Judged{Verdict::not_worse, 0});
    CHECK(verdicts(with_floor, clean, clean) == Judged{Verdict::not_worse, 0});
    CHECK(verdicts(same, clean, clean) == Judged{Verdict::equivalent, 0});
    CHECK(verdicts(gain, clean, clean) == Judged{Verdict::not_better, 1});

    CHECK(verdicts(relative, clean, each_run) == Judged{Verdict::worse, 1});
    CHECK(verdicts(with_floor, clean, each_run) == Judged{Verdict::not_worse, 0});
    CHECK(verdicts(same, clean, each_run) == Judged{Verdict::worse, 1});
    CHECK(verdicts(gain, clean, each_run) == Judged{Verdict::worse, 1});
    CHECK(verdicts(relative, clean, single) == Judged{Verdict::inconclusive, 3});
    CHECK(verdicts(with_floor, clean, single) == Judged{Verdict::not_worse, 0});
    CHECK(verdicts(same, clean, single) == Judged{Verdict::inconclusive, 3});

    CHECK(verdicts(relative, each_run, clean) == Judged{Verdict::not_worse, 0});
    CHECK(verdicts(gain, each_run, clean) == Judged{Verdict::better, 0});

    const auto limit = bench::with_gate(objective(), "cuts", 0, bench::Rule::at_most, 0, 0);
    CHECK(bench::verdict_status(cuts_judged(limit, clean, clean)) == 0);
    CHECK(bench::verdict_status(cuts_judged(limit, clean, single)) == 1);
}

TEST_CASE("a scenario that stays at zero lets the other scenarios decide, and needs ten pairs itself") {
    using bench::Verdict;
    const auto each =
        bench::with_scenario_gate(objective(), "cuts", relative.margin, relative.rule, relative.floor);
    const auto clean = cuts_in_small(none);
    const auto more_in_large = changed(
        [](std::vector<double> &v, std::size_t scenario, std::uint32_t) { v[0] = scenario == 0 ? 0 : 6; });
    CHECK(bench::verdict_status(cuts_judged(each, clean, clean)) == 0);
    const auto worse = cuts_judged(each, clean, more_in_large);
    CHECK(worse.at(0).verdict == Verdict::worse);
    CHECK(failing_names(each, worse.at(0)) == std::vector<std::string>{"large"});
    const auto few = cuts_judged(each, clean, clean, 9);
    CHECK(few.at(0).verdict == Verdict::inconclusive);
    CHECK(failing_names(each, few.at(0)) == std::vector<std::string>{"small", "large"});

    const auto better = bench::with_scenario_gate(objective(), "cuts", gain.margin, gain.rule);
    const auto fewer_in_large = changed(
        [](std::vector<double> &v, std::size_t scenario, std::uint32_t) { v[0] = scenario == 0 ? 0 : 2; });
    const auto half = cuts_judged(better, clean, fewer_in_large);
    CHECK(half.at(0).verdict == Verdict::not_better);
    CHECK(failing_names(better, half.at(0)) == std::vector<std::string>{"small"});
}

TEST_CASE("a metric that is not defined at zero is left out there, also where lower is better") {
    auto turning = objective();
    turning.metrics[2].pooling = bench::Pooling::log_ratio_where_defined;
    turning.metrics[2].continuity = 0.001;
    const auto still = [](double share) {
        return changed([share](std::vector<double> &v, std::size_t scenario, std::uint32_t) {
            v[2] *= scenario == 0 ? 0 : share;
        });
    };
    const auto gated = bench::with_scenario_gate(turning, "waiting_s", 0.1, bench::Rule::better);
    const auto results = bench::compare(gated, paired(still(1), {still(0.5)}));
    CHECK_FALSE(scenario_row_of(results.at(0), "small", 2).verdict);
    CHECK(bench::verdict_status(results) == 0);
    const auto nothing = bench::compare(gated, paired(still(0), {still(0)}));
    CHECK(nothing.at(0).verdict == bench::Verdict::inconclusive);
}

namespace {
Values waiting(double small, double large) {
    return changed([small, large](std::vector<double> &v, std::size_t scenario, std::uint32_t) {
        v[2] = scenario == 0 ? small : large;
    });
}

bench::Objective waiting_zero_is_none(bool none) {
    auto declared = objective();
    declared.metrics[2].zero_is_none = none;
    return declared;
}
}

TEST_CASE("zero in every run passes a gate only where the metric declares that its zero means none") {
    using bench::Verdict;
    using Judged = std::pair<std::optional<Verdict>, int>;
    const auto judged = [](bool none, const CountGate &gate) {
        const auto declared = waiting_zero_is_none(none);
        const auto nothing = paired(waiting(0, 0), {waiting(0, 0)});
        const auto pooled_gate = bench::compare(
            bench::with_gate(declared, "waiting_s", gate.margin, gate.rule, gate.floor), nothing);
        const auto each = bench::compare(
            bench::with_scenario_gate(declared, "waiting_s", gate.margin, gate.rule, gate.floor), nothing);
        CHECK(bench::verdict_status(pooled_gate) == bench::verdict_status(each));
        CHECK(pooled(pooled_gate.at(0), 2).verdict == scenario_row_of(each.at(0), "small", 2).verdict);
        return Judged{pooled(pooled_gate.at(0), 2).verdict, bench::verdict_status(pooled_gate)};
    };
    for (const auto &gate : {relative, with_floor, same, gain}) {
        CAPTURE(int(gate.rule));
        CHECK(judged(false, gate) == Judged{std::nullopt, 3});
    }
    CHECK(judged(true, relative) == Judged{Verdict::not_worse, 0});
    CHECK(judged(true, with_floor) == Judged{Verdict::not_worse, 0});
    CHECK(judged(true, same) == Judged{Verdict::equivalent, 0});
    CHECK(judged(true, gain) == Judged{Verdict::not_better, 1});
}

TEST_CASE("a scenario without a measurement on either side leaves a gate to the other scenarios") {
    const auto undeclared = waiting_zero_is_none(false);
    const auto pooled_gate = bench::with_gate(undeclared, "waiting_s", 0.1, bench::Rule::not_worse);
    const auto each = bench::with_scenario_gate(undeclared, "waiting_s", 0.1, bench::Rule::not_worse);
    for (const auto &gated : {pooled_gate, each}) {
        CHECK(bench::verdict_status(bench::compare(gated, paired(waiting(0, 9), {waiting(0, 9)}))) == 0);
        CHECK(bench::verdict_status(bench::compare(gated, paired(waiting(0, 9), {waiting(0, 12)}))) == 1);
    }
    const auto results = bench::compare(each, paired(waiting(0, 9), {waiting(0, 9)}));
    CHECK_FALSE(scenario_row_of(results.at(0), "small", 2).verdict);
}

namespace {
void check_measured_on_one_side(bench::Pooling pooling) {
    using bench::Verdict;
    const auto measured = waiting(10, 9), lost_in_small = waiting(0, 9), lost = waiting(0, 0);
    const std::vector<std::pair<Values, Values>> sides{
        {measured, lost_in_small}, {lost_in_small, measured}, {measured, lost}, {lost, measured}};
    for (const auto &gate : {relative, with_floor, same, gain, CountGate{bench::Rule::not_worse, 0, 50}})
        for (std::size_t k = 0; k < sides.size(); ++k) {
            CAPTURE(int(pooling));
            CAPTURE(int(gate.rule));
            CAPTURE(k);
            auto undeclared = waiting_zero_is_none(false);
            undeclared.metrics[2].pooling = pooling;
            undeclared.metrics[2].continuity = 0.001;
            const auto pairings = paired(sides[k].first, {sides[k].second});
            const auto together = bench::compare(
                bench::with_gate(undeclared, "waiting_s", gate.margin, gate.rule, gate.floor), pairings);
            CHECK(pooled(together.at(0), 2).verdict == Verdict::inconclusive);
            CHECK(bench::verdict_status(together) == 3);
            const auto each = bench::compare(bench::with_scenario_gate(undeclared, "waiting_s", gate.margin,
                                                                       gate.rule, gate.floor, {"small"}),
                                             pairings);
            CHECK(scenario_row_of(each.at(0), "small", 2).verdict == Verdict::inconclusive);
            CHECK(bench::verdict_status(each) == 3);
        }
}
}

TEST_CASE(
    "a metric measured on one side alone is inconclusive where less is better, pooled as a difference") {
    check_measured_on_one_side(bench::Pooling::difference);
}

TEST_CASE("a metric measured on one side alone is inconclusive where less is better, pooled as a log ratio") {
    check_measured_on_one_side(bench::Pooling::log_ratio);
}

TEST_CASE("a metric measured on one side alone is inconclusive where less is better, pooled as a log ratio "
          "where it is defined") {
    check_measured_on_one_side(bench::Pooling::log_ratio_where_defined);
}

TEST_CASE("a metric whose zero means none and that the candidate alone does not measure passes where less is "
          "better") {
    const auto declared = bench::with_gate(waiting_zero_is_none(true), "waiting_s", 0.1, bench::Rule::better);
    CHECK(bench::verdict_status(bench::compare(declared, paired(waiting(10, 9), {waiting(0, 0)}))) == 0);
}

TEST_CASE("a limit holds only where the candidate measured, unless its zero means none") {
    const auto status = [](bool none, const Values &before, const Values &after) {
        return bench::verdict_status(bench::compare(
            bench::with_gate(waiting_zero_is_none(none), "waiting_s", 0, bench::Rule::at_most, 0, 10),
            paired(before, {after})));
    };
    CHECK(status(false, waiting(9, 9), waiting(9, 9)) == 0);
    CHECK(status(false, waiting(0, 9), waiting(0, 9)) == 0);
    CHECK(status(false, waiting(0, 0), waiting(9, 9)) == 0);
    CHECK(status(false, waiting(9, 9), waiting(0, 9)) == 3);
    CHECK(status(false, waiting(9, 9), waiting(0, 11)) == 1);
    CHECK(status(false, waiting(0, 0), waiting(0, 0)) == 3);
    CHECK(status(true, waiting(9, 9), waiting(0, 9)) == 0);
    CHECK(status(true, waiting(0, 0), waiting(0, 0)) == 0);
}

namespace {
std::vector<bench::Pairing> waiting_with_data(const Values &baseline, bool baseline_data,
                                              const Values &candidate, bool candidate_data) {
    auto all = runs("base", baseline);
    for (auto &run : all)
        if (!baseline_data && run.scenario == "small")
            run.without_data = {2};
    for (auto run : runs("candidate-1", candidate)) {
        if (!candidate_data && run.scenario == "small")
            run.without_data = {2};
        all.push_back(run);
    }
    return bench::pair_variants(all, "base");
}
}

TEST_CASE("a metric whose zero means none is judged by it only in a scenario whose runs held data") {
    using bench::Verdict;
    const auto declared = waiting_zero_is_none(true);
    const auto each = [&](const CountGate &gate) {
        return bench::with_scenario_gate(declared, "waiting_s", gate.margin, gate.rule, gate.floor,
                                         {"small"});
    };
    const auto judged = [&](const CountGate &gate, const std::vector<bench::Pairing> &pairings) {
        const auto results = bench::compare(each(gate), pairings);
        return std::pair{scenario_row_of(results.at(0), "small", 2).verdict, bench::verdict_status(results)};
    };
    using Judged = std::pair<std::optional<Verdict>, int>;
    const auto some = waiting(10, 9), none = waiting(0, 9);
    CHECK(judged(gain, waiting_with_data(some, true, none, true)) == Judged{Verdict::better, 0});
    CHECK(judged(gain, waiting_with_data(some, true, none, false)) == Judged{Verdict::inconclusive, 3});
    CHECK(judged(relative, waiting_with_data(none, true, none, true)) == Judged{Verdict::not_worse, 0});
    CHECK(judged(relative, waiting_with_data(none, false, none, false)) == Judged{std::nullopt, 3});
    CHECK(judged(relative, waiting_with_data(none, true, none, false)) == Judged{Verdict::inconclusive, 3});
    CHECK(judged(relative, waiting_with_data(none, false, none, true)) == Judged{Verdict::inconclusive, 3});

    const auto pooled_status = [&](bool candidate_data) {
        const auto gated = bench::with_gate(declared, "waiting_s", 0.1, bench::Rule::better);
        return bench::verdict_status(
            bench::compare(gated, waiting_with_data(some, true, waiting(0, 1), candidate_data)));
    };
    CHECK(pooled_status(true) == 0);
    CHECK(pooled_status(false) == 3);
    const auto limit_status = [&](bool candidate_data) {
        const auto gated = bench::with_gate(declared, "waiting_s", 0, bench::Rule::at_most, 0, 10);
        return bench::verdict_status(
            bench::compare(gated, waiting_with_data(some, true, none, candidate_data)));
    };
    CHECK(limit_status(true) == 0);
    CHECK(limit_status(false) == 3);
}

TEST_CASE("the report says why a gate without a measurement does not pass") {
    const auto undeclared = waiting_zero_is_none(false);
    const auto pooled_gate = bench::with_gate(undeclared, "waiting_s", 0.1, bench::Rule::not_worse);
    const auto nothing = bench::compare(pooled_gate, paired(waiting(0, 0), {waiting(0, 0)}));
    const auto nothing_report = bench::report_markdown(pooled_gate, nothing, {"Test", {}});
    CHECK(nothing_report.find("| **inconclusive** | tier 3, waiting, a gate |") != std::string::npos);
    CHECK(nothing_report.find("| left out, a gate |") != std::string::npos);
    CHECK(nothing_report.find("Tier 3 says nothing: `waiting_s` is zero in every run on both sides") !=
          std::string::npos);

    const auto lost = paired(waiting(10, 9), {waiting(0, 9)});
    const auto lost_report =
        bench::report_markdown(pooled_gate, bench::compare(pooled_gate, lost), {"Test", {}});
    CHECK(lost_report.find(
              "Tier 3 cannot pass: `waiting_s` is zero in every run on one side alone in small,") !=
          std::string::npos);
    const auto each = bench::with_scenario_gate(undeclared, "waiting_s", 0.1, bench::Rule::not_worse);
    CHECK(bench::report_markdown(each, bench::compare(each, lost), {"Test", {}})
              .find("| inconclusive, zero in every run on one side |") != std::string::npos);

    const auto no_gate = bench::compare(undeclared, paired(waiting(0, 0), {waiting(0, 0)}));
    CHECK(no_gate.at(0).verdict == bench::Verdict::equivalent);
    CHECK_FALSE(pooled(no_gate.at(0), 2).verdict);
}

TEST_CASE("the report says that a limit cannot pass only where the candidate measured nothing") {
    const auto gated =
        bench::with_gate(waiting_zero_is_none(false), "waiting_s", 0, bench::Rule::at_most, 0, 10);
    const auto report = [&](const Values &before, const Values &after) {
        return bench::report_markdown(gated, bench::compare(gated, paired(before, {after})), {"Test", {}});
    };
    const auto passed = report(waiting(0, 0), waiting(9, 9));
    CHECK(passed.find("| **equivalent** | every gate passes |") != std::string::npos);
    CHECK(passed.find("cannot pass") == std::string::npos);
    const auto lost = report(waiting(9, 9), waiting(0, 9));
    CHECK(lost.find("| **inconclusive** | tier 3, waiting, a gate |") != std::string::npos);
    CHECK(lost.find("Tier 3 cannot pass: `waiting_s` is zero in every run on one side alone in small,") !=
          std::string::npos);
}

TEST_CASE("the report says that a tier was left out only where no gate decides") {
    const auto report = [](const bench::Objective &judged) {
        return bench::report_markdown(judged, bench::compare(judged, paired(waiting(0, 0), {waiting(0, 0)})),
                                      {"Test", {}});
    };
    const auto undeclared = waiting_zero_is_none(false);
    CHECK(report(bench::with_gate(undeclared, "cuts", 0.1)).find("| every gate equivalent |") !=
          std::string::npos);
    CHECK(report(undeclared).find("| every tier equivalent or left out |") != std::string::npos);
}

TEST_CASE(
    "the report says that a metric pooled where its log ratio is defined is left out at zero, even when "
    "its zero means none") {
    auto turning = waiting_zero_is_none(true);
    turning.metrics[2].pooling = bench::Pooling::log_ratio_where_defined;
    turning.metrics[2].continuity = 0.001;
    const auto gated = bench::with_gate(turning, "waiting_s", 0.1, bench::Rule::not_worse);
    const auto results = bench::compare(gated, paired(waiting(0, 0), {waiting(0, 0)}));
    CHECK_FALSE(pooled(results.at(0), 2).verdict);
    CHECK(results.at(0).verdict == bench::Verdict::inconclusive);
    CHECK(
        bench::report_markdown(gated, results, {"Test", {}})
            .find("so is a metric pooled by its log ratio where that is defined, which it is not at zero.") !=
        std::string::npos);
}

TEST_CASE("a report without tiers has no empty table, and a gate per scenario is not called descriptive") {
    auto no_tiers = objective();
    no_tiers.tiers.clear();
    const auto gated =
        bench::with_scenario_gate(std::move(no_tiers), "products_per_hour", 0.05, bench::Rule::not_worse);
    const auto report = bench::report_markdown(
        gated, bench::compare(gated, paired(baseline_values, {baseline_values})), {"Test", {}});
    CHECK(report.find("| Tier |") == std::string::npos);
    CHECK(report.find("| Scenario | Metric |") == std::string::npos);
    CHECK(report.find("Gate per scenario, products") != std::string::npos);
    const auto descriptive = report.find("Descriptive, never decisive");
    REQUIRE(descriptive != std::string::npos);
    CHECK(report.find("| waiting (`waiting_s`) |", descriptive) != std::string::npos);
    CHECK(report.find("`products_per_hour`", descriptive) == std::string::npos);
    CHECK(report.find("the tiers' and the gates' per scenario at the confidence Holm's correction") !=
          std::string::npos);
    CHECK(bench::report_markdown(objective(),
                                 bench::compare(objective(), paired(baseline_values, {baseline_values})),
                                 {"Test", {}})
              .find("the tiers' at the confidence Holm's correction") != std::string::npos);
}

TEST_CASE("a gate per scenario names the scenarios it covers that did not run") {
    auto declared = objective();
    declared.scenarios = {"small", "medium", "large"};
    const auto listed = bench::with_scenario_gate(declared, "products_per_hour", 0.05,
                                                  bench::Rule::equivalent, 0, {"large", "small", "medium"});
    const auto each = bench::with_scenario_gate(declared, "products_per_hour", 0.05);
    const auto small_runs = [](const std::string &variant, const Values &values) {
        auto list = runs(variant, values);
        std::erase_if(list, [](const bench::RunValues &run) { return run.scenario != "small"; });
        return list;
    };
    const auto compared = [&](const bench::Objective &gated, const Values &candidate) {
        auto all = small_runs("base", baseline_values);
        const auto others = small_runs("candidate", candidate);
        all.insert(all.end(), others.begin(), others.end());
        return bench::compare(gated, bench::pair_variants(all, "base"));
    };
    const auto lines_with = [](const std::string &text, const std::string &part) {
        std::size_t count = 0;
        for (auto at = text.find(part); at != std::string::npos; at = text.find(part, at + 1))
            ++count;
        return count;
    };

    const std::pair<const bench::Objective *, std::string> gates[]{
        {&listed, "not judged: large, medium (did not run)"},
        {&each, "not judged: medium, large (did not run)"}};
    for (const auto &[gated, missing] : gates) {
        CAPTURE(missing);
        const auto judged = compared(*gated, baseline_values);
        CHECK(judged.at(0).verdict == bench::Verdict::equivalent);
        CHECK(bench::verdict_status(judged) == 0);
        const auto passed = bench::report_markdown(*gated, judged, {"Test", {}});
        CHECK(passed.find("| every gate passes; products per scenario, a gate, " + missing + " |") !=
              std::string::npos);
        CHECK(passed.find("Of this gate's scenarios " + missing + ".\n") != std::string::npos);
        const auto csv = bench::comparison_csv(*gated, judged);
        CHECK(csv.find("\ncandidate,base,products_per_hour,medium,,0,,,,,,,,,,,,,,,,,,not judged,,,\n") !=
              std::string::npos);
        CHECK(csv.find("\ncandidate,base,products_per_hour,large,,0,") != std::string::npos);
        CHECK(lines_with(csv, "not judged") == 2);

        const auto loss = compared(
            *gated, changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[1] *= 0.8; }));
        CHECK(bench::verdict_status(loss) == 1);
        CHECK(bench::report_markdown(*gated, loss, {"Test", {}})
                  .find("products per scenario, a gate: small (worse, -20.0 %), " + missing + " |") !=
              std::string::npos);
    }

    const auto elsewhere =
        bench::with_scenario_gate(declared, "products_per_hour", 0.05, bench::Rule::equivalent, 0, {"large"});
    const auto none = compared(elsewhere, baseline_values);
    CHECK(bench::verdict_status(none) == 3);
    CHECK(
        bench::report_markdown(elsewhere, none, {"Test", {}})
            .find("products per scenario, a gate: no scenario to judge, not judged: large (did not run) |") !=
        std::string::npos);
}

TEST_CASE("a gate per scenario whose scenarios all ran says nothing of scenarios that did not") {
    auto declared = objective();
    declared.scenarios = {"small", "large"};
    const auto pairs = paired(baseline_values, {baseline_values});
    for (const auto &scenarios : {std::vector<std::string>{}, std::vector<std::string>{"large"}}) {
        const auto undeclared = bench::with_scenario_gate(objective(), "products_per_hour", 0.05,
                                                          bench::Rule::equivalent, 0, scenarios);
        const auto gated = bench::with_scenario_gate(declared, "products_per_hour", 0.05,
                                                     bench::Rule::equivalent, 0, scenarios);
        const auto results = bench::compare(gated, pairs);
        const auto report = bench::report_markdown(gated, results, {"Test", {}});
        CHECK(report.find("not judged") == std::string::npos);
        CHECK(report == bench::report_markdown(undeclared, bench::compare(undeclared, pairs), {"Test", {}}));
        CHECK(bench::comparison_csv(gated, results).find("not judged") == std::string::npos);
    }
}
