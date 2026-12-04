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
/// The runs of `runs` whose variant is `variant`, in order.
std::vector<const RunValues *> runs_of(std::span<const RunValues> runs, std::string_view variant) {
    std::vector<const RunValues *> selected;
    for (const auto &run : runs)
        if (run.variant == variant)
            selected.push_back(&run);
    return selected;
}

/// The variants of `runs` in the order they first appear.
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

/// Pairs `candidate`'s runs with `baseline`'s by scenario and seed. Both must hold the same
/// scenarios and seeds; `where` names the baseline's side in an error.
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
                                    .candidate_replay = run->replay});
    }
    return pairing;
}

/// The values of metric `m` of one side of `pairs`.
std::vector<double> side(const std::vector<Pair> &pairs, std::size_t m, bool candidate) {
    std::vector<double> values;
    values.reserve(pairs.size());
    for (const auto &pair : pairs) {
        const auto &all = candidate ? pair.candidate : pair.baseline;
        values.push_back(all.at(m));
    }
    return values;
}

/// Wins, ties and losses of the candidate from a paired summary, by `direction`.
void count_outcomes(ComparisonRow &row, const kinetra::PairedSummary &summary, Direction direction) {
    const bool lower = direction == Direction::lower_is_better;
    row.wins += lower ? summary.lower : summary.higher;
    row.ties += summary.equal;
    row.losses += lower ? summary.higher : summary.lower;
}

/// An interval divided by `denominator`, which is not zero.
kinetra::Interval scaled(const kinetra::Interval &interval, double denominator) {
    const double a = interval.low / denominator, b = interval.high / denominator;
    return {std::min(a, b), std::max(a, b)};
}

/// The row of metric `m` on scenario `s` of `pairing`.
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
    const auto bootstrap =
        kinetra::stratified_bootstrap(kinetra::differences(baseline, candidate), settings.bootstrap);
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

/// The row of metric `m` pooled over every scenario of `pairing`, and its bootstrap. Pooled by
/// log ratio where defined, over the scenarios in which no pair lacks the metric on both sides.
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
    // Pooled by log ratio only when every value is positive, otherwise by difference; where
    // defined always by log ratio.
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
            // A pair with the metric zero on one side only takes the continuity on both sides
            // (Haldane's correction), so that its log ratio exists and a total loss shows.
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
    // No scenario left gives no distribution and so no interval.
    auto bootstrap = strata.empty() ? kinetra::Bootstrap{.pairs = row.pairs, .estimate = {}, .resampled = {}}
                                    : kinetra::stratified_bootstrap(strata, settings.bootstrap);
    row.estimate = bootstrap.estimate.value_or(0);
    row.p_value = kinetra::bootstrap_p_value(bootstrap);
    // Log ratios are dimensionless, so their d_z over every scenario means something; differences
    // of scenarios whose values differ by orders of magnitude mix their scales.
    if (logs)
        row.effect_size = kinetra::standardized_difference(all);
    if (logs && bootstrap.estimate)
        row.relative_change = std::exp(row.estimate) - 1;
    else if (!logs && row.baseline_mean != 0)
        row.relative_change = row.estimate / row.baseline_mean;
    return {row, std::move(bootstrap)};
}

/// Sets the interval of `row` from `bootstrap` at `confidence`, and its relative interval.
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

/// The tier's verdict on its pooled row: the interval oriented so that positive is worse, in
/// relative terms for a log ratio and in the metric's units for a difference.
void judge_tier(ComparisonRow &row, const Metric &metric, const Tier &tier) {
    // Every scenario left out: the tier says nothing.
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
        // One-sided the other way (#247): only an interval wholly past the margin on the better
        // side passes; one that is worse stays worse, and anything else is not better.
        const auto verdict = judge(interval, row.margin);
        row.verdict = verdict == Verdict::better || verdict == Verdict::worse ? verdict : Verdict::not_better;
        return;
    }
    // The floor is in the metric's units per run; a relative interval takes it as a share of the
    // baseline, which a log ratio's positive values give.
    const double floor = !relative                ? tier.floor
                         : row.baseline_mean != 0 ? tier.floor / std::abs(row.baseline_mean)
                                                  : 0;
    row.margin = std::max(floor, row.margin);
    row.verdict = judge_not_worse(interval, row.margin);
}

/// Whether a gate under `rule` with `verdict` passes: equivalent, not worse under
/// Rule::not_worse, within the limit under Rule::at_most, or better under Rule::better.
bool passes(Verdict verdict, Rule rule) {
    if (rule == Rule::better)
        return verdict == Verdict::better;
    return verdict == Verdict::equivalent || verdict == Verdict::not_worse ||
           verdict == Verdict::within_limit;
}

