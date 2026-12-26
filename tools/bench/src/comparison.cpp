#include "bench/comparison.h"
#include "bench/tables.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace bench {
namespace {
std::vector<const RunValues *> runs_of(std::span<const RunValues> runs, std::string_view variant) {
    std::vector<const RunValues *> selected;
    for (const auto &run : runs)
        if (run.variant == variant)
            selected.push_back(&run);
    return selected;
}

std::vector<std::string> variants_of(std::span<const RunValues> runs) {
    std::vector<std::string> names;
    for (const auto &run : runs)
        if (std::find(names.begin(), names.end(), run.variant) == names.end())
            names.push_back(run.variant);
    return names;
}

std::string run_name(const RunValues &run) {
    return run.variant + '/' + run.scenario + '/' + std::to_string(run.seed);
}

Pairing make_pairing(std::string candidate_name, std::string baseline_name,
                     const std::vector<const RunValues *> &baseline,
                     const std::vector<const RunValues *> &candidate, const std::string &where) {
    Pairing pairing;
    pairing.candidate = std::move(candidate_name);
    pairing.baseline = std::move(baseline_name);
    std::map<std::pair<std::string, std::uint32_t>, const RunValues *> by_key;
    for (const auto *run : baseline)
        by_key.emplace(std::pair{run->scenario, run->seed}, run);
    if (by_key.size() != baseline.size() || candidate.size() != baseline.size()) {
        throw std::runtime_error(pairing.candidate + " and " + pairing.baseline +
                                 " do not hold the same scenarios and seeds");
    }
    for (const auto *run : baseline)
        if (std::find(pairing.scenarios.begin(), pairing.scenarios.end(), run->scenario) ==
            pairing.scenarios.end())
            pairing.scenarios.push_back(run->scenario);
    pairing.pairs.resize(pairing.scenarios.size());
    for (const auto *run : candidate) {
        const auto match = by_key.find({run->scenario, run->seed});
        if (match == by_key.end())
            throw std::runtime_error(run_name(*run) + " has no run in " + where);
        const auto s =
            std::size_t(std::find(pairing.scenarios.begin(), pairing.scenarios.end(), run->scenario) -
                        pairing.scenarios.begin());
        pairing.pairs[s].push_back({.seed = run->seed,
                                    .baseline = match->second->values,
                                    .candidate = run->values,
                                    .candidate_replay = run->replay,
                                    .baseline_without_data = match->second->without_data,
                                    .candidate_without_data = run->without_data});
    }
    return pairing;
}

std::vector<double> side(const std::vector<Pair> &pairs, std::size_t m, bool candidate) {
    std::vector<double> values;
    values.reserve(pairs.size());
    for (const auto &pair : pairs) {
        const auto &all = candidate ? pair.candidate : pair.baseline;
        values.push_back(all.at(m));
    }
    return values;
}

void count_outcomes(ComparisonRow &row, const kinetra::PairedSummary &summary, Direction direction) {
    const bool lower = direction == Direction::lower_is_better;
    row.wins += lower ? summary.lower : summary.higher;
    row.ties += summary.equal;
    row.losses += lower ? summary.higher : summary.lower;
}

kinetra::Interval scaled(const kinetra::Interval &interval, double denominator) {
    const double a = interval.low / denominator, b = interval.high / denominator;
    return {std::min(a, b), std::max(a, b)};
}

kinetra::Bootstrap scenario_bootstrap(std::span<const double> baseline, std::span<const double> candidate,
                                      const ComparisonSettings &settings) {
    return kinetra::stratified_bootstrap(kinetra::differences(baseline, candidate), settings.bootstrap);
}

ComparisonRow scenario_row(const Metric &metric, std::size_t m, const Pairing &pairing, std::size_t s,
                           const ComparisonSettings &settings) {
    const auto &pairs = pairing.pairs[s];
    const auto baseline = side(pairs, m, false), candidate = side(pairs, m, true);
    const auto summary = kinetra::summarize_pairs(baseline, candidate);
    ComparisonRow row;
    row.metric = m;
    row.scenario = pairing.scenarios[s];
    row.pairs = summary.pairs;
    row.baseline_mean = summary.baseline_mean;
    row.candidate_mean = summary.candidate_mean;
    row.estimate = summary.mean_difference;
    row.confidence = 1 - settings.alpha;
    row.relative_change = summary.relative_change;
    row.effect_size = summary.effect_size;
    row.correlation = summary.correlation;
    count_outcomes(row, summary, metric.direction);
    const auto bootstrap = scenario_bootstrap(baseline, candidate, settings);
    row.interval = kinetra::percentile_interval(bootstrap, row.confidence);
    row.p_value = kinetra::bootstrap_p_value(bootstrap);
    if (row.interval && summary.baseline_mean != 0)
        row.relative_interval = scaled(*row.interval, summary.baseline_mean);
    for (std::size_t i = 0; i < pairs.size(); ++i) {
        row.candidate_nonzero += candidate[i] != 0 ? 1u : 0u;
        const bool worse = metric.direction == Direction::lower_is_better ? candidate[i] > row.worst_value
                                                                          : candidate[i] < row.worst_value;
        if (!row.worst_seed || worse) {
            row.worst_seed = pairs[i].seed;
            row.worst_value = candidate[i];
            row.worst_replay = pairs[i].candidate_replay;
        }
    }
    return row;
}

std::pair<ComparisonRow, kinetra::Bootstrap>
pooled_row(const Metric &metric, std::size_t m, const Pairing &pairing, const ComparisonSettings &settings) {
    ComparisonRow row;
    row.metric = m;
    row.confidence = 1 - settings.alpha;
    const bool where_defined = metric.pooling == Pooling::log_ratio_where_defined;
    std::vector<bool> held(pairing.pairs.size(), true);
    if (where_defined)
        for (std::size_t s = 0; s < pairing.pairs.size(); ++s)
            if (std::any_of(pairing.pairs[s].begin(), pairing.pairs[s].end(), [m](const Pair &pair) {
                    return !(pair.baseline.at(m) > 0) && !(pair.candidate.at(m) > 0);
                })) {
                held[s] = false;
                row.left_out.push_back(pairing.scenarios[s]);
            }
    bool positive = true;
    for (const auto &pairs : pairing.pairs)
        for (const auto &pair : pairs)
            positive = positive && pair.baseline.at(m) > 0 && pair.candidate.at(m) > 0;
    row.statistic = where_defined || (metric.pooling == Pooling::log_ratio && positive) ? Pooling::log_ratio
                                                                                        : Pooling::difference;
    const bool logs = row.statistic == Pooling::log_ratio;
    std::vector<std::vector<double>> strata;
    std::vector<double> all;
    double baseline_sum = 0, candidate_sum = 0;
    std::size_t scenarios = 0;
    for (std::size_t s = 0; s < pairing.pairs.size(); ++s) {
        if (!held[s])
            continue;
        const auto &pairs = pairing.pairs[s];
        const auto baseline = side(pairs, m, false), candidate = side(pairs, m, true);
        const auto summary = kinetra::summarize_pairs(baseline, candidate);
        count_outcomes(row, summary, metric.direction);
        row.pairs += summary.pairs;
        baseline_sum += summary.baseline_mean;
        candidate_sum += summary.candidate_mean;
        ++scenarios;
        for (const double value : candidate)
            row.candidate_nonzero += value != 0 ? 1u : 0u;
        if (where_defined) {
            auto corrected_baseline = baseline, corrected_candidate = candidate;
            for (std::size_t i = 0; i < baseline.size(); ++i)
                if (!(baseline[i] > 0) || !(candidate[i] > 0)) {
                    corrected_baseline[i] += metric.continuity;
                    corrected_candidate[i] += metric.continuity;
                    ++row.corrected;
                }
            strata.push_back(kinetra::log_ratios(corrected_baseline, corrected_candidate));
        } else {
            strata.push_back(logs ? kinetra::log_ratios(baseline, candidate)
                                  : kinetra::differences(baseline, candidate));
        }
        all.insert(all.end(), strata.back().begin(), strata.back().end());
    }
    if (scenarios > 0) {
        row.baseline_mean = baseline_sum / double(scenarios);
        row.candidate_mean = candidate_sum / double(scenarios);
    }
    auto bootstrap = strata.empty() ? kinetra::Bootstrap{.pairs = row.pairs, .estimate = {}, .resampled = {}}
                                    : kinetra::stratified_bootstrap(strata, settings.bootstrap);
    row.estimate = bootstrap.estimate.value_or(0);
    row.p_value = kinetra::bootstrap_p_value(bootstrap);
    if (logs)
        row.effect_size = kinetra::standardized_difference(all);
    if (logs && bootstrap.estimate)
        row.relative_change = std::exp(row.estimate) - 1;
    else if (!logs && row.baseline_mean != 0)
        row.relative_change = row.estimate / row.baseline_mean;
    return {row, std::move(bootstrap)};
}

void set_interval(ComparisonRow &row, const kinetra::Bootstrap &bootstrap, double confidence) {
    row.confidence = confidence;
    row.interval = kinetra::percentile_interval(bootstrap, confidence);
    if (!row.interval)
        return;
    if (row.statistic == Pooling::log_ratio)
        row.relative_interval =
            kinetra::Interval{std::exp(row.interval->low) - 1, std::exp(row.interval->high) - 1};
    else if (row.baseline_mean != 0)
        row.relative_interval = scaled(*row.interval, row.baseline_mean);
}

void judge_tier(ComparisonRow &row, const Metric &metric, const Tier &tier) {
    if (row.pairs == 0)
        return;
    const bool relative = row.statistic == Pooling::log_ratio;
    std::optional<kinetra::Interval> interval = relative ? row.relative_interval : row.interval;
    row.margin = relative ? tier.margin : tier.margin * std::abs(row.baseline_mean);
    if (interval && metric.direction == Direction::higher_is_better)
        interval = kinetra::Interval{-interval->high, -interval->low};
    if (tier.rule == Rule::equivalent) {
        row.verdict = judge(interval, row.margin);
        return;
    }
    if (tier.rule == Rule::better) {
        const auto verdict = judge(interval, row.margin);
        row.verdict = verdict == Verdict::better || verdict == Verdict::worse ? verdict : Verdict::not_better;
        return;
    }
    const double floor = !relative                ? tier.floor
                         : row.baseline_mean != 0 ? tier.floor / std::abs(row.baseline_mean)
                                                  : 0;
    row.margin = std::max(floor, row.margin);
    const bool zero_on_both_sides = row.baseline_mean == 0 && row.candidate_nonzero == 0;
    row.verdict = interval && zero_on_both_sides ? Verdict::not_worse : judge_not_worse(interval, row.margin);
}

bool zero_in_every_run(const std::vector<Pair> &pairs, std::size_t m, bool candidate) {
    return std::all_of(pairs.begin(), pairs.end(), [&](const Pair &pair) {
        return (candidate ? pair.candidate : pair.baseline)[m] == 0;
    });
}

bool nothing_measured(const Metric &metric, std::size_t m, const std::vector<Pair> &pairs, bool candidate) {
    const auto without_data = [&](const Pair &pair) {
        const auto &metrics = candidate ? pair.candidate_without_data : pair.baseline_without_data;
        return std::find(metrics.begin(), metrics.end(), m) != metrics.end();
    };
    return zero_in_every_run(pairs, m, candidate) &&
           (!metric.zero_means_none() || std::all_of(pairs.begin(), pairs.end(), without_data));
}

Evidence evidence_of(const Metric &metric, std::size_t m, const std::vector<Pair> &pairs) {
    const bool baseline_nothing = nothing_measured(metric, m, pairs, false),
               candidate_nothing = nothing_measured(metric, m, pairs, true);
    const bool zero_never_best =
        metric.direction == Direction::higher_is_better || metric.pooling == Pooling::log_ratio_where_defined;
    if ((baseline_nothing && candidate_nothing) ||
        (zero_never_best && zero_in_every_run(pairs, m, false) && zero_in_every_run(pairs, m, true)))
        return Evidence::neither_side;
    return baseline_nothing != candidate_nothing && metric.direction == Direction::lower_is_better
               ? Evidence::one_side
               : Evidence::both_sides;
}

void find_evidence(ComparisonRow &row, const Metric &metric, const Pairing &pairing) {
    row.evidence = Evidence::neither_side;
    for (std::size_t s = 0; s < pairing.scenarios.size(); ++s) {
        const auto &scenario = pairing.scenarios[s];
        if (std::find(row.left_out.begin(), row.left_out.end(), scenario) != row.left_out.end())
            continue;
        const auto evidence = evidence_of(metric, row.metric, pairing.pairs[s]);
        if (evidence == Evidence::one_side)
            row.one_sided.push_back(scenario);
        if (evidence == Evidence::both_sides && row.evidence == Evidence::neither_side)
            row.evidence = evidence;
    }
    if (!row.one_sided.empty())
        row.evidence = Evidence::one_side;
}

void judge_evidence(ComparisonRow &row, const Metric &metric, const Tier &tier) {
    if (row.evidence == Evidence::neither_side)
        return;
    judge_tier(row, metric, tier);
    if (row.evidence == Evidence::one_side && row.verdict)
        row.verdict = Verdict::inconclusive;
}

void judge_limit(ComparisonRow &row, const Metric &metric, const Tier &tier, const Pairing &pairing) {
    row.margin = tier.limit;
    double largest = -std::numeric_limits<double>::infinity();
    bool measured = false, lost = false;
    for (const auto &pairs : pairing.pairs) {
        for (const auto &pair : pairs)
            largest = std::max(largest, pair.candidate[row.metric]);
        const bool candidate_nothing = nothing_measured(metric, row.metric, pairs, true);
        measured = measured || !candidate_nothing;
        lost = lost || (candidate_nothing && !nothing_measured(metric, row.metric, pairs, false));
    }
    row.verdict = judge_at_most(largest, tier.limit);
    if (row.verdict == Verdict::within_limit && (lost || !measured))
        row.verdict = Verdict::inconclusive;
}

bool passes(Verdict verdict, Rule rule) {
    if (rule == Rule::better)
        return verdict == Verdict::better;
    return verdict == Verdict::equivalent || verdict == Verdict::not_worse ||
           verdict == Verdict::within_limit;
}

std::vector<std::size_t> covered_rows(const ScenarioGate &gate, const CandidateResult &result) {
    std::vector<std::size_t> rows;
    for (std::size_t r = 0; r < result.rows.size(); ++r)
        if (result.rows[r].metric == gate.metric && !result.rows[r].scenario.empty() &&
            gate.covers(result.rows[r].scenario))
            rows.push_back(r);
    return rows;
}

const std::vector<Pair> &pairs_of(const Pairing &pairing, const std::string &scenario) {
    const auto match = std::find(pairing.scenarios.begin(), pairing.scenarios.end(), scenario);
    return pairing.pairs[std::size_t(match - pairing.scenarios.begin())];
}

double hardest_p_value(const ScenarioGate &gate, const CandidateResult &result, const Pairing &pairing) {
    std::optional<double> hardest;
    for (const auto r : covered_rows(gate, result)) {
        const auto &pairs = pairs_of(pairing, result.rows[r].scenario);
        if (!zero_in_every_run(pairs, gate.metric, false) || !zero_in_every_run(pairs, gate.metric, true))
            hardest = std::max(hardest.value_or(0), result.rows[r].p_value.value_or(1));
    }
    return hardest.value_or(1);
}

std::optional<Verdict> judge_scenarios(const Objective &objective, const ScenarioGate &gate,
                                       CandidateResult &result, const Pairing &pairing, double confidence,
                                       const ComparisonSettings &settings) {
    std::optional<Verdict> passed, failed;
    const auto weight = [](Verdict verdict) {
        return verdict == Verdict::worse ? 3 : verdict == Verdict::inconclusive ? 1 : 2;
    };
    for (const auto r : covered_rows(gate, result)) {
        auto &row = result.rows[r];
        const auto &pairs = pairs_of(pairing, row.scenario);
        row.evidence = evidence_of(objective.metrics[gate.metric], gate.metric, pairs);
        if (row.evidence == Evidence::neither_side)
            continue;
        set_interval(
            row,
            scenario_bootstrap(side(pairs, gate.metric, false), side(pairs, gate.metric, true), settings),
            confidence);
        judge_evidence(
            row, objective.metrics[gate.metric],
            {.metric = gate.metric, .margin = gate.margin, .rule = gate.rule, .floor = gate.floor});
        if (passes(*row.verdict, gate.rule))
            passed = row.verdict;
        else if (!failed || weight(*row.verdict) > weight(*failed))
            failed = row.verdict;
    }
    return failed ? failed : passed;
}

struct Judgement {
    Verdict verdict{};
    bool passed{};
    std::optional<std::size_t> tier, scenario_gate;
};

std::vector<Judgement> judgements_in_order(const Objective &objective, const CandidateResult &result) {
    std::vector<Judgement> judged;
    const auto add_tier = [&](std::size_t t) {
        const auto verdict = result.rows[objective.tiers[t].metric].verdict;
        if (verdict || result.gated)
            judged.push_back({.verdict = verdict.value_or(Verdict::inconclusive),
                              .passed = result.gated && verdict && passes(*verdict, objective.tiers[t].rule),
                              .tier = t,
                              .scenario_gate = {}});
    };
    if (!result.gated) {
        for (std::size_t t = 0; t < objective.tiers.size(); ++t)
            add_tier(t);
        return judged;
    }
    std::size_t pooled = 0;
    for (std::size_t g = 0; g < objective.scenario_gates.size(); ++g) {
        const auto &gate = objective.scenario_gates[g];
        for (; pooled < std::min(gate.pooled_before, objective.gates.size()); ++pooled)
            add_tier(objective.gates[pooled]);
        const auto verdict = result.scenario_gate_verdicts[g].value_or(Verdict::inconclusive);
        judged.push_back(
            {.verdict = verdict, .passed = passes(verdict, gate.rule), .tier = {}, .scenario_gate = g});
    }
    for (; pooled < objective.gates.size(); ++pooled)
        add_tier(objective.gates[pooled]);
    return judged;
}

void decide(const Objective &objective, CandidateResult &result) {
    result.gated = objective.has_gates();
    const auto judged = judgements_in_order(objective, result);
    auto deciding = std::find_if(judged.begin(), judged.end(), [](const Judgement &judgement) {
        return !judgement.passed &&
               (judgement.verdict == Verdict::better || judgement.verdict == Verdict::worse ||
                judgement.verdict == Verdict::not_better);
    });
    if (deciding == judged.end())
        deciding = std::find_if(judged.begin(), judged.end(), [](const Judgement &judgement) {
            return judgement.verdict == Verdict::inconclusive;
        });
    if (deciding != judged.end()) {
        result.verdict = deciding->verdict;
        result.deciding_tier = deciding->tier;
        result.deciding_scenario_gate = deciding->scenario_gate;
    }
    if (!result.gated)
        return;
    for (const auto &judgement : judged) {
        if (judgement.passed)
            continue;
        if (judgement.tier)
            result.failed_gates.push_back(*judgement.tier);
        else
            result.failed_scenario_gates.push_back(*judgement.scenario_gate);
    }
    std::stable_partition(result.failed_gates.begin(), result.failed_gates.end(),
                          [&](std::size_t t) { return result.deciding_tier == t; });
    for (std::size_t t = 0; t < objective.tiers.size(); ++t) {
        const auto verdict = result.rows[objective.tiers[t].metric].verdict;
        if (!objective.gated(t) && (verdict == Verdict::better || verdict == Verdict::worse))
            result.findings.push_back(t);
    }
}

void validate(const Objective &objective, std::span<const Pairing> pairings) {
    for (const auto &metric : objective.metrics)
        if (metric.pooling == Pooling::log_ratio_where_defined &&
            !(metric.continuity > 0 && std::isfinite(metric.continuity)))
            throw std::invalid_argument("The metric " + metric.name +
                                        ", pooled by log ratio where defined, needs a positive continuity");
    for (const auto &tier : objective.tiers) {
        if (tier.metric >= objective.metrics.size() || !(tier.margin >= 0) || !std::isfinite(tier.margin) ||
            !(tier.floor >= 0) || !std::isfinite(tier.floor))
            throw std::invalid_argument(
                "A tier must name a metric and have a margin and floor of zero or more");
        if ((tier.rule == Rule::equivalent || tier.rule == Rule::better) && tier.floor != 0)
            throw std::invalid_argument("Only a tier under the rule not_worse has a floor");
        if (tier.rule == Rule::not_worse && tier.floor == 0 && tier.margin == 0)
            throw std::invalid_argument(
                "A tier under the rule not_worse needs a floor or a relative bound above "
                "zero");
        if (tier.rule == Rule::at_most && (tier.margin != 0 || tier.floor != 0))
            throw std::invalid_argument("A tier under the rule at_most has a limit, no margin or floor");
        if (!std::isfinite(tier.limit) || (tier.rule != Rule::at_most && tier.limit != 0))
            throw std::invalid_argument("Only a tier under the rule at_most has a limit, and it is finite");
    }
    for (const auto &gate : objective.scenario_gates)
        if (gate.metric >= objective.metrics.size() || gate.rule == Rule::at_most)
            throw std::invalid_argument(
                "A gate per scenario must name a metric and compare with the baseline");
    for (std::size_t g = 0; g < objective.gates.size(); ++g)
        if (objective.gates[g] >= objective.tiers.size() ||
            std::find(objective.gates.begin(), objective.gates.begin() + std::ptrdiff_t(g),
                      objective.gates[g]) != objective.gates.begin() + std::ptrdiff_t(g))
            throw std::invalid_argument("A gate must name a tier, and each tier at most once");
    for (std::size_t t = 0; t < objective.tiers.size(); ++t)
        for (std::size_t u = 0; u < t; ++u)
            if (objective.tiers[t].metric == objective.tiers[u].metric)
                throw std::invalid_argument("Two tiers name the same metric");
    for (const auto &pairing : pairings)
        for (const auto &pairs : pairing.pairs)
            for (const auto &pair : pairs)
                if (pair.baseline.size() != objective.metrics.size() ||
                    pair.candidate.size() != objective.metrics.size())
                    throw std::invalid_argument("A run has " + std::to_string(pair.candidate.size()) +
                                                " values for " + std::to_string(objective.metrics.size()) +
                                                " metrics");
}

std::string csv_number(double value) {
    std::ostringstream out;
    out << std::setprecision(12) << value;
    return out.str();
}

template <class T> std::string csv_optional(const std::optional<T> &value) {
    if (!value)
        return "";
    if constexpr (std::is_floating_point_v<T>)
        return csv_number(*value);
    else
        return std::to_string(*value);
}

std::string readable(double value) {
    const double size = std::abs(value);
    const int decimals = size >= 1000 ? 0 : size >= 100 ? 1 : size >= 10 ? 2 : 3;
    std::ostringstream out;
    out << std::fixed << std::setprecision(decimals) << value;
    auto text = out.str();
    if (text.find('.') != std::string::npos) {
        while (text.back() == '0')
            text.pop_back();
        if (text.back() == '.')
            text.pop_back();
    }
    return text == "-0" ? "0" : text;
}

std::string percent(double fraction) {
    std::ostringstream out;
    out << std::showpos << std::fixed << std::setprecision(1) << fraction * 100 << " %";
    auto text = out.str();
    return text == "-0.0 %" || text == "+0.0 %" ? "0.0 %" : text;
}

std::string direction_name(Direction direction) {
    return direction == Direction::lower_is_better ? "lower" : "higher";
}

std::string change_text(const ComparisonRow &row) {
    if (row.pairs == 0)
        return "";
    if (row.relative_change)
        return percent(*row.relative_change);
    return (row.estimate > 0 ? "+" : "") + readable(row.estimate);
}

std::string interval_text(const ComparisonRow &row) {
    if (!row.interval)
        return row.pairs == 0 ? "no scenario" : "too few pairs";
    if (row.relative_change && row.relative_interval)
        return "[" + percent(row.relative_interval->low) + ", " + percent(row.relative_interval->high) + "]";
    return "[" + readable(row.interval->low) + ", " + readable(row.interval->high) + "]";
}

std::string margin_text(const Objective &objective, const Tier &tier) {
    const bool relative = objective.metrics[tier.metric].pooling != Pooling::difference;
    std::ostringstream out;
    out << tier.margin * 100 << " %" << (relative ? "" : " of the baseline");
    if (tier.rule == Rule::not_worse)
        return "not worse: below max(" + readable(tier.floor) + " per run, " + out.str() + ")";
    if (tier.rule == Rule::at_most)
        return "at most " + readable(tier.limit) + " in every run";
    if (tier.rule == Rule::better)
        return "better beyond " + (tier.margin == 0 ? std::string("zero") : out.str());
    return tier.margin == 0 ? "none" : out.str();
}

std::string scenario_margin_text(const ScenarioGate &gate) {
    const auto share = readable(gate.margin * 100) + " % of the baseline";
    if (gate.rule == Rule::not_worse)
        return "not worse: below max(" + readable(gate.floor) + " per run, " + share + ")";
    if (gate.rule == Rule::better)
        return "better beyond " + (gate.margin == 0 ? std::string("zero") : share);
    return gate.margin == 0 ? "none" : share;
}

std::string outcomes_text(const ComparisonRow &row) {
    return std::to_string(row.wins) + " / " + std::to_string(row.ties) + " / " + std::to_string(row.losses);
}

std::string confidence_text(double confidence) {
    std::ostringstream out;
    out << std::setprecision(4) << confidence * 100 << " %";
    return out.str();
}

const ComparisonRow &pooled(const CandidateResult &result, std::size_t m) {
    for (const auto &row : result.rows)
        if (row.metric == m && row.scenario.empty())
            return row;
    throw std::logic_error("A result has no pooled row of a metric");
}

std::string listed(std::span<const std::string> names) {
    std::string text;
    for (const auto &name : names)
        text += (text.empty() ? "" : ", ") + name;
    return text;
}

void write_tiers(std::ostream &out, const Objective &objective, const CandidateResult &result) {
    if (objective.tiers.empty())
        return;
    out << "\n| Tier | Metric | Better | Margin | Baseline | Candidate | Change | Interval | Confidence | "
           "d_z "
           "| "
           "Wins / ties / losses | Verdict |\n"
        << "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |\n";
    for (std::size_t t = 0; t < objective.tiers.size(); ++t) {
        const auto &tier = objective.tiers[t];
        const auto &metric = objective.metrics[tier.metric];
        const auto &row = pooled(result, tier.metric);
        out << "| " << t + 1 << " | " << metric.label << " (`" << metric.name << "`) | "
            << direction_name(metric.direction) << " | " << margin_text(objective, tier) << " | "
            << readable(row.baseline_mean) << " | " << readable(row.candidate_mean) << " | "
            << change_text(row) << " | " << interval_text(row) << " | " << confidence_text(row.confidence)
            << " | " << (row.effect_size ? readable(*row.effect_size) : "") << " | " << outcomes_text(row)
            << " | " << (row.verdict ? verdict_name(*row.verdict) : "left out")
            << (objective.gated(t)      ? ", a gate"
                : objective.has_gates() ? ", reported"
                                        : "")
            << " |\n";
    }
    for (std::size_t t = 0; t < objective.tiers.size(); ++t) {
        const auto &metric = objective.metrics[objective.tiers[t].metric];
        const auto &row = pooled(result, objective.tiers[t].metric);
        if (row.evidence == Evidence::neither_side && row.left_out.empty())
            out << "\nTier " << t + 1 << " says nothing: `" << metric.name
                << "` is zero in every run on both sides, which for this metric is no result.\n";
        if (row.evidence == Evidence::one_side && row.verdict == Verdict::inconclusive)
            out << "\nTier " << t + 1 << " cannot pass: `" << metric.name
                << "` is zero in every run on one side alone in " << listed(row.one_sided)
                << ", and its zero can also mean that nothing was measured.\n";
        if (!row.left_out.empty())
            out << "\nTier " << t + 1 << " leaves out " << listed(row.left_out) << ": a run there has `"
                << metric.name << "` zero on both sides, where its log ratio is not defined"
                << (row.pairs == 0 ? "; with no scenario left, the tier says nothing." : ".") << '\n';
        if (row.corrected > 0)
            out << "\nTier " << t + 1 << " adds " << readable(metric.continuity) << " to both sides of "
                << row.corrected << " pair" << (row.corrected == 1 ? "" : "s") << " with `" << metric.name
                << "` zero on one side only, so that their log ratio exists.\n";
    }
}

void write_scenario_gates(std::ostream &out, const Objective &objective, const CandidateResult &result) {
    for (const auto &gate : objective.scenario_gates) {
        const auto &metric = objective.metrics[gate.metric];
        out << "\nGate per scenario, " << metric.label << " (`" << metric.name << "`), "
            << direction_name(metric.direction) << " is better, margin " << scenario_margin_text(gate)
            << ":\n\n| Scenario | Pairs | Baseline | Candidate | Change | Interval | Confidence | Verdict "
               "|\n| --- | --- | --- | --- | --- | --- | --- | --- |\n";
        for (const auto r : covered_rows(gate, result)) {
            const auto &row = result.rows[r];
            out << "| " << row.scenario << " | " << row.pairs << " | " << readable(row.baseline_mean) << " | "
                << readable(row.candidate_mean) << " | " << change_text(row) << " | " << interval_text(row)
                << " | " << confidence_text(row.confidence) << " | "
                << (row.verdict ? verdict_name(*row.verdict) : "left out, zero in every run")
                << (row.evidence == Evidence::one_side ? ", zero in every run on one side" : "") << " |\n";
        }
        if (const auto unjudged = unjudged_scenarios(objective, gate, result); !unjudged.empty())
            out << "\nOf this gate's scenarios " << unjudged_text(unjudged) << ".\n";
    }
}

void write_scenarios(std::ostream &out, const Objective &objective, const CandidateResult &result,
                     double confidence) {
    if (objective.tiers.empty())
        return;
    out << "\n| Scenario | Metric | Pairs | Baseline | Candidate | Change | 95 % interval | d_z | "
           "Correlation | "
           "Wins / ties / losses |\n"
        << "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |\n";
    for (const auto &tier : objective.tiers)
        for (const auto &row : result.rows) {
            if (row.metric != tier.metric || row.scenario.empty())
                continue;
            out << "| " << row.scenario << " | `" << objective.metrics[row.metric].name << "` | " << row.pairs
                << " | " << readable(row.baseline_mean) << " | " << readable(row.candidate_mean) << " | "
                << change_text(row) << " | " << interval_text(row)
                << (row.confidence == confidence ? "" : " at " + confidence_text(row.confidence)) << " | "
                << (row.effect_size ? readable(*row.effect_size) : "") << " | "
                << (row.correlation ? readable(*row.correlation) : "") << " | " << outcomes_text(row)
                << " |\n";
        }
}

void write_zero_counts(std::ostream &out, const Objective &objective, const CandidateResult &result) {
    bool any = false;
    for (std::size_t m = 0; m < objective.metrics.size(); ++m) {
        if (!objective.metrics[m].zero_goal)
            continue;
        if (!any)
            out << "\nCounts that should be zero, in the candidate's runs:\n\n| Metric | Runs that show one "
                   "| "
                   "Bound at 95 % |\n| --- | --- | --- |\n";
        any = true;
        const auto &row = pooled(result, m);
        out << "| `" << objective.metrics[m].name << "` | " << row.candidate_nonzero << " of " << row.pairs
            << " | ";
        if (row.candidate_nonzero == 0)
            out << "below " << readable(kinetra::rule_of_three(row.pairs) * 100)
                << " % of runs (rule of three)";
        out << " |\n";
    }
}

void write_worst_seeds_of(std::ostream &out, const CandidateResult &result, std::size_t m) {
    out << "| Scenario | Seed | Value | Replay |\n| --- | --- | --- | --- |\n";
    for (const auto &row : result.rows)
        if (row.metric == m && !row.scenario.empty() && row.worst_seed)
            out << "| " << row.scenario << " | " << *row.worst_seed << " | " << readable(row.worst_value)
                << " | `" << row.worst_replay << "` |\n";
}

void write_worst_seeds(std::ostream &out, const Objective &objective, const CandidateResult &result) {
    if (objective.tiers.empty() && objective.scenario_gates.empty())
        return;
    const bool by_scenario =
        result.deciding_scenario_gate ||
        (!result.deciding_tier && !objective.scenario_gates.empty() &&
         (objective.gates.empty() || objective.scenario_gates.front().pooled_before == 0));
    const auto t = result.deciding_tier      ? *result.deciding_tier
                   : objective.gates.empty() ? std::size_t{0}
                                             : objective.gates.front();
    const auto m = by_scenario ? objective.scenario_gates[result.deciding_scenario_gate.value_or(0)].metric
                               : objective.tiers[t].metric;
    out << "\nThe candidate's worst seed per scenario in `" << objective.metrics[m].name
        << "`, the first runs to look at:\n\n";
    write_worst_seeds_of(out, result, m);
}

void write_findings(std::ostream &out, const Objective &objective, const CandidateResult &result) {
    for (const auto t : result.findings) {
        const auto m = objective.tiers[t].metric;
        const auto &row = pooled(result, m);
        out << "\nFinding, not the verdict: tier " << t + 1 << ", " << objective.metrics[m].label << " (`"
            << objective.metrics[m].name << "`), is **" << verdict_name(*row.verdict) << "**, "
            << change_text(row) << ' ' << interval_text(row)
            << ". The candidate's worst seed per scenario in it:\n\n";
        write_worst_seeds_of(out, result, m);
    }
}

std::string scenario_gate_text(const Objective &objective, std::size_t g, const CandidateResult &result) {
    const auto &gate = objective.scenario_gates[g];
    std::string names;
    for (const auto *row : failing_scenarios(gate, result))
        names += (names.empty() ? "" : ", ") + row->scenario + " (" +
                 std::string(verdict_name(*row->verdict)) + ", " + change_text(*row) + ")";
    const auto unjudged = unjudged_scenarios(objective, gate, result);
    return objective.metrics[gate.metric].label +
           " per scenario, a gate: " + (names.empty() ? "no scenario to judge" : names) +
           (unjudged.empty() ? "" : ", " + unjudged_text(unjudged));
}

void write_descriptive(std::ostream &out, const Objective &objective, const CandidateResult &result) {
    bool any = false;
    for (std::size_t m = 0; m < objective.metrics.size(); ++m) {
        if (std::any_of(objective.tiers.begin(), objective.tiers.end(),
                        [&](const Tier &tier) { return tier.metric == m; }) ||
            std::any_of(objective.scenario_gates.begin(), objective.scenario_gates.end(),
                        [&](const ScenarioGate &gate) { return gate.metric == m; }))
            continue;
        if (!any)
            out << "\nDescriptive, never decisive, pooled over the scenarios:\n\n| Metric | Better | "
                   "Baseline | "
                   "Candidate | Change | 95 % interval | Wins / ties / losses |\n| --- | --- | --- | --- | "
                   "--- | "
                   "--- | --- |\n";
        any = true;
        const auto &metric = objective.metrics[m];
        const auto &row = pooled(result, m);
        out << "| " << metric.label << " (`" << metric.name << "`) | " << direction_name(metric.direction)
            << " | " << readable(row.baseline_mean) << " | " << readable(row.candidate_mean) << " | "
            << change_text(row) << " | " << interval_text(row) << " | " << outcomes_text(row) << " |\n";
    }
}
}

