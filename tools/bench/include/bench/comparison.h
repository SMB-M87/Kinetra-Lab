#pragma once
// The paired comparison of kinetra_bench, whatever the lab: candidates against a baseline on the
// same scenarios and seeds, each metric's differences with a bootstrap interval, effect sizes and
// the worst seed, and the verdict of the lab's objective, an ordered list of tiers. The
// statistics are Kinetra's (kinetra/experiment/statistics.h); this file pairs the runs, orients
// the intervals by each metric's direction, applies the margins and writes comparison.csv and
// report.md.
//
// A comparison is either of two variants within one output (`run` with a `baseline` in the
// experiment) or of one variant across two outputs of the same experiment (`compare`, a
// baseline build against a candidate build).
#include <kinetra/experiment/statistics.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace bench {
/// Which way a metric improves.
enum class Direction { lower_is_better, higher_is_better };

/// How the differences of a metric are pooled over scenarios whose values differ by orders of
/// magnitude.
enum class Pooling {
    /// The stratified mean of `log(candidate / baseline)`, as a relative change: for rates that
    /// are positive in every run, such as products per hour. A metric with a value that is not
    /// positive in some run falls back to `difference` for that comparison.
    log_ratio,
    /// The stratified mean of `candidate - baseline`, every scenario weighing the same: for
    /// counts that can be zero.
    difference,
    /// The stratified mean of `log(candidate / baseline)` over the scenarios where the metric
    /// occurs, each weighing the same: for a rate that some scenarios lack, such as Demo's legs
    /// per minute, zero in Terrain, which commands no legs. A scenario in which a pair has the
    /// metric zero on both sides leaves the pooled row. A pair with it zero on one side only
    /// adds the metric's `continuity` to both sides before its log ratio (Haldane's
    /// correction), so that a total loss shows as a loss. Never falls back to `difference`, so
    /// that a scenario with a large rate does not outweigh one with a small rate (settled with
    /// the user on 2026-12-03).
    log_ratio_where_defined,
};

/// A metric the comparison reads from every run.
struct Metric {
    /// Its column name in comparison.csv, with its unit (`products_per_hour`).
    std::string name;
    /// What it measures, for a reader of report.md.
    std::string label;
    Direction direction{Direction::lower_is_better};
    Pooling pooling{Pooling::difference};
    /// A count that should be zero in every run (contacts, cuts): the report gives how many runs
    /// show one, or the rule-of-three bound when none does.
    bool zero_goal{};
    /// Pooled by log ratio where defined: what a pair with the metric zero on one side only adds
    /// to both of its sides before the log ratio, in the metric's units; positive. For Demo's
    /// legs per minute, half a leg per run.
    double continuity{};
};

/// How a tier judges its interval.
enum class Rule {
    /// Two-sided, by judge(): better, equivalent, worse or inconclusive within the margin.
    equivalent,
    /// One-sided, for a gate that asks only that the candidate is no worse, as i4sim's tier 1 in
    /// a convergence check (settled with the user on 2026-12-04): it passes, `not_worse`, when
    /// the upper end of the interval oriented so that positive is worse stays below the larger
    /// of the tier's `floor` and its `margin` as a fraction of the baseline. A smaller value
    /// never fails it. By judge_not_worse().
    not_worse,
    /// Absolute, for a gate that asks a bound of every run of the candidate, as Demo's guarantee
    /// gate asks zero contact episodes between agents in every run (#245): it passes,
    /// `within_limit`, when the metric is at most the tier's `limit` in every run of the
    /// candidate, and is `worse` otherwise, whatever the baseline and the interval say.
    at_most,
    /// One-sided toward a gain, for a gate that asks the candidate to improve, as #247's path
    /// columns ask turning per metre and peak curvature to fall by more than 10 %: it passes,
    /// `better`, only when judge() finds the tier better, its whole interval past the margin on
    /// the better side; it is `worse` when judge() finds it worse, and `not_better` otherwise.
    better,
};

