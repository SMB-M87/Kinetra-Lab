// Tests of kinetra_bench's paired comparison: the verdict rule, the pairing of runs, the rows of
// comparison.csv and report.md, on runs made up so that the answer is known.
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
/// Tier 1 a count that should be zero (no margin), tier 2 a rate pooled by log ratio (1 %),
/// tier 3 a waiting time (5 %), and one descriptive metric.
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

/// The values of one run: `seed` spreads the baseline over seeds, as floors and seeds do.
using Values = std::function<std::vector<double>(std::size_t scenario, std::uint32_t seed)>;

/// Runs of `variant` on two scenarios, a hundred times apart, and `seeds` seeds each.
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

/// The baseline: a few cuts, products and waiting that vary over seeds, a hundred times more on
/// the large scenario.
std::vector<double> baseline_values(std::size_t scenario, std::uint32_t seed) {
    const double scale = scenario == 0 ? 1 : 100;
    return {double(seed % 3), scale * (100 + double(seed % 5)), scale * (10 + double(seed % 4)), 1000};
}

/// `values` with `change` applied to the baseline's values.
Values changed(const std::function<void(std::vector<double> &, std::size_t, std::uint32_t)> &change) {
    return [change](std::size_t scenario, std::uint32_t seed) {
        auto values = baseline_values(scenario, seed);
        change(values, scenario, seed);
        return values;
    };
}

/// One output: the baseline `base` and every candidate, then compared with `base`.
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
} // namespace

TEST_CASE("a tier is better wholly past minus the margin, worse above zero and past the margin, "
          "equivalent within it, otherwise inconclusive") {
    using bench::Verdict;
    using kinetra::Interval;
    // Better only when the whole interval lies past -margin: below zero without a margin.
    CHECK(bench::judge(Interval{-3, -1}, 0) == Verdict::better);
    CHECK(bench::judge(Interval{-3, -1.5}, 1) == Verdict::better);
    CHECK(bench::judge(Interval{-0.058, -0.0002}, 0) == Verdict::better);
    // Below zero but not wholly past -margin is no gain shown (settled with the user on
    // 2026-12-03): within the margin equivalent, else inconclusive. The departure-check
    // experiment's waiting, -2.9 % [-5.8, -0.02] with a 5 % margin, is such a tier.
    CHECK(bench::judge(Interval{-0.5, -0.1}, 1) == Verdict::equivalent);
    CHECK(bench::judge(Interval{-0.058, -0.0002}, 0.05) == Verdict::inconclusive);
    CHECK(bench::judge(Interval{-1.5, -1}, 1) == Verdict::inconclusive);
    // Wholly above zero and past the margin on the worse side.
    CHECK(bench::judge(Interval{2, 3}, 1) == Verdict::worse);
    CHECK(bench::judge(Interval{0.5, 1.5}, 1) == Verdict::worse);
    CHECK(bench::judge(Interval{0.1, 0.5}, 0) == Verdict::worse);
    // Straddling zero past the margin is not shown worse: inconclusive, the next tier decides
    // (the rule settled with the user on 2026-12-03). The departure-check experiment's cuts,
    // [-3.4 %, +5.8 %] without a margin, are such a tier.
    CHECK(bench::judge(Interval{-0.5, 1.5}, 1) == Verdict::inconclusive);
    CHECK(bench::judge(Interval{-1, 0.5}, 0) == Verdict::inconclusive);
    CHECK(bench::judge(Interval{-0.034, 0.058}, 0) == Verdict::inconclusive);
    // Within the margin on both sides, bounds included.
    CHECK(bench::judge(Interval{-1, 1}, 1) == Verdict::equivalent);
    CHECK(bench::judge(Interval{0.2, 0.8}, 1) == Verdict::equivalent);
    CHECK(bench::judge(Interval{0, 0}, 0) == Verdict::equivalent);
    // Possibly better beyond the margin, not shown better.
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
    // Every metric, pooled and per scenario: zero difference, an interval of zero width at zero.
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
    // Two percent fewer products in every run, the cuts and the waiting unchanged.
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

    // The same change the other way is better.
    const auto more = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[1] *= 1.02; });
    const auto better = compare_with_baseline({runs("base", baseline_values), runs("more", more)});
    CHECK(better.at(0).verdict == bench::Verdict::better);
    CHECK(better.at(0).deciding_tier == 1);
    CHECK(pooled(better.at(0), 1).wins == 24);
}

TEST_CASE("a higher tier decides before a lower one, and a change within the margin passes to the next") {
    // More cuts in every run outweigh more products.
    const auto cuts = changed([](std::vector<double> &v, std::size_t, std::uint32_t) {
        v[0] += 2;
        v[1] *= 1.1;
    });
    // Half a percent fewer products, within the 1 % margin, and much less waiting.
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
    // The margin of a tier pooled by difference is a share of the baseline's mean.
    CHECK(pooled(results[1], 2).margin == doctest::Approx(0.05 * pooled(results[1], 2).baseline_mean));
}

