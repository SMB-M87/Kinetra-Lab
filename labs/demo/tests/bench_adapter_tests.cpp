#include "demo/testing/bench_adapter.h"

#include "demo/application.h"
#include "demo/zoom.h"
#include "kinetra_lab/testing/path_measure.h"
#include "kinetra_lab/testing/test_support.h"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <kinetra/experiment/runner.h>
#include <kinetra/experiment/statistics.h>
#include <kinetra/simulation/geometry.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace demo;
using namespace demo::testing;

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
    kinetra::Experiment experiment{.variants = {}, .scenarios = {}, .seeds = std::move(seeds)};
    for (const auto &variant : bench.variants())
        experiment.variants.push_back(variant.name);
    for (const auto &scenario : bench.scenarios())
        experiment.scenarios.push_back(scenario.name);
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

std::string values(const BenchAdapter &bench, const CrowdRun &result) {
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

std::pair<std::vector<kinetra::ExperimentRun>, std::vector<CrowdRun>>
run_all(const BenchAdapter &bench, std::vector<std::uint32_t> seeds) {
    auto runs = kinetra::experiment_runs(matrix(bench, std::move(seeds)));
    auto results = kinetra::run_experiment(
        runs, kinetra::default_jobs(), [&](const kinetra::ExperimentRun &run) { return bench.run(run, {}); });
    return {std::move(runs), std::move(results)};
}

struct Tier {
    std::string_view column;
    bool higher_is_better;
};
const std::vector<Tier> objective{{"deep_overlaps", false},
                                  {"sweep_exhausted", false},
                                  {"contact_episodes", false},
                                  {"legs_per_min", true},
                                  {"waiting_agent_s", false}};

const CrowdStatistic &statistic(std::string_view column) {
    for (const auto &statistic : crowd_statistics())
        if (statistic.column == column)
            return statistic;
    throw std::invalid_argument("No statistic " + std::string(column));
}

kinetra::Interval paired_interval(const std::vector<kinetra::ExperimentRun> &runs,
                                  const std::vector<CrowdRun> &results, std::size_t scenarios,
                                  std::size_t baseline, std::size_t candidate, std::string_view column) {
    const auto &value = statistic(column).value;
    std::vector<std::vector<double>> strata(scenarios);
    for (std::size_t s = 0; s < scenarios; ++s) {
        std::vector<double> base, other;
        for (std::size_t i = 0; i < runs.size(); ++i) {
            if (runs[i].scenario != s)
                continue;
            if (runs[i].variant == baseline)
                base.push_back(value(results[i]));
            if (runs[i].variant == candidate)
                other.push_back(value(results[i]));
        }
        strata[s] = kinetra::differences(base, other);
    }
    const auto interval =
        kinetra::percentile_interval(kinetra::stratified_bootstrap(strata, kinetra::BootstrapSettings{}));
    REQUIRE(interval.has_value());
    return *interval;
}
}

TEST_CASE("an adapter reads its scenarios and variants as written") {
    const auto bench =
        adapter({"swarm", "terrain-24", "chaos"},
                {{"zz-first", R"({"avoidance": "legacy", "passing": true, "wander": "route"})"},
                 {"plain", "{}"},
                 {"explicit", R"({"avoidance": "reciprocal", "passing": false, "wander": "steering"})"}});
    REQUIRE(bench.scenarios().size() == 3);
    CHECK(bench.scenarios()[0].name == "swarm");
    CHECK(bench.scenarios()[0].scenario == Scenario::swarm);
    CHECK(bench.scenarios()[0].agents == 0);
    CHECK(bench.scenarios()[1].scenario == Scenario::terrain);
    CHECK(bench.scenarios()[1].agents == 24);
    CHECK(bench.scenarios()[2].scenario == Scenario::chaos);
    REQUIRE(bench.variants().size() == 3);
    CHECK(bench.variants()[0].name == "zz-first");
    CHECK_FALSE(bench.variants()[0].reciprocal);
    CHECK(bench.variants()[0].passing);
    CHECK(bench.variants()[0].wander == WanderMode::route);
    for (const std::size_t v : {std::size_t{1}, std::size_t{2}}) {
        CHECK(bench.variants()[v].reciprocal);
        CHECK_FALSE(bench.variants()[v].passing);
        CHECK(bench.variants()[v].wander == WanderMode::steering);
    }
    for (const auto &variant : bench.variants()) {
        CHECK_FALSE(variant.geometry.exact_predicates);
        CHECK_FALSE(variant.geometry.rotational_sweep);
        CHECK_FALSE(variant.geometry.guaranteed_avoidance);
    }
    const auto geometry = adapter({"maze"}, {{"exact", R"({"geometry": {"exactPredicates": true}})"},
                                             {"sweep", R"({"geometry": {"rotationalSweep": true}})"},
                                             {"hard", R"({"geometry": {"guaranteedAvoidance": true}})"},
                                             {"off", R"({"geometry": {"guaranteedAvoidance": false}})"}});
    const auto &read = geometry.variants();
    CHECK((read[0].geometry.exact_predicates && !read[0].geometry.rotational_sweep &&
           !read[0].geometry.guaranteed_avoidance));
    CHECK((!read[1].geometry.exact_predicates && read[1].geometry.rotational_sweep &&
           !read[1].geometry.guaranteed_avoidance));
    CHECK((!read[2].geometry.exact_predicates && !read[2].geometry.rotational_sweep &&
           read[2].geometry.guaranteed_avoidance));
    CHECK_FALSE(read[3].geometry.guaranteed_avoidance);
    for (const auto &variant : read)
        CHECK(variant.geometry.guarantee_mutation == kinetra::GuaranteeMutation::none);
    const auto mutated = adapter(
        {"maze"},
        {{"drop",
          R"({"geometry": {"guaranteedAvoidance": true, "guaranteeMutation": "drop_hard_constraint"}})"},
         {"minimax",
          R"({"geometry": {"guaranteedAvoidance": true, "guaranteeMutation": "minimax_relaxation"}})"},
         {"none", R"({"geometry": {"guaranteedAvoidance": true, "guaranteeMutation": "none"}})"}});
    CHECK(mutated.variants()[0].geometry.guarantee_mutation ==
          kinetra::GuaranteeMutation::drop_hard_constraint);
    CHECK(mutated.variants()[1].geometry.guarantee_mutation ==
          kinetra::GuaranteeMutation::minimax_relaxation);
    CHECK(mutated.variants()[2].geometry.guarantee_mutation == kinetra::GuaranteeMutation::none);
    for (const auto &variant : bench.variants()) {
        CHECK(variant.paths == PathSettings{});
        CHECK_FALSE(variant.paths.flow_fields);
    }
    const auto paths = adapter(
        {"maze"},
        {{"default", R"({"paths": {"pathSmoothing": "funnel_catmull_rom", "pathFollowing": "visible"}})"},
         {"fillet", R"({"paths": {"pathSmoothing": "fillet", "pathFollowing": "pursuit"}})"},
         {"none", R"({"paths": {"pathSmoothing": "none", "pathFollowing": "visible"}})"}});
    CHECK(paths.variants()[0].paths.smoothing == kinetra::PathSmoothing::funnel_catmull_rom);
    CHECK_FALSE(paths.variants()[0].paths.pursuit);
    CHECK(paths.variants()[1].paths.smoothing == kinetra::PathSmoothing::fillet);
    CHECK(paths.variants()[1].paths.pursuit);
    CHECK(paths.variants()[2].paths.smoothing == kinetra::PathSmoothing::none);
    CHECK_FALSE(paths.variants()[2].paths.pursuit);
    for (const auto &variant : bench.variants()) {
        CHECK(variant.motion.response_time == MotionTuning{}.response_time);
        CHECK(variant.motion.horizon == MotionTuning{}.horizon);
        CHECK(variant.motion.passing_bias == MotionTuning{}.passing_bias);
    }
    const auto motion =
        adapter({"maze"}, {{"tuned", R"({"motion": {"responseTime": 0.4, "lookahead": 1.2, "clearance": 0.08,
                                            "separationRadius": 2, "separationWeight": 0.5,
                                            "horizon": 2.25, "passingBias": 0}})"},
                           {"horizon", R"({"motion": {"horizon": 3}})"}});
    const auto &tuned = motion.variants()[0].motion;
    CHECK(tuned.response_time == 0.4f);
    CHECK(tuned.lookahead == 1.2f);
    CHECK(tuned.clearance == 0.08f);
    CHECK(tuned.separation_radius == 2.0f);
    CHECK(tuned.separation_weight == 0.5f);
    CHECK(tuned.horizon == 2.25f);
    CHECK(tuned.passing_bias == 0.0f);
    const auto &horizon = motion.variants()[1].motion;
    CHECK(horizon.horizon == 3.0f);
    CHECK(horizon.response_time == MotionTuning{}.response_time);
    CHECK(horizon.max_speed == MotionTuning{}.max_speed);
    CHECK(bench.event_file({.variant = 0, .scenario = 1, .seed = 7}) ==
          std::filesystem::path("zz-first") / "terrain-24-7.csv");
    CHECK(adapter({"maze", "doorway", "corridor", "crossing", "circle", "bottleneck", "chaos", "fleet",
                   "swarm", "rally", "terrain-0", "terrain-300"},
                  {{"a", "{}"}})
              .scenarios()
              .size() == 12);
}

