#include "i4sim/simulation/event_log_entry.h"
#include "i4sim/testing/bench_adapter.h"
#include "i4sim/testing/invariants.h"
#include "i4sim/testing/named_motion.h"
#include "i4sim/testing/new_default.h"
#include "i4sim/testing/same_motion.h"
#include "i4sim/testing/showcase.h"

#include <doctest/doctest.h>

#include <kinetra/experiment/runner.h>
#include <kinetra/testing/failure_artifacts.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <numeric>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace i4sim;
using namespace i4sim::test;

namespace {
BenchAdapter adapter(const std::vector<std::string> &floors,
                     const std::vector<std::pair<std::string, std::string>> &variants, double seconds = 1.5,
                     double warmup = 0) {
    kinetra::Experiment experiment{.variants = {}, .scenarios = floors, .seeds = {1}};
    std::vector<std::string> settings;
    for (const auto &[name, json] : variants) {
        experiment.variants.push_back(name);
        settings.push_back(json);
    }
    return BenchAdapter(experiment, settings, seconds, fixture_blueprint("test-environment").parent_path(),
                        warmup);
}

kinetra::Experiment matrix(const BenchAdapter &bench, std::vector<std::uint32_t> seeds = {1, 2}) {
    kinetra::Experiment experiment{.variants = {}, .scenarios = {}, .seeds = std::move(seeds)};
    for (const auto &variant : bench.variants())
        experiment.variants.push_back(variant.name);
    for (const auto &floor : bench.floors())
        experiment.scenarios.push_back(floor.name);
    return experiment;
}

std::string fault(const std::vector<std::string> &floors,
                  const std::vector<std::pair<std::string, std::string>> &variants, double seconds = 0.045,
                  double warmup = 0) {
    try {
        adapter(floors, variants, seconds, warmup);
    } catch (const std::runtime_error &e) {
        return e.what();
    }
    return "";
}

void check_same(const MotionRun &a, const MotionRun &b) {
    CHECK(a.completed == b.completed);
    CHECK(a.contacts == b.contacts);
    CHECK(a.contact_ticks == b.contact_ticks);
    CHECK(a.acceleration_change == b.acceleration_change);
    CHECK(a.stuck_movers == b.stuck_movers);
    CHECK(a.stuck_at_end == b.stuck_at_end);
    CHECK(a.passing_plans == b.passing_plans);
    CHECK(a.passing_cancelled == b.passing_cancelled);
    CHECK(a.passing_contacts == b.passing_contacts);
    CHECK(a.contact_episodes == b.contact_episodes);
    CHECK(a.safety_stops == b.safety_stops);
    CHECK(a.safety_stop_ticks == b.safety_stop_ticks);
    CHECK(a.ticks == b.ticks);
    CHECK(a.safety_cuts == b.safety_cuts);
    CHECK(a.negligible_cuts == b.negligible_cuts);
    CHECK(a.measured_ticks == b.measured_ticks);
    CHECK(a.products_per_hour == b.products_per_hour);
    CHECK(a.waiting_seconds == b.waiting_seconds);
    CHECK(a.active_goal_seconds == b.active_goal_seconds);
    CHECK(a.violations == b.violations);
    CHECK(a.first_violation_tick == b.first_violation_tick);
    CHECK(a.first_violation == b.first_violation);
    CHECK(a.turning_per_meter == b.turning_per_meter);
    CHECK(a.peak_curvature == b.peak_curvature);
    CHECK(a.path_length_ratio == b.path_length_ratio);
    CHECK(a.measured_legs == b.measured_legs);
    CHECK(a.smoothing_fallbacks == b.smoothing_fallbacks);
}

constexpr std::uint32_t touching_seed = 2;
MotionSettings touching_settings() {
    auto settings = with_original();
    settings.speed = 6 * 200;
    settings.acceleration_limit = 6 * 200 * 200;
    settings.horizon = 4.0 / 200;
    return settings;
}

std::optional<std::uint64_t>
run_checked(const MotionSettings &settings, std::uint32_t seed, std::uint64_t ticks,
            InvariantChecker &checker,
            const std::filesystem::path &floor = fixture_blueprint("test-environment")) {
    Simulation simulation(load_blueprint(floor), seed);
    simulation.configure_motion(settings);
    simulation.record_events(true);
    simulation.run();
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
        simulation.tick();
        checker.observe(simulation);
    }
    for (const auto &event : simulation.event_log().events())
        if (event.kind == EventKind::contact)
            return event.tick;
    return std::nullopt;
}

Blueprint two_station_floor(Vec2 dimension, Vec2 first, Vec2 last) {
    constexpr float extent = 120;
    const Vec2 to_corner{extent / 2, extent / 2};
    const Vec2 outside{0, -120};
    Blueprint floor;
    floor.name = "two-stations";
    floor.dimension = dimension;
    floor.cell_size = {240, 240};
    floor.mover_max_extent = extent;
    floor.producer_max_queue = 2;
    floor.movers = {{"mover", Model::apm4220, last - mover_spec(Model::apm4220).dimension / 2}};
    floor.producers = {{"first", Model::kuka, outside, first - to_corner},
                       {"card", Model::staubli, outside, last - to_corner},
                       {"personalize", Model::viper, outside, last - to_corner},
                       {"last", Model::manuel, outside, last - to_corner}};
    return floor;
}

Blueprint aisle_floor() {
    return two_station_floor({2400, 240}, {120, 120}, {2280, 120});
}

Blueprint walled_floor() {
    auto floor = two_station_floor({720, 480}, {120, 120}, {600, 120});
    floor.zones = {{"wall", {240, 0}, {240, 240}}};
    return floor;
}
}

TEST_CASE("an adapter reads its floors and variants as written") {
    const auto bench =
        adapter({"test-environment", "3840x2400", "../blueprints/showcase/corridor-passing.json"},
                {{"zz-first",
                  R"({"profile": "reciprocal", "pathPlanning": false, "heatMap": false,
                                     "recovery": true, "parkingTraffic": true, "junctionTraffic": true,
                                     "corridorTraffic": true, "predictivePassing": true, "makeWay": true,
                                     "departureCheck": true, "rightOfWay": true,
                                     "speed": 300, "force": 2500, "horizon": 0.08, "stepsPerSecond": 400})"},
                 {"a_second", "{}"}},
                6.17);
    CHECK(bench.seconds() == 6.17);
    CHECK_MESSAGE(bench.ticks(bench.variants()[1]) == 1234, "6.17 s at 200 steps per second");
    CHECK_MESSAGE(bench.ticks(bench.variants()[0]) == 2468, "and at 400");
    REQUIRE(bench.floors().size() == 3);
    CHECK(bench.floors()[0].path == fixture_blueprint("test-environment"));
    CHECK(bench.floors()[1].path == default_blueprint_directory() / "3840x2400.json");
    CHECK(bench.floors()[2].path.filename() == "corridor-passing.json");
    CHECK(bench.floors()[2].name == "../blueprints/showcase/corridor-passing.json");
    REQUIRE(bench.variants().size() == 2);
    CHECK(bench.variants()[0].name == "zz-first");
    CHECK(bench.variants()[1].name == "a_second");
    const auto &set = bench.variants()[0].settings;
    CHECK(set.profile == SteeringProfile::reciprocal);
    CHECK_FALSE(set.path_planning);
    CHECK_FALSE(set.heatmap);
    CHECK(set.route_recovery);
    CHECK(set.parking_traffic);
    CHECK(set.junction_traffic);
    CHECK(set.corridor_traffic);
    CHECK(set.predictive_passing);
    CHECK(set.make_way);
    CHECK(set.departure_check);
    CHECK(set.right_of_way);
    CHECK(set.speed == 300);
    CHECK(set.acceleration_limit == 2500);
    CHECK(set.horizon == 0.08);
    CHECK(set.steps_per_second == 400);
    const MotionSettings defaults;
    const auto &plain = bench.variants()[1].settings;
    CHECK(plain.profile == defaults.profile);
    CHECK(plain.speed == defaults.speed);
}

