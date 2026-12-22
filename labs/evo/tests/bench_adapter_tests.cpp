#include "evo/testing/bench_adapter.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace evo::testing;

namespace {

using Variants = std::vector<std::pair<std::string, std::string>>;

BenchAdapter adapter(const std::vector<std::string> &scenarios, const Variants &variants,
                     double seconds = 2) {
    kinetra::Experiment experiment{.variants = {}, .scenarios = scenarios, .seeds = {1}};
    std::vector<std::string> settings;
    for (const auto &[name, json] : variants) {
        experiment.variants.push_back(name);
        settings.push_back(json);
    }
    return BenchAdapter(experiment, settings, seconds);
}

std::string fault(const std::vector<std::string> &scenarios, const std::string &variant, double seconds = 2) {
    try {
        adapter(scenarios, {{"v", variant}}, seconds);
    } catch (const std::runtime_error &error) {
        return error.what();
    }
    return {};
}

evo::World world_of(const std::string &scenario, const std::string &variant) {
    const auto bench = adapter({scenario}, {{"v", variant}});
    return found(bench.scenarios()[0], bench.variants()[0], 1);
}

std::vector<std::string> fields(const std::string &line) {
    std::vector<std::string> result;
    std::istringstream in(line);
    for (std::string field; std::getline(in, field, ',');)
        result.push_back(field);
    return result;
}

std::string values(const BenchAdapter &bench, const PopulationRun &run) {
    std::ostringstream out;
    bench.write_values(out, run);
    return out.str();
}

}

TEST_CASE("each of Evo's worlds is a scenario by its own name, and its settings found that world (#993)") {
    std::set<std::string> names;
    for (const auto configuration : evo::configurations) {
        const auto name = scenario_name(configuration);
        CAPTURE(name);
        names.insert(name);
        const auto bench = adapter({name}, {{"own", "{}"}});
        CHECK(bench.scenarios()[0].configuration == configuration);
        CHECK(evo::configuration_of(scenario_settings(configuration)) == configuration);
        CHECK_FALSE(found(bench.scenarios()[0], bench.variants()[0], 3).creatures().empty());
    }
    CHECK(names.size() == evo::configurations.size());
    CHECK(names.contains("one-line"));
    CHECK(names.contains("meadow-with-hunters"));
}

TEST_CASE("a variant sets the live rules and the founding settings it names, and leaves the others (#993)") {
    const auto own = world_of("one-line", "{}");
    CHECK(own.rules() == evo::own_rules(own.settings()));

    const auto ruled = world_of("one-line", R"({"rules": {"food": 1.5, "mutation": 0.2, "hunters": 3}})");
    CHECK(ruled.rules() == evo::WorldRules{.food_share = 1.5f, .mutation_chance = 0.2f, .night_hunters = 3});
    CHECK_FALSE(world_of("one-line", R"({"rules": {"hunters": "auto"}})").rules().night_hunters);

    const auto founded = world_of("meadow", R"({"founding": {"brain": "mind", "rewardRate": 0.02,
        "movement": "glide", "lifespan": 60, "bodyDrift": 0.1, "ecology": "flow"}})");
    CHECK(founded.settings().brain_kind == evo::BrainKind::mind);
    CHECK(founded.settings().reward_rate == 0.02f);
    CHECK(founded.settings().movement == evo::Movement::glide);
    CHECK(founded.settings().lifespan == 60);
    CHECK(founded.settings().body_drift == 0.1f);
    CHECK(founded.plants() != nullptr);
    CHECK(founded.settings().rest_cost == evo::WorldSettings{}.rest_cost);

    CHECK_FALSE(world_of("one-line", R"({"founding": {"night": "off"}})").settings().night.on);
    const auto bare = world_of("settlers", R"({"founding": {"night": "unsheltered"}})");
    CHECK(bare.settings().night.on);
    CHECK_FALSE(bare.settings().night.shelter);
}

TEST_CASE("a scenario or variant Evo does not know is refused with the reason (#993)") {
    CHECK(fault({"desert"}, "{}").starts_with("Unknown scenario desert; Evo's experiments know meadow, "));
    CHECK(fault({"meadow"}, R"({"rule": {}})") ==
          "Unknown property in variants.v: rule; known are rules and founding");
    CHECK(fault({"meadow"}, R"({"rules": {"speed": 2}})") ==
          "Unknown property in variants.v.rules: speed; known are food, mutation and hunters");
    CHECK(fault({"meadow"}, R"({"rules": {"food": 3}})") ==
          "variants.v in meadow: food takes a share of the world's own growth from 0 to 2.5");
    CHECK(fault({"meadow"}, R"({"rules": {"food": "much"}})").starts_with("variants.v.rules.food: "));
    CHECK(fault({"meadow"}, R"({"rules": {"food": true}})") ==
          "variants.v.rules.food must be a number or a word");
    CHECK(fault({"one-line", "meadow"}, R"({"rules": {"hunters": 2}})") ==
          "variants.v in meadow: hunters: this world has no nights");
    CHECK(fault({"one-line"}, R"({"rules": {"hunters": 2.5}})").starts_with("variants.v.rules.hunters: "));
    CHECK(fault({"meadow"}, R"({"founding": {"brain": "large"}})") ==
          R"(variants.v.founding.brain must be "reflex" or "mind")");
    CHECK(fault({"meadow"}, R"({"founding": {"wings": 2}})")
              .starts_with("Unknown property in variants.v.founding: wings; known are ecology, "));
    CHECK(fault({"meadow"}, R"({"founding": {"lifespan": "long"}})") ==
          "variants.v.founding.lifespan must be a finite number");
    CHECK(fault({"meadow"}, R"({"founding": {"lifespan": 0}})") ==
          "variants.v in meadow: Invalid world settings");
    CHECK(
        fault({"one-line"}, R"({"founding": {"ecology": "flow"}})").starts_with("variants.v in one-line: "));
    CHECK(fault({"meadow"}, "[]") == "variants.v must be a JSON object");
    CHECK(fault({"meadow"}, "{}", 0) == "seconds must give 1 to 100000000 ticks");
}