/// A tier of an objective: a metric and its margin.
struct Tier {
    /// Index into Objective::metrics.
    std::size_t metric{};
    /// The margin as a fraction of the baseline (0.01 is 1 %): of the relative change for a
    /// metric pooled by log ratio, of the stratified baseline mean for one pooled by difference.
    /// Zero or more. Under Rule::not_worse, the relative part of the bound.
    double margin{};
    Rule rule{Rule::equivalent};
    /// Under Rule::not_worse, the absolute part of the bound, in the metric's units per run
    /// (i4sim's tier 1: 0.05 mover-seconds); zero or more, and zero under the other rules.
    double floor{};
    /// Under Rule::at_most, the largest value a run of the candidate may have, in the metric's
    /// units per run; finite, and zero under the other rules. The margin is zero under it.
    double limit{};
};

/// A lab's objective: its metrics, and the tiers that decide, most important first. The
/// metrics that are no tier are descriptive.
struct Objective {
    std::vector<Metric> metrics;
    std::vector<Tier> tiers;
    /// The gates, indices into `tiers` in the experiment's order: the tiers that decide, where
    /// the experiment asks for equivalence on each, as a metamorphic relation or a convergence
    /// check does. The other tiers are judged alike but only reported: a better or worse one is
    /// a finding, never the verdict. Empty: every tier decides in its order.
    std::vector<std::size_t> gates;

    /// Whether tier `t` is a gate.
    bool gated(std::size_t t) const;
};

/// What one run gives the comparison.
struct RunValues {
    std::string variant, scenario;
    std::uint32_t seed{};
    /// One value per metric of the objective, in its order; each finite.
    std::vector<double> values;
    /// The command that repeats the run alone.
    std::string replay;
};

/// One seed of one scenario, run by the baseline and by the candidate.
struct Pair {
    std::uint32_t seed{};
    std::vector<double> baseline, candidate;
    std::string candidate_replay;
};

/// A candidate against its baseline: their runs paired by scenario and seed.
struct Pairing {
    /// Names for a reader: the variants, or a variant in two outputs.
    std::string candidate, baseline;
    /// The scenarios in the order of the runs, and the pairs of each, in the order of the runs.
    std::vector<std::string> scenarios;
    std::vector<std::vector<Pair>> pairs;
};

/// Pairs each variant of `runs` but `baseline` with `baseline`, by scenario and seed, in the
/// order the variants first appear. Throws std::runtime_error when `baseline` has no run, or a
/// candidate's runs and the baseline's differ in their scenarios and seeds.
std::vector<Pairing> pair_variants(std::span<const RunValues> runs, std::string_view baseline);

/// Pairs every variant of `candidate` with the same variant of `baseline`, two outputs of the
/// same experiment, by scenario and seed. Names the sides `variant` and `variant` in
/// `baseline_name`. Throws std::runtime_error unless both hold the same runs.
std::vector<Pairing> pair_outputs(std::span<const RunValues> baseline, std::span<const RunValues> candidate,
                                  std::string_view baseline_name);

/// `objective` with one more gate on the metric named `metric`, with `margin` and `rule` (an
/// experiment's `gates`, applied in their order); under Rule::not_worse, `margin` is the
/// relative part of the bound and `floor` its absolute part; under Rule::at_most, `limit` is the
/// largest value a run may have. A tier with that metric takes the gate's margin, rule, floor and
/// limit and becomes a gate; a metric of the lab that is no tier becomes
/// a tier after the lab's and a gate. Gated, only the gates decide, and every gate must pass:
/// equivalent, under Rule::not_worse not worse, under Rule::at_most within the limit, under
/// Rule::better better; the other tiers are reported. Throws std::invalid_argument, naming the tiers'
/// metrics, when no metric has that name; when the metric is gated already; for a margin or floor that is
/// negative or not finite, or a limit that is not finite; for a floor under Rule::equivalent or Rule::better;
/// under Rule::not_worse with a floor and a margin both zero, a bound that only a candidate shown better
/// could pass; for a margin or floor under Rule::at_most; or for a limit under another rule.
Objective with_gate(Objective objective, std::string_view metric, double margin, Rule rule = Rule::equivalent,
                    double floor = 0, double limit = 0);