bool RunValues::has_data(std::size_t metric) const {
    return std::find(without_data.begin(), without_data.end(), metric) == without_data.end();
}

std::vector<Pairing> pair_variants(std::span<const RunValues> runs, std::string_view baseline) {
    const auto baseline_runs = runs_of(runs, baseline);
    if (baseline_runs.empty())
        throw std::runtime_error("The baseline " + std::string(baseline) + " has no run");
    std::vector<Pairing> pairings;
    for (const auto &variant : variants_of(runs))
        if (variant != baseline)
            pairings.push_back(make_pairing(variant, std::string(baseline), baseline_runs,
                                            runs_of(runs, variant), std::string(baseline)));
    return pairings;
}

std::vector<Pairing> pair_outputs(std::span<const RunValues> baseline, std::span<const RunValues> candidate,
                                  std::string_view baseline_name) {
    const auto variants = variants_of(candidate);
    if (variants != variants_of(baseline))
        throw std::runtime_error("The two outputs do not hold the same variants");
    std::vector<Pairing> pairings;
    for (const auto &variant : variants)
        pairings.push_back(make_pairing(variant, variant + " in " + std::string(baseline_name),
                                        runs_of(baseline, variant), runs_of(candidate, variant),
                                        std::string(baseline_name)));
    return pairings;
}