TEST_CASE("an adapter plays the experiment's seconds at the variant's ticks per second, 120 by default, "
          "rounded up") {
    const auto ticks = [](double seconds, const std::string &variant = "{}") {
        const auto bench = adapter({"maze"}, {{"a", variant}}, seconds);
        return bench.ticks(bench.variants()[0]);
    };
    CHECK(ticks(60) == 7200);
    CHECK(ticks(2) == 240);
    CHECK(ticks(0.001) == 1);
    CHECK(ticks(0.01) == 2);
    CHECK(ticks(0.1) == 12);
    CHECK(adapter({"maze"}, {{"a", "{}"}}).variants()[0].ticks_per_second == 120);
    CHECK(ticks(60, R"({"ticksPerSecond": 60})") == 3600);
    CHECK(ticks(60, R"({"ticksPerSecond": 480})") == 28800);
    CHECK(ticks(0.1, R"({"ticksPerSecond": 250})") == 25);
    CHECK(ticks(0.001, R"({"ticksPerSecond": 240})") == 1);
}

TEST_CASE("an adapter names what is wrong with its experiment") {
    const std::string known =
        "; Demo's experiments know maze, doorway, corridor, crossing, circle, bottleneck, "
        "chaos, fleet, swarm, rally and terrain-N with N from 0 to 300";
    CHECK(fault({"labyrinth"}, {{"a", "{}"}}) == "Unknown scenario labyrinth" + known);
    CHECK(fault({"Maze"}, {{"a", "{}"}}) == "Unknown scenario Maze" + known);
    CHECK(fault({"gravity"}, {{"a", "{}"}}) == "Scenario gravity has no agents to measure" + known);
    for (const auto *count :
         {"terrain", "terrain-", "terrain-301", "terrain--1", "terrain-x", "terrain-07", "terrain-1x"})
        CHECK(fault({count}, {{"a", "{}"}}) == "Terrain needs 0 to 300 agents: " + std::string(count));
    CHECK(fault({"maze"}, {{"a", "[]"}}) == "variants.a must be a JSON object");
    CHECK(fault({"maze"}, {{"a", R"({"speed": 2})"}}) == "Unknown property in variants.a: speed");
    CHECK(fault({"maze"}, {{"a", R"({"avoidance": "none"})"}}) ==
          R"(variants.a.avoidance must be "reciprocal" or "legacy")");
    CHECK(fault({"maze"}, {{"a", R"({"passing": "yes"})"}}) == "variants.a.passing must be true or false");
    CHECK(fault({"maze"}, {{"a", R"({"wander": "path"})"}}) ==
          R"(variants.a.wander must be "steering" or "route")");
    CHECK(fault({"maze"}, {{"a", R"({"numerics": {}})"}}) == "Unknown property in variants.a: numerics");
    CHECK(fault({"maze"}, {{"a", R"({"geometry": true})"}}) == "variants.a.geometry must be a JSON object");
    CHECK(fault({"maze"}, {{"a", R"({"geometry": {"exact": true}})"}}) ==
          "Unknown property in variants.a.geometry: exact");
    CHECK(fault({"maze"}, {{"a", R"({"geometry": {"rotationalSweep": 1}})"}}) ==
          "variants.a.geometry.rotationalSweep must be true or false");
    CHECK(fault({"maze"},
                {{"a", R"({"geometry": {"guaranteedAvoidance": true, "guaranteeMutation": "drop"}})"}}) ==
          R"(variants.a.geometry.guaranteeMutation must be one of "none", "drop_hard_constraint" or )"
          R"("minimax_relaxation")");
    CHECK(fault({"maze"}, {{"a", R"({"geometry": {"guaranteeMutation": "minimax_relaxation"}})"}}) ==
          "variants.a.geometry.guaranteeMutation needs guaranteedAvoidance");
    CHECK(fault({"maze"}, {{"a", R"({"paths": "funnel"})"}}) == "variants.a.paths must be a JSON object");
    CHECK(fault({"maze"}, {{"a", R"({"paths": {"smoothing": "funnel"}})"}}) ==
          "Unknown property in variants.a.paths: smoothing");
    CHECK(fault({"maze"}, {{"a", R"({"paths": {"pathSmoothing": "spline"}})"}})
              .starts_with("variants.a.paths.pathSmoothing must be one of"));
    CHECK(fault({"maze"}, {{"a", R"({"paths": {"pathSmoothing": true}})"}})
              .starts_with("variants.a.paths.pathSmoothing must be one of"));
    CHECK(fault({"maze"}, {{"a", R"({"paths": {"pathFollowing": "ahead"}})"}}) ==
          R"(variants.a.paths.pathFollowing must be "visible" or "pursuit")");
    CHECK(fault({"maze"}, {{"a", R"({"paths": {"flowFields": 1}})"}}) ==
          "variants.a.paths.flowFields must be true or false");
    CHECK(fault({"maze"}, {{"a", R"({"paths": {"flowFieldAgents": 1}})"}}) ==
          "variants.a.paths.flowFieldAgents must be a whole number from 2 to 1000");
    CHECK(fault({"maze"}, {{"a", R"({"paths": {"flowFieldRadius": -1}})"}}) ==
          "variants.a.paths.flowFieldRadius must be a number of zero or more");
    for (const char *walk : {"0", "-1", "1e300", "1e-300", "true"}) {
        CAPTURE(walk);
        CHECK(fault({"maze"}, {{"a", R"({"paths": {"flowFieldWalk": )" + std::string(walk) + "}}"}}) ==
              "variants.a.paths.flowFieldWalk must be a number above zero");
    }
    const auto fields = adapter(
        {"rally"},
        {{"a",
          R"({"paths": {"flowFields": true, "flowFieldAgents": 3, "flowFieldRadius": 2.5, "flowFieldWalk": 1.5}})"}});
    CHECK(fields.variants()[0].paths.flow_fields);
    CHECK(fields.variants()[0].paths.flow_field_agents == 3);
    CHECK(fields.variants()[0].paths.flow_field_radius == 2.5f);
    CHECK(fields.variants()[0].paths.flow_field_walk == 1.5f);
    CHECK(fault({"fleet"}, {{"a", R"({"paths": {"slotAssignment": "on"}})"}}) ==
          "variants.a.paths.slotAssignment must be true or false");
    CHECK(adapter({"fleet"}, {{"a", "{}"}}).variants()[0].paths.slot_assignment);
    CHECK_FALSE(adapter({"fleet"}, {{"a", R"({"paths": {"slotAssignment": false}})"}})
                    .variants()[0]
                    .paths.slot_assignment);
    CHECK(adapter({"fleet"}, {{"a", R"({"paths": {"slotAssignment": true}})"}})
              .variants()[0]
              .paths.slot_assignment);
    CHECK(fault({"maze"}, {{"a", R"({"motion": 1})"}}) == "variants.a.motion must be a JSON object");
    CHECK(fault({"maze"}, {{"a", R"({"motion": {"maxSpeed": 5}})"}}) ==
          "Unknown property in variants.a.motion: maxSpeed; known are responseTime, lookahead, clearance, "
          "separationRadius, separationWeight, horizon and passingBias");
    CHECK(fault({"maze"}, {{"a", R"({"motion": {"horizon": "long"}})"}}) ==
          "variants.a.motion.horizon must be a finite number");
    CHECK(fault({"maze"}, {{"a", R"({"motion": {"horizon": 0}})"}})
              .starts_with("variants.a.motion is invalid: "));
    CHECK(fault({"maze"}, {{"a", R"({"motion": {"clearance": -0.1}})"}})
              .starts_with("variants.a.motion is invalid: "));
    CHECK(fault({"maze"}, {{"a", R"({"motion": {"responseTime": 0.1, "passingBias": 0}})"}}) == "");
    for (const auto *rate : {"60", "120", "333", "480"})
        CHECK(fault({"maze"}, {{"a", R"({"ticksPerSecond": )" + std::string(rate) + "}"}}) == "");
    for (const auto *rate : {"59", "481", "0", "-120", "120.5", "\"120\"", "true"})
        CHECK(fault({"maze"}, {{"a", R"({"ticksPerSecond": )" + std::string(rate) + "}"}}) ==
              "variants.a.ticksPerSecond must be a whole number from 60 to 480");
    CHECK(fault({"maze"}, {{"a", "{}"}}, 1000000) == "seconds must give variant a 1 to 100000000 ticks");
    CHECK(fault({"maze"}, {{"a", "{}"}}, 0) == "seconds must give variant a 1 to 100000000 ticks");
    CHECK(fault({"maze"}, {{"a", "{}"}}, 60) == "");
    CHECK(fault({"maze"}, {{"a", "{}"}, {"fine", R"({"ticksPerSecond": 480})"}}, 400000) ==
          "seconds must give variant fine 1 to 100000000 ticks");
}