TEST_CASE("a tier whose interval straddles zero passes to the next, which decides") {
    // Cuts up or down by one in alternate seeds: a tier-1 interval around zero, no margin.
    const auto cuts = [](std::vector<double> &v, std::uint32_t seed) { v[0] += seed % 2 == 0 ? 1 : -1; };
    // With the same products, much less waiting decides on tier 3.
    const auto less_waiting = changed([&](std::vector<double> &v, std::size_t, std::uint32_t seed) {
        cuts(v, seed);
        v[0] = std::max(v[0], 0.0);
        v[2] *= 0.5;
    });
    // With nothing else changed, no tier decides: inconclusive, named by tier 1.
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
    // The smaller p-value of two is judged at alpha / 2, the next at alpha.
    CHECK(pooled(results[0], 1).confidence == doctest::Approx(1 - 0.05 / 2));
    CHECK(pooled(results[1], 1).confidence == doctest::Approx(0.95));
    // Descriptive metrics and scenarios are not corrected.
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
    // The candidate makes no product in seed 3 of the small scenario, and its waiting is worst
    // in seed 7 of each.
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
/// Demo's shape: tier 1 a count that should be zero (no margin), tier 2 legs per minute pooled
/// by `legs` (1 %) with a continuity of half a leg per run of a minute, tier 3 waiting (5 %).
bench::Objective legs_objective(bench::Pooling legs) {
    using bench::Direction;
    using bench::Pooling;
    return {.metrics = {{"overlaps", "overlaps", Direction::lower_is_better, Pooling::difference, true},
                        {"legs_per_min", "legs", Direction::higher_is_better, legs, false, 0.5},
                        {"waiting_s", "waiting", Direction::lower_is_better, Pooling::difference, false}},
            .tiers = {{0, 0}, {1, 0.01}, {2, 0.05}},
            .gates = {}};
}

/// Demo's scenarios by their legs per minute: Maze's tens, Fleet's and Swarm's thousands, and
/// Terrain, which commands no legs.
constexpr std::array<std::pair<const char *, double>, 4> legs_scenarios{
    {{"maze", 23}, {"fleet", 1976}, {"swarm", 3300}, {"terrain", 0}}};

/// Runs of `variant` on the scenarios of legs_scenarios, twelve seeds each; `legs` gives a run's
/// legs per minute from its scenario and seed.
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

/// The baseline's legs per minute: the scenario's rate, a few percent apart over seeds.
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
} // namespace