TEST_CASE("an adapter names the faults of its floors and variants") {
    const auto expect = [](const std::string &message, const std::string &part) {
        CAPTURE(message);
        CHECK(message.find(part) != std::string::npos);
    };
    const std::vector<std::pair<std::string, std::string>> plain{{"a", "{}"}};
    expect(fault({"test-environment"}, plain, 500001), "seconds give variant a more than 100000000 ticks");
    expect(fault({"test-environment"}, {{"a", "{}"}, {"fine", R"({"stepsPerSecond": 400})"}}, 250001),
           "seconds give variant fine more than 100000000 ticks");
    expect(fault({"no-such-floor"}, plain), "Blueprint no-such-floor");
    expect(fault({"test-environment", "Test-Environment.json"}, plain), "Duplicate blueprint");
    expect(fault({"test-environment"}, {{"a", R"({"profle": "reciprocal"})"}}), "variants.a: profle");
    expect(fault({"test-environment"}, {{"a", R"({"profile": "quick"})"}}), "Unknown profile: quick");
    expect(fault({"test-environment"}, {{"a", R"({"makeWay": 1})"}}), "makeway must be true or false");
    expect(fault({"test-environment"}, {{"a", R"({"horizon": 5.125})"}}),
           "horizon must be at most 1024 steps");
    expect(fault({"test-environment"}, {{"a", R"({"speed": -1})"}}), "speed");
    expect(fault({"test-environment"}, {{"a", "[]"}}), "variants.a must be an object");
    expect(fault({"test-environment"}, {{"a", R"({"transform": {"rotate": 45}})"}}),
           "variants.a.transform: rotate must be 0, 90, 180 or 270");
    expect(fault({"test-environment"}, {{"a", R"({"transform": {"turn": 90}})"}}),
           "variants.a.transform: unknown property turn");
    expect(fault({"test-environment"}, {{"a", R"({"transform": {"relabel": "random"}})"}}),
           "variants.a.transform: relabel must be");
    expect(fault({"test-environment"}, {{"a", R"({"transform": {"translate": {"x": 100, "y": 0}}})"}}),
           "variants.a.transform on test-environment: An offset must be a whole number of cells");
    for (const char *shift : {R"("much")", "-0.02", "true", "1e60"})
        expect(fault({"test-environment"},
                     {{"a", R"({"transform": {"shiftStarts": )" + std::string(shift) + "}}"}}),
               "variants.a.transform: shiftStarts must be a finite number of mm, at least zero");
    expect(fault({"test-environment"}, {{"a", R"({"transform": {"shiftStarts": 2}})"}}),
           "variants.a.transform on test-environment: A shifted start could come too close");
    expect(fault({"3840x2400"}, {{"a", R"({"transform": {"rotate": 90}})"}}),
           "variants.a.transform on 3840x2400: A quarter turn needs square movers");
    expect(fault({"test-environment"}, {{"a", R"({"numerics": []})"}}),
           "variants.a.numerics must be a JSON object");
    expect(fault({"test-environment"}, {{"a", R"({"numerics": {"relativeGuards": true}})"}}),
           "Unknown property in variants.a.numerics: relativeGuards");
    expect(fault({"test-environment"}, {{"a", R"({"numerics": {"preferredResponse": true}})"}}),
           "Unknown property in variants.a.numerics: preferredResponse");
    expect(fault({"test-environment"}, {{"a", R"({"numerics": {"routeTiesByTravel": 1}})"}}),
           "variants.a.numerics.routeTiesByTravel must be true or false");
    expect(fault({"test-environment"}, {{"a", R"({"geometry": true})"}}),
           "variants.a.geometry must be a JSON object");
    expect(fault({"test-environment"}, {{"a", R"({"geometry": {"rotationalSweep": true}})"}}),
           "Unknown property in variants.a.geometry: rotationalSweep");
    expect(fault({"test-environment"}, {{"a", R"({"geometry": {"guaranteedAvoidance": "on"}})"}}),
           "variants.a.geometry.guaranteedAvoidance must be true or false");
    expect(fault({"test-environment"}, {{"a", R"({"planning": true})"}}),
           "variants.a.planning must be a JSON object");
    expect(fault({"test-environment"}, {{"a", R"({"planning": {"planonly": true}})"}}),
           "Unknown property in variants.a.planning: planonly");
    expect(fault({"test-environment"}, {{"a", R"({"planning": {"planOnly": "on"}})"}}),
           "variants.a.planning.planOnly must be true or false");
    expect(fault({"test-environment"}, {{"a", R"({"geometry": {"exactPredicates": 1}})"}}),
           "variants.a.geometry.exactPredicates must be true or false");
    expect(fault({"test-environment"}, {{"a", R"({"planning": "all"})"}}),
           "variants.a.planning must be a JSON object");
    expect(fault({"test-environment"}, {{"a", R"({"planning": {"reservations": "on"}})"}}),
           "variants.a.planning.reservations must be true or false");
    for (
        const auto *settings :
        {R"({"planning": {"reservations": true, "waitForGraph": true}})",
         R"({"profile": "reciprocal", "geometry": {"guaranteedAvoidance": true}, "planning": {"reservations": true}})"})
        expect(fault({"test-environment"}, {{"a", settings}}),
               "variants.a.planning.reservations needs path planning, waitForGraph and "
               "geometry.guaranteedAvoidance");
    expect(fault({"test-environment"}, {{"a", R"({"planning": {"reservations": true, "planOnly": true}})"}}),
           "variants.a.planning.planOnly and reservations exclude each other");
    for (const auto *mutation : {R"("none")", "true"})
        expect(fault({"test-environment"},
                     {{"a", std::string(R"({"planning": {"reservationMutation": )") + mutation + "}}"}}),
               "variants.a.planning.reservationMutation must be \"ignore_others\"");
    expect(fault({"test-environment"}, {{"a", R"({"planning": {"reservationMutation": "ignore_others"}})"}}),
           "variants.a.planning.reservationMutation needs reservations");
    expect(fault({"test-environment"}, {{"a", R"({"planning": {"demandParking": "on"}})"}}),
           "variants.a.planning.demandParking must be true or false");
    expect(fault({"test-environment"}, {{"a", R"({"planning": {"waitForGraph": 1}})"}}),
           "variants.a.planning.waitForGraph must be true or false");
    expect(fault({"test-environment"}, {{"a", R"({"planning": {"detourClearance": null}})"}}),
           "variants.a.planning.detourClearance must be true or false");
    for (const auto *assignment : {R"("bidding")", R"("Together")", R"("")", "true", "null"})
        expect(fault({"test-environment"},
                     {{"a", std::string(R"({"planning": {"assignment": )") + assignment + "}}"}}),
               R"(variants.a.planning.assignment must be one of "nearest" or "together")");
    const auto known = R"( must be one of "none", "drop_hard_constraint" or "minimax_relaxation")";
    for (const auto *mutation : {R"("drop")", "true"})
        expect(
            fault({"test-environment"},
                  {{"a", std::string(R"({"geometry": {"guaranteedAvoidance": true, "guaranteeMutation": )") +
                             mutation + "}}"}}),
            std::string("variants.a.geometry.guaranteeMutation") + known);
    expect(
        fault({"test-environment"}, {{"a", R"({"geometry": {"guaranteeMutation": "minimax_relaxation"}})"}}),
        "variants.a.geometry.guaranteeMutation needs guaranteedAvoidance");
}

TEST_CASE("an experiment that asks for reservations where they would rest is refused, not run without") {
    const std::string planned = R"("geometry": {"guaranteedAvoidance": true},
        "planning": {"reservations": true, "waitForGraph": true}})";
    CHECK_NOTHROW((void)adapter({"test-environment"}, {{"a", "{" + planned}}));
    for (const auto *rests : {R"({"profile": "original", )", R"({"pathPlanning": false, )"}) {
        CAPTURE(rests);
        CHECK_THROWS_WITH_AS((void)adapter({"test-environment"}, {{"a", rests + planned}}),
                             doctest::Contains("variants.a.planning.reservations needs path planning"),
                             std::runtime_error);
    }
}

TEST_CASE("a variant that names no setting is the new default, and ORIGINAL named alone is ORIGINAL") {
    const auto bench = adapter({"test-environment"}, {{"default", "{}"},
                                                      {"reciprocal", R"({"profile": "reciprocal"})"},
                                                      {"original", R"({"profile": "original"})"},
                                                      {"planner-off", R"({"pathPlanning": false})"}});
    check_same_motion(bench.variants()[0].settings, new_default());
    check_same_motion(bench.variants()[1].settings, new_default());
    check_same_motion(settings_in_force(bench.variants()[2].settings), with_original());
    check_same_motion(settings_in_force(bench.variants()[3].settings), with_planner_off());
}