bool ScenarioGate::covers(std::string_view scenario) const {
    return scenarios.empty() || std::find(scenarios.begin(), scenarios.end(), scenario) != scenarios.end();
}

bool Objective::gated(std::size_t t) const {
    return std::find(gates.begin(), gates.end(), t) != gates.end();
}

bool CandidateResult::scenario_gate_failed(std::size_t g) const {
    return std::find(failed_scenario_gates.begin(), failed_scenario_gates.end(), g) !=
           failed_scenario_gates.end();
}

namespace {
std::size_t gate_metric(const Objective &objective, std::string_view metric, double margin, Rule rule,
                        double floor, double limit) {
    if (!std::isfinite(margin) || margin < 0)
        throw std::invalid_argument("A gate's margin must be a number of zero or more");
    if (!std::isfinite(floor) || floor < 0)
        throw std::invalid_argument("A gate's floor must be a number of zero or more");
    if ((rule == Rule::equivalent || rule == Rule::better) && floor != 0)
        throw std::invalid_argument("The gate " + std::string(metric) +
                                    " has a floor, which only the rule not_worse takes");
    if (rule == Rule::not_worse && floor == 0 && margin == 0)
        throw std::invalid_argument("The gate " + std::string(metric) +
                                    " under the rule not_worse needs a floor or a relative bound above zero");
    if (rule == Rule::at_most && (margin != 0 || floor != 0))
        throw std::invalid_argument("The gate " + std::string(metric) +
                                    " under the rule at_most takes a limit, no margin or floor");
    if (!std::isfinite(limit) || (rule != Rule::at_most && limit != 0))
        throw std::invalid_argument("The gate " + std::string(metric) +
                                    ": only the rule at_most takes a limit, and it must be finite");
    const auto match = std::find_if(objective.metrics.begin(), objective.metrics.end(),
                                    [&](const Metric &candidate) { return candidate.name == metric; });
    if (match == objective.metrics.end()) {
        std::string names;
        for (const auto &tier : objective.tiers)
            names += (names.empty() ? "" : ", ") + objective.metrics.at(tier.metric).name;
        throw std::invalid_argument("The gate " + std::string(metric) +
                                    " names no metric of the lab; the tiers are " + names);
    }
    return std::size_t(match - objective.metrics.begin());
}
}