/// What a tier, or a whole comparison, concludes. `not_worse` only on a tier under
/// Rule::not_worse and `within_limit` only on one under Rule::at_most, where each passes as
/// `equivalent` does; `not_better` only on a tier under Rule::better, where it fails as `worse`
/// does, and only there does `better` pass.
enum class Verdict { better, equivalent, worse, inconclusive, not_worse, within_limit, not_better };

/// The name of `verdict` as the report writes it.
std::string_view verdict_name(Verdict verdict);

/// The verdict of one tier from its interval oriented so that positive is worse, in the units of
/// `margin` (zero or more): `better` when the whole interval lies below `-margin` (below zero
/// with no margin); `worse` when it lies wholly above zero and reaches past the margin;
/// `equivalent` when it lies within the margin on both sides; `inconclusive` otherwise, an
/// interval that straddles zero or `-margin` among them, and when there is no interval. The
/// asymmetry is deliberate, so that a real loss is still caught quickly (rules settled with the
/// user on 2026-12-03).
Verdict judge(const std::optional<kinetra::Interval> &worse_oriented, double margin);

/// The verdict of a tier under Rule::not_worse from its interval oriented so that positive is
/// worse, in the units of `bound` (positive): `not_worse` when its upper end lies below `bound`,
/// however far below zero; `worse` when it reaches `bound` and lies wholly above zero;
/// `inconclusive` otherwise, and when there is no interval.
Verdict judge_not_worse(const std::optional<kinetra::Interval> &worse_oriented, double bound);

/// The verdict of a tier under Rule::at_most from the largest value of its metric over the
/// candidate's runs: `within_limit` when it is at most `limit`, otherwise `worse`.
Verdict judge_at_most(double largest, double limit);

/// One line of comparison.csv: one metric of one candidate, on one scenario or pooled.
struct ComparisonRow {
    std::size_t metric{};
    /// The scenario, or empty for the row pooled over every scenario.
    std::string scenario;
    std::size_t pairs{};
    /// Means of each side; pooled, the mean over scenarios of each scenario's mean.
    double baseline_mean{}, candidate_mean{};
    /// How the estimate and its interval are expressed: per scenario and for a metric pooled by
    /// difference, the mean difference; pooled by log ratio, the mean log ratio (never
    /// `log_ratio_where_defined`, which pools by log ratio).
    Pooling statistic{Pooling::difference};
    /// Pooled by log ratio where defined: the scenarios the row leaves out, in which a pair has
    /// the metric zero on both sides. Its pairs, means and counts are those of the other
    /// scenarios; with none left, the row has no pair and its tier no verdict.
    std::vector<std::string> left_out;
    /// Pooled by log ratio where defined: the pairs with the metric zero on one side only, whose
    /// log ratio takes the metric's continuity on both sides.
    std::size_t corrected{};
    /// The estimate, and its interval at `confidence`; no interval with too few pairs.
    double estimate{};
    std::optional<kinetra::Interval> interval;
    double confidence{0.95};
    /// The estimate and its interval as a relative change (0.02 is 2 %); none when the baseline
    /// mean is zero.
    std::optional<double> relative_change;
    std::optional<kinetra::Interval> relative_interval;
    /// d_z of the differences (of the log ratios, pooled by log ratio); none pooled by difference
    /// over scenarios, where scales mix.
    std::optional<double> effect_size;
    /// Pairs in which the candidate is better, equal and worse, by the metric's direction.
    std::size_t wins{}, ties{}, losses{};
    /// Correlation within pairs; per scenario only.
    std::optional<double> correlation;
    std::optional<double> p_value;
    /// The candidate's seed with the worst value of the metric, and that value and its replay
    /// command; per scenario only.
    std::optional<std::uint32_t> worst_seed;
    double worst_value{};
    std::string worst_replay;
    /// Runs of the candidate in which the metric is not zero.
    std::size_t candidate_nonzero{};
    /// The tier this pooled row decides, and its margin in the units of the oriented interval
    /// (under Rule::not_worse, the bound the upper end must stay below; under Rule::at_most, the
    /// limit every run must stay at or below) and its verdict. No verdict when the
    /// row has no pair, every scenario left out: the tier says nothing and passes to the next, and under a
    /// gate leaves it inconclusive.
    std::optional<std::size_t> tier;
    double margin{};
    std::optional<Verdict> verdict;
};