TEST_CASE("runs on Kinetra's runner do not depend on the threads and equal a run played alone" *
          doctest::test_suite("long")) {
    const auto bench = adapter({"corridor", "chaos", "swarm", "terrain-24"},
                               {{"reciprocal", "{}"}, {"legacy", R"({"avoidance": "legacy"})"}}, 1);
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
            play_crowd(bench.scenarios()[run.scenario], variant, run.seed, bench.ticks(variant));
        CHECK(values(bench, direct) == values(bench, alone[i]));
        CHECK(alone[i].ticks == 120);
        CHECK(alone[i].agents > 0);
    }
    for (std::size_t i = 0; i < runs.size() / 2; ++i)
        CHECK(alone[i].fingerprint != alone[i + runs.size() / 2].fingerprint);
}

TEST_CASE("a run at another tick rate plays the same seconds in its own ticks and reports in seconds") {
    const auto bench = adapter({"crossing", "terrain-24"},
                               {{"t120", "{}"},
                                {"t240", R"({"ticksPerSecond": 240})"},
                                {"t60", R"({"ticksPerSecond": 60, "passing": true})"}},
                               2);
    const auto [runs, results] = run_all(bench, {3});
    for (std::size_t i = 0; i < runs.size(); ++i) {
        const auto &variant = bench.variants()[runs[i].variant];
        const auto &result = results[i];
        CAPTURE(variant.name);
        CAPTURE(bench.scenarios()[runs[i].scenario].name);
        CHECK(result.ticks == 2 * variant.ticks_per_second);
        CHECK(result.ticks_per_second == double(variant.ticks_per_second));
        CHECK(result.simulated(result.ticks) == doctest::Approx(2));
        CHECK(result.contact_seconds() ==
              doctest::Approx(double(result.contact_ticks) / variant.ticks_per_second));
        CHECK(result.legs_per_minute() == doctest::Approx(double(result.legs) * 30));
        CHECK(result.agents > 0);
        CHECK(result.contact_episodes <= result.contact_ticks);
        CHECK(result.agent_contact_episodes + result.player_contact_episodes + result.prop_contact_episodes ==
              result.contact_episodes);
    }
    CHECK(results[0].fingerprint != results[2].fingerprint);
    CHECK(results[1].fingerprint != results[3].fingerprint);
}

std::uint64_t application_fingerprint(const BenchScenario &scenario, const BenchVariant &variant,
                                      std::uint32_t seed, std::uint64_t ticks) {
    auto application = std::make_unique<Application>(scenario.agents, seed, scenario.scenario);
    application->tuning().wander.mode = variant.wander;
    FrameCommands commands;
    commands.reciprocal_avoidance = variant.reciprocal;
    commands.passing = variant.passing;
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = initial_zoom;
    kinetra::Fingerprint fingerprint;
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
        application->advance(tick_seconds, commands, camera);
        REQUIRE(application->ticks_run() == 1);
        const auto &scene = application->simulation();
        for (const auto mover : scene.bodies().movers()) {
            fingerprint.add(scene.bodies().body(mover).position);
            fingerprint.add(scene.bodies().body(mover).velocity);
        }
        fingerprint.add(std::uint64_t{scene.population().agents().size()});
    }
    return fingerprint.value();
}

TEST_CASE("a run without start offsets is a session's run without input" * doctest::test_suite("long")) {
    const auto bench =
        adapter({"corridor", "chaos", "terrain-24"},
                {{"reciprocal", "{}"}, {"legacy", R"({"avoidance": "legacy", "passing": true})"}}, 1);
    for (std::size_t v = 0; v < bench.variants().size(); ++v)
        for (std::size_t s = 0; s < bench.scenarios().size(); ++s)
            for (const std::uint32_t seed : {0u, 5u}) {
                if (seed != 0 && bench.scenarios()[s].scenario != Scenario::terrain)
                    continue;
                CAPTURE(v);
                CAPTURE(s);
                CAPTURE(seed);
                const auto run = bench.run({.variant = v, .scenario = s, .seed = seed}, std::nullopt);
                CHECK(run.fingerprint == application_fingerprint(bench.scenarios()[s], bench.variants()[v],
                                                                 seed, bench.ticks(bench.variants()[v])));
            }
}

TEST_CASE("the seed moves each showcase agent's start by at most the start offset, crowding no body") {
    for (const auto scenario : {Scenario::corridor, Scenario::swarm, Scenario::bottleneck, Scenario::maze}) {
        CAPTURE(scenario_label(scenario));
        const auto contacts = [](const Simulation &scene) {
            std::vector<float> depths;
            const auto movers = scene.bodies().movers();
            const auto bodies = scene.bodies().world().bodies();
            for (const auto mover : movers)
                for (const auto &other : bodies) {
                    const auto &body = scene.bodies().body(mover);
                    if (&other == &body)
                        continue;
                    const auto hit = kinetra::collide(body, other);
                    depths.push_back(hit ? std::max(hit->penetration, 0.f) : -1.f);
                }
            return depths;
        };
        const auto starts = [&](std::uint32_t seed, std::vector<float> *depths = nullptr) {
            Simulation scene(0, seed, scenario);
            offset_starts(scene, seed);
            if (depths)
                *depths = contacts(scene);
            std::vector<kinetra::Vec2> positions;
            for (const auto &agent : scene.population().agents())
                positions.push_back(scene.bodies().body(agent.body()).position);
            return positions;
        };
        std::vector<float> authored_depths;
        const auto authored = starts(0, &authored_depths);
        Simulation plain(0, 0, scenario);
        REQUIRE(authored.size() == plain.population().agents().size());
        for (std::size_t i = 0; i < authored.size(); ++i)
            CHECK(authored[i] == plain.bodies().body(plain.population().agents()[i].body()).position);
        for (const std::uint32_t seed : {1u, 2u}) {
            std::vector<float> depths;
            const auto moved = starts(seed, &depths);
            REQUIRE(moved.size() == authored.size());
            std::size_t changed = 0;
            for (std::size_t i = 0; i < moved.size(); ++i) {
                CHECK(kinetra::length(moved[i] - authored[i]) <= start_offset * 1.0001f);
                changed += !(moved[i] == authored[i]);
            }
            CHECK(changed > moved.size() / 2);
            CHECK(moved == starts(seed));
            REQUIRE(depths.size() == authored_depths.size());
            for (std::size_t i = 0; i < depths.size(); ++i)
                if (authored_depths[i] < 0)
                    CHECK(depths[i] < 0);
        }
        CHECK_FALSE(starts(1) == starts(2));
    }
    Simulation terrain(24, 3, Scenario::terrain);
    std::vector<kinetra::Vec2> before;
    for (const auto mover : terrain.bodies().movers())
        before.push_back(terrain.bodies().body(mover).position);
    offset_starts(terrain, 3);
    for (std::size_t i = 0; i < before.size(); ++i)
        CHECK(before[i] == terrain.bodies().body(terrain.bodies().movers()[i]).position);
}