Objective with_gate(Objective objective, std::string_view metric, double margin, Rule rule, double floor,
                    double limit) {
    const auto m = gate_metric(objective, metric, margin, rule, floor, limit);
    auto tier = std::find_if(objective.tiers.begin(), objective.tiers.end(),
                             [&](const Tier &candidate) { return candidate.metric == m; });
    if (tier == objective.tiers.end()) {
        objective.tiers.push_back({.metric = m, .margin = margin});
        tier = objective.tiers.end() - 1;
    }
    const auto t = std::size_t(tier - objective.tiers.begin());
    if (objective.gated(t))
        throw std::invalid_argument("The gate " + std::string(metric) + " is given twice");
    tier->margin = margin;
    tier->rule = rule;
    tier->floor = floor;
    tier->limit = limit;
    objective.gates.push_back(t);
    return objective;
}

Objective with_scenario_gate(Objective objective, std::string_view metric, double margin, Rule rule,
                             double floor, std::vector<std::string> scenarios) {
    const auto m = gate_metric(objective, metric, margin, rule, floor, 0);
    if (rule == Rule::at_most)
        throw std::invalid_argument(
            "The gate " + std::string(metric) +
            " under the rule at_most already holds in every run, so not per scenario");
    if (std::any_of(objective.scenario_gates.begin(), objective.scenario_gates.end(),
                    [&](const ScenarioGate &gate) { return gate.metric == m; }))
        throw std::invalid_argument("The gate " + std::string(metric) + " per scenario is given twice");
    objective.scenario_gates.push_back({.metric = m,
                                        .margin = margin,
                                        .rule = rule,
                                        .floor = floor,
                                        .scenarios = std::move(scenarios),
                                        .pooled_before = objective.gates.size()});
    return objective;
}