/// The largest value of metric `m` over the candidate's runs of `pairing`.
double largest_candidate(const Pairing &pairing, std::size_t m) {
    double largest = -std::numeric_limits<double>::infinity();
    for (const auto &pairs : pairing.pairs)
        for (const auto &pair : pairs)
            largest = std::max(largest, pair.candidate[m]);
    return largest;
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

// --- Writing ---------------------------------------------------------------------------------

/// A number as comparison.csv writes it: twelve significant digits, so a last bit that a C
/// library rounds differently does not show.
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

/// A number for a reader: four significant digits at most, without an exponent.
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

/// A fraction as a signed percentage with one decimal (0.0234 is `+2.3 %`).
std::string percent(double fraction) {
    std::ostringstream out;
    out << std::showpos << std::fixed << std::setprecision(1) << fraction * 100 << " %";
    auto text = out.str();
    return text == "-0.0 %" || text == "+0.0 %" ? "0.0 %" : text;
}

std::string direction_name(Direction direction) {
    return direction == Direction::lower_is_better ? "lower" : "higher";
}

/// The change of a row for a reader: relative when the baseline is not zero, else the difference.
std::string change_text(const ComparisonRow &row) {
    if (row.pairs == 0)
        return "";
    if (row.relative_change)
        return percent(*row.relative_change);
    return (row.estimate > 0 ? "+" : "") + readable(row.estimate);
}

/// The interval of a row for a reader, relative when the change is.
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

std::string outcomes_text(const ComparisonRow &row) {
    return std::to_string(row.wins) + " / " + std::to_string(row.ties) + " / " + std::to_string(row.losses);
}

std::string confidence_text(double confidence) {
    std::ostringstream out;
    out << std::setprecision(4) << confidence * 100 << " %";
    return out.str();
}

/// The pooled row of metric `m` in `result`.
const ComparisonRow &pooled(const CandidateResult &result, std::size_t m) {
    for (const auto &row : result.rows)
        if (row.metric == m && row.scenario.empty())
            return row;
    throw std::logic_error("A result has no pooled row of a metric");
}

void write_tiers(std::ostream &out, const Objective &objective, const CandidateResult &result) {
    out << "| Tier | Metric | Better | Margin | Baseline | Candidate | Change | Interval | Confidence | d_z "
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
            << (objective.gated(t)         ? ", a gate"
                : !objective.gates.empty() ? ", reported"
                                           : "")
            << " |\n";
    }
    for (std::size_t t = 0; t < objective.tiers.size(); ++t) {
        const auto &metric = objective.metrics[objective.tiers[t].metric];
        const auto &row = pooled(result, objective.tiers[t].metric);
        std::string names;
        for (const auto &scenario : row.left_out)
            names += (names.empty() ? "" : ", ") + scenario;
        if (!row.left_out.empty())
            out << "\nTier " << t + 1 << " leaves out " << names << ": a run there has `" << metric.name
                << "` zero on both sides, where its log ratio is not defined"
                << (row.pairs == 0 ? "; with no scenario left, the tier says nothing." : ".") << '\n';
        if (row.corrected > 0)
            out << "\nTier " << t + 1 << " adds " << readable(metric.continuity) << " to both sides of "
                << row.corrected << " pair" << (row.corrected == 1 ? "" : "s") << " with `" << metric.name
                << "` zero on one side only, so that their log ratio exists.\n";
    }
}

