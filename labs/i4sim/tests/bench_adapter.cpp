#include "i4sim/testing/bench_adapter.h"
#include "i4sim/blueprint/scenario.h"
#include "i4sim/testing/invariants.h"
#include "i4sim/testing/showcase.h"
#include "kinetra_lab/testing/guarantee_mutation_names.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>
#include <stdexcept>

namespace i4sim::test {
namespace {
constexpr std::uint64_t most_ticks = 100000000;

std::filesystem::path floor_path(const std::string &name, const std::filesystem::path &base) {
    if (name.size() > 5 && name.ends_with(".json"))
        return base / name;
    if (name == "test-environment" || name == "disruption-environment" || name == "aisle-rush-environment")
        return fixture_blueprint(name);
    return default_blueprint_directory() / (name + ".json");
}

std::size_t column(std::string_view columns, std::string_view name) {
    std::size_t index = 0, start = 0;
    while (true) {
        const auto end = columns.find(',', start);
        if (columns.substr(start, end - start) == name)
            return index;
        if (end == std::string_view::npos)
            throw std::logic_error("No column " + std::string(name));
        start = end + 1;
        ++index;
    }
}

const std::size_t compared_columns =
    std::size_t(std::count(BenchAdapter::columns.begin(), BenchAdapter::columns.end(), ',')) + 1;
const std::size_t runs_columns = compared_columns + 3;

double number_field(std::span<const std::string> fields, std::string_view name) {
    const auto &field =
        fields[name == "ticks_per_second" ? compared_columns + 1 : column(BenchAdapter::columns, name)];
    std::size_t used = 0;
    double value = 0;
    try {
        value = std::stod(field, &used);
    } catch (const std::exception &) {
        used = 0;
    }
    if (used == 0 || used != field.size() || !std::isfinite(value))
        throw std::runtime_error("Column " + std::string(name) + " holds no number: " + field);
    return value;
}

void write_file(const std::filesystem::path &path, const std::string &text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
    if (!out)
        throw std::runtime_error("Cannot write " + path.string());
}
}

NumericsSettings parse_numerics_settings(const std::string &json, const std::string &context) {
    const auto object = nlohmann::json::parse(json, nullptr, false);
    if (!object.is_object())
        throw std::runtime_error(context + " must be a JSON object");
    NumericsSettings settings;
    for (const auto &item : object.items()) {
        if (item.key() != "routeTiesByTravel")
            throw std::runtime_error("Unknown property in " + context + ": " + item.key());
        if (!item.value().is_boolean())
            throw std::runtime_error(context + "." + item.key() + " must be true or false");
        settings.route_ties_by_travel = item.value().get<bool>();
    }
    return settings;
}

GeometrySettings parse_geometry_settings(const std::string &json, const std::string &context) {
    const auto object = nlohmann::json::parse(json, nullptr, false);
    if (!object.is_object())
        throw std::runtime_error(context + " must be a JSON object");
    GeometrySettings settings;
    for (const auto &item : object.items()) {
        if (item.key() == "guaranteeMutation") {
            const auto mutation =
                item.value().is_string()
                    ? kinetra_lab::testing::guarantee_mutation_of(item.value().get<std::string>())
                    : std::nullopt;
            if (!mutation)
                throw std::runtime_error(context + ".guaranteeMutation must be one of " +
                                         std::string(kinetra_lab::testing::known_guarantee_mutations));
            settings.guarantee_mutation = *mutation;
            continue;
        }
        bool *flag = nullptr;
        if (item.key() == "exactPredicates")
            flag = &settings.exact_predicates;
        else if (item.key() == "guaranteedAvoidance")
            flag = &settings.guaranteed_avoidance;
        else
            throw std::runtime_error("Unknown property in " + context + ": " + item.key());
        if (!item.value().is_boolean())
            throw std::runtime_error(context + "." + item.key() + " must be true or false");
        *flag = item.value().get<bool>();
    }
    if (settings.guarantee_mutation != kinetra::GuaranteeMutation::none && !settings.guaranteed_avoidance)
        throw std::runtime_error(context + ".guaranteeMutation needs guaranteedAvoidance");
    return settings;
}

VariantPlanning parse_variant_planning(const std::string &json, const std::string &context) {
    const auto object = nlohmann::json::parse(json, nullptr, false);
    if (!object.is_object())
        throw std::runtime_error(context + " must be a JSON object");
    VariantPlanning planning;
    for (const auto &item : object.items()) {
        if (item.key() == "assignment") {
            if (item.value() == "nearest")
                planning.settings.assignment = WorkAssignment::nearest;
            else if (item.value() == "together")
                planning.settings.assignment = WorkAssignment::together;
            else
                throw std::runtime_error(context + ".assignment must be one of \"nearest\" or \"together\"");
            continue;
        }
        if (item.key() == "reservationMutation") {
            if (item.value() == "ignore_others")
                planning.settings.reservation_mutation = ReservationMutation::ignore_others;
            else
                throw std::runtime_error(context + ".reservationMutation must be \"ignore_others\"");
            continue;
        }
        bool *flag = nullptr;
        if (item.key() == "waitForGraph")
            flag = &planning.settings.wait_for_graph;
        else if (item.key() == "detourClearance")
            flag = &planning.settings.detour_clearance;
        else if (item.key() == "reservations")
            flag = &planning.settings.reservations;
        else if (item.key() == "demandParking")
            flag = &planning.settings.demand_parking;
        else if (item.key() == "planOnly")
            flag = &planning.plan_only;
        else
            throw std::runtime_error("Unknown property in " + context + ": " + item.key());
        if (!item.value().is_boolean())
            throw std::runtime_error(context + "." + item.key() + " must be true or false");
        *flag = item.value().get<bool>();
    }
    planning.names_reservations = object.contains("reservations") || object.contains("reservationMutation");
    if (planning.plan_only && !planning.names_reservations)
        planning.settings.reservations = false;
    if (planning.plan_only && planning.settings.reservations)
        throw std::runtime_error(context + ".planOnly and reservations exclude each other");
    if (planning.settings.reservation_mutation != ReservationMutation::none &&
        !planning.settings.reservations)
        throw std::runtime_error(context + ".reservationMutation needs reservations");
    return planning;
}

BenchAdapter::BenchAdapter(const kinetra::Experiment &experiment,
                           std::span<const std::string> variant_settings, double seconds,
                           const std::filesystem::path &base, double warmup_seconds)
    : seconds_(seconds), warmup_seconds_(warmup_seconds) {
    if (variant_settings.size() != experiment.variants.size())
        throw std::invalid_argument("Every variant needs its settings");
    if (!(warmup_seconds >= 0) || !(warmup_seconds < seconds))
        throw std::runtime_error("The warm-up must be at least 0 and shorter than seconds");
    std::set<std::string> stems;
    for (const auto &name : experiment.scenarios) {
        const auto path = floor_path(name, base);
        std::string stem;
        for (const char c : path.stem().string())
            stem += char(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        if (!stems.insert(stem).second)
            throw std::runtime_error("Duplicate blueprint: " + name);
        try {
            auto blueprint = load_blueprint(path);
            const auto scenario = load_scenario(path);
            floors_.push_back({name, path, std::move(blueprint),
                               scenario ? scenario->disruptions : std::vector<ScenarioDisruption>{}});
        } catch (const std::exception &e) {
            throw std::runtime_error("Blueprint " + name + ": " + e.what());
        }
    }
    for (std::size_t v = 0; v < experiment.variants.size(); ++v) {
        const auto &name = experiment.variants[v];
        const auto context = "variants." + name;
        const auto parts = split_variant(variant_settings[v]);
        auto settings = parse_motion_settings(parts.motion, context);
        settings.numerics = parse_numerics_settings(parts.numerics, context + ".numerics");
        settings.geometry = parse_geometry_settings(parts.geometry, context + ".geometry");
        auto planning = parse_variant_planning(parts.planning, context + ".planning");
        settings.planning = planning.settings;
        if (!planning.names_reservations && !can_drive_by_plans(settings))
            settings.planning.reservations = false;
        if (settings.planning.reservations && !can_drive_by_plans(settings))
            throw std::runtime_error(context + ".planning.reservations needs path planning, waitForGraph and "
                                               "geometry.guaranteedAvoidance");
        settings = with_profile_defaults(settings);
        variants_.push_back({name, settings, parse_variant_transform(parts.transform, context + ".transform"),
                             planning.plan_only});
        if (seconds_ * variants_.back().settings.steps_per_second > double(most_ticks))
            throw std::runtime_error("seconds give variant " + name + " more than 100000000 ticks");
        if (!variants_.back().transform.identity())
            for (const auto &floor : floors_)
                try {
                    (void)variants_.back().transform.of(floor.blueprint, 0);
                } catch (const std::invalid_argument &e) {
                    throw std::runtime_error(context + ".transform on " + floor.name + ": " + e.what());
                }
    }
}

namespace {
std::uint64_t ticks_of(double seconds, unsigned steps_per_second) {
    const double ticks = seconds * steps_per_second;
    return std::uint64_t(std::ceil(ticks - 1e-9 * ticks));
}
}

std::uint64_t BenchAdapter::ticks(const BenchVariant &variant) const {
    return std::max<std::uint64_t>(1, ticks_of(seconds_, variant.settings.steps_per_second));
}

std::uint64_t BenchAdapter::warmup_ticks(const BenchVariant &variant) const {
    return ticks_of(warmup_seconds_, variant.settings.steps_per_second);
}

MotionRun BenchAdapter::run(const kinetra::ExperimentRun &run,
                            const std::optional<std::filesystem::path> &event_log, kinetra::Log *log) const {
    const auto &variant = variants_.at(run.variant);
    const auto &blueprint = floors_.at(run.scenario).blueprint;
    auto result =
        run_motion(variant.transform.identity() ? blueprint : variant.transform.of(blueprint, run.seed),
                   run.seed, variant.settings,
                   {.ticks = ticks(variant),
                    .warmup_ticks = warmup_ticks(variant),
                    .keep_events = event_log.has_value(),
                    .check_invariants = true,
                    .log = log,
                    .disruptions = floors_.at(run.scenario).disruptions,
                    .plan_only = variant.plan_only});
    if (event_log) {
        write_events(*event_log, result.events);
        result.events = {};
    }
    return result;
}

void BenchAdapter::write_values(std::ostream &out, const MotionRun &result) const {
    out << result.completed << ',' << result.contacts << ',' << result.contact_ticks << ','
        << std::setprecision(17) << result.acceleration_change << std::setprecision(6) << ','
        << result.stuck_movers << ',' << result.stuck_at_end << ',' << result.passing_plans << ','
        << result.passing_cancelled << ',' << result.passing_contacts << ',' << result.contact_episodes << ','
        << result.safety_stops << ',' << result.safety_stop_ticks << ',' << result.ticks << ','
        << result.safety_cuts << ',' << result.negligible_cuts << ',' << std::setprecision(10)
        << result.products_per_hour << ',' << result.waiting_seconds << ',' << result.active_goal_seconds
        << std::setprecision(6);
    for (const auto count : result.violations)
        out << ',' << count;
    out << ',';
    if (result.first_violation_tick)
        out << *result.first_violation_tick;
    out << ',' << result.border_stop_ticks << ',' << result.infeasible_stop_ticks << ','
        << result.border_contact_ticks << ',' << result.infeasible_solves << ',' << result.unguarded_solves
        << std::setprecision(17) << ',' << result.turning_per_meter << ',' << result.peak_curvature << ','
        << result.path_length_ratio << std::setprecision(6) << ',' << result.measured_legs << ','
        << result.smoothing_fallbacks;
    const auto &planning = result.planning;
    const auto waiting = [&](WaitCause cause) { return planning.waiting_seconds[std::size_t(cause)]; };
    out << std::setprecision(10) << ',' << planning.longest_standstill;
    for (const auto &standstills : {planning.cycles, planning.seals})
        out << ',' << standstills.found << ',' << standstills.late << ',' << standstills.longest_seconds;
    out << ',' << waiting(WaitCause::cycle) << ',' << waiting(WaitCause::seal) << ','
        << waiting(WaitCause::turn) << ',' << waiting(WaitCause::processing) << ','
        << waiting(WaitCause::congestion) << ',' << waiting(WaitCause::unnamed) << ',' << planning.replans
        << ',' << planning.route_recoveries << ',' << planning.corridor_recoveries << ','
        << planning.right_of_ways << ',' << planning.make_ways << ',' << planning.stranded << ','
        << planning.passing_timeouts << ',' << planning.departures << ',' << planning.products << ','
        << planning.empty_travel << std::setprecision(6);
    const auto &plan = result.plan_only;
    out << ',' << plan.counts.goals << ',' << plan.counts.goals_without_plan << ',' << plan.counts.plans
        << ',' << plan.counts.start_taken << ',' << plan.counts.goal_taken << ',' << plan.counts.no_route
        << ',' << plan.conflicts << ',' << plan.counts.arrivals << ',' << plan.counts.planned_seconds << ','
        << plan.counts.driven_seconds << ',' << plan.counts.error_seconds;
    for (std::size_t cause = 1; cause < plan.counts.by_cause.size(); ++cause)
        out << ',' << plan.counts.by_cause[cause];
    out << ',' << plan.counts.extend_failed << ',' << plan.counts.start_tight << ',' << plan.counts.goal_tight
        << ',' << plan.ends_taken;
}

std::optional<std::string> BenchAdapter::violation(const MotionRun &result) const {
    if (!result.first_violation_tick)
        return std::nullopt;
    std::string text;
    for (std::size_t i = 0; i < invariants.size(); ++i)
        if (result.violations[i] > 0)
            text += std::string(invariant_name(invariants[i])) + ' ' + std::to_string(result.violations[i]) +
                    ", ";
    return text + "first " + result.first_violation;
}

std::filesystem::path BenchAdapter::event_file(const kinetra::ExperimentRun &run) const {
    return std::filesystem::path(variants_.at(run.variant).name) /
           (floors_.at(run.scenario).path.stem().string() + '-' + std::to_string(run.seed) + ".csv");
}

void BenchAdapter::report(std::ostream &out, const std::optional<std::filesystem::path> &output,
                          std::span<const kinetra::ExperimentRun> runs,
                          std::span<const MotionRun> results) const {
    const auto summaries = summarize_runs(*this, runs, results);
    write_summary_table(out, summaries);
    if (!output)
        return;
    std::ostringstream summary;
    write_summary_csv(summary, summaries);
    write_file(*output / "summary.csv", summary.str());
    std::ostringstream floors;
    write_summary_csv(floors, summarize_runs(*this, runs, results, true), true);
    write_file(*output / "floors.csv", floors.str());
}

BenchMetrics::BenchMetrics(std::span<const std::string> variants,
                           std::span<const std::string> variant_settings)
    : variants_(variants.begin(), variants.end()) {
    if (variant_settings.size() != variants.size())
        throw std::invalid_argument("Every variant needs its settings");
    for (std::size_t v = 0; v < variants.size(); ++v)
        steps_per_second_.push_back(
            parse_motion_settings(split_variant(variant_settings[v]).motion, "variants." + variants[v])
                .steps_per_second);
}

std::vector<double> BenchMetrics::values(std::span<const std::string> fields) const {
    if (fields.size() != runs_columns)
        throw std::runtime_error("A line of runs.csv has " + std::to_string(fields.size()) + " fields, not " +
                                 std::to_string(runs_columns));
    const auto variant = std::find(variants_.begin(), variants_.end(), fields[0]);
    if (variant == variants_.end())
        throw std::runtime_error("runs.csv names an unknown variant: " + fields[0]);
    const double rate = steps_per_second_[std::size_t(variant - variants_.begin())];
    const auto field = [&](std::string_view name) { return number_field(fields, name); };
    const double goal_hours = field("active_goal_mover_s") / 3600;
    const double steering_contact_ticks =
        field("safety_cuts") - field("negligible_cuts") + field("contact_ticks");
    const double empty_kilometers = field("empty_travel_m") / 1000;
    double timers = 0;
    for (const auto name :
         {"replan_timers", "route_recovery_timers", "corridor_recovery_timers", "right_of_way_timers",
          "make_way_timers", "stranded_timers", "passing_timers", "departure_timers"})
        timers += field(name);
    const std::array<double, metrics.size()> values{
        steering_contact_ticks / rate,
        field("products_per_hour"),
        goal_hours > 0 ? field("waiting_mover_s") / goal_hours : 0,
        field("waiting_mover_s"),
        field("overlap_violations") + field("motion_violations") + field("conservation_violations"),
        field("contacts"),
        field("safety_cuts"),
        field("negligible_cuts"),
        field("safety_stops"),
        field("safety_stop_ticks") / rate,
        field("contact_ticks") / rate,
        field("contact_episodes"),
        field("stuck_movers"),
        field("stuck_at_end"),
        field("acceleration_change"),
        field("ticks_per_second"),
        (field("safety_stop_ticks") - field("border_stop_ticks")) / rate,
        field("border_stop_ticks") / rate,
        field("infeasible_stop_ticks") / rate,
        (field("contact_ticks") - field("border_contact_ticks")) / rate,
        field("border_contact_ticks") / rate,
        field("infeasible_solves") / rate,
        field("unguarded_solves") / rate,
        field("turning_per_meter"),
        field("peak_curvature"),
        field("path_length_ratio"),
        field("smoothing_fallbacks"),
        field("longest_standstill_s"),
        field("wait_cycles"),
        field("longest_wait_cycle_s"),
        field("seals"),
        field("longest_seal_s"),
        field("cycle_wait_mover_s"),
        field("seal_wait_mover_s"),
        field("turn_wait_mover_s"),
        field("processing_wait_mover_s"),
        field("congestion_wait_mover_s"),
        field("unnamed_wait_mover_s"),
        timers,
        empty_kilometers > 0 ? field("measured_products") / empty_kilometers : 0,
        field("planned_conflicts"),
    };
    return {values.begin(), values.end()};
}

bool BenchMetrics::has_data(std::string_view metric, std::span<const std::string> fields) const {
    if (metric == "products_per_empty_km")
        return number_field(fields, "empty_travel_m") > 0;
    return metric != "waiting_s_per_goal_h" || number_field(fields, "active_goal_mover_s") > 0;
}

std::vector<ModeSummary> summarize_runs(const BenchAdapter &adapter,
                                        std::span<const kinetra::ExperimentRun> runs,
                                        std::span<const MotionRun> results, bool per_floor) {
    std::vector<ModeSummary> summaries;
    const auto &variants = adapter.variants();
    const auto &floors = adapter.floors();
    for (std::size_t v = 0; v < variants.size(); ++v) {
        const std::size_t floor_count = per_floor ? floors.size() : 1;
        for (std::size_t f = 0; f < floor_count; ++f) {
            ModeSummary summary{.mode = variants[v].name,
                                .blueprint = per_floor ? floors[f].name : std::string{}};
            const double rate = variants[v].settings.steps_per_second;
            double completed = 0;
            for (std::size_t i = 0; i < runs.size(); ++i) {
                if (runs[i].variant != v || (per_floor && runs[i].scenario != f))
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
                summary.safety_cuts += result.safety_cuts;
                for (const auto count : result.violations)
                    summary.violations += count;
                summary.products_per_hour_mean += result.products_per_hour;
                summary.waiting_displacement_seconds += result.waiting_seconds;
                summary.stuck_at_end += result.stuck_at_end;
                summary.safety_stop_seconds += double(result.safety_stop_ticks) / rate;
                summary.contact_seconds += double(result.contact_ticks) / rate;
                summary.ticks += result.ticks;
                summary.run_seconds += result.seconds;
            }
            if (summary.runs == 0)
                continue;
            summary.completed_mean = completed / double(summary.runs);
            summary.products_per_hour_mean /= double(summary.runs);
            summaries.push_back(std::move(summary));
        }
    }
    return summaries;
}

void write_summary_csv(std::ostream &out, std::span<const ModeSummary> summaries, bool per_floor) {
    out << (per_floor ? "mode,blueprint," : "mode,")
        << "runs,completed_mean,completed_min,completed_max,contacts,contact_episodes,runs_with_contacts,"
           "safety_stops,stuck_at_end,safety_stop_seconds,contact_seconds,ticks,run_"
           "seconds,safety_cuts,products_per_hour_mean,waiting_displacement_seconds,invariant_violations\n";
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
            << s.contact_seconds << std::defaultfloat << ',' << s.ticks << ',' << std::fixed
            << std::setprecision(1) << s.run_seconds << std::defaultfloat << ',' << s.safety_cuts << ','
            << std::fixed << std::setprecision(2) << s.products_per_hour_mean << ',' << std::setprecision(1)
            << s.waiting_displacement_seconds << std::defaultfloat << ',' << s.violations << '\n';
    }
}

void write_summary_table(std::ostream &out, std::span<const ModeSummary> summaries) {
    std::size_t width = 4;
    for (const auto &s : summaries)
        width = std::max(width, s.mode.size());
    out << std::left << std::setw(int(width)) << "mode" << std::right << std::setw(6) << "runs"
        << std::setw(26) << "products mean (min-max)" << std::setw(10) << "contacts" << std::setw(10)
        << "episodes" << std::setw(12) << "touch runs" << std::setw(8) << "stops" << std::setw(9) << "stop s"
        << std::setw(8) << "stuck" << std::setw(9) << "cuts" << std::setw(12) << "violations" << '\n';
    for (const auto &s : summaries) {
        std::ostringstream products;
        products << std::fixed << std::setprecision(1) << s.completed_mean << " (" << s.completed_min << '-'
                 << s.completed_max << ')';
        out << std::left << std::setw(int(width)) << s.mode << std::right << std::setw(6) << s.runs
            << std::setw(26) << products.str() << std::setw(10) << s.contacts << std::setw(10)
            << s.contact_episodes << std::setw(12) << s.runs_with_contacts << std::setw(8) << s.safety_stops
            << std::fixed << std::setprecision(1) << std::setw(9) << s.safety_stop_seconds
            << std::defaultfloat << std::setw(8) << s.stuck_at_end << std::setw(9) << s.safety_cuts
            << std::setw(12) << s.violations << '\n';
    }
}
}