TEST_CASE("a variant's work assignment follows its profile unless the file names it") {
    const auto bench =
        adapter({"test-environment"},
                {{"original", R"({"profile": "original", "planning": {"assignment": "together"}})"},
                 {"reciprocal", R"({"profile": "reciprocal", "planning": {"assignment": "nearest"}})"}});
    CHECK(WorkAssignment(bench.variants()[0].settings.planning.assignment) == WorkAssignment::together);
    CHECK(WorkAssignment(bench.variants()[1].settings.planning.assignment) == WorkAssignment::nearest);
}

TEST_CASE(
    "reservations that a variant does not name rest where they cannot work, and named they are refused") {
    for (const std::string without :
         {R"("profile": "original")", R"("pathPlanning": false)",
          R"("geometry": {"guaranteedAvoidance": false})", R"("planning": {"waitForGraph": false})"}) {
        CAPTURE(without);
        const auto bench = adapter({"test-environment"}, {{"a", "{" + without + "}"}}, 0.1);
        CHECK_FALSE(plans_drive(bench.variants()[0].settings));
        CHECK_NOTHROW((void)bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt));
        for (const std::string named :
             {R"("reservations": true)", R"("reservationMutation": "ignore_others")"}) {
            CAPTURE(named);
            const bool has_planning = without.starts_with(R"("planning")");
            const auto json = has_planning ? R"({"planning": {"waitForGraph": false, )" + named + "}}"
                                           : "{" + without + R"(, "planning": {)" + named + "}}";
            CHECK(fault({"test-environment"}, {{"a", json}})
                      .starts_with("variants.a.planning.reservations needs"));
        }
    }
    const auto plan_only = adapter({"test-environment"}, {{"a", R"({"planning": {"planOnly": true}})"}});
    CHECK(plan_only.variants()[0].plan_only);
    CHECK_FALSE(plan_only.variants()[0].settings.planning.reservations);
}

TEST_CASE("an experiment's variant with a removed profile or safetyStop is refused by name") {
    const auto refused = [](const std::string &settings) {
        try {
            (void)adapter({"test-environment"}, {{"a", settings}});
        } catch (const std::exception &error) {
            return std::string(error.what());
        }
        return std::string();
    };
    CHECK(refused(R"({"profile": "improved"})").find("Unknown profile: improved") != std::string::npos);
    CHECK(refused(R"({"profile": "experimentalRvo"})").find("Unknown profile: experimentalRvo") !=
          std::string::npos);
    CHECK(refused(R"({"safetyStop": false})").find("Unknown property in variants.a: safetystop") !=
          std::string::npos);
    CHECK(refused(R"({"profile": "original"})").empty());
}

TEST_CASE("a variant's geometry object turns #245's switches on apart from its motion settings") {
    const auto bench =
        adapter({"test-environment"},
                {{"exact", R"({"geometry": {"exactPredicates": true}, "profile": "reciprocal"})"},
                 {"empty", R"({"geometry": {}})"},
                 {"without", "{}"}});
    CHECK(bench.variants()[0].settings.geometry.exact_predicates);
    CHECK_FALSE(bench.variants()[0].settings.geometry.guaranteed_avoidance);
    CHECK(bench.variants()[0].settings.profile == SteeringProfile::reciprocal);
    CHECK_FALSE(bench.variants()[1].settings.geometry.exact_predicates);
    CHECK_FALSE(bench.variants()[2].settings.geometry.exact_predicates);
    for (const auto &variant : bench.variants())
        CHECK(variant.settings.geometry.guarantee_mutation == kinetra::GuaranteeMutation::none);
    const auto mutated = adapter(
        {"test-environment"},
        {{"drop",
          R"({"geometry": {"guaranteedAvoidance": true, "guaranteeMutation": "drop_hard_constraint"}})"},
         {"minimax",
          R"({"geometry": {"guaranteedAvoidance": true, "guaranteeMutation": "minimax_relaxation"}})"},
         {"none", R"({"geometry": {"guaranteedAvoidance": true, "guaranteeMutation": "none"}})"}});
    CHECK(mutated.variants()[0].settings.geometry.guarantee_mutation ==
          kinetra::GuaranteeMutation::drop_hard_constraint);
    CHECK(mutated.variants()[1].settings.geometry.guarantee_mutation ==
          kinetra::GuaranteeMutation::minimax_relaxation);
    CHECK(mutated.variants()[2].settings.geometry.guarantee_mutation == kinetra::GuaranteeMutation::none);
    CHECK(mutated.variants()[0].settings.geometry.guaranteed_avoidance);
    const auto parts = split_variant(R"({"geometry": {"exactPredicates": false}, "speed": 300})");
    CHECK(parts.geometry == R"({"exactPredicates":false})");
    CHECK(parts.motion == R"({"speed":300})");
    CHECK(split_variant("{}").geometry == "{}");
}

TEST_CASE("a variant's planning object turns each of #246's switches on by itself, and none by default") {
    const auto bench =
        adapter({"test-environment"}, {{"graph", R"({"planning": {"waitForGraph": true}, "makeWay": true})"},
                                       {"detour", R"({"planning": {"detourClearance": true}})"},
                                       {"empty", R"({"planning": {}})"},
                                       {"without", "{}"},
                                       {"nearest", R"({"planning": {"assignment": "nearest"}})"},
                                       {"together", R"({"planning": {"assignment": "together"}})"}});
    CHECK(bench.variants()[0].settings.planning.wait_for_graph);
    CHECK_FALSE(bench.variants()[0].settings.planning.detour_clearance);
    CHECK(bench.variants()[0].settings.make_way);
    CHECK_FALSE(bench.variants()[1].settings.planning.wait_for_graph);
    CHECK(bench.variants()[1].settings.planning.detour_clearance);
    for (std::size_t i = 0; i < bench.variants().size(); ++i)
        CHECK(bench.variants()[i].settings.planning.assignment ==
              (i == 5 ? i4sim::WorkAssignment::together : i4sim::WorkAssignment::nearest));
    for (const std::size_t off : {2U, 3U, 4U, 5U}) {
        CHECK_FALSE(bench.variants()[off].settings.planning.wait_for_graph);
        CHECK_FALSE(bench.variants()[off].settings.planning.detour_clearance);
    }
    const auto parts = split_variant(R"({"planning": {"waitForGraph": false}, "speed": 300})");
    CHECK(parts.planning == R"({"waitForGraph":false})");
    CHECK(parts.motion == R"({"speed":300})");
    CHECK(split_variant("{}").planning == "{}");
}

TEST_CASE("a variant's numerics object is read apart from its motion settings") {
    const auto bench =
        adapter({"test-environment"}, {{"with", R"({"numerics": {}, "stepsPerSecond": 400})"},
                                       {"without", R"({"stepsPerSecond": 400})"},
                                       {"on", R"({"numerics": {"routeTiesByTravel": true}})"},
                                       {"off", R"({"numerics": {"routeTiesByTravel": false}})"}});
    CHECK_FALSE(bench.variants()[0].settings.numerics.route_ties_by_travel);
    CHECK_FALSE(bench.variants()[1].settings.numerics.route_ties_by_travel);
    CHECK(bench.variants()[2].settings.numerics.route_ties_by_travel);
    CHECK_FALSE(bench.variants()[3].settings.numerics.route_ties_by_travel);
    CHECK(bench.variants()[0].settings.steps_per_second == 400);
    CHECK(bench.variants()[0].transform.identity());
    const auto parts = split_variant(R"({"numerics": {}, "transform": {"rotate": 180}, "speed": 300})");
    CHECK(parts.numerics == "{}");
    CHECK(parts.transform == R"({"rotate":180})");
    CHECK(parts.motion == R"({"speed":300})");
    CHECK(split_variant("{}").numerics == "{}");
}