TEST_CASE("legs per minute pooled where defined: a loss in Maze alone is worse, Terrain left out") {
    // Ten percent fewer legs in Maze, every other scenario unchanged.
    const auto fewer = [](std::size_t scenario, std::uint32_t seed) {
        return baseline_legs(scenario, seed) * (scenario == 0 ? 0.9 : 1);
    };
    const std::vector<std::vector<bench::RunValues>> outputs{legs_runs("base", baseline_legs),
                                                             legs_runs("maze-loses", fewer)};

    // Today's log ratio falls back to a difference for Terrain's zeros: Maze's loss of about
    // two legs per minute weighs nothing against Fleet's and Swarm's thousands, within 1 %.
    const auto fallback = compare_legs(bench::Pooling::log_ratio, outputs).at(0);
    CHECK(pooled(fallback, 1).statistic == bench::Pooling::difference);
    CHECK(pooled(fallback, 1).verdict == bench::Verdict::equivalent);
    CHECK(fallback.verdict == bench::Verdict::equivalent);

    // By log ratio where defined, each scenario with legs weighs the same: -10 % in one of three
    // is about -3.5 %, worse past the 1 % margin.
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
    // Per scenario the rows stay as they were, Terrain's among them.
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
    // One percent fewer legs in Maze alone is within the margin.
    const auto slower = [](std::size_t scenario, std::uint32_t seed) {
        return baseline_legs(scenario, seed) * (scenario == 0 ? 0.99 : 1);
    };
    // And completing no leg in seed 5 of Maze besides is a loss: half a leg per run on both
    // sides of that pair (Haldane's correction) gives it a log ratio near log(0.5 / 23.7).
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

    // A rate pooled where defined needs a continuity.
    auto objective = legs_objective(bench::Pooling::log_ratio_where_defined);
    objective.metrics[1].continuity = 0;
    std::vector<bench::RunValues> both = legs_runs("base", baseline_legs);
    const auto stuck_runs = legs_runs("stuck", stuck);
    both.insert(both.end(), stuck_runs.begin(), stuck_runs.end());
    CHECK_THROWS_AS(bench::compare(objective, bench::pair_variants(both, "base")), std::invalid_argument);

    // Only Terrain: the tier has no scenario and no verdict, and passes to the next, where
    // more waiting decides.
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
    // Under a gate on it, the tier cannot show equivalence.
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

    // Across two outputs, each variant against itself.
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
    // The cuts never occur in seeds divisible by three: 8 of 24 runs show none.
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
    // As i4sim's tier 1 in mover-seconds: a descriptive metric becomes a gated tier 4.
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
    // A gated metric is a tier, so it is no longer descriptive.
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
    // A/A: every gate equivalent, every interval [0, 0], cuts without a margin among them.
    const auto same = compare_gated(baseline_values);
    CHECK(same.at(0).verdict == bench::Verdict::equivalent);
    CHECK_FALSE(same.at(0).deciding_tier);
    CHECK(same.at(0).failed_gates.empty());
    CHECK(bench::verdict_status(same) == 0);
    CHECK(bench::report_markdown(gated, same, {"Test", {}})
              .find("| candidate | base | **equivalent** | every gate equivalent |") != std::string::npos);
    // More cuts and half the waiting: the cuts gate decides worse, and the waiting gate, better
    // by more than its margin, fails as well; the report names both.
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
    // A later gate decides when an earlier one is equivalent: half the waiting alone is better on
    // gate 3, which fails it.
    const auto waiting = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[2] *= 0.5; });
    const auto later = compare_gated(waiting);
    CHECK(later.at(0).verdict == bench::Verdict::better);
    CHECK(later.at(0).deciding_tier == 2u);
    CHECK(bench::verdict_status(later) == 1);
    // A difference inside every margin but cuts that differ: the cuts gate, with no margin, is
    // inconclusive or worse, never equivalent; an inconclusive gate decides before a later
    // equivalent one.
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
    // One-sided: only the upper end counts against the bound.
    CHECK(bench::judge_not_worse(Interval{-0.02, 0.04}, 0.05) == Verdict::not_worse);
    CHECK(bench::judge_not_worse(Interval{-30, -20}, 0.05) == Verdict::not_worse);
    CHECK(bench::judge_not_worse(Interval{0, 0}, 0.05) == Verdict::not_worse);
    CHECK(bench::judge_not_worse(Interval{0.01, 0.05}, 0.05) == Verdict::worse);
    CHECK(bench::judge_not_worse(Interval{0.06, 0.06}, 0.05) == Verdict::worse);
    CHECK(bench::judge_not_worse(Interval{-0.01, 0.06}, 0.05) == Verdict::inconclusive);
    CHECK(bench::judge_not_worse(std::nullopt, 0.05) == Verdict::inconclusive);
    CHECK(bench::verdict_name(Verdict::not_worse) == "not worse");

    // The baseline's cuts average one per run on both scenarios, so 10 % of it is 0.1 per run.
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

    // A/A passes: every difference zero, below the bound.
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

    // Fewer cuts never fail it, however many fewer; an equivalence gate without a margin fails
    // the same candidate as better.
    const auto none = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[0] = 0; });
    const auto fewer = compare_gated(convergence, none);
    CHECK(pooled(fewer.at(0), 0).verdict == Verdict::not_worse);
    CHECK(fewer.at(0).failed_gates.empty());
    CHECK(bench::verdict_status(fewer) == 0);
    const auto two_sided = compare_gated(bench::with_gate(objective(), "cuts", 0), none);
    CHECK(two_sided.at(0).verdict == Verdict::better);
    CHECK(bench::verdict_status(two_sided) == 1);

    // Just above the floor fails, just below passes, when the floor is the larger bound.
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

    // The bound is the larger of the two: 10 % of one cut, 0.1, over a floor of 0.05 ...
    const auto relative_wins = compare_gated(convergence, shifted(0.08));
    CHECK(pooled(relative_wins.at(0), 0).margin == doctest::Approx(0.1));
    CHECK(pooled(relative_wins.at(0), 0).verdict == Verdict::not_worse);
    CHECK(pooled(compare_gated(convergence, shifted(0.12)).at(0), 0).verdict == Verdict::worse);
    // ... and a floor of 0.2 over 10 %.
    const auto large_floor = gated(0.2, 0.1);
    const auto floor_wins = compare_gated(large_floor, shifted(0.15));
    CHECK(pooled(floor_wins.at(0), 0).margin == doctest::Approx(0.2));
    CHECK(pooled(floor_wins.at(0), 0).verdict == Verdict::not_worse);
    CHECK(pooled(compare_gated(large_floor, shifted(0.25)).at(0), 0).verdict == Verdict::worse);

    // Any tier can take the rule: on a rate pooled by log ratio the bound is relative, and 2 %
    // fewer products fail 1 % where half a percent fewer, or half as many more, pass.
    const auto products = bench::with_gate(objective(), "products_per_hour", 0.01, bench::Rule::not_worse, 0);
    const auto scaled = [](double factor) {
        return changed([factor](std::vector<double> &v, std::size_t, std::uint32_t) { v[1] *= factor; });
    };
    CHECK(pooled(compare_gated(products, scaled(0.98)).at(0), 1).verdict == Verdict::worse);
    CHECK(pooled(compare_gated(products, scaled(0.995)).at(0), 1).verdict == Verdict::not_worse);
    CHECK(pooled(compare_gated(products, scaled(1.5)).at(0), 1).verdict == Verdict::not_worse);

    // A configuration that cannot mean what it says is refused, naming the gate.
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

    // No cuts in any run, as a guarantee asks (#245); the baseline's cuts do not matter.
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

    // One cut in one run of thirty-six fails it, where the pooled interval alone could not.
    const auto one_cut = changed([](std::vector<double> &v, std::size_t scenario, std::uint32_t seed) {
        v[0] = scenario == 1 && seed == 7 ? 1 : 0;
    });
    const auto failed = compare_gated(guarantee, one_cut);
    CHECK(pooled(failed.at(0), 0).verdict == Verdict::worse);
    CHECK(failed.at(0).verdict == Verdict::worse);
    CHECK(failed.at(0).failed_gates == std::vector<std::size_t>{0});
    CHECK(bench::verdict_status(failed) == 1);
    // A limit of one lets that run pass.
    const auto one = bench::with_gate(objective(), "cuts", 0, bench::Rule::at_most, 0, 1);
    CHECK(pooled(compare_gated(one, one_cut).at(0), 0).verdict == Verdict::within_limit);

    // A configuration that cannot mean what it says is refused, naming the gate.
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
    // 10 % more products, as #247 asks 10 % less turning; products is tier 2, so the gate keeps
    // its index.
    const auto gain = bench::with_gate(objective(), "products_per_hour", 0.1, bench::Rule::better);
    CHECK(gain.gates == std::vector<std::size_t>{1});
    CHECK(gain.tiers[1].rule == bench::Rule::better);
    const auto compare_gated = [&](const Values &values) {
        auto all = runs("base", baseline_values);
        const auto candidate = runs("candidate", values);
        all.insert(all.end(), candidate.begin(), candidate.end());
        return bench::compare(gain, bench::pair_variants(all, "base"));
    };
    // An A/A, as paths.json runs on main: equivalent, so not better, and the gate fails.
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
    // 5 % more is better on its own, but not beyond the margin: not better.
    const auto little = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[1] *= 1.05; });
    CHECK(pooled(compare_gated(little).at(0), 1).verdict == Verdict::not_better);
    // 20 % more passes: better on the gate decides nothing, and the candidate passes.
    const auto much = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[1] *= 1.2; });
    const auto passed = compare_gated(much);
    CHECK(pooled(passed.at(0), 1).verdict == Verdict::better);
    CHECK(passed.at(0).verdict == Verdict::equivalent);
    CHECK_FALSE(passed.at(0).deciding_tier);
    CHECK(passed.at(0).failed_gates.empty());
    CHECK(bench::verdict_status(passed) == 0);
    CHECK(bench::report_markdown(gain, passed, {"Test", {}}).find("every gate passes") != std::string::npos);
    // 20 % fewer stays worse.
    const auto fewer = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[1] *= 0.8; });
    const auto lost = compare_gated(fewer);
    CHECK(pooled(lost.at(0), 1).verdict == Verdict::worse);
    CHECK(lost.at(0).verdict == Verdict::worse);
    CHECK(bench::verdict_status(lost) == 1);
    // No floor and no limit under it.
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
    // More cuts in every run and the same products: worse on tier 1 without a gate; with one,
    // equivalent on the gate, the cuts a finding.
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

    // A gate asks for equivalence: 2 % more products is better on the gate, which fails it.
    const auto more = changed([](std::vector<double> &v, std::size_t, std::uint32_t) { v[1] *= 1.02; });
    const auto better = compare_gated(runs("more", more));
    CHECK(better.at(0).verdict == bench::Verdict::better);
    CHECK(better.at(0).findings.empty());
    CHECK(bench::verdict_status(better) == 1);
    // Without a gate, better passes.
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
    // A fingerprint ignores the carriage returns of a checkout on Windows.
    CHECK(bench::fingerprint("a\r\nb\r\n") == bench::fingerprint("a\nb\n"));
    CHECK(bench::fingerprint("a\nb\n") != bench::fingerprint("a\nc\n"));
}