TEST_CASE("a run counts the legs that arrive and the slots of a formation" * doctest::test_suite("long")) {
    const auto bench = adapter({"circle", "fleet"}, {{"reciprocal", "{}"}}, 15);
    const auto circle = bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt);
    CHECK(circle.legs >= 16);
    CHECK(circle.legs_timed_out == 0);
    CHECK(circle.formation_ticks == 0);
    CHECK(circle.formation_error() == 0);
    CHECK(circle.awake_ticks == 16 * circle.ticks);
    CHECK(circle.deep_overlaps == 0);
    const auto fleet = bench.run({.variant = 0, .scenario = 1, .seed = 1}, std::nullopt);
    CHECK(fleet.formation_ticks == 12 * fleet.ticks);
    CHECK(fleet.formation_error() > 0);
    CHECK(fleet.formation_error() < 3);
}

TEST_CASE("a run's event log lists the events it counted and does not change the run" *
          doctest::test_suite("long")) {
    const auto bench = adapter({"chaos"}, {{"legacy", R"({"avoidance": "legacy"})"}}, 10);
    const auto directory = std::filesystem::temp_directory_path() / "kinetra_demo_bench_adapter_events";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    const kinetra::ExperimentRun run{.variant = 0, .scenario = 0, .seed = 3};
    const auto log = directory / "chaos-3.csv";
    const auto logged = bench.run(run, log);
    const auto quiet = bench.run(run, std::nullopt);
    CHECK(values(bench, logged) == values(bench, quiet));

    std::istringstream text(read(log));
    std::string line;
    REQUIRE(std::getline(text, line));
    CHECK(line == "tick,agent,event,detail");
    std::uint64_t arrive = 0, timeout = 0, deep = 0, exhausted = 0, previous = 0;
    while (std::getline(text, line)) {
        const auto field = fields(line + ",");
        REQUIRE(field.size() == 4);
        const auto tick = std::stoull(field[0]);
        CHECK(tick >= previous);
        CHECK(tick < logged.ticks);
        previous = tick;
        arrive += field[2] == "arrive";
        timeout += field[2] == "timeout";
        deep += field[2] == "deep_overlap";
        exhausted += field[2] == "sweep_exhausted";
        CHECK(field[1].empty() == (field[2] == "deep_overlap" || field[2] == "sweep_exhausted"));
    }
    CHECK(arrive == logged.legs);
    CHECK(timeout == logged.legs_timed_out);
    CHECK(deep == logged.deep_overlaps);
    CHECK(exhausted == logged.sweep_exhausted);
    CHECK(arrive > 0);
    std::filesystem::remove_all(directory);
}

TEST_CASE("runs.csv holds a value for every result column, the fingerprint in sixteen digits") {
    const auto bench = adapter(
        {"swarm"},
        {{"old",
          R"({"paths": {"pathSmoothing": "none", "pathFollowing": "visible", "slotAssignment": false}})"}},
        3);
    const auto result = bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt);
    const auto row = fields(values(bench, result));
    const auto header = fields(std::string(BenchAdapter::columns));
    REQUIRE(header.size() == 31);
    REQUIRE(row.size() == header.size() - 3);
    CHECK(row.front() == std::to_string(result.ticks));
    CHECK(row[1] == "30");
    CHECK(row[17].size() == 16);
    CHECK(row[17].find_first_not_of("0123456789abcdef") == std::string::npos);
    CHECK(std::stod(row[18]) == result.turning_per_unit);
    CHECK(std::stod(row[19]) == result.peak_curvature);
    CHECK(std::stod(row[20]) == result.path_length_ratio);
    CHECK(row[21] == std::to_string(result.measured_legs));
    CHECK(row[22] == "0");
    CHECK(std::stod(row[23]) == result.route_plans_per_minute());
    CHECK(result.route_plans > 0);
    CHECK(row[24] == "0");
    CHECK(header[28] == "slot_error");
    CHECK(std::stod(row[25]) == result.slot_error());
    CHECK(result.slot_error() > 0);
    CHECK(header[29] == "clearance_shortfall");
    CHECK(std::stof(row[26]) == result.clearance_shortfall);
    CHECK(header[30] == "route_searches_per_min");
    CHECK(std::stod(row[27]) == result.route_searches_per_minute());
    CHECK(std::stod(row[6]) == result.contact_seconds());
    CHECK(row[7] == std::to_string(result.contact_episodes));
    CHECK(row[8] == std::to_string(result.agent_contact_episodes));
    CHECK(row[9] == std::to_string(result.player_contact_episodes));
    CHECK(row[10] == std::to_string(result.prop_contact_episodes));
    CHECK(std::stod(row[14]) == result.formation_error());
    CHECK(std::stod(row[15]) == result.waiting_seconds());
    for (const auto &statistic : crowd_statistics())
        CHECK((statistic.column == "tick_us" ||
               std::find(header.begin(), header.end(), statistic.column) != header.end()));
}

TEST_CASE("the statistics give the mean of each variant and scenario over its seeds") {
    const auto bench = adapter({"chaos", "doorway"}, {{"reciprocal", "{}"}}, 2);
    const auto [runs, results] = run_all(bench, {4, 5});
    const auto directory = std::filesystem::temp_directory_path() / "kinetra_demo_bench_adapter_report";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    std::ostringstream out;
    bench.report(out, directory, runs, results);
    CHECK(out.str().find("Variant reciprocal, 2 seeds per scenario, means") != std::string::npos);
    CHECK(out.str().find("| Statistic | chaos | doorway |") != std::string::npos);
    CHECK(out.str().find("| Legs / min |") != std::string::npos);
    std::istringstream csv(read(directory / "statistics.csv"));
    std::string header, line;
    REQUIRE(std::getline(csv, header));
    CHECK(header ==
          "variant,scenario,runs,deep_overlaps,sweep_exhausted,contact_pair_s,contact_episodes,"
          "agent_contact_episodes,player_contact_episodes,prop_contact_episodes,clearance_shortfall,"
          "legs_per_min,formation_error,slot_error,waiting_agent_s,legs_timed_out,deepest_overlap,"
          "avoidance_limited_agent_s,turning_per_unit,peak_curvature,path_length_ratio,tick_us");
    REQUIRE(std::getline(csv, line));
    const auto chaos = fields(line);
    REQUIRE(chaos.size() == fields(header).size());
    CHECK(chaos[0] == "reciprocal");
    CHECK(chaos[1] == "chaos");
    CHECK(chaos[2] == "2");
    CHECK(std::stod(chaos[11]) ==
          doctest::Approx((results[0].legs_per_minute() + results[1].legs_per_minute()) / 2).epsilon(1e-3));
    REQUIRE(std::getline(csv, line));
    CHECK(fields(line)[1] == "doorway");
    CHECK_FALSE(std::getline(csv, line));
    std::filesystem::remove_all(directory);
}

TEST_CASE("a variant against itself is equivalent on every tier of Demo's objective" *
          doctest::test_suite("long")) {
    const auto bench = adapter({"chaos", "terrain-24"},
                               {{"baseline", "{}"}, {"again", R"({"avoidance": "reciprocal"})"}}, 5);
    const auto [runs, results] = run_all(bench, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10});
    for (const auto &tier : objective) {
        CAPTURE(tier.column);
        const auto interval = paired_interval(runs, results, 2, 0, 1, tier.column);
        CHECK(interval.low == 0);
        CHECK(interval.high == 0);
        CHECK(kinetra::equivalent(interval, 0));
    }
}

TEST_CASE("legacy steering against reciprocal avoidance gives a decided difference" *
          doctest::test_suite("long")) {
    const auto bench =
        adapter({"bottleneck"}, {{"reciprocal", "{}"}, {"legacy", R"({"avoidance": "legacy"})"}}, 10);
    const auto [runs, results] = run_all(bench, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10});
    std::optional<std::string_view> decided;
    for (const auto &tier : objective) {
        CAPTURE(tier.column);
        const auto interval = paired_interval(runs, results, 1, 0, 1, tier.column);
        if (kinetra::equivalent(interval, 0))
            continue;
        CHECK((tier.higher_is_better ? interval.high < 0 : interval.low > 0));
        MESSAGE("Decided on " << tier.column << ": legacy minus reciprocal in [" << interval.low << ", "
                              << interval.high << "]");
        decided = tier.column;
        break;
    }
    REQUIRE(decided.has_value());
    CHECK(*decided == "contact_episodes");
}