TEST_CASE("a variant's transform turns, moves or relabels the floor of each of its runs") {
    const auto bench =
        adapter({"test-environment"},
                {{"floor", "{}"},
                 {"same", R"({"transform": {}})"},
                 {"half-turn", R"({"transform": {"rotate": 180}})"},
                 {"shuffled", R"({"transform": {"relabel": "shuffle"}, "profile": "reciprocal"})"}},
                15);
    CHECK(bench.variants()[1].transform.identity());
    CHECK(bench.variants()[2].transform.quarter_turns == 2);
    CHECK(bench.variants()[3].settings.profile == SteeringProfile::reciprocal);
    const auto runs = kinetra::experiment_runs(matrix(bench));
    const auto results = kinetra::run_experiment(
        runs, 4, [&](const kinetra::ExperimentRun &r) { return bench.run(r, std::nullopt); });
    REQUIRE(results.size() == 8);
    check_same(results[0], results[2]);
    check_same(results[1], results[3]);
    CHECK(results[0].acceleration_change != results[4].acceleration_change);
    const auto &floor = bench.floors()[0].blueprint;
    const auto direct = run_motion(transformed(floor, {2, {}, {}}), 1, bench.variants()[2].settings,
                                   {.ticks = bench.ticks(bench.variants()[2]), .check_invariants = true});
    check_same(direct, results[4]);
    const auto shuffled = run_motion(transformed(floor, {0, {}, shuffled_order(floor.movers.size(), 2)}), 2,
                                     bench.variants()[3].settings,
                                     {.ticks = bench.ticks(bench.variants()[3]), .check_invariants = true});
    check_same(shuffled, results[7]);
}

TEST_CASE("shifted starts are the same for every variant of a seed, turned or relabeled with the floor") {
    const auto bench =
        adapter({"test-environment"},
                {{"plain", R"({"transform": {"shiftStarts": 0.02}})"},
                 {"zero", R"({"transform": {"shiftStarts": 0}})"},
                 {"turned", R"({"transform": {"shiftStarts": 0.02, "rotate": 180}})"},
                 {"reversed", R"({"transform": {"shiftStarts": 0.02, "relabel": "reverse"}})"},
                 {"original", R"({"transform": {"shiftStarts": 0.02}, "profile": "original"})"}},
                15);
    const auto &floor = bench.floors()[0].blueprint;
    const auto &variants = bench.variants();
    CHECK(variants[1].transform.identity());
    const auto shifted = with_shifted_starts(floor, 0.02f, 3);
    CHECK(variants[0].transform.of(floor, 3) == shifted);
    CHECK(variants[4].transform.of(floor, 3) == shifted);
    CHECK(variants[2].transform.of(floor, 3) == transformed(shifted, {2, {}, {}}));
    CHECK(variants[3].transform.of(floor, 3) ==
          transformed(shifted, {0, {}, reversed_order(floor.movers.size())}));
    const auto run = bench.run({.variant = 0, .scenario = 0, .seed = 3}, std::nullopt);
    check_same(run, run_motion(shifted, 3, variants[0].settings,
                               {.ticks = bench.ticks(variants[0]), .check_invariants = true}));
    CHECK(run.acceleration_change !=
          bench.run({.variant = 1, .scenario = 0, .seed = 3}, std::nullopt).acceleration_change);
}

TEST_CASE("runs on Kinetra's runner do not depend on the threads and equal run_motion()'s") {
    const auto bench = adapter(
        {"test-environment"},
        {{"original", R"({"profile": "original"})"}, {"reciprocal", R"({"profile": "reciprocal"})"}}, 15);
    const auto runs = kinetra::experiment_runs(matrix(bench));
    REQUIRE(runs.size() == 4);
    const auto run = [&](const kinetra::ExperimentRun &r) { return bench.run(r, std::nullopt); };
    const auto alone = kinetra::run_experiment(runs, 1, run);
    const auto pooled = kinetra::run_experiment(runs, 4, run);
    REQUIRE(alone.size() == runs.size());
    REQUIRE(pooled.size() == runs.size());
    for (std::size_t i = 0; i < runs.size(); ++i) {
        CAPTURE(i);
        check_same(alone[i], pooled[i]);
        const auto &variant = bench.variants()[runs[i].variant];
        const auto direct =
            run_motion(bench.floors()[runs[i].scenario].blueprint, runs[i].seed, variant.settings,
                       {.ticks = bench.ticks(variant), .check_invariants = true});
        check_same(direct, pooled[i]);
        CHECK(pooled[i].ticks == 3000);
    }
    CHECK(alone[0].acceleration_change != alone[2].acceleration_change);
    CHECK(alone[1].acceleration_change != alone[3].acceleration_change);
}

TEST_CASE("a run writes its event log when asked and keeps none") {
    const auto bench = adapter({"test-environment"}, {{"a", R"({"profile": "reciprocal"})"}});
    const auto runs = kinetra::experiment_runs(matrix(bench));
    CHECK(bench.event_file(runs[1]) == std::filesystem::path("a") / "test-environment-2.csv");
    const auto root = std::filesystem::temp_directory_path() / "kinetra_i4sim_bench_adapter_events";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "a");
    const auto logged = bench.run(runs[0], root / bench.event_file(runs[0]));
    CHECK(logged.events.empty());
    REQUIRE(std::filesystem::exists(root / bench.event_file(runs[0])));
    CHECK(std::filesystem::file_size(root / bench.event_file(runs[0])) > 0);
    check_same(logged, bench.run(runs[0], std::nullopt));
    std::filesystem::remove_all(root);
}

TEST_CASE("a run with its log at trace gives the same result, and every event at its tick (#402)" *
          doctest::test_suite("long")) {
    const auto bench = adapter(
        {"4320x2400"}, {{"fullest", R"({"profile": "reciprocal", "pathPlanning": true, "recovery": true,
                                  "parkingTraffic": true, "junctionTraffic": true, "corridorTraffic": true,
                                  "predictivePassing": true, "makeWay": true, "rightOfWay": true})"}},
        20);
    const auto runs = kinetra::experiment_runs(matrix(bench));
    const auto &variant = bench.variants()[runs[0].variant];
    const auto &floor = bench.floors()[runs[0].scenario].blueprint;
    kinetra::Log log(kinetra::LogLevel::trace);
    const auto &ring = log.add_sink<kinetra::RingLogSink>(1000000);
    kinetra::testing::FailureArtifacts evidence;
    evidence.seed(runs[0].seed);
    evidence.log(ring);
    const auto plain =
        run_motion(floor, runs[0].seed, variant.settings,
                   {.ticks = bench.ticks(variant), .keep_events = true, .check_invariants = true});
    const auto logged = run_motion(
        floor, runs[0].seed, variant.settings,
        {.ticks = bench.ticks(variant), .keep_events = true, .check_invariants = true, .log = &log});
    check_same(plain, logged);
    REQUIRE(logged.events.size() == plain.events.size());
    REQUIRE_FALSE(logged.events.empty());
    REQUIRE(ring.dropped() == 0);
    REQUIRE(ring.records().size() == logged.events.size());
    for (std::size_t i = 0; i < logged.events.size(); ++i) {
        const auto &record = ring.records()[i];
        CAPTURE(i);
        CHECK(record.category == i4sim::events_category);
        CHECK(record.time.tick == logged.events[i].tick);
        CHECK(record.message == name(logged.events[i].kind));
    }
    log.set_level(kinetra::LogLevel::off);
    CHECK(bench.run(runs[0], std::nullopt, &log).ticks == logged.ticks);
}