void write_scenarios(std::ostream &out, const Objective &objective, const CandidateResult &result) {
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
                << change_text(row) << " | " << interval_text(row) << " | "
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

/// The candidate's worst seed per scenario in metric `m`, with its replay command.
void write_worst_seeds_of(std::ostream &out, const CandidateResult &result, std::size_t m) {
    out << "| Scenario | Seed | Value | Replay |\n| --- | --- | --- | --- |\n";
    for (const auto &row : result.rows)
        if (row.metric == m && !row.scenario.empty() && row.worst_seed)
            out << "| " << row.scenario << " | " << *row.worst_seed << " | " << readable(row.worst_value)
                << " | `" << row.worst_replay << "` |\n";
}

void write_worst_seeds(std::ostream &out, const Objective &objective, const CandidateResult &result) {
    if (objective.tiers.empty())
        return;
    // Without a deciding tier, every tier or gate equivalent: the first gate's, or tier 1's.
    const auto t = result.deciding_tier      ? *result.deciding_tier
                   : objective.gates.empty() ? std::size_t{0}
                                             : objective.gates.front();
    const auto m = objective.tiers[t].metric;
    out << "\nThe candidate's worst seed per scenario in `" << objective.metrics[m].name
        << "`, the first runs to look at:\n\n";
    write_worst_seeds_of(out, result, m);
}

/// Under gates: each other tier that is better or worse, a finding with its replay commands.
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

void write_descriptive(std::ostream &out, const Objective &objective, const CandidateResult &result) {
    bool any = false;
    for (std::size_t m = 0; m < objective.metrics.size(); ++m) {
        if (std::any_of(objective.tiers.begin(), objective.tiers.end(),
                        [&](const Tier &tier) { return tier.metric == m; }))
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
} // namespace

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

bool Objective::gated(std::size_t t) const {
    return std::find(gates.begin(), gates.end(), t) != gates.end();
}

Objective with_gate(Objective objective, std::string_view metric, double margin, Rule rule, double floor,
                    double limit) {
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
    const auto m = std::size_t(match - objective.metrics.begin());
    auto tier = std::find_if(objective.tiers.begin(), objective.tiers.end(),
                             [&](const Tier &candidate) { return candidate.metric == m; });
    // A metric that is no tier, such as a tier's metric in other units, is judged as a tier
    // after the lab's own.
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
    // Better only when the whole interval lies past the margin on the better side, below zero
    // without one; worse as soon as it lies wholly above zero and reaches past the margin. The
    // asymmetry is deliberate: a real loss is caught quickly, a gain must be shown beyond the
    // margin (settled with the user on 2026-12-03).
    if (worse_oriented->high < -margin)
        return Verdict::better;
    // Worse only when the whole interval lies above zero, so that a change shown worse is
    // worse; one that straddles zero is inconclusive on this tier and the next tier decides
    // (settled with the user on 2026-12-03).
    if (worse_oriented->low > 0 && worse_oriented->high > margin)
        return Verdict::worse;
    return kinetra::equivalent(*worse_oriented, margin) ? Verdict::equivalent : Verdict::inconclusive;
}

Verdict judge_not_worse(const std::optional<kinetra::Interval> &worse_oriented, double bound) {
    if (!worse_oriented)
        return Verdict::inconclusive;
    // One-sided: only the upper end counts, so a candidate that is better, however much, passes
    // (settled with the user on 2026-12-04). It fails as worse as judge() does, once the whole
    // interval lies above zero; one that straddles zero and reaches the bound is open.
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
    // The pooled bootstrap of every tier of every candidate, for Holm's correction over the
    // candidates.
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
        // A candidate without a distribution has no interval and is never rejected.
        std::vector<double> p_values;
        for (const auto &bootstrap : tier_bootstraps[t])
            p_values.push_back(kinetra::bootstrap_p_value(bootstrap).value_or(1));
        const auto levels = kinetra::holm_levels(p_values, settings.alpha);
        const auto &tier = objective.tiers[t];
        for (std::size_t k = 0; k < results.size(); ++k) {
            auto &row = results[k].rows[tier.metric];
            set_interval(row, tier_bootstraps[t][k], 1 - levels[k]);
            row.tier = t;
            if (tier.rule == Rule::at_most) {
                // Absolute: every run of the candidate, whatever the baseline and the interval.
                row.margin = tier.limit;
                row.verdict = judge_at_most(largest_candidate(pairings[k], tier.metric), tier.limit);
                continue;
            }
            judge_tier(row, objective.metrics[tier.metric], tier);
        }
    }
    for (auto &result : results) {
        result.gated = !objective.gates.empty();
        // The tiers that decide: under gates the gates in their order, otherwise every tier in
        // the objective's.
        std::vector<std::size_t> deciding = objective.gates;
        if (!result.gated)
            for (std::size_t t = 0; t < objective.tiers.size(); ++t)
                deciding.push_back(t);
        // The first tier that is better or worse decides. An equivalent or inconclusive tier
        // passes to the next, as does one that says nothing; with none decisive, an inconclusive
        // tier leaves the candidate inconclusive, named by the first such tier. A gate that says
        // nothing, every scenario left out, cannot show equivalence: it is inconclusive.
        std::optional<std::size_t> open;
        for (const auto t : deciding) {
            auto row_verdict = result.rows[objective.tiers[t].metric].verdict;
            if (!row_verdict && result.gated)
                row_verdict = Verdict::inconclusive;
            if (!row_verdict)
                continue;
            const auto verdict = *row_verdict;
            const bool passed = result.gated && passes(verdict, objective.tiers[t].rule);
            if (result.gated && !passed)
                result.failed_gates.push_back(t);
            // A gate under Rule::better that passes decides nothing; one that is not better
            // decides as a worse one does.
            if (!passed &&
                (verdict == Verdict::better || verdict == Verdict::worse || verdict == Verdict::not_better)) {
                if (!result.deciding_tier) {
                    result.verdict = verdict;
                    result.deciding_tier = t;
                }
                if (!result.gated)
                    break;
            }
            if (verdict == Verdict::inconclusive && !open)
                open = t;
        }
        if (!result.deciding_tier && open) {
            result.verdict = Verdict::inconclusive;
            result.deciding_tier = open;
        }
        // The deciding gate first, then the others that failed in their order.
        if (result.deciding_tier)
            std::stable_partition(result.failed_gates.begin(), result.failed_gates.end(),
                                  [&](std::size_t t) { return t == *result.deciding_tier; });
        if (result.gated)
            for (std::size_t t = 0; t < objective.tiers.size(); ++t) {
                const auto verdict = result.rows[objective.tiers[t].metric].verdict;
                if (!objective.gated(t) && (verdict == Verdict::better || verdict == Verdict::worse))
                    result.findings.push_back(t);
            }
    }
    return results;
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
    for (const auto &result : results)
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
                << (row.tier ? csv_number(row.margin) : "") << ','
                << (row.verdict ? verdict_name(*row.verdict) : "") << ',' << csv_optional(row.worst_seed)
                << ',' << (row.worst_seed ? csv_number(row.worst_value) : "") << ',';
            write_csv_field(out, row.worst_replay);
            out << '\n';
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
        << settings.bootstrap.minimum_pairs << " pairs per scenario; the tiers' at the confidence Holm's "
        << "correction over " << results.size() << " candidate" << (results.size() == 1 ? "" : "s")
        << " gives, the others at " << confidence_text(1 - settings.alpha) << ".\n";
    out << "\n## Verdict\n\n| Candidate | Baseline | Verdict | Decided by |\n| --- | --- | --- | --- |\n";
    for (const auto &result : results) {
        out << "| " << result.candidate << " | " << result.baseline << " | **" << verdict_name(result.verdict)
            << "** | ";
        if (result.deciding_tier) {
            const auto &metric = objective.metrics[objective.tiers[*result.deciding_tier].metric];
            out << "tier " << *result.deciding_tier + 1 << ", " << metric.label
                << (result.gated ? ", a gate" : "");
            // Under gates, every other gate that is not equivalent, so the report says each that
            // failed.
            for (std::size_t f = 1; f < result.failed_gates.size(); ++f) {
                const auto t = result.failed_gates[f];
                const auto &row = result.rows[objective.tiers[t].metric];
                out << (f == 1 ? "; also not equivalent: " : ", ") << "tier " << t + 1 << ", "
                    << objective.metrics[objective.tiers[t].metric].label << " ("
                    << (row.verdict ? verdict_name(*row.verdict) : "left out") << ')';
            }
        } else {
            // A gate under the rule not_worse, at_most or better passes without being equivalent.
            const bool not_worse =
                std::any_of(objective.gates.begin(), objective.gates.end(), [&](std::size_t t) {
                    const auto verdict = result.rows[objective.tiers[t].metric].verdict;
                    return verdict == Verdict::not_worse || verdict == Verdict::within_limit ||
                           verdict == Verdict::better;
                });
            out << (!result.gated ? "every tier equivalent"
                    : not_worse   ? "every gate passes"
                                  : "every gate equivalent");
            for (const auto &tier : objective.tiers)
                if (!result.rows[tier.metric].verdict) {
                    out << " or left out";
                    break;
                }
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
                   "however far below zero the interval lies, so a smaller value never fails it; it is "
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
    } else
        out << "An equivalent or inconclusive tier passes to the next; when none is better or worse, the "
               "candidate is inconclusive if a tier is: more seeds, or the user decides.\n";
    for (const auto &result : results) {
        out << "\n## " << result.candidate << " against " << result.baseline << "\n\n";
        write_tiers(out, objective, result);
        write_scenarios(out, objective, result);
        write_zero_counts(out, objective, result);
        write_worst_seeds(out, objective, result);
        write_findings(out, objective, result);
        write_descriptive(out, objective, result);
    }
    return out.str();
}
} // namespace bench