TEST_CASE("the metrics that are zero without data, where less is better, do not count that zero as none") {
    std::vector<std::string_view> not_measured;
    for (const auto &metric : BenchMetrics::metrics)
        if (metric.lower_is_better && metric.zero == BenchMetrics::Zero::not_measured)
            not_measured.push_back(metric.name);
    CHECK(not_measured == std::vector<std::string_view>{"formation_error", "turning_per_unit",
                                                        "peak_curvature", "path_length_ratio", "slot_error"});
}

TEST_CASE("the comparison's metrics are read from a line of runs.csv") {
    const auto bench = adapter({"fleet"}, {{"reciprocal", "{}"}});
    const CrowdRun result{.ticks = 7200,
                          .agents = 10,
                          .awake_ticks = 72000,
                          .deep_overlaps = 3,
                          .deepest_overlap = 0.25f,
                          .sweep_exhausted = 2,
                          .contact_ticks = 240,
                          .contact_episodes = 17,
                          .agent_contact_episodes = 9,
                          .player_contact_episodes = 3,
                          .prop_contact_episodes = 5,
                          .clearance_shortfall = 0.03125f,
                          .legs = 30,
                          .legs_timed_out = 1,
                          .formation_distance = 360,
                          .formation_ticks = 720,
                          .waiting_windows = 50,
                          .avoidance_limited = 120,
                          .turning_per_unit = 0.75,
                          .peak_curvature = 2.5,
                          .path_length_ratio = 1.125,
                          .measured_legs = 28,
                          .smoothing_fallbacks = 4,
                          .route_plans = 90,
                          .route_searches = 25,
                          .fingerprint = 0xabc};
    auto line = fields("reciprocal,fleet,1," + values(bench, result) + ",1440,5000,kinetra_bench run x.json");
    const BenchMetrics metrics;
    const auto read = metrics.values(line);
    REQUIRE(read.size() == BenchMetrics::metrics.size());
    const std::vector<double> expected{5, 2, 30, 5,    0.5, 3,     2, 1,  0.25, 1, 5000,    17,
                                       9, 3, 5,  0.75, 2.5, 1.125, 4, 90, 0,    0, 0.03125, 25};
    for (std::size_t m = 0; m < expected.size(); ++m) {
        CAPTURE(BenchMetrics::metrics[m].name);
        CHECK(read[m] == doctest::Approx(expected[m]));
    }
    for (const auto &tier : BenchMetrics::objective)
        CHECK(std::any_of(BenchMetrics::metrics.begin(), BenchMetrics::metrics.end(),
                          [&](const BenchMetrics::Metric &metric) { return metric.name == tier.metric; }));
    REQUIRE(BenchMetrics::objective.size() == 4);
    CHECK(BenchMetrics::objective[0].metric == "deep_overlaps_and_exhausted_sweeps");
    CHECK(BenchMetrics::objective[1].metric == "contact_episodes");
    CHECK(BenchMetrics::objective[2].metric == "legs_per_min");
    CHECK(BenchMetrics::objective[3].metric == "waiting_agent_s");
    CHECK(BenchMetrics::objective[0].margin == 0);
    CHECK(BenchMetrics::objective[1].margin == 0.05);
    CHECK(BenchMetrics::objective[2].margin == 0.01);
    CHECK(BenchMetrics::objective[3].margin == 0.05);
    CHECK(std::none_of(BenchMetrics::objective.begin(), BenchMetrics::objective.end(),
                       [](const BenchMetrics::Tier &tier) { return tier.metric == "formation_error"; }));
    CHECK_FALSE(BenchMetrics::metrics[2].lower_is_better);
    CHECK(BenchMetrics::metrics[2].pooling == BenchMetrics::Pooling::log_ratio_where_defined);
    CHECK(BenchMetrics::continuity(BenchMetrics::metrics[2], 60) == 0.5);
    CHECK(BenchMetrics::continuity(BenchMetrics::metrics[2], 10) == 3);
    CHECK(BenchMetrics::continuity(BenchMetrics::metrics[1], 60) == 0);
    CHECK(BenchMetrics::metrics[15].pooling == BenchMetrics::Pooling::log_ratio_where_defined);
    CHECK(BenchMetrics::metrics[16].pooling == BenchMetrics::Pooling::log_ratio_where_defined);
    CHECK(BenchMetrics::continuity(BenchMetrics::metrics[15], 60) == 0.001);
    CHECK(BenchMetrics::continuity(BenchMetrics::metrics[16], 60) == 0.001);
    CHECK(BenchMetrics::metrics.back().name == "route_searches_per_min");
    CHECK(BenchMetrics::metrics.back().lower_is_better);
    CHECK(BenchMetrics::metrics.back().pooling == BenchMetrics::Pooling::log_ratio_where_defined);
    CHECK(BenchMetrics::continuity(BenchMetrics::metrics.back(), 60) == 0.5);
    CHECK(BenchMetrics::metrics[1].lower_is_better);
    CHECK(BenchMetrics::metrics[3].lower_is_better);

    auto bad = line;
    bad[13] = "30x";
    CHECK_THROWS_AS(metrics.values(bad), std::runtime_error);
    line.pop_back();
    CHECK_THROWS_AS(metrics.values(line), std::runtime_error);
}

TEST_CASE("the path measure counts turning, peak curvature and path length per leg (#247)") {
    kinetra_lab::testing::PathMeasure paths;
    CHECK(paths.turning_per_length() == 0);
    CHECK(paths.peak_curvature() == 0);
    CHECK(paths.path_length_ratio() == 0);
    for (int tick = 0; tick < 10; ++tick)
        paths.tick({1, 0}, {1, 0}, {1, 0}, 0.1f);
    CHECK(paths.turning_per_length() == 0);
    paths.tick({1, 0}, {0, 1}, {0, 1}, 0.1f);
    CHECK(paths.turning_per_length() == doctest::Approx(1.5707963 / 11));
    CHECK(paths.peak_curvature() == doctest::Approx(1.5707963));
    paths.tick({0.05f, 0}, {0, 1}, {0, 1}, 0.1f);
    paths.tick({1, 0}, {0, 0.05f}, {0, 1}, 0.1f);
    paths.tick({1, 0}, {0, 1}, {0, 0}, 0.1f);
    CHECK(paths.turning_per_length() == doctest::Approx(1.5707963 / 11));
    for (int tick = 0; tick < 20; ++tick)
        paths.tick({1, 0}, {1, 0}, {1, 0}, 0.1f);
    CHECK(paths.peak_curvature() == 0);
    paths.leg(12, 10);
    paths.leg(3, 0);
    paths.leg(6, 5);
    CHECK(paths.path_length_ratio() == doctest::Approx(18.0 / 15));
    CHECK(paths.legs() == 2);
}

TEST_CASE("a run measures how its agents' paths look and changes nothing it counts (#247)") {
    const auto bench = adapter(
        {"maze", "fleet"},
        {{"old",
          R"({"paths": {"pathSmoothing": "none", "pathFollowing": "visible", "slotAssignment": false}})"}},
        10);
    for (std::size_t scenario = 0; scenario < 2; ++scenario) {
        CAPTURE(scenario);
        const auto result = bench.run({.variant = 0, .scenario = scenario, .seed = 1}, std::nullopt);
        CHECK(result.turning_per_unit > 0);
        CHECK(result.peak_curvature > 0);
        CHECK(result.smoothing_fallbacks == 0);
        if (result.measured_legs > 0)
            CHECK(result.path_length_ratio >= 1);
        CHECK(result.measured_legs <= result.legs);
    }
    CHECK(bench.run({.variant = 0, .scenario = 1, .seed = 1}, std::nullopt).measured_legs > 0);
}

TEST_CASE(
    "smoothed routes are the default and turn less than the grid routes, which count no fallback (#247)") {
    const auto bench = adapter(
        {"maze"},
        {{"default", "{}"},
         {"old", R"({"paths": {"pathSmoothing": "none", "pathFollowing": "visible"}})"},
         {"smoothed", R"({"paths": {"pathSmoothing": "funnel_catmull_rom", "pathFollowing": "pursuit"}})"}},
        10);
    const auto plain = bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt);
    const auto old = bench.run({.variant = 1, .scenario = 0, .seed = 1}, std::nullopt);
    const auto smoothed = bench.run({.variant = 2, .scenario = 0, .seed = 1}, std::nullopt);
    CHECK(values(bench, smoothed) == values(bench, plain));
    CHECK(old.smoothing_fallbacks == 0);
    CHECK(smoothed.fingerprint != old.fingerprint);
    CHECK(smoothed.turning_per_unit < old.turning_per_unit);
}