std::string_view verdict_name(Verdict verdict) {
    switch (verdict) {
    case Verdict::better:
        return "better";
    case Verdict::equivalent:
        return "equivalent";
    case Verdict::worse:
        return "worse";
    case Verdict::not_worse:
        return "not worse";
    case Verdict::within_limit:
        return "within the limit";
    case Verdict::not_better:
        return "not better";
    case Verdict::inconclusive:
        break;
    }
    return "inconclusive";
}

Verdict judge(const std::optional<kinetra::Interval> &worse_oriented, double margin) {
    if (!worse_oriented)
        return Verdict::inconclusive;
    if (worse_oriented->high < -margin)
        return Verdict::better;
    if (worse_oriented->low > 0 && worse_oriented->high > margin)
        return Verdict::worse;
    return kinetra::equivalent(*worse_oriented, margin) ? Verdict::equivalent : Verdict::inconclusive;
}

Verdict judge_not_worse(const std::optional<kinetra::Interval> &worse_oriented, double bound) {
    if (!worse_oriented)
        return Verdict::inconclusive;
    if (worse_oriented->high < bound)
        return Verdict::not_worse;
    return worse_oriented->low > 0 ? Verdict::worse : Verdict::inconclusive;
}

Verdict judge_at_most(double largest, double limit) {
    return largest <= limit ? Verdict::within_limit : Verdict::worse;
}