/// The comparison of one candidate with its baseline.
struct CandidateResult {
    std::string candidate, baseline;
    /// Pooled rows first, one per metric in the objective's order, then per scenario.
    std::vector<ComparisonRow> rows;
    Verdict verdict{Verdict::equivalent};
    /// The tier that decided, an index into Objective::tiers: the first better or worse one, or
    /// without one the first inconclusive one; none when every tier is equivalent. Under gates,
    /// the same over the gates in their order: the first gate that does not pass.
    std::optional<std::size_t> deciding_tier;
    /// Under gates: the verdict asks for equivalence, so `better` fails it as `worse` does.
    bool gated{};
    /// Under gates: the gates that do not pass (neither equivalent nor, under Rule::not_worse,
    /// not worse), in the gates' order, the deciding one first; empty when the candidate passes
    /// every gate.
    std::vector<std::size_t> failed_gates;
    /// Under gates: the other tiers that are better or worse, in the objective's order; each a
    /// finding, reported with the candidate's worst seeds and their replay commands.
    std::vector<std::size_t> findings;
};

/// How the statistics are taken.
struct ComparisonSettings {
    /// The family-wise error rate of the tiers' intervals: each tier's intervals over the
    /// candidates are Holm-corrected at this level; every other interval is at `1 - alpha`.
    double alpha{0.05};
    kinetra::BootstrapSettings bootstrap{};
};

/// Compares every pairing under `objective`. A tier's verdict uses its pooled interval, at the
/// confidence Holm's step-down gives it among the candidates (kinetra::holm_levels). A
/// candidate's verdict is that of its first tier that is better or worse: an equivalent or
/// inconclusive tier passes to the next. With none such, it is inconclusive when a tier is,
/// decided by the first inconclusive tier, and otherwise equivalent. A tier pooled by log ratio
/// where defined whose every scenario is left out has no verdict and passes to the next; as a
/// gate it is inconclusive. Under gates, the same rule runs over the gates alone, in their
/// order, so the candidate is equivalent only when every gate passes, a gate under
/// Rule::not_worse when it is not worse, a gate under Rule::at_most when every run of the
/// candidate is within its limit, a gate under Rule::better when it is better, which then
/// decides nothing, while one that is not better decides as a worse one does; the other tiers
/// that are better or worse are findings.
/// Throws std::invalid_argument for an objective whose tier names no metric, has a negative
/// margin or floor, a floor under Rule::equivalent, or a bound of zero under Rule::not_worse, a
/// margin or floor under Rule::at_most or a limit under another rule, or one that is not finite,
/// a metric pooled by log ratio where defined without a positive finite continuity,
/// a gate that names no tier or one tier twice, a run with another number of values than the objective has
/// metrics, or a nonfinite value.
std::vector<CandidateResult> compare(const Objective &objective, std::span<const Pairing> pairings,
                                     const ComparisonSettings &settings = {});

/// The exit status of a comparison: 1 when a candidate is worse, or better under gates (a
/// difference where equivalence is asked), or not better on a gate under Rule::better,
/// otherwise 3 when one is inconclusive, otherwise 0.
int verdict_status(std::span<const CandidateResult> results);

/// The text of comparison.csv: a header and one line per row of every result.
std::string comparison_csv(const Objective &objective, std::span<const CandidateResult> results);

/// What report.md says about where the results come from.
struct ReportContext {
    /// The title: the experiment's description or its file.
    std::string title;
    /// Lines on the experiment and the builds, each written as a list item.
    std::vector<std::string> facts;
};

/// The text of report.md: the verdict per candidate and the tier that decided, the tiers'
/// pooled rows, the tiers per scenario, the zero counts with their rule-of-three bounds, the
/// worst seeds of the deciding metric with their replay commands, under gates the findings with
/// the worst seeds of each, and the descriptive metrics.
std::string report_markdown(const Objective &objective, std::span<const CandidateResult> results,
                            const ReportContext &context, const ComparisonSettings &settings = {});
} // namespace bench