TEST_CASE(
    "the default plays every scene bit for bit as smoothed routes and assigned slots without fields (#247)" *
    doctest::test_suite("long")) {
    const auto bench = adapter({"maze", "doorway", "corridor", "crossing", "circle", "bottleneck", "chaos",
                                "fleet", "swarm", "rally", "terrain-24"},
                               {{"default", "{}"},
                                {"switched-on", R"({"paths": {"pathSmoothing": "funnel_catmull_rom",
                                    "pathFollowing": "pursuit", "slotAssignment": true, "flowFields": false}})"},
                                {"old", R"({"paths": {"pathSmoothing": "none", "pathFollowing": "visible",
                                    "slotAssignment": false}})"}},
                               10);
    CHECK(bench.variants()[0].paths == PathSettings{});
    CHECK(bench.variants()[1].paths == PathSettings{});
    CHECK(bench.variants()[2].paths == grid_paths);
    CHECK_FALSE(PathSettings{}.flow_fields);
    for (std::size_t scenario = 0; scenario < bench.scenarios().size(); ++scenario) {
        const auto &name = bench.scenarios()[scenario].name;
        CAPTURE(name);
        const auto play = [&](std::size_t variant) {
            return bench.run({.variant = variant, .scenario = scenario, .seed = 2}, std::nullopt);
        };
        const auto plain = play(0), old = play(2);
        CHECK(values(bench, plain) == values(bench, play(1)));
        CHECK(plain.field_builds == 0);
        if (name != "terrain-24" && name != "crossing" && name != "circle")
            CHECK(plain.fingerprint != old.fingerprint);
    }
}

TEST_CASE(
    "every Demo experiment of the old paths' day names its paths and motion, so no default moves it (#247)") {
    const auto old = nlohmann::json::parse(
        R"({"pathSmoothing": "none", "pathFollowing": "visible", "slotAssignment": false})");
    const auto motion = nlohmann::json::parse(
        R"({"responseTime": 0.25, "horizon": 1.5, "clearance": 0.05, "passingBias": 0.05})");
    for (const std::string name :
         {"flow-fields-all", "flow-fields-bottleneck", "flow-fields-rally", "formation-slots",
          "motion-tuning", "paths", "paths-methods", "motion-paths-tuning", "verdict-motion",
          "verdict-motion-paths", "verdict-motion-rally"}) {
        CAPTURE(name);
        std::ifstream in(std::filesystem::path(KINETRA_DEMO_EXPERIMENT_DIR) / (name + ".json"));
        const auto json = nlohmann::json::parse(in);
        const auto &baseline = json.at("variants").at(json.at("baseline").get<std::string>());
        if (name != "motion-paths-tuning")
            CHECK(baseline.at("paths") == old);
        CHECK(baseline.at("motion") == motion);
        for (const auto &[variant, settings] : json.at("variants").items()) {
            CAPTURE(variant);
            for (const char *key : {"pathSmoothing", "pathFollowing", "slotAssignment"})
                CHECK(settings.at("paths").contains(key));
            CHECK(settings.contains("motion"));
        }
    }
}

TEST_CASE("flow fields off play as before, and on serve Rally's crowd with fewer routes (#247)" *
          doctest::test_suite("long")) {
    const auto bench = adapter({"rally"},
                               {{"plain", "{}"},
                                {"off", R"({"paths": {"flowFields": false, "flowFieldWalk": 5}})"},
                                {"fields", R"({"paths": {"flowFields": true}})"}},
                               10);
    const auto plain = bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt);
    const auto off = bench.run({.variant = 1, .scenario = 0, .seed = 1}, std::nullopt);
    const auto fields = bench.run({.variant = 2, .scenario = 0, .seed = 1}, std::nullopt);
    CHECK(off.fingerprint == plain.fingerprint);
    CHECK(off.field_builds == 0);
    CHECK(plain.route_searches > 0);
    CHECK(plain.route_searches < plain.route_plans);
    CHECK(off.route_searches == plain.route_searches);
    CHECK(fields.field_builds > 0);
    CHECK(fields.route_searches < plain.route_searches);
    CHECK(fields.deep_overlaps == 0);
    auto plans = plain.route_plans, plans_with_fields = fields.route_plans;
    for (const std::uint32_t seed : {2u, 3u, 4u}) {
        plans += bench.run({.variant = 0, .scenario = 0, .seed = seed}, std::nullopt).route_plans;
        plans_with_fields += bench.run({.variant = 2, .scenario = 0, .seed = seed}, std::nullopt).route_plans;
    }
    CHECK(plans_with_fields < plans);
}

TEST_CASE("assigned slots are the default and hold Swarm's slots closer without legs than fixed ones (#247)" *
          doctest::test_suite("long")) {
    const auto bench = adapter({"swarm"},
                               {{"plain", "{}"},
                                {"off", R"({"paths": {"slotAssignment": false}})"},
                                {"assigned", R"({"paths": {"slotAssignment": true}})"}},
                               10);
    const auto plain = bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt);
    const auto off = bench.run({.variant = 1, .scenario = 0, .seed = 1}, std::nullopt);
    const auto assigned = bench.run({.variant = 2, .scenario = 0, .seed = 1}, std::nullopt);
    CHECK(values(bench, assigned) == values(bench, plain));
    CHECK(assigned.fingerprint != off.fingerprint);
    CHECK(assigned.slot_error() < off.slot_error());
    CHECK(assigned.route_plans < off.route_plans);
    CHECK(assigned.legs < off.legs);
    CHECK(assigned.deep_overlaps == 0);
}

TEST_CASE("motion at its defaults plays as before, and another horizon changes the run (#248)" *
          doctest::test_suite("long")) {
    const auto bench = adapter({"bottleneck"},
                               {{"plain", "{}"},
                                {"defaults", R"({"motion": {"responseTime": 0.25, "horizon": 1.5,
                                                            "clearance": 0.05, "passingBias": 0.05}})"},
                                {"horizon", R"({"motion": {"horizon": 2.5}})"}},
                               10);
    const auto plain = bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt);
    const auto defaults = bench.run({.variant = 1, .scenario = 0, .seed = 1}, std::nullopt);
    const auto horizon = bench.run({.variant = 2, .scenario = 0, .seed = 1}, std::nullopt);
    CHECK(defaults.fingerprint == plain.fingerprint);
    CHECK(horizon.fingerprint != plain.fingerprint);
}

TEST_CASE("every bundled Demo experiment builds an adapter") {
    std::size_t files = 0;
    for (const auto &entry : std::filesystem::directory_iterator(KINETRA_DEMO_EXPERIMENT_DIR)) {
        if (entry.path().extension() != ".json")
            continue;
        CAPTURE(entry.path().string());
        std::ifstream in(entry.path());
        const auto json = nlohmann::json::parse(in);
        CHECK(json.at("lab") == "demo");
        kinetra::Experiment experiment{
            .variants = {}, .scenarios = json.at("scenarios").get<std::vector<std::string>>(), .seeds = {1}};
        std::vector<std::string> settings;
        for (const auto &[name, variant] : json.at("variants").items()) {
            experiment.variants.push_back(name);
            settings.push_back(variant.dump());
        }
        CHECK_NOTHROW(BenchAdapter(experiment, settings, json.at("seconds").get<double>()));
        if (json.contains("baseline"))
            CHECK(std::find(experiment.variants.begin(), experiment.variants.end(),
                            json.at("baseline").get<std::string>()) != experiment.variants.end());
        ++files;
    }
    CHECK(files == 20);
    for (const char *name : {"convergence.json", "convergence-smoke.json"}) {
        CAPTURE(name);
        std::ifstream in(std::filesystem::path(KINETRA_DEMO_EXPERIMENT_DIR) / name);
        const auto json = nlohmann::json::parse(in);
        CHECK(json.at("gates") == nlohmann::json::parse(R"([
            {"metric": "deep_overlaps_and_exhausted_sweeps", "margin": 0},
            {"metric": "contact_episodes", "margin": 0.2},
            {"metric": "legs_per_min", "margin": 0.01}])"));
    }
    std::ifstream in(std::filesystem::path(KINETRA_DEMO_EXPERIMENT_DIR) / "convergence.json");
    const auto convergence = nlohmann::json::parse(in);
    CHECK(convergence.at("seeds").at("count") == 30);
    CHECK(convergence.at("baseline") == "tick-480");
    for (const auto &[rate, name] : {std::pair{60, "tick-60"}, std::pair{120, "tick-120"},
                                     std::pair{240, "tick-240"}, std::pair{480, "tick-480"}}) {
        CAPTURE(name);
        const auto &variant = convergence.at("variants").at(name);
        CHECK(variant.value("ticksPerSecond", 120) == rate);
    }
}