TEST_CASE("the result columns follow the compared header and write the movement exactly") {
    const auto bench = adapter({"test-environment"}, {{"a", "{}"}});
    MotionRun result;
    result.completed = 3;
    result.acceleration_change = 1.0000000001;
    result.ticks = 300;
    std::ostringstream out;
    bench.write_values(out, result);
    CHECK(out.str() ==
          "3,0,0,1.0000000001,0,0,0,0,0,0,0,0,300,0,0,0,0,0,0,0,0,,0,0,0,0,0,0,0,0,0,0"
          ",0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0");
    CHECK_FALSE(bench.violation(result));
    result.safety_cuts = 9;
    result.negligible_cuts = 4;
    result.products_per_hour = 230.4;
    result.waiting_seconds = 0.30000000000000004;
    result.active_goal_seconds = 333.375;
    result.violations = {2, 0, 1};
    result.first_violation_tick = 812;
    result.first_violation = "overlap at tick 812: 1 pair touching with SAFETY STOP on";
    result.border_stop_ticks = 3;
    result.infeasible_stop_ticks = 2;
    result.border_contact_ticks = 1;
    result.infeasible_solves = 11;
    result.unguarded_solves = 5;
    result.turning_per_meter = 0.1;
    result.peak_curvature = 2.5;
    result.path_length_ratio = 1.125;
    result.measured_legs = 16;
    result.smoothing_fallbacks = 7;
    result.planning = {.longest_standstill = 12.5,
                       .cycles = {7, 2, 3.25},
                       .seals = {4, 1, 1.5},
                       .waiting_seconds = {0.5, 0.4, 0.3, 0.25, 0.2, 0.1},
                       .replans = 21,
                       .route_recoveries = 22,
                       .corridor_recoveries = 23,
                       .right_of_ways = 24,
                       .make_ways = 25,
                       .stranded = 26,
                       .passing_timeouts = 27,
                       .departures = 28,
                       .products = 4,
                       .empty_travel = 24.5};
    result.plan_only.counts = {.goals = 21,
                               .goals_without_plan = 22,
                               .plans = 23,
                               .start_taken = 24,
                               .goal_taken = 25,
                               .no_route = 26,
                               .by_cause = {0, 31, 32, 33, 34, 35, 40},
                               .extend_failed = 36,
                               .start_tight = 37,
                               .goal_tight = 38,
                               .arrivals = 27,
                               .planned_seconds = 1.5,
                               .driven_seconds = 2.5,
                               .error_seconds = 0.5};
    result.plan_only.conflicts = 28;
    result.plan_only.ends_taken = 39;
    out.str("");
    bench.write_values(out, result);
    CHECK(out.str() == "3,0,0,1.0000000001,0,0,0,0,0,0,0,0,300,9,4,230.4,0.3,333.375,2,0,1,812,3,2,1,11,5,"
                       "0.10000000000000001,2.5,1.125,16,7,12.5,7,2,3.25,4,1,1.5,0.1,0.2,0.25,0.3,0.4,0.5,"
                       "21,22,23,24,25,26,27,28,4,24.5"
                       ",21,22,23,24,25,26,28,27,1.5,2.5,0.5,31,32,33,34,35,40,36,37,38,39");
    CHECK(bench.violation(result) ==
          "overlap 2, conservation 1, first overlap at tick 812: 1 pair touching with SAFETY STOP on");
    std::size_t columns = 1, values = 1;
    for (const char c : BenchAdapter::columns)
        columns += c == ',';
    for (const char c : out.str())
        values += c == ',';
    CHECK(values == columns - 3);
}

TEST_CASE("planning without following it leaves the run alone and keeps every plan clear") {
    const auto bench =
        adapter({"1680x960+", "3840x2400"}, {{"a", "{}"}, {"b", R"({"planning": {"planOnly": true}})"}}, 20);
    CHECK_FALSE(bench.variants()[0].plan_only);
    REQUIRE(bench.variants()[1].plan_only);
    for (std::size_t floor = 0; floor < 2; ++floor) {
        const auto without = bench.run({.variant = 0, .scenario = floor, .seed = 1}, std::nullopt);
        auto with = bench.run({.variant = 1, .scenario = floor, .seed = 1}, std::nullopt);
        CHECK(without.plan_only.counts.goals == 0);
        CHECK(with.plan_only.counts.goals > 0);
        CHECK(with.plan_only.counts.arrivals > 0);
        CHECK(with.plan_only.conflicts == 0);
        with.plan_only = {};
        std::ostringstream first, second;
        bench.write_values(first, without);
        bench.write_values(second, with);
        CHECK(first.str() == second.str());
    }
    CHECK_THROWS_WITH(parse_variant_planning(R"({"follow": true})", "x"), "Unknown property in x: follow");
    CHECK_THROWS_WITH(parse_variant_planning(R"({"planOnly": 1})", "x"), "x.planOnly must be true or false");
}

TEST_CASE("planning without following it leaves a run with every other planning switch on alone") {
    const std::string switches = R"("waitForGraph": true, "detourClearance": true, "assignment": "together")";
    const std::string rest =
        R"("profile": "reciprocal", "makeWay": true, "departureCheck": true, "geometry": {"guaranteedAvoidance": true})";
    const auto bench = adapter({"1680x960+", "3840x2400"},
                               {{"a", "{" + rest + R"(, "planning": {)" + switches + "}}"},
                                {"b", "{" + rest + R"(, "planning": {"planOnly": true, )" + switches + "}}"}},
                               60);
    for (const auto &variant : bench.variants()) {
        REQUIRE(variant.settings.planning.wait_for_graph);
        REQUIRE(variant.settings.planning.detour_clearance);
        REQUIRE(variant.settings.planning.assignment == WorkAssignment::together);
        REQUIRE(guaranteed_avoidance(variant.settings));
    }
    for (std::size_t floor = 0; floor < 2; ++floor) {
        CAPTURE(floor);
        const auto without = bench.run({.variant = 0, .scenario = floor, .seed = 3}, std::nullopt);
        auto with = bench.run({.variant = 1, .scenario = floor, .seed = 3}, std::nullopt);
        CHECK(with.plan_only.counts.arrivals > 0);
        CHECK(with.plan_only.conflicts == 0);
        CHECK(with.contacts == 0);
        with.plan_only = {};
        std::ostringstream first, second;
        bench.write_values(first, without);
        bench.write_values(second, with);
        CHECK(first.str() == second.str());
    }
}

TEST_CASE("the summary adds up and bounds the runs of each variant") {
    const auto bench = adapter({"test-environment"}, {{"a", "{}"}, {"b", "{}"}, {"c", "{}"}});
    const auto runs =
        kinetra::experiment_runs(matrix(bench), {.variants = {"a", "c"}, .scenarios = {}, .seeds = {}});
    REQUIRE(runs.size() == 4);
    std::vector<MotionRun> results(4);
    results[0].completed = 10;
    results[0].contacts = 2;
    results[0].contact_episodes = 1;
    results[0].stuck_at_end = 1;
    results[1].completed = 4;
    results[1].safety_stops = 3;
    results[2].completed = 7;
    results[3].completed = 7;
    results[3].contacts = 5;
    results[3].ticks = 300;
    results[3].seconds = 1.5;
    const auto summaries = summarize_runs(bench, runs, results);
    REQUIRE(summaries.size() == 2);
    CHECK(summaries[0].mode == "a");
    CHECK(summaries[0].runs == 2);
    CHECK(summaries[0].completed_mean == 7.0);
    CHECK(summaries[0].completed_min == 4);
    CHECK(summaries[0].completed_max == 10);
    CHECK(summaries[0].contacts == 2);
    CHECK(summaries[0].contact_episodes == 1);
    CHECK(summaries[0].runs_with_contacts == 1);
    CHECK(summaries[0].safety_stops == 3);
    CHECK(summaries[0].stuck_at_end == 1);
    CHECK(summaries[1].mode == "c");
    CHECK(summaries[1].completed_min == 7);
    CHECK(summaries[1].completed_max == 7);
    CHECK(summaries[1].runs_with_contacts == 1);
    CHECK(summaries[1].ticks == 300);
    CHECK(summaries[1].run_seconds == 1.5);
    std::ostringstream csv, table;
    write_summary_csv(csv, summaries);
    write_summary_table(table, summaries);
    CHECK(csv.str().find("a,2,7.00,4,10,2,1,1,3,1,0.000,0.000,0,0.0,0,0.00,0.0,0\n") != std::string::npos);
    CHECK(table.str().find("7.0 (4-10)") != std::string::npos);
}