std::vector<CandidateResult> compare(const Objective &objective, std::span<const Pairing> pairings,
                                     const ComparisonSettings &settings) {
    validate(objective, pairings);
    std::vector<CandidateResult> results;
    std::vector<std::vector<kinetra::Bootstrap>> tier_bootstraps(objective.tiers.size());
    for (const auto &pairing : pairings) {
        CandidateResult result;
        result.candidate = pairing.candidate;
        result.baseline = pairing.baseline;
        for (std::size_t m = 0; m < objective.metrics.size(); ++m) {
            auto [row, bootstrap] = pooled_row(objective.metrics[m], m, pairing, settings);
            set_interval(row, bootstrap, 1 - settings.alpha);
            for (std::size_t t = 0; t < objective.tiers.size(); ++t)
                if (objective.tiers[t].metric == m)
                    tier_bootstraps[t].push_back(bootstrap);
            result.rows.push_back(std::move(row));
        }
        for (std::size_t m = 0; m < objective.metrics.size(); ++m)
            for (std::size_t s = 0; s < pairing.scenarios.size(); ++s)
                result.rows.push_back(scenario_row(objective.metrics[m], m, pairing, s, settings));
        results.push_back(std::move(result));
    }
    for (std::size_t t = 0; t < objective.tiers.size(); ++t) {
        std::vector<double> p_values;
        for (const auto &bootstrap : tier_bootstraps[t])
            p_values.push_back(kinetra::bootstrap_p_value(bootstrap).value_or(1));
        const auto levels = kinetra::holm_levels(p_values, settings.alpha);
        const auto &tier = objective.tiers[t];
        for (std::size_t k = 0; k < results.size(); ++k) {
            auto &row = results[k].rows[tier.metric];
            set_interval(row, tier_bootstraps[t][k], 1 - levels[k]);
            row.tier = t;
            const auto &metric = objective.metrics[tier.metric];
            find_evidence(row, metric, pairings[k]);
            if (tier.rule == Rule::at_most)
                judge_limit(row, metric, tier, pairings[k]);
            else
                judge_evidence(row, metric, tier);
        }
    }
    for (const auto &gate : objective.scenario_gates) {
        std::vector<double> p_values;
        for (std::size_t k = 0; k < results.size(); ++k)
            p_values.push_back(hardest_p_value(gate, results[k], pairings[k]));
        const auto levels = kinetra::holm_levels(p_values, settings.alpha);
        for (std::size_t k = 0; k < results.size(); ++k)
            results[k].scenario_gate_verdicts.push_back(
                judge_scenarios(objective, gate, results[k], pairings[k], 1 - levels[k], settings));
    }
    for (auto &result : results)
        decide(objective, result);
    return results;
}