TEST_CASE("a run lives the world's own ticks, and its event log changes nothing (#993)") {
    const auto bench = adapter({"meadow-with-hunters", "one-line"},
                               {{"own", "{}"}, {"food", R"({"rules": {"food": 2}})"}}, 10);
    CHECK(bench.ticks() == 600);
    for (std::size_t variant = 0; variant < 2; ++variant)
        for (std::size_t scenario = 0; scenario < 2; ++scenario) {
            CAPTURE(variant);
            CAPTURE(scenario);
            const auto &named = bench.scenarios()[scenario];
            const auto &ruled = bench.variants()[variant];
            const auto run = play_population(named, ruled, 5, bench.ticks());
            std::ostringstream events;
            const auto logged = play_population(named, ruled, 5, bench.ticks(), &events);
            auto world = found(named, ruled, 5);
            for (std::uint64_t tick = 0; tick < bench.ticks(); ++tick)
                world.tick();
            CHECK(run.fingerprint == world.fingerprint());
            CHECK(values(bench, run) == values(bench, logged));
            CHECK(run.grazers + run.hunters == world.creatures().size());
            CHECK(events.str().starts_with("{\"format\":1,\"seed\":5,"));
            CHECK(events.str().find("\"event\":\"present\"") != std::string::npos);
            CHECK(events.str().ends_with("}\n"));
        }
}

TEST_CASE("the columns tell how the population fared, and add up (#993)") {
    const auto bench = adapter({"meadow-with-hunters"}, {{"own", "{}"}}, 60);
    const auto run = play_population(bench.scenarios()[0], bench.variants()[0], 2, bench.ticks());
    const auto founders = scenario_settings(evo::Configuration::meadow_with_hunters);
    CHECK(run.births > 0);
    CHECK(run.starved + run.aged + run.caught > 0);
    CHECK(run.grazers + run.hunters + run.starved + run.aged + run.caught ==
          static_cast<std::uint64_t>(founders.founders + founders.hunters) + run.births + run.rescued);
    CHECK(run.fewest_grazers <= run.grazers);
    CHECK(run.grazers <= run.most_grazers);
    CHECK(run.mean_grazers() >= static_cast<double>(run.fewest_grazers));
    CHECK(run.mean_grazers() <= static_cast<double>(run.most_grazers));
    CHECK(run.mean_generation() <= static_cast<double>(run.max_generation));
    CHECK(run.empty_ticks == 0);
}

TEST_CASE("a line without food dies out, and the run counts the ticks without a grazer (#993)") {
    const auto bench =
        adapter({"one-line"}, {{"barren", R"({"rules": {"food": 0}, "founding": {"lifespan": 5}})"}}, 20);
    const auto run = play_population(bench.scenarios()[0], bench.variants()[0], 1, bench.ticks());
    CHECK(run.fewest_grazers == 0);
    CHECK(run.empty_ticks > 0);
    CHECK(run.grazer_ticks + run.empty_ticks >= run.ticks);
}

TEST_CASE("the metrics read their columns by name (#993)") {
    const auto bench = adapter({"meadow"}, {{"own", "{}"}}, 1);
    PopulationRun run{.ticks = 4, .grazers = 7, .hunters = 1, .fewest_grazers = 2, .grazer_ticks = 10};
    run.births = 11;
    run.generations = 4;
    auto line = fields("own,meadow,1," + values(bench, run) + ",5,1200,replay");
    const auto count = fields(std::string(BenchAdapter::columns)).size();
    REQUIRE(line.size() == count + 3);
    const BenchMetrics metrics;
    const auto read = metrics.values(line);
    const auto value = [&](std::string_view name) {
        const auto at = std::ranges::find(BenchMetrics::metrics, name, &BenchMetrics::Metric::name);
        REQUIRE(at != BenchMetrics::metrics.end());
        return read[static_cast<std::size_t>(at - BenchMetrics::metrics.begin())];
    };
    CHECK(value("grazers") == 7);
    CHECK(value("fewest_grazers") == 2);
    CHECK(value("mean_grazers") == 2.5);
    CHECK(value("births") == 11);
    CHECK(value("mean_generation") == 0.5);
    CHECK(value("ticks_per_second") == 1200);
    line.pop_back();
    CHECK_THROWS_AS((void)metrics.values(line), std::runtime_error);
}

TEST_CASE("each run has its own event file, and the report means the seeds of a scenario (#993)") {
    const auto bench = adapter({"one-line", "meadow"}, {{"own", "{}"}, {"other", "{}"}});
    const kinetra::ExperimentRun first{.variant = 1, .scenario = 0, .seed = 4};
    CHECK(bench.event_file(first).generic_string() == "other/one-line-4.jsonl");
    const std::vector<kinetra::ExperimentRun> runs{first, {.variant = 1, .scenario = 0, .seed = 5}};
    const std::vector<PopulationRun> results{{.ticks = 1, .births = 2}, {.ticks = 1, .births = 5}};
    std::ostringstream out;
    bench.report(out, {}, runs, results);
    CHECK(out.str().find("Variant other, 2 seeds per scenario, means") != std::string::npos);
    CHECK(out.str().find("| Births | 3.500 |") != std::string::npos);
    CHECK(out.str().find("Variant own") == std::string::npos);
}