TEST_CASE("the summary gives the times in seconds at each variant's step, over every floor and per floor") {
    const auto bench = adapter({"test-environment", "1680x960+"},
                               {{"coarse", "{}"}, {"fine", R"({"stepsPerSecond": 1600})"}});
    const auto runs = kinetra::experiment_runs(matrix(bench, {1}));
    REQUIRE(runs.size() == 4);
    std::vector<MotionRun> results(4);
    for (std::size_t i = 0; i < runs.size(); ++i) {
        const std::uint64_t scale = runs[i].variant == 0 ? 1 : 8;
        results[i].safety_stop_ticks = (runs[i].scenario + 1) * 100 * scale;
        results[i].contact_ticks = (runs[i].scenario + 1) * 20 * scale;
        results[i].completed = runs[i].scenario == 0 ? 2 : 6;
    }
    const auto variants = summarize_runs(bench, runs, results);
    REQUIRE(variants.size() == 2);
    for (const auto &variant : variants) {
        CAPTURE(variant.mode);
        CHECK(variant.blueprint.empty());
        CHECK(variant.runs == 2);
        CHECK(variant.safety_stop_seconds == doctest::Approx(1.5));
        CHECK(variant.contact_seconds == doctest::Approx(0.3));
    }
    const auto floors = summarize_runs(bench, runs, results, true);
    REQUIRE(floors.size() == 4);
    CHECK(floors[0].mode == "coarse");
    CHECK(floors[0].blueprint == "test-environment");
    CHECK(floors[1].mode == "coarse");
    CHECK(floors[1].blueprint == "1680x960+");
    CHECK(floors[2].mode == "fine");
    CHECK(floors[2].blueprint == "test-environment");
    for (const auto &floor : floors) {
        CAPTURE(floor.mode);
        CAPTURE(floor.blueprint);
        const double share = floor.blueprint == "test-environment" ? 1 : 2;
        CHECK(floor.runs == 1);
        CHECK(floor.completed_mean == (share == 1 ? 2.0 : 6.0));
        CHECK(floor.safety_stop_seconds == doctest::Approx(0.5 * share));
        CHECK(floor.contact_seconds == doctest::Approx(0.1 * share));
    }
    std::ostringstream csv;
    write_summary_csv(csv, floors, true);
    CHECK(csv.str().rfind("mode,blueprint,runs,", 0) == 0);
    CHECK(csv.str().find("\nfine,1680x960+,1,6.00,6,6,0,0,0,0,0,1.000,0.200,0,0.0,0,0.00,0.0,0\n") !=
          std::string::npos);
}

TEST_CASE("the metrics that are zero without data, where less is better, do not count that zero as none") {
    std::vector<std::string_view> not_measured;
    for (const auto &metric : BenchMetrics::metrics)
        if (metric.lower_is_better && metric.zero == BenchMetrics::Zero::not_measured)
            not_measured.push_back(metric.name);
    CHECK(not_measured == std::vector<std::string_view>{"acceleration_change", "turning_per_meter",
                                                        "peak_curvature", "path_length_ratio"});
}

TEST_CASE("the comparison's metrics are read from a line of runs.csv at each variant's step") {
    const std::vector<std::string> variants{"default", "fine"};
    const BenchMetrics metrics(variants, std::vector<std::string>{"{}", R"({"stepsPerSecond": 800})"});
    const auto line = [](const std::string &variant) {
        return std::vector<std::string>{variant,  "test-environment",
                                        "1",      "18",
                                        "3",      "100",
                                        "2.5",    "1",
                                        "4",      "0",
                                        "0",      "0",
                                        "6",      "2",
                                        "50",     "72000",
                                        "57",     "7",
                                        "150",    "36",
                                        "720",    "0",
                                        "0",      "1",
                                        "9000",   "10",
                                        "20",     "40",
                                        "400",    "60",
                                        "1.5",    "4.25",
                                        "1.125",  "16",
                                        "7",      "12.5",
                                        "7",      "2",
                                        "3.25",   "4",
                                        "1",      "1.5",
                                        "0.1",    "0.2",
                                        "0.25",   "0.3",
                                        "0.4",    "0.5",
                                        "1",      "2",
                                        "3",      "4",
                                        "5",      "6",
                                        "7",      "8",
                                        "4",      "24.5",
                                        "21",     "22",
                                        "23",     "24",
                                        "25",     "26",
                                        "28",     "27",
                                        "1.5",    "2.5",
                                        "0.5",    "31",
                                        "32",     "33",
                                        "34",     "35",
                                        "40",     "36",
                                        "37",     "38",
                                        "39",     "250",
                                        "288000", "kinetra_bench run x.json"};
    };
    const auto at_default = metrics.values(line("default"));
    REQUIRE(at_default.size() == BenchMetrics::metrics.size());
    const std::vector<double> expected{
        0.75, 150,    180, 36,   1,   3,   57,   7,   2,   0.25, 0.5,  6,          1, 4,
        2.5,  288000, 0.2, 0.05, 0.1, 0.3, 0.2,  2,   0.3, 1.5,  4.25, 1.125,      7, 12.5,
        7,    3.25,   4,   1.5,  0.1, 0.2, 0.25, 0.3, 0.4, 0.5,  36,   163.265306, 28};
    for (std::size_t m = 0; m < expected.size(); ++m) {
        CAPTURE(BenchMetrics::metrics[m].name);
        CHECK(at_default[m] == doctest::Approx(expected[m]));
    }
    const auto fine = metrics.values(line("fine"));
    CHECK(fine[1] == 150);
    CHECK(fine[2] == 180);
    CHECK(fine[9] == doctest::Approx(0.0625));
    CHECK(fine[0] == doctest::Approx(0.1875));
    auto flush = line("default");
    flush[16] = "7";
    const auto flush_values = metrics.values(flush);
    CHECK(flush_values[0] == doctest::Approx(0.5));
    CHECK(flush_values[6] == 7);
    CHECK(flush_values[7] == 7);
    for (const auto &tier : BenchMetrics::objective)
        CHECK(std::any_of(BenchMetrics::metrics.begin(), BenchMetrics::metrics.end(),
                          [&](const BenchMetrics::Metric &metric) { return metric.name == tier.metric; }));
    CHECK(BenchMetrics::objective[0].margin == 0);
    CHECK(BenchMetrics::objective[1].margin == 0.01);
    CHECK(BenchMetrics::objective[2].margin == 0.05);
    CHECK(BenchMetrics::objective[0].metric == "steering_contact_s");
    CHECK(BenchMetrics::objective[1].metric == "products_per_hour");
    CHECK(BenchMetrics::objective[2].metric == "waiting_s_per_goal_h");
    auto idle = line("default");
    idle[20] = "0";
    CHECK(metrics.values(idle)[2] == 0);
    CHECK_FALSE(metrics.has_data("waiting_s_per_goal_h", idle));
    CHECK(metrics.has_data("waiting_mover_s", idle));
    auto flowing = line("default");
    flowing[19] = "0";
    CHECK(metrics.values(flowing)[2] == 0);
    CHECK(metrics.has_data("waiting_s_per_goal_h", flowing));
    CHECK(BenchMetrics::metrics[2].zero == BenchMetrics::Zero::none);
    auto gridlocked = line("default");
    REQUIRE(gridlocked[56] == "4");
    gridlocked[56] = "0";
    const auto per_empty = std::size_t(
        std::ranges::find(BenchMetrics::metrics, "products_per_empty_km", &BenchMetrics::Metric::name) -
        BenchMetrics::metrics.begin());
    REQUIRE(per_empty < BenchMetrics::metrics.size());
    CHECK(at_default[per_empty] > 0);
    CHECK(metrics.values(gridlocked)[per_empty] == 0);
    CHECK(metrics.has_data("products_per_empty_km", gridlocked));
    auto never_empty = line("default");
    REQUIRE(never_empty[57] == "24.5");
    never_empty[57] = "0";
    CHECK(metrics.values(never_empty)[per_empty] == 0);
    CHECK_FALSE(metrics.has_data("products_per_empty_km", never_empty));
    CHECK_FALSE(BenchMetrics::metrics[per_empty].lower_is_better);

    auto unknown = line("other");
    CHECK_THROWS_AS(metrics.values(unknown), std::runtime_error);
    auto bad = line("default");
    bad[18] = "150x";
    CHECK_THROWS_AS(metrics.values(bad), std::runtime_error);
    bad.pop_back();
    CHECK_THROWS_AS(metrics.values(bad), std::runtime_error);
    CHECK_THROWS_AS(BenchMetrics(variants, std::vector<std::string>{"{}", R"({"speed": -1})"}),
                    std::runtime_error);
}