std::vector<const ComparisonRow *> failing_scenarios(const ScenarioGate &gate,
                                                     const CandidateResult &result) {
    std::vector<const ComparisonRow *> failing;
    for (const auto r : covered_rows(gate, result))
        if (result.rows[r].verdict && !passes(*result.rows[r].verdict, gate.rule))
            failing.push_back(&result.rows[r]);
    return failing;
}

std::vector<std::string> unjudged_scenarios(std::span<const std::string> gate,
                                            std::span<const std::string> experiment,
                                            std::span<const std::string> ran) {
    std::vector<std::string> unjudged;
    for (const auto &scenario : gate.empty() ? experiment : gate)
        if (std::find(ran.begin(), ran.end(), scenario) == ran.end())
            unjudged.push_back(scenario);
    return unjudged;
}

std::vector<std::string> unjudged_scenarios(const Objective &objective, const ScenarioGate &gate,
                                            const CandidateResult &result) {
    std::vector<std::string> ran;
    for (const auto r : covered_rows(gate, result))
        ran.push_back(result.rows[r].scenario);
    return unjudged_scenarios(gate.scenarios, objective.scenarios, ran);
}

std::string unjudged_text(std::span<const std::string> scenarios) {
    return scenarios.empty() ? "" : "not judged: " + listed(scenarios) + " (did not run)";
}

int verdict_status(std::span<const CandidateResult> results) {
    const auto any = [&](Verdict verdict) {
        return std::any_of(results.begin(), results.end(),
                           [&](const CandidateResult &result) { return result.verdict == verdict; });
    };
    const bool gate_failed = std::any_of(results.begin(), results.end(), [](const CandidateResult &result) {
        return result.gated && (result.verdict == Verdict::better || result.verdict == Verdict::not_better);
    });
    return any(Verdict::worse) || gate_failed ? 1 : any(Verdict::inconclusive) ? 3 : 0;
}

std::string comparison_csv(const Objective &objective, std::span<const CandidateResult> results) {
    std::ostringstream out;
    out << "candidate,baseline,metric,scenario,tier,pairs,baseline_mean,candidate_mean,statistic,estimate,"
           "low,"
           "high,confidence,relative_change,relative_low,relative_high,effect_size,wins,ties,losses,"
           "correlation,p_value,margin,verdict,worst_seed,worst_value,worst_replay\n";
    for (const auto &result : results) {
        for (const auto &row : result.rows) {
            write_csv_field(out, result.candidate);
            out << ',';
            write_csv_field(out, result.baseline);
            out << ',' << objective.metrics[row.metric].name << ',';
            write_csv_field(out, row.scenario.empty() ? "*" : row.scenario);
            out << ',' << (row.tier ? std::to_string(*row.tier + 1) : "") << ',' << row.pairs << ','
                << csv_number(row.baseline_mean) << ',' << csv_number(row.candidate_mean) << ','
                << (row.statistic == Pooling::log_ratio ? "log_ratio" : "difference") << ','
                << csv_number(row.estimate) << ',' << (row.interval ? csv_number(row.interval->low) : "")
                << ',' << (row.interval ? csv_number(row.interval->high) : "") << ','
                << csv_number(row.confidence) << ',' << csv_optional(row.relative_change) << ','
                << (row.relative_interval ? csv_number(row.relative_interval->low) : "") << ','
                << (row.relative_interval ? csv_number(row.relative_interval->high) : "") << ','
                << csv_optional(row.effect_size) << ',' << row.wins << ',' << row.ties << ',' << row.losses
                << ',' << csv_optional(row.correlation) << ',' << csv_optional(row.p_value) << ','
                << (row.tier || row.verdict ? csv_number(row.margin) : "") << ','
                << (row.verdict ? verdict_name(*row.verdict) : "") << ',' << csv_optional(row.worst_seed)
                << ',' << (row.worst_seed ? csv_number(row.worst_value) : "") << ',';
            write_csv_field(out, row.worst_replay);
            out << '\n';
        }
        for (const auto &gate : objective.scenario_gates)
            for (const auto &scenario : unjudged_scenarios(objective, gate, result)) {
                write_csv_field(out, result.candidate);
                out << ',';
                write_csv_field(out, result.baseline);
                out << ',' << objective.metrics[gate.metric].name << ',';
                write_csv_field(out, scenario);
                out << ",,0" << std::string(18, ',') << "not judged,,,\n";
            }
    }
    return out.str();
}