TEST_CASE("each motion tuning's parameters are valid variants at both ends of their ranges (#248)") {
    const auto directory = std::filesystem::path(KINETRA_DEMO_EXPERIMENT_DIR);
    for (const char *file : {"motion.json", "motion-paths.json"}) {
        CAPTURE(file);
        std::ifstream tuning_in(directory / "tuning" / file);
        const auto tuning = nlohmann::json::parse(tuning_in);
        std::ifstream experiment_in(directory / "tuning" / tuning.at("experiment").get<std::string>());
        const auto experiment = nlohmann::json::parse(experiment_in);
        const auto &parameters = tuning.at("parameters");
        for (std::size_t corner = 0; corner < (std::size_t{1} << parameters.size()); ++corner) {
            auto variant = experiment.at("variants").at(tuning.at("baseline").get<std::string>());
            for (std::size_t i = 0; i < parameters.size(); ++i) {
                const auto &parameter = parameters[i];
                variant[nlohmann::json::json_pointer(parameter.at("path").get<std::string>())] =
                    parameter.at((corner >> i) & 1 ? "max" : "min");
            }
            CAPTURE(variant.dump());
            CHECK(fault(tuning.at("scenarios").get<std::vector<std::string>>(),
                        {{"candidate", variant.dump()}}) == "");
        }
        const MotionTuning today;
        for (const auto &[name, value] :
             {std::pair{"responseTime", today.response_time}, std::pair{"horizon", today.horizon},
              std::pair{"clearance", today.clearance}, std::pair{"passingBias", today.passing_bias}}) {
            CAPTURE(name);
            const auto match = std::find_if(parameters.begin(), parameters.end(), [&](const auto &parameter) {
                return parameter.at("name") == name;
            });
            REQUIRE(match != parameters.end());
            CHECK(match->at("start").template get<float>() == value);
        }
    }
}

TEST_CASE("the motion verdicts judge the tuned paths, without flow fields, on seeds the tuning never saw") {
    const auto read = [](const char *name) {
        std::ifstream in(std::filesystem::path(KINETRA_DEMO_EXPERIMENT_DIR) / name);
        return nlohmann::json::parse(in);
    };
    const auto tuning = read("tuning/motion-paths.json");
    const auto paths = read("motion-paths-tuning.json").at("variants").at("paths").at("paths");
    CHECK(paths == nlohmann::json::parse(R"({"pathSmoothing": "funnel_catmull_rom",
        "pathFollowing": "pursuit", "slotAssignment": true})"));
    const auto held_out = nlohmann::json::parse(R"({"from": 101, "count": 30})");
    const auto rally_held_out = nlohmann::json::parse(R"({"from": 101, "count": 120})");
    for (const char *key : {"seeds", "validationSeeds"}) {
        CAPTURE(key);
        const auto from = tuning.at(key).at("from").get<int>(), count = tuning.at(key).at("count").get<int>();
        CHECK((from + count <= 101 || from > 220));
    }
    const auto motion = read("verdict-motion.json").at("variants").at("tuned").at("motion");
    for (const char *name :
         {"verdict-motion.json", "verdict-motion-paths.json", "verdict-motion-rally.json"}) {
        CAPTURE(name);
        const auto verdict = read(name);
        CHECK(verdict.at("seeds") ==
              (std::string_view{name} == "verdict-motion-rally.json" ? rally_held_out : held_out));
        CHECK(verdict.at("baseline") == "today");
        CHECK(verdict.at("variants").size() == 2);
        CHECK(verdict.at("variants").at("today").at("paths") ==
              nlohmann::json::parse(
                  R"({"pathSmoothing": "none", "pathFollowing": "visible", "slotAssignment": false})"));
        CHECK(verdict.at("variants").at("tuned").at("paths") == paths);
        CHECK(verdict.at("variants").at("tuned").at("motion") == motion);
    }
}

TEST_CASE("the guarantee experiment gates agent pairs at zero in every run") {
    std::ifstream in(std::filesystem::path(KINETRA_DEMO_EXPERIMENT_DIR) / "guarantee.json");
    const auto json = nlohmann::json::parse(in);
    CHECK(json.at("seeds").at("count") == 30);
    CHECK(json.at("baseline") == "reciprocal");
    CHECK(json.at("variants").at("reciprocal") == nlohmann::json::object());
    CHECK(json.at("variants").at("guaranteed") ==
          nlohmann::json::parse(R"({"geometry": {"guaranteedAvoidance": true}})"));
    CHECK(json.at("gates") == nlohmann::json::parse(R"([
        {"metric": "agent_contact_episodes", "rule": "at_most", "limit": 0},
        {"metric": "legs_per_min", "rule": "not_worse", "floor": 0, "relative": 0.01}])"));
}

TEST_CASE("the mutation check gates the clearance and contacts beside two faults in the guarantee") {
    const auto read = [](const char *name) {
        std::ifstream in(std::filesystem::path(KINETRA_DEMO_EXPERIMENT_DIR) / name);
        return nlohmann::json::parse(in);
    };
    const auto guarantee = read("guarantee.json");
    auto scenarios = guarantee.at("scenarios").get<std::vector<std::string>>();
    std::erase(scenarios, "swarm");
    for (const char *name : {"guarantee-mutation.json", "guarantee-mutation-smoke.json"}) {
        CAPTURE(name);
        const auto json = read(name);
        const nlohmann::json clearance{{"metric", "clearance_shortfall"}, {"rule", "at_most"}, {"limit", 0}};
        CHECK(json.at("gates") == nlohmann::json::array({clearance, guarantee.at("gates").at(0)}));
        CHECK(json.at("baseline") == "reciprocal");
        CHECK(json.at("variants").at("reciprocal") == guarantee.at("variants").at("reciprocal"));
        CHECK(json.at("variants").at("guaranteed") == guarantee.at("variants").at("guaranteed"));
        for (const auto *mutation : {"drop_hard_constraint", "minimax_relaxation"}) {
            auto variant = guarantee.at("variants").at("guaranteed");
            variant["geometry"]["guaranteeMutation"] = mutation;
            std::string variant_name = mutation;
            std::replace(variant_name.begin(), variant_name.end(), '_', '-');
            CHECK(json.at("variants").at(variant_name) == variant);
        }
        CHECK(json.at("variants").size() == 4);
        if (std::string_view(name) == "guarantee-mutation.json") {
            CHECK(json.at("scenarios").get<std::vector<std::string>>() == scenarios);
            CHECK(json.at("seeds") == guarantee.at("seeds"));
            CHECK(json.at("seconds") == guarantee.at("seconds"));
        }
    }
}

TEST_CASE("the clearance shortfall is the clearance once two agents touch, and never more") {
    const auto bench = adapter({"bottleneck"},
                               {{"usual", "{}"},
                                {"wide", R"({"motion": {"clearance": 0.1}})"},
                                {"none", R"({"motion": {"clearance": 0}})"}},
                               20);
    const auto [runs, results] = run_all(bench, {1});
    for (const auto &result : results)
        CHECK(result.agent_contact_episodes > 0);
    CHECK(results[0].clearance_shortfall == 0.05f);
    CHECK(results[1].clearance_shortfall == 0.1f);
    CHECK(results[2].clearance_shortfall == 0);
}