TEST_CASE("a run measures throughput and waiting after its warm-up and checks every invariant") {
    const auto bench =
        adapter({"test-environment"}, {{"a", "{}"}, {"fine", R"({"stepsPerSecond": 800})"}}, 6, 2);
    CHECK(bench.warmup_seconds() == 2);
    CHECK(bench.warmup_ticks(bench.variants()[0]) == 400);
    CHECK(bench.warmup_ticks(bench.variants()[1]) == 1600);
    const auto runs = kinetra::experiment_runs(matrix(bench, {1}));
    for (const auto &run : runs) {
        CAPTURE(run.variant);
        const auto result = bench.run(run, std::nullopt);
        const auto &variant = bench.variants()[run.variant];
        CHECK(result.ticks == bench.ticks(variant));
        CHECK(result.measured_ticks == result.ticks - bench.warmup_ticks(variant));
        CHECK(result.products_per_hour >= 0);
        CHECK(result.products_per_hour <= double(result.completed) * 3600 / 4);
        CHECK(result.active_goal_seconds <= 4.0 * double(bench.floors()[0].blueprint.movers.size()));
        CHECK(result.waiting_seconds <= result.active_goal_seconds);
        CHECK(result.waiting_seconds * 10 == doctest::Approx(std::round(result.waiting_seconds * 10)));
        const auto &causes = result.planning.waiting_seconds;
        CHECK(std::accumulate(causes.begin(), causes.end(), 0.0) == doctest::Approx(result.waiting_seconds));
        CHECK(result.planning.longest_standstill <= doctest::Approx(4));
        CHECK(result.safety_cuts - result.negligible_cuts == result.safety_stop_ticks);
        CHECK(result.violations == std::array<std::uint64_t, 3>{});
        CHECK_FALSE(result.first_violation_tick);
        CHECK_FALSE(bench.violation(result));
    }
    const auto whole = adapter({"test-environment"}, {{"a", "{}"}}, 60);
    const auto result = whole.run(kinetra::experiment_runs(matrix(whole, {1}))[0], std::nullopt);
    REQUIRE(result.completed > 0);
    CHECK(result.products_per_hour == doctest::Approx(double(result.completed) * 60));
    CHECK(fault({"test-environment"}, {{"a", "{}"}}, 1, 1) ==
          "The warm-up must be at least 0 and shorter than seconds");
    CHECK(fault({"test-environment"}, {{"a", "{}"}}, 1, -1) ==
          "The warm-up must be at least 0 and shorter than seconds");
}

namespace {
MotionSettings planning_motion(bool policies) {
    MotionSettings motion;
    motion.profile = SteeringProfile::reciprocal;
    motion.geometry.guaranteed_avoidance = true;
    motion.heatmap = false;
    motion.route_recovery = motion.parking_traffic = motion.junction_traffic = motion.corridor_traffic =
        motion.predictive_passing = motion.make_way = motion.departure_check = motion.right_of_way = policies;
    return motion;
}
}

TEST_CASE("the measurements before and after a warm-up add up to those of the whole run") {
    const auto motion = test::with_planner_off(planning_motion(true));
    const auto blueprint = load_blueprint(blueprint_directory() / "4320x2400.json");
    const std::uint64_t half = 8000;
    const auto before = run_motion(blueprint, 3, motion, {.ticks = half});
    const auto after = run_motion(blueprint, 3, motion, {.ticks = 2 * half, .warmup_ticks = half});
    const auto whole = run_motion(blueprint, 3, motion, {.ticks = 2 * half, .keep_events = true});
    const auto sum = [&](auto field) {
        CHECK(field(before.planning) + field(after.planning) == doctest::Approx(field(whole.planning)));
        return field(whole.planning);
    };
    const auto events = [&](auto matches) { return double(std::ranges::count_if(whole.events, matches)); };
    CHECK(sum([](const PlanningRun &run) { return double(run.replans); }) > 0);
    CHECK(sum([](const PlanningRun &run) { return double(run.route_recoveries); }) > 0);
    CHECK(sum([](const PlanningRun &run) { return double(run.right_of_ways); }) ==
          events([](const SimulationEvent &event) { return event.kind == EventKind::right_of_way_granted; }));
    CHECK(sum([](const PlanningRun &run) { return double(run.make_ways); }) ==
          events([](const SimulationEvent &event) { return event.kind == EventKind::make_way_started; }));
    CHECK(sum([](const PlanningRun &run) { return double(run.passing_timeouts); }) ==
          events([](const SimulationEvent &event) { return event.end == PassingEnd::no_progress; }));
    sum([](const PlanningRun &run) { return double(run.corridor_recoveries); });
    sum([](const PlanningRun &run) { return double(run.stranded); });
    sum([](const PlanningRun &run) { return double(run.departures); });
    for (std::size_t cause = 0; cause < wait_cause_count; ++cause) {
        CAPTURE(cause);
        sum([&](const PlanningRun &run) { return run.waiting_seconds[cause]; });
    }
    CHECK(sum([](const PlanningRun &run) { return run.empty_travel; }) > 0);
    CHECK(sum([](const PlanningRun &run) { return double(run.products); }) == double(whole.completed));
}

TEST_CASE("the causes add up to the waiting when a warm-up ends inside a waiting window") {
    const auto blueprint = load_blueprint(blueprint_directory() / "4320x2400.json");
    for (const std::uint64_t warmup : {4000U, 4010U}) {
        CAPTURE(warmup);
        const auto run =
            run_motion(blueprint, 3, planning_motion(false), {.ticks = 6000, .warmup_ticks = warmup});
        const auto &causes = run.planning.waiting_seconds;
        CHECK(run.waiting_seconds > 0);
        CHECK(std::accumulate(causes.begin(), causes.end(), 0.0) == doctest::Approx(run.waiting_seconds));
    }
}

TEST_CASE("a run measures how its movers' paths look, and traffic is what makes them turn (#247)") {
    const auto floor = load_blueprint(fixture_blueprint("test-environment"));
    auto lone_floor = floor;
    lone_floor.movers.resize(1);
    const MotionRunOptions options{.ticks = 12000};
    const auto motion = with_reservations_off();
    const auto alone = run_motion(lone_floor, 1, motion, options);
    const auto crowd = run_motion(floor, 1, motion, options);
    for (const auto *run : {&alone, &crowd}) {
        CHECK(run->measured_legs >= run->completed);
        CHECK(run->path_length_ratio >= 1);
        CHECK(run->turning_per_meter > 0);
        CHECK(run->peak_curvature > 0);
        CHECK(run->smoothing_fallbacks == 0);
    }
    CHECK(alone.measured_legs < crowd.measured_legs);
    CHECK(alone.turning_per_meter < 1);
    CHECK(alone.peak_curvature < 0.1);
    CHECK(alone.path_length_ratio < 1.1);
    CHECK(crowd.turning_per_meter > 2 * alone.turning_per_meter);
    CHECK(crowd.peak_curvature > 0.5);
    CHECK(crowd.path_length_ratio > alone.path_length_ratio);
}

TEST_CASE("a lone mover's paths measure the same at a finer step (#247)") {
    auto floor = load_blueprint(fixture_blueprint("test-environment"));
    floor.movers.resize(1);
    MotionSettings fine;
    fine.steps_per_second = 800;
    const auto run = run_motion(floor, 1, {}, {.ticks = 12000});
    REQUIRE(run.measured_legs > 0);
    const auto finer = run_motion(floor, 1, fine, {.ticks = 48000});
    CHECK(finer.measured_legs == run.measured_legs);
    CHECK(finer.path_length_ratio == doctest::Approx(run.path_length_ratio).epsilon(0.02));
    CHECK(finer.turning_per_meter == doctest::Approx(run.turning_per_meter).epsilon(0.1));
}

TEST_CASE("a mover that shuttles along a straight aisle turns nothing and drives the straight line (#247)") {
    const auto run = run_motion(aisle_floor(), 1, {}, {.ticks = 40000});
    REQUIRE(run.completed >= 3);
    CHECK(run.measured_legs >= 2 * run.completed);
    CHECK(run.measured_legs <= 2 * run.completed + 2);
    CHECK(run.path_length_ratio == doctest::Approx(1).epsilon(0.001));
    CHECK(run.turning_per_meter == doctest::Approx(0).epsilon(0.001));
    CHECK(run.peak_curvature == doctest::Approx(0).epsilon(0.001));
}