std::string report_markdown(const Objective &objective, std::span<const CandidateResult> results,
                            const ReportContext &context, const ComparisonSettings &settings) {
    std::ostringstream out;
    out << "# Comparison: " << context.title << "\n\n";
    for (const auto &fact : context.facts)
        out << "- " << fact << '\n';
    out << "- Intervals: a paired bootstrap of " << settings.bootstrap.resamples
        << " resamples within each scenario (seed " << settings.bootstrap.seed << "), at least "
        << settings.bootstrap.minimum_pairs << " pairs per scenario; the tiers'"
        << (objective.scenario_gates.empty() ? "" : " and the gates' per scenario")
        << " at the confidence Holm's "
        << "correction over " << results.size() << " candidate" << (results.size() == 1 ? "" : "s")
        << " gives, the others at " << confidence_text(1 - settings.alpha) << ".\n";
    out << "\n## Verdict\n\n| Candidate | Baseline | Verdict | Decided by |\n| --- | --- | --- | --- |\n";
    for (const auto &result : results) {
        out << "| " << result.candidate << " | " << result.baseline << " | **" << verdict_name(result.verdict)
            << "** | ";
        if (result.deciding_tier || result.deciding_scenario_gate) {
            if (result.deciding_scenario_gate) {
                out << scenario_gate_text(objective, *result.deciding_scenario_gate, result);
            } else {
                const auto &metric = objective.metrics[objective.tiers[*result.deciding_tier].metric];
                out << "tier " << *result.deciding_tier + 1 << ", " << metric.label
                    << (result.gated ? ", a gate" : "");
            }
            const std::size_t others = result.deciding_scenario_gate ? 0 : 1;
            for (std::size_t f = others; f < result.failed_gates.size(); ++f) {
                const auto t = result.failed_gates[f];
                const auto &row = result.rows[objective.tiers[t].metric];
                out << (f == others ? "; also not equivalent: " : ", ") << "tier " << t + 1 << ", "
                    << objective.metrics[objective.tiers[t].metric].label << " ("
                    << (row.verdict ? verdict_name(*row.verdict) : "left out") << ')';
            }
            for (const auto g : result.failed_scenario_gates)
                if (g != result.deciding_scenario_gate)
                    out << "; also " << scenario_gate_text(objective, g, result);
        } else {
            const bool not_worse =
                !objective.scenario_gates.empty() ||
                std::any_of(objective.gates.begin(), objective.gates.end(), [&](std::size_t t) {
                    const auto verdict = result.rows[objective.tiers[t].metric].verdict;
                    return verdict == Verdict::not_worse || verdict == Verdict::within_limit ||
                           verdict == Verdict::better;
                });
            out << (!result.gated ? "every tier equivalent"
                    : not_worse   ? "every gate passes"
                                  : "every gate equivalent");
            if (!result.gated &&
                std::any_of(objective.tiers.begin(), objective.tiers.end(),
                            [&](const Tier &tier) { return !result.rows[tier.metric].verdict; }))
                out << " or left out";
        }
        for (std::size_t g = 0; g < objective.scenario_gates.size(); ++g) {
            const auto &gate = objective.scenario_gates[g];
            const auto unjudged = unjudged_scenarios(objective, gate, result);
            if (!unjudged.empty() && !result.scenario_gate_failed(g))
                out << "; " << objective.metrics[gate.metric].label << " per scenario, a gate, "
                    << unjudged_text(unjudged);
        }
        out << " |\n";
    }
    out << "\nTier by tier: *better* when the tier's interval lies wholly past the margin on the better "
           "side (below zero without a margin); *worse* when it lies wholly on the worse side of zero "
           "and reaches past the margin; *equivalent* when it lies within the margin; *inconclusive* "
           "otherwise, as when it straddles zero. ";
    if (!objective.gates.empty()) {
        out << "This experiment has " << (objective.gates.size() == 1 ? "a gate" : "gates") << ", ";
        for (std::size_t g = 0; g < objective.gates.size(); ++g)
            out << (g == 0                            ? ""
                    : g + 1 == objective.gates.size() ? " and "
                                                      : ", ")
                << "tier " << objective.gates[g] + 1 << ", "
                << objective.metrics[objective.tiers[objective.gates[g]].metric].label;
        out << ": each asks for equivalence, so better fails a gate as worse does, and the candidate passes "
               "only "
               "when every gate is equivalent; the first gate that is not decides its verdict. The other "
               "tiers "
               "are reported, and one that is better or worse is a finding with its replay commands, not the "
               "verdict.\n";
        if (std::any_of(objective.gates.begin(), objective.gates.end(),
                        [&](std::size_t t) { return objective.tiers[t].rule == Rule::not_worse; }))
            out << "A gate whose margin reads *not worse* asks only that: it passes, *not worse*, when the "
                   "upper "
                   "end of its interval stays below the larger of its floor and its share of the baseline, "
                   "however far below zero the interval lies, so a smaller value never fails it, nor does a "
                   "count that stays zero in every run on both sides; it is "
                   "*worse* "
                   "when its interval also lies wholly above zero.\n";
        if (std::any_of(objective.gates.begin(), objective.gates.end(),
                        [&](std::size_t t) { return objective.tiers[t].rule == Rule::at_most; }))
            out << "A gate whose margin reads *at most* is absolute: it passes, *within the limit*, when the "
                   "metric stays at or below its limit in every run of the candidate, and is *worse* "
                   "otherwise, whatever the baseline and the interval say.\n";
        if (std::any_of(objective.gates.begin(), objective.gates.end(),
                        [&](std::size_t t) { return objective.tiers[t].rule == Rule::better; }))
            out << "A gate whose margin reads *better beyond* asks for a gain: it passes, *better*, only "
                   "when "
                   "its whole interval lies past the margin on the better side, and is *not better* "
                   "otherwise, *worse* when the interval lies wholly on the worse side of zero and reaches "
                   "past the margin.\n";
    }
    if (!objective.scenario_gates.empty())
        out << "A gate *per scenario* judges each of its scenarios by itself, on the paired differences "
               "there, and passes only when every one passes: a gain in one scenario never pays for a loss "
               "in another. A pass needs all scenarios at once, so the number of scenarios takes no "
               "correction; the number of candidates takes Holm's, over each candidate's largest p value.\n";
    if (objective.has_gates())
        out << "Zero in every run on both sides is a result only for a metric whose zero means none, as a "
               "count of contacts: it passes *not worse* and *equivalent*, never *better*. For any other "
               "metric it is left out, because more is better or nothing may have been measured, and so is a "
               "metric pooled by its log ratio where that is defined, which it is not at zero. A gate "
               "with nothing left to judge is *inconclusive*. Zero in every run on one side alone is "
               "*inconclusive* too when less is better and nothing may have been measured there.\n";
    if (!objective.has_gates())
        out << "An equivalent or inconclusive tier passes to the next; when none is better or worse, the "
               "candidate is inconclusive if a tier is: more seeds, or the user decides.\n";
    for (const auto &result : results) {
        out << "\n## " << result.candidate << " against " << result.baseline << '\n';
        write_tiers(out, objective, result);
        write_scenario_gates(out, objective, result);
        write_scenarios(out, objective, result, 1 - settings.alpha);
        write_zero_counts(out, objective, result);
        write_worst_seeds(out, objective, result);
        write_findings(out, objective, result);
        write_descriptive(out, objective, result);
    }
    return out.str();
}
}