TEST_CASE("each fault in the guarantee falls short of the clearance in every seed of the smoke" *
          doctest::test_suite("long")) {
    std::ifstream in(std::filesystem::path(KINETRA_DEMO_EXPERIMENT_DIR) / "guarantee-mutation-smoke.json");
    const auto json = nlohmann::json::parse(in);
    std::vector<std::pair<std::string, std::string>> variants;
    for (const char *name : {"guaranteed", "drop-hard-constraint", "minimax-relaxation"})
        variants.emplace_back(name, json.at("variants").at(name).dump());
    const auto bench =
        adapter(json.at("scenarios").get<std::vector<std::string>>(), variants, json.at("seconds"));
    const auto [runs, results] = run_all(bench, json.at("seeds").get<std::vector<std::uint32_t>>());
    for (std::size_t i = 0; i < runs.size(); ++i) {
        const auto &variant = bench.variants()[runs[i].variant];
        CAPTURE(variant.name);
        CAPTURE(runs[i].seed);
        const bool fault = variant.geometry.guarantee_mutation != kinetra::GuaranteeMutation::none;
        CHECK((results[i].clearance_shortfall > 0) == fault);
    }
}

std::vector<float> smallest_agent_gaps(const BenchScenario &scenario, const BenchVariant &variant,
                                       std::uint32_t seed, std::uint64_t ticks) {
    Simulation scene(scenario.agents, seed, scenario.scenario);
    scene.set_reciprocal_avoidance(variant.reciprocal);
    scene.set_passing(variant.passing);
    scene.tuning().motion = variant.motion;
    scene.tuning().motion.geometry = variant.geometry;
    offset_starts(scene, seed);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = initial_zoom;
    std::vector<float> gaps;
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
        scene.follow(camera);
        scene.stream(camera);
        scene.update(float(1.0 / variant.ticks_per_second), PlayerControl{});
        scene.refill_record();
        const auto agents = scene.population().agents();
        float smallest = std::numeric_limits<float>::infinity();
        for (std::size_t a = 0; a < agents.size(); ++a)
            for (std::size_t b = a + 1; b < agents.size(); ++b) {
                const auto &one = scene.bodies().body(agents[a].body());
                const auto &other = scene.bodies().body(agents[b].body());
                if (kinetra::length(one.position - other.position) <=
                    kinetra::bounding_radius(one) + kinetra::bounding_radius(other) + 1)
                    smallest = std::min(smallest, kinetra::distance(one, other).distance);
            }
        gaps.push_back(smallest);
    }
    return gaps;
}

TEST_CASE("the clearance shortfall is that of the closest two agents over every pair and tick") {
    const auto bench = adapter(
        {"bottleneck", "chaos"},
        {{"usual", "{}"},
         {"wide", R"({"motion": {"clearance": 0.1}})"},
         {"fault",
          R"({"geometry": {"guaranteedAvoidance": true, "guaranteeMutation": "drop_hard_constraint"}})"}},
        3);
    constexpr std::uint32_t seed = 4;
    std::size_t partial = 0;
    for (std::size_t s = 0; s < bench.scenarios().size(); ++s)
        for (std::size_t v = 0; v < bench.variants().size(); ++v) {
            const auto &variant = bench.variants()[v];
            CAPTURE(bench.scenarios()[s].name);
            CAPTURE(variant.name);
            const auto run = bench.run({.variant = v, .scenario = s, .seed = seed}, std::nullopt);
            const auto gaps = smallest_agent_gaps(bench.scenarios()[s], variant, seed, bench.ticks(variant));
            const float smallest = *std::min_element(gaps.begin(), gaps.end());
            CHECK(run.clearance_shortfall == std::max(0.f, variant.motion.clearance - smallest));
            partial += run.clearance_shortfall > 0 && run.clearance_shortfall < variant.motion.clearance;
        }
    CHECK(partial >= 3);
}

TEST_CASE("the clearance shortfall counts a run's last tick and keeps the most of the ticks before") {
    const auto bench = adapter(
        {"bottleneck"},
        {{"fault",
          R"({"geometry": {"guaranteedAvoidance": true, "guaranteeMutation": "drop_hard_constraint"}})"}},
        5);
    const auto &variant = bench.variants()[0];
    const auto &scenario = bench.scenarios()[0];
    const float clearance = variant.motion.clearance;
    const auto gaps = smallest_agent_gaps(scenario, variant, 5, bench.ticks(variant));
    const auto short_of = [&](float gap) { return gap < clearance; };
    const auto first = std::find_if(gaps.begin(), gaps.end(), short_of);
    REQUIRE(first != gaps.end());
    const auto before = std::uint64_t(first - gaps.begin());
    REQUIRE(before > 0);
    CHECK(play_crowd(scenario, variant, 5, before).clearance_shortfall == 0);
    CHECK(play_crowd(scenario, variant, 5, before + 1).clearance_shortfall == clearance - *first);
    const auto closest = std::min_element(gaps.begin(), gaps.end());
    const auto apart = std::find_if(closest, gaps.end(), [&](float gap) { return gap > *closest; });
    REQUIRE(apart != gaps.end());
    const auto after = std::uint64_t(apart - gaps.begin()) + 1;
    CHECK(play_crowd(scenario, variant, 5, after).clearance_shortfall == clearance - *closest);
}

TEST_CASE("props that touch each other are no clearance shortfall") {
    const auto bench = adapter({"terrain-24"}, {{"usual", "{}"}}, 4);
    const auto run = bench.run({.variant = 0, .scenario = 0, .seed = 1}, std::nullopt);
    CHECK(run.prop_contact_episodes > 0);
    CHECK(run.agent_contact_episodes == 0);
    CHECK(run.clearance_shortfall == 0);
}

TEST_CASE("the guarantee keeps the variant's own clearance at every tick rate, and a fault in it does not") {
    const auto bench =
        adapter({"bottleneck"},
                {{"60", R"({"geometry": {"guaranteedAvoidance": true}, "ticksPerSecond": 60})"},
                 {"240", R"({"geometry": {"guaranteedAvoidance": true}, "ticksPerSecond": 240})"},
                 {"wide", R"({"geometry": {"guaranteedAvoidance": true}, "motion": {"clearance": 0.1}})"},
                 {"fault 60", R"({"geometry": {"guaranteedAvoidance": true, "guaranteeMutation":
             "drop_hard_constraint"}, "ticksPerSecond": 60})"},
                 {"fault 240", R"({"geometry": {"guaranteedAvoidance": true, "guaranteeMutation":
             "drop_hard_constraint"}, "ticksPerSecond": 240})"},
                 {"fault wide", R"({"geometry": {"guaranteedAvoidance": true, "guaranteeMutation":
             "drop_hard_constraint"}, "motion": {"clearance": 0.1}})"}},
                10);
    const auto [runs, results] = run_all(bench, {5});
    for (std::size_t i = 0; i < runs.size(); ++i) {
        const auto &variant = bench.variants()[runs[i].variant];
        CAPTURE(variant.name);
        const bool fault = variant.geometry.guarantee_mutation != kinetra::GuaranteeMutation::none;
        CHECK((results[i].clearance_shortfall > 0) == fault);
    }
}

TEST_CASE("a clearance shortfall far below a thousandth of a unit reaches the gate through runs.csv") {
    const auto bench = adapter({"chaos"}, {{"usual", "{}"}});
    for (const float shortfall : {1e-9f, 5.58793545e-08f}) {
        const CrowdRun run{.clearance_shortfall = shortfall};
        const auto line =
            fields("usual,chaos,1," + values(bench, run) + ",240,5000,kinetra_bench run x.json");
        const auto read = BenchMetrics{}.values(line);
        const auto metric = std::find_if(BenchMetrics::metrics.begin(), BenchMetrics::metrics.end(),
                                         [](const auto &m) { return m.name == "clearance_shortfall"; });
        REQUIRE(metric != BenchMetrics::metrics.end());
        CHECK(read[std::size_t(metric - BenchMetrics::metrics.begin())] == double(shortfall));
        CHECK(statistic("clearance_shortfall").value(run) == double(shortfall));
    }
}

TEST_CASE("Doorway at 60 ticks per second completes the rounds of 480" * doctest::test_suite("long")) {
    const BenchScenario doorway{"doorway", Scenario::doorway, 0};
    const auto legs = [&](unsigned ticks_per_second) {
        BenchVariant variant;
        variant.name = "v";
        variant.ticks_per_second = ticks_per_second;
        return play_crowd(doorway, variant, 1, std::uint64_t(60) * ticks_per_second, nullptr).legs;
    };
    CHECK(legs(60) == legs(480));
}