TEST_CASE("a detour around a wall measures its length and its corners in meters (#247)") {
    const auto run = run_motion(walled_floor(), 1, {}, {.ticks = 40000});
    REQUIRE(run.completed >= 3);
    CHECK(run.measured_legs >= 2 * run.completed);
    CHECK(run.measured_legs <= 2 * run.completed + 2);
    const double half = 113.0 / 2;
    const double to_corner = std::hypot(120 - half, 120 + half);
    const double shortest = 2 * to_corner + 240 + 2 * half;
    const double through_centers = 240 + 480 + 240;
    CHECK(run.path_length_ratio >= shortest / 480);
    CHECK(run.path_length_ratio <= 1.05 * through_centers / 480);
    const double least_turn = 2 * std::atan2(120 + half, 120 - half);
    CHECK(run.turning_per_meter >= least_turn / (1.05 * through_centers / 1000));
    CHECK(run.turning_per_meter <= 2 * std::acos(-1.0) / (shortest / 1000));
}

TEST_CASE("a leg whose goal changes on the way is not counted, and the next starts where it changed (#247)") {
    const std::vector<ScenarioDisruption> stop{
        {.seconds = 3, .kind = DisruptionKind::producer_stop, .target = "first", .repair = false}};
    const auto calm = run_motion(aisle_floor(), 1, {}, {.ticks = 2400});
    CHECK(calm.measured_legs == 1);
    const auto turned_back = run_motion(aisle_floor(), 1, {}, {.ticks = 2400, .disruptions = stop});
    REQUIRE(turned_back.disruptions == 1);
    CHECK(turned_back.measured_legs == 1);
    CHECK(turned_back.path_length_ratio >= 1);
    CHECK(turned_back.path_length_ratio < 1.1);
    const auto cut_short = run_motion(aisle_floor(), 1, {}, {.ticks = 700, .disruptions = stop});
    CHECK(cut_short.measured_legs == 0);
    CHECK(cut_short.path_length_ratio == 0);
}

TEST_CASE("a mover that turns back on the spot is too slow there for its heading to count (#247)") {
    MotionSettings fine;
    fine.steps_per_second = 800;
    const auto run = run_motion(
        aisle_floor(), 1, fine,
        {.ticks = 9600,
         .disruptions = {
             {.seconds = 3, .kind = DisruptionKind::producer_stop, .target = "first", .repair = false}}});
    REQUIRE(run.disruptions == 1);
    CHECK(run.measured_legs == 1);
    CHECK(run.turning_per_meter == doctest::Approx(0).epsilon(0.001));
}

TEST_CASE("an operator who holds a mover halfway its detour leaves its leg whole (#247)") {
    const auto free = run_motion(walled_floor(), 1, {}, {.ticks = 1200});
    REQUIRE(free.measured_legs == 1);
    const auto held = run_motion(
        walled_floor(), 1, {},
        {.ticks = 1200,
         .disruptions = {
             {.seconds = 1.2, .kind = DisruptionKind::mover_failure, .target = "mover", .repair = false},
             {.seconds = 2.2, .kind = DisruptionKind::mover_failure, .target = "mover", .repair = true}}});
    REQUIRE(held.disruptions == 2);
    CHECK(held.measured_legs == 1);
    CHECK(held.path_length_ratio == doctest::Approx(free.path_length_ratio).epsilon(0.02));
}

TEST_CASE("a run in which no mover arrives measures no leg (#247)") {
    const auto run = run_motion(aisle_floor(), 1, {}, {.ticks = 200});
    CHECK(run.measured_legs == 0);
    CHECK(run.path_length_ratio == 0);
}

TEST_CASE("a move that skips SAFETY STOP is an overlap at the tick its movers first touch") {
    const auto asked = touching_settings();
    auto mutated = asked;
    mutated.profile = SteeringProfile::reciprocal;
    mutated.geometry.guaranteed_avoidance = true;
    mutated.geometry.guarantee_mutation = kinetra::GuaranteeMutation::drop_hard_constraint;
    const auto floor = blueprint_directory() / "3840x2400.json";
    InvariantChecker checker(asked, load_blueprint(floor).dimension);
    const auto touched = run_checked(mutated, touching_seed, 8000, checker, floor);
    REQUIRE(touched);
    CHECK(*touched == 6915);
    CHECK(checker.violations(Invariant::overlap) > 0);
    CHECK(checker.first_tick() == touched);
    CHECK(checker.first_violation().rfind("overlap at tick 6915: ", 0) == 0);
    CHECK(checker.first_violation().find("with SAFETY STOP on") != std::string::npos);
    InvariantChecker guarded(mutated, load_blueprint(floor).dimension);
    CHECK(run_checked(mutated, touching_seed, 8000, guarded, floor) == touched);
    CHECK(guarded.violations(Invariant::overlap) == checker.violations(Invariant::overlap));
    CHECK(guarded.violations() == guarded.violations(Invariant::overlap));
    CHECK(guarded.first_tick() == touched);
    CHECK(guarded.first_violation().rfind("overlap at tick 6915: ", 0) == 0);
    CHECK(guarded.first_violation().find("under the guarantee") != std::string::npos);
    mutated.geometry.guarantee_mutation = kinetra::GuaranteeMutation::none;
    InvariantChecker kept(mutated, load_blueprint(floor).dimension);
    CHECK_FALSE(run_checked(mutated, touching_seed, 8000, kept, floor));
    CHECK(kept.violations() == 0);
}

TEST_CASE("movers that start on each other are an overlap from the first tick, whatever keeps them apart") {
    const auto floor = fixture_blueprint("test-environment").parent_path() / "touching-start.json";
    for (const bool guaranteed : {false, true}) {
        CAPTURE(guaranteed);
        auto motion = with_original();
        if (guaranteed) {
            motion.profile = SteeringProfile::reciprocal;
            motion.geometry.guaranteed_avoidance = true;
        }
        InvariantChecker checker(motion, load_blueprint(floor).dimension);
        CHECK(run_checked(motion, 1, 1, checker, floor) == 1);
        CHECK(checker.violations(Invariant::overlap) == 1);
        CHECK(checker.first_tick() == 1);
        CHECK(checker.first_violation() == std::string("overlap at tick 1: 1 pair touching ") +
                                               (guaranteed ? "under the guarantee" : "with SAFETY STOP on"));
    }
}

TEST_CASE("motion above the limits the run was asked for is a motion violation") {
    MotionSettings asked, given;
    asked.speed = 200;
    asked.acceleration_limit = 12000;
    InvariantChecker checker(asked, load_blueprint(fixture_blueprint("test-environment")).dimension);
    run_checked(given, 1, 2000, checker);
    CHECK(checker.violations(Invariant::motion) > 0);
    CHECK(checker.violations(Invariant::overlap) == 0);
    CHECK(checker.violations(Invariant::conservation) == 0);
    CHECK(checker.first_violation().find("motion at tick ") == 0);
    CHECK(checker.first_violation().find(" times the ") != std::string::npos);
    InvariantChecker kept(given, load_blueprint(fixture_blueprint("test-environment")).dimension);
    run_checked(given, 1, 2000, kept);
    CHECK(kept.violations() == 0);
    CHECK_FALSE(kept.first_tick());
    CHECK_THROWS_AS(InvariantChecker(given, {0, 100}), std::invalid_argument);
    CHECK(invariant_name(Invariant::conservation) == "conservation");
}

TEST_CASE("a bench floor's scripted disruptions are applied in its runs, the same each time") {
    const auto bench = adapter({"disruption-environment", "test-environment"},
                               {{"original", R"({"profile": "original"})"}}, 55);
    REQUIRE(bench.floors()[0].disruptions.size() == 4);
    CHECK(bench.floors()[1].disruptions.empty());
    const auto disrupted = bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt);
    const auto again = bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt);
    const auto calm = bench.run({.variant = 0, .scenario = 1, .seed = 1}, std::nullopt);
    CHECK(disrupted.disruptions == 4);
    CHECK(calm.disruptions == 0);
    check_same(disrupted, again);
    CHECK(disrupted.completed <= calm.completed);
}

TEST_CASE("a bench floor's scripted aisle and rush are applied in its runs, the same each time") {
    const auto bench = adapter({"aisle-rush-environment", "test-environment"},
                               {{"original", R"({"profile": "original"})"}}, 60);
    REQUIRE(bench.floors()[0].disruptions.size() == 3);
    const auto disrupted = bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt);
    const auto again = bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt);
    CHECK(disrupted.disruptions == 3);
    check_same(disrupted, again);
}
