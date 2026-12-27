#include "bench/experiment_file.h"
#include "bench/tables.h"
#include "i4sim/testing/bench_adapter.h"

#include <doctest/doctest.h>

#include <kinetra/experiment/runner.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

namespace {
const std::filesystem::path experiments = KINETRA_BENCH_EXPERIMENT_DIR;

std::string experiment_text(const std::string &variants = R"({"improved": {}})",
                            const std::string &extra = "") {
    return R"({"lab": "i4sim", "seconds": 1.5, "scenarios": ["test-environment"], "seeds": [1, 2], "variants": )" +
           variants + extra + "}";
}

std::string fault(const std::string &text) {
    try {
        bench::parse_experiment_file(text);
    } catch (const std::runtime_error &e) {
        return e.what();
    }
    return "";
}

constexpr std::string_view columns = "mode,blueprint,seed,completed,stops";

std::string runs_csv(const std::vector<std::tuple<int, int, int>> &lines, const std::string &replay = "x") {
    std::string text = bench::runs_header(columns) + '\n';
    for (const auto &[seed, completed, stops] : lines)
        text += "a,floor," + std::to_string(seed) + ',' + std::to_string(completed) + ',' +
                std::to_string(stops) + ",12,3400," + replay + '\n';
    return text;
}

std::string fingerprint(const std::string &text) {
    std::uint64_t hash = 0xcbf29ce484222325;
    for (const char c : text)
        hash = (hash ^ std::uint8_t(c)) * 0x100000001b3;
    std::ostringstream out;
    out << std::hex << std::setw(16) << std::setfill('0') << hash;
    return out.str();
}

void write(const std::filesystem::path &path, const std::string &text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << text;
}
}

TEST_CASE("an experiment file is read as written") {
    const auto file = bench::parse_experiment_file(R"({
        "lab": "i4sim",
        "description": "Two variants",
        "seconds": 6.17,
        "budgetSeconds": 90.5,
        "scenarios": ["test-environment", "3840x2400"],
        "seeds": [7, 0, 4294967295],
        "variants": {"zz-first": {"profile": "reciprocal", "speed": 300}, "a_second": {}}})");
    CHECK(file.lab == "i4sim");
    CHECK(file.description == "Two variants");
    CHECK(file.seconds == 6.17);
    REQUIRE(file.budget_seconds);
    CHECK(*file.budget_seconds == 90.5);
    CHECK(file.matrix.scenarios == std::vector<std::string>{"test-environment", "3840x2400"});
    CHECK(file.matrix.seeds == std::vector<std::uint32_t>{7, 0, 4294967295u});
    CHECK(file.matrix.variants == std::vector<std::string>{"zz-first", "a_second"});
    CHECK(file.variant_settings == std::vector<std::string>{R"({"profile":"reciprocal","speed":300})", "{}"});
    CHECK_FALSE(file.baseline);
    CHECK(file.warmup_seconds == 0);
    CHECK(bench::parse_experiment_file(experiment_text(R"({"a": {}})", R"(, "warmupSeconds": 0.5)"))
              .warmup_seconds == 0.5);
    const auto compared =
        bench::parse_experiment_file(experiment_text(R"({"a": {}, "b": {}})", R"(, "baseline": "b")"));
    CHECK(compared.baseline == 1u);
    CHECK(compared.gates.empty());
    const auto gated = bench::parse_experiment_file(experiment_text(
        R"({"a": {}})",
        R"(, "gates": [{"metric": "products_per_hour", "margin": 0.01}, {"metric": "cuts_s", "margin": 0}])"));
    REQUIRE(gated.gates.size() == 2);
    CHECK(gated.gates[0].metric == "products_per_hour");
    CHECK(gated.gates[0].margin == 0.01);
    CHECK(gated.gates[1].metric == "cuts_s");
    CHECK(gated.gates[1].margin == 0);
    CHECK(gated.gates[0].rule == bench::Rule::equivalent);
    CHECK(gated.gates[0].floor == 0);
    const auto one_sided = bench::parse_experiment_file(experiment_text(
        R"({"a": {}})",
        R"(, "gates": [{"metric": "cuts_s", "rule": "not_worse", "floor": 0.05, "relative": 0.1},
                       {"metric": "products_per_hour", "rule": "equivalent", "margin": 0.01}])"));
    REQUIRE(one_sided.gates.size() == 2);
    CHECK(one_sided.gates[0].rule == bench::Rule::not_worse);
    CHECK(one_sided.gates[0].floor == 0.05);
    CHECK(one_sided.gates[0].margin == 0.1);
    CHECK(one_sided.gates[1].rule == bench::Rule::equivalent);
    CHECK(one_sided.gates[1].margin == 0.01);
    const auto absolute = bench::parse_experiment_file(experiment_text(
        R"({"a": {}})", R"(, "gates": [{"metric": "cuts_s", "rule": "at_most", "limit": 0}])"));
    REQUIRE(absolute.gates.size() == 1);
    CHECK(absolute.gates[0].rule == bench::Rule::at_most);
    CHECK(absolute.gates[0].limit == 0);
    CHECK(absolute.gates[0].margin == 0);
    const auto gain = bench::parse_experiment_file(experiment_text(
        R"({"a": {}})", R"(, "gates": [{"metric": "turning_per_unit", "rule": "better", "margin": 0.1}])"));
    REQUIRE(gain.gates.size() == 1);
    CHECK(gain.gates[0].rule == bench::Rule::better);
    CHECK(gain.gates[0].margin == 0.1);
    CHECK(gain.gates[0].floor == 0);
}

TEST_CASE("a seed range gives its seeds in ascending order") {
    const auto file = bench::parse_experiment_file(R"({"lab": "i4sim", "seconds": 1, "scenarios": ["s"],
        "seeds": {"from": 4294967293, "count": 3}, "variants": {"v": {}}})");
    CHECK(file.matrix.seeds == std::vector<std::uint32_t>{4294967293u, 4294967294u, 4294967295u});
    const auto one = bench::parse_experiment_file(R"({"lab": "x", "seconds": 1, "scenarios": ["s"],
        "seeds": {"count": 1, "from": 0}, "variants": {"v": {}}})");
    CHECK(one.matrix.seeds == std::vector<std::uint32_t>{0});
}

TEST_CASE("a gate may hold in each scenario, or in the ones it names, beside the pooled one") {
    const auto gates = [](const std::string &scenarios) {
        return bench::parse_experiment_file(
                   R"({"lab": "demo", "seconds": 1, "scenarios": ["maze", "circle", "rally"], "seeds": [1], )"
                   R"("variants": {"a": {}}, "gates": [{"metric": "x", "margin": 0.1}, )"
                   R"({"metric": "x", "rule": "not_worse", "floor": 0, "relative": 0.05, "scenarios": )" +
                   scenarios + "}]}")
            .gates;
    };
    const auto each = gates(R"("each")");
    REQUIRE(each.size() == 2);
    CHECK_FALSE(each[0].scenarios);
    REQUIRE(each[1].scenarios);
    CHECK(each[1].scenarios->empty());
    CHECK(each[1].rule == bench::Rule::not_worse);
    CHECK(each[1].margin == 0.05);
    CHECK(gates(R"(["rally", "maze"])")[1].scenarios == std::vector<std::string>{"rally", "maze"});
}

TEST_CASE("an invalid experiment file names its fault") {
    const auto expect = [](const std::string &text, const std::string &part) {
        CAPTURE(text);
        const auto message = fault(text);
        CAPTURE(message);
        CHECK(message.find(part) != std::string::npos);
    };
    const std::string body = R"("scenarios": ["s"], "seeds": [1], "variants": {"a": {}})";
    expect("[1]", "JSON object");
    expect("{", "Not a JSON experiment");
    expect(experiment_text(R"({"a": {}})", R"(, "seed": 3)"), "Unknown property in the experiment: seed");
    expect(R"({"seconds": 1, )" + body + "}", "needs lab");
    expect(R"({"lab": "", "seconds": 1, )" + body + "}", "lab must name a lab");
    expect(R"({"lab": 4, "seconds": 1, )" + body + "}", "lab must name a lab");
    expect(R"({"lab": "i4sim", )" + body + "}", "needs seconds");
    expect(R"({"lab": "i4sim", "seconds": 0, )" + body + "}", "seconds must be a positive number");
    expect(R"({"lab": "i4sim", "seconds": "9", )" + body + "}", "seconds must be a positive number");
    expect(R"({"lab": "i4sim", "ticks": 9, "seconds": 1, )" + body + "}",
           "Unknown property in the experiment: ticks");
    expect(R"({"lab": "i4sim", "seconds": 1, "blueprints": ["s"], "seeds": [1], "variants": {"a": {}}})",
           "Unknown property in the experiment: blueprints");
    expect(R"({"lab": "i4sim", "seconds": 1, "scenarios": ["s"], "seeds": [1], "modes": {"a": {}}})",
           "Unknown property in the experiment: modes");
    expect(experiment_text(R"({"a": {}})", R"(, "budgetSeconds": 0)"), "budgetSeconds");
    for (const char *warmup : {"1.5", "2", "-0.5", "\"1\"", "null"})
        expect(experiment_text(R"({"a": {}})", std::string(R"(, "warmupSeconds": )") + warmup),
               "warmupSeconds must be a number from 0 to less than seconds");
    CHECK(fault(experiment_text(R"({"a": {}})", R"(, "warmupSeconds": 0)")).empty());
    expect(experiment_text(R"({"a": {}})", R"(, "description": 1)"), "description must be a string");
    expect(experiment_text(R"({"a": {}})", R"(, "gate": {"metric": "products_per_hour", "margin": 0.01})"),
           "Unknown property in the experiment: gate; gates are a list");
    expect(experiment_text(R"({"a": {}})", R"(, "gates": {"metric": "x", "margin": 0})"),
           "gates must be a list of at least one gate");
    expect(experiment_text(R"({"a": {}})", R"(, "gates": [])"), "gates must be a list of at least one gate");
    expect(experiment_text(R"({"a": {}})", R"(, "gates": ["products_per_hour"])"),
           "Every gate must be an object");
    expect(experiment_text(R"({"a": {}})", R"(, "gates": [{"margin": 0.01}])"),
           "A gate's metric must name a metric");
    expect(experiment_text(R"({"a": {}})", R"(, "gates": [{"metric": "x", "margin": -1}])"),
           "A gate's margin must be a number of zero or more");
    expect(experiment_text(R"({"a": {}})", R"(, "gates": [{"metric": "x"}])"),
           "A gate's margin must be a number of zero or more");
    expect(experiment_text(R"({"a": {}})", R"(, "gates": [{"metric": "x", "margin": 0, "tier": 2}])"),
           "Unknown property in a gate: tier");
    expect(experiment_text(R"({"a": {}})",
                           R"(, "gates": [{"metric": "x", "margin": 0}, {"metric": "x", "margin": 1}])"),
           "Duplicate gate: x");
    const auto gate = [](const std::string &object) {
        return experiment_text(R"({"a": {}})", R"(, "gates": [)" + object + "]");
    };
    expect(gate(R"({"metric": "x", "rule": "smaller", "margin": 0})"),
           "The gate x: a gate's rule must be \"equivalent\", \"not_worse\", \"at_most\" or \"better\"");
    expect(gate(R"({"metric": "x", "rule": "better"})"), "A gate's margin must be a number of zero or more");
    expect(gate(R"({"metric": "x", "rule": "better", "margin": 0.1, "floor": 1})"),
           "floor and relative belong to the rule not_worse");
    expect(gate(R"({"metric": "x", "rule": "better", "margin": 0.1, "limit": 0})"),
           "a limit belongs to the rule at_most");
    expect(gate(R"({"metric": "x", "rule": "at_most"})"),
           "The gate x: an at_most gate's limit must be a number of zero or more");
    expect(gate(R"({"metric": "x", "rule": "at_most", "limit": -1})"),
           "an at_most gate's limit must be a number of zero or more");
    expect(gate(R"({"metric": "x", "rule": "at_most", "limit": 0, "margin": 0})"),
           "The gate x under the rule at_most takes a limit, not margin, floor or relative");
    expect(gate(R"({"metric": "x", "margin": 0, "limit": 0})"),
           "The gate x: a limit belongs to the rule at_most");
    expect(gate(R"({"metric": "x", "rule": 1, "margin": 0})"), "a gate's rule must be");
    expect(gate(R"({"metric": "x", "rule": "not_worse", "margin": 0.1, "floor": 1, "relative": 0})"),
           "The gate x under the rule not_worse takes floor and relative, not margin");
    expect(gate(R"({"metric": "x", "rule": "not_worse", "relative": 0.1})"),
           "The gate x: a not_worse gate's floor must be a number of zero or more");
    expect(gate(R"({"metric": "x", "rule": "not_worse", "floor": 0.05})"),
           "The gate x: a not_worse gate's relative must be a number of zero or more");
    expect(gate(R"({"metric": "x", "rule": "not_worse", "floor": -0.05, "relative": 0.1})"),
           "a not_worse gate's floor must be a number of zero or more");
    expect(gate(R"({"metric": "x", "rule": "not_worse", "floor": 0.05, "relative": "10 %"})"),
           "a not_worse gate's relative must be a number of zero or more");
    expect(gate(R"({"metric": "x", "rule": "not_worse", "floor": 0, "relative": 0})"),
           "The gate x under the rule not_worse needs a floor or a relative above zero");
    expect(gate(R"({"metric": "x", "margin": 0, "floor": 0.05})"),
           "The gate x: floor and relative belong to the rule not_worse");
    expect(gate(R"({"metric": "x", "rule": "equivalent", "margin": 0, "relative": 0.1})"),
           "floor and relative belong to the rule not_worse");
    for (const char *scenarios : {"\"all\"", "[]", "3", "null", "{}"})
        expect(gate(std::string(R"({"metric": "x", "margin": 0, "scenarios": )") + scenarios + "}"),
               "The gate x: scenarios, when not \"each\", must be a list of at least one scenario");
    expect(gate(R"({"metric": "x", "margin": 0, "scenarios": ["s", ""]})"),
           "Every scenario must be a nonempty name");
    expect(gate(R"({"metric": "x", "margin": 0, "scenarios": ["s", "s"]})"), "Duplicate scenario: s");
    expect(gate(R"({"metric": "x", "margin": 0, "scenarios": ["elsewhere"]})"),
           "The gate x names the scenario elsewhere, which does not run here");
    expect(gate(R"({"metric": "x", "rule": "at_most", "limit": 0, "scenarios": "each"})"),
           "The gate x under the rule at_most already holds in every run; leave out scenarios");
    expect(gate(R"({"metric": "x", "margin": 0, "scenarios": "each"}, )"
                R"({"metric": "x", "margin": 1, "scenarios": "each"})"),
           "Duplicate gate: x");
    expect(R"({"lab": "i4sim", "seconds": 1, "scenarios": [], "seeds": [1], "variants": {"a": {}}})",
           "scenarios");
    expect(R"({"lab": "i4sim", "seconds": 1, "scenarios": [""], "seeds": [1], "variants": {"a": {}}})",
           "Every scenario must be a nonempty name");
    expect(R"({"lab": "i4sim", "seconds": 1, "scenarios": ["s", "s"], "seeds": [1], "variants": {"a": {}}})",
           "Duplicate scenario: s");
    expect(R"({"lab": "i4sim", "seconds": 1, "scenarios": ["s"], "seeds": [], "variants": {"a": {}}})",
           "seeds");
    expect(R"({"lab": "i4sim", "seconds": 1, "scenarios": ["s"], "seeds": [-1], "variants": {"a": {}}})",
           "seed");
    expect(
        R"({"lab": "i4sim", "seconds": 1, "scenarios": ["s"], "seeds": [4294967296], "variants": {"a": {}}})",
        "seed");
    expect(R"({"lab": "i4sim", "seconds": 1, "scenarios": ["s"], "seeds": [3, 3], "variants": {"a": {}}})",
           "Duplicate seed: 3");
    expect(
        R"({"lab": "i4sim", "seconds": 1, "scenarios": ["s"], "seeds": {"from": 1}, "variants": {"a": {}}})",
        "A seed range needs from and count");
    expect(R"({"lab": "i4sim", "seconds": 1, "scenarios": ["s"], "seeds": {"from": 1, "count": 0},
               "variants": {"a": {}}})",
           "count must be at least 1");
    expect(R"({"lab": "i4sim", "seconds": 1, "scenarios": ["s"], "seeds": {"from": 4294967295, "count": 2},
               "variants": {"a": {}}})",
           "end at 4294967295 at most");
    expect(R"({"lab": "i4sim", "seconds": 1, "scenarios": ["s"], "seeds": {"from": 1, "count": 2, "to": 3},
               "variants": {"a": {}}})",
           "Unknown property in the seed range: to");
    expect(experiment_text("{}"), "variants");
    expect(experiment_text(R"({"a b": {}})"), "Variant names");
    expect(experiment_text(R"({"Fast": {}, "fast": {}})"), "Duplicate variant: fast");
    expect(experiment_text(R"({"a": []})"), "variants.a must be an object");
    expect(experiment_text(R"({"a": {}})", R"(, "baseline": "b")"), "baseline must name a variant");
    expect(experiment_text(R"({"a": {}})", R"(, "baseline": 0)"), "baseline must name a variant");
}

TEST_CASE("every bundled experiment loads, and the convergence experiments run the standard floors from "
          "400 steps per second") {
    const auto load = [](const char *name) {
        const auto file = bench::load_experiment_file(experiments / name);
        CHECK(file.lab == "i4sim");
        return std::tuple(file, i4sim::test::BenchAdapter(file.matrix, file.variant_settings, file.seconds,
                                                          experiments, file.warmup_seconds));
    };
    for (const char *name : {"smoke.json",
                             "comparison-smoke.json",
                             "original-reciprocal.json",
                             "departure-check.json",
                             "departure-check-improved.json",
                             "standard.json",
                             "head-on.json",
                             "make-way.json",
                             "convergence.json",
                             "convergence-reciprocal.json",
                             "convergence-200.json",
                             "convergence-reciprocal-200.json",
                             "convergence-smoke.json",
                             "convergence-profiles.json",
                             "metamorphic.json",
                             "metamorphic-quarter.json",
                             "metamorphic-ties.json",
                             "guarantee.json",
                             "guarantee-1600.json",
                             "guarantee-mutation.json",
                             "guarantee-mutation-smoke.json",
                             "planning.json",
                             "planning-shut-in.json",
                             "planning-graph.json",
                             "plan-only.json",
                             "reservations-mutation.json",
                             "reservations-mutation-smoke.json",
                             "paths.json"}) {
        CAPTURE(name);
        CHECK_NOTHROW(load(name));
    }
    for (const char *name :
         {"original-reciprocal.json", "departure-check.json", "departure-check-improved.json",
          "metamorphic.json", "metamorphic-quarter.json", "metamorphic-ties.json", "convergence.json",
          "convergence-reciprocal.json", "convergence-200.json", "convergence-reciprocal-200.json",
          "guarantee.json", "guarantee-1600.json"}) {
        CAPTURE(name);
        const auto file = bench::load_experiment_file(experiments / name);
        CHECK(file.seconds == 600);
        CHECK(file.warmup_seconds == 60);
    }
    for (const char *name : {"metamorphic.json", "metamorphic-quarter.json", "metamorphic-ties.json"}) {
        CAPTURE(name);
        const auto file = bench::load_experiment_file(experiments / name);
        REQUIRE(file.gates.size() == 1);
        CHECK(file.gates[0].metric == "products_per_hour");
        CHECK(file.gates[0].margin == 0.01);
    }
    for (const char *name : {"convergence.json", "convergence-reciprocal.json", "convergence-smoke.json"}) {
        CAPTURE(name);
        const auto file = bench::load_experiment_file(experiments / name);
        REQUIRE(file.gates.size() == 3);
        CHECK(
            std::tuple(file.gates[0].metric, file.gates[0].rule, file.gates[0].floor, file.gates[0].margin) ==
            std::tuple("steering_contact_s", bench::Rule::not_worse, 0.05, 0.1));
        CHECK(std::tuple(file.gates[1].metric, file.gates[1].margin) ==
              std::tuple("products_per_hour", 0.01));
        CHECK(std::tuple(file.gates[2].metric, file.gates[2].margin) ==
              std::tuple("waiting_s_per_goal_h", 0.2));
        if (std::string_view(name) != "convergence-smoke.json") {
            CHECK(file.matrix.seeds.size() == 30);
            REQUIRE(file.baseline);
            CHECK(file.matrix.variants[*file.baseline] == "step-1600");
        }
    }
    for (const auto &[name, steps, seeds, relative] :
         {std::tuple("guarantee.json", std::vector<unsigned>{200, 400, 800}, std::size_t{30}, 0.01),
          std::tuple("guarantee-1600.json", std::vector<unsigned>{1600}, std::size_t{60}, 0.02)}) {
        CAPTURE(name);
        const auto [guarantee, guarantee_adapter] = load(name);
        REQUIRE(guarantee.gates.size() == 2);
        CHECK(std::tuple(guarantee.gates[0].metric, guarantee.gates[0].rule, guarantee.gates[0].limit) ==
              std::tuple("steering_contact_s", bench::Rule::at_most, 0.0));
        CHECK(std::tuple(guarantee.gates[1].metric, guarantee.gates[1].rule, guarantee.gates[1].floor,
                         guarantee.gates[1].margin) ==
              std::tuple("products_per_hour", bench::Rule::not_worse, 0.0, relative));
        CHECK(guarantee.matrix.seeds.size() == seeds);
        REQUIRE(guarantee.baseline);
        CHECK(guarantee.matrix.variants[*guarantee.baseline] == "reciprocal");
        const auto &variants = guarantee_adapter.variants();
        REQUIRE(variants.size() == steps.size() + 1);
        CHECK(i4sim::safety_stop_on(variants[0].settings));
        CHECK_FALSE(i4sim::guaranteed_avoidance(variants[0].settings));
        for (std::size_t v = 1; v < variants.size(); ++v) {
            CAPTURE(variants[v].name);
            CHECK(i4sim::guaranteed_avoidance(variants[v].settings));
            CHECK_FALSE(i4sim::safety_stop_on(variants[v].settings));
            CHECK(variants[v].settings.steps_per_second == steps[v - 1]);
        }
    }
    {
        const auto guarantee = bench::load_experiment_file(experiments / "guarantee.json");
        for (const char *name : {"guarantee-mutation.json", "guarantee-mutation-smoke.json"}) {
            CAPTURE(name);
            const auto [mutation, mutation_adapter] = load(name);
            const bool smoke = std::string_view(name) == "guarantee-mutation-smoke.json";
            REQUIRE(mutation.gates.size() == (smoke ? 1 : guarantee.gates.size()));
            for (std::size_t g = 0; g < mutation.gates.size(); ++g)
                CHECK(std::tuple(mutation.gates[g].metric, mutation.gates[g].rule, mutation.gates[g].limit,
                                 mutation.gates[g].floor, mutation.gates[g].margin) ==
                      std::tuple(guarantee.gates[g].metric, guarantee.gates[g].rule, guarantee.gates[g].limit,
                                 guarantee.gates[g].floor, guarantee.gates[g].margin));
            if (!smoke) {
                CHECK(mutation.matrix.scenarios == guarantee.matrix.scenarios);
                CHECK(mutation.matrix.seeds == guarantee.matrix.seeds);
                CHECK(std::tuple(mutation.seconds, mutation.warmup_seconds) ==
                      std::tuple(guarantee.seconds, guarantee.warmup_seconds));
            }
            REQUIRE(mutation.baseline);
            CHECK(mutation.matrix.variants[*mutation.baseline] == "reciprocal");
            std::size_t faults = 0;
            for (const auto &variant : mutation_adapter.variants()) {
                CAPTURE(variant.name);
                if (variant.name == "reciprocal")
                    continue;
                CHECK(i4sim::guaranteed_avoidance(variant.settings));
                CHECK_FALSE(i4sim::safety_stop_on(variant.settings));
                const auto fault = variant.settings.geometry.guarantee_mutation;
                faults += fault != kinetra::GuaranteeMutation::none ? 1 : 0;
                CHECK(
                    (variant.name.starts_with("guaranteed") == (fault == kinetra::GuaranteeMutation::none)));
                CHECK((variant.name.starts_with("drop-hard-constraint") ==
                       (fault == kinetra::GuaranteeMutation::drop_hard_constraint)));
            }
            CHECK(faults == (smoke ? 2 : 6));
        }
    }
    for (const char *name : {"reservations-mutation.json", "reservations-mutation-smoke.json"}) {
        CAPTURE(name);
        const auto [mutation, mutation_adapter] = load(name);
        REQUIRE(mutation.gates.size() == 1);
        CHECK(std::tuple(mutation.gates[0].metric, mutation.gates[0].rule, mutation.gates[0].limit) ==
              std::tuple("planned_conflicts", bench::Rule::at_most, 0.0));
        REQUIRE(mutation.baseline);
        CHECK(mutation.matrix.variants[*mutation.baseline] == "astar");
        const auto &variants = mutation_adapter.variants();
        REQUIRE(variants.size() == 3);
        for (const auto &variant : variants) {
            CAPTURE(variant.name);
            CHECK(i4sim::guaranteed_avoidance(variant.settings));
            CHECK(i4sim::plans_drive(variant.settings) == (variant.name != "astar"));
            CHECK((variant.settings.planning.reservation_mutation ==
                   i4sim::ReservationMutation::ignore_others) == (variant.name == "ignore-others"));
        }
    }
    {
        const auto [planning, planning_adapter] = load("planning.json");
        CHECK(planning.matrix.scenarios ==
              bench::load_experiment_file(experiments / "guarantee.json").matrix.scenarios);
        CHECK(planning.matrix.seeds.size() == 30);
        CHECK(planning.seconds - planning.warmup_seconds == 600);
        REQUIRE(planning.baseline);
        CHECK(planning.matrix.variants[*planning.baseline] == "astar");
        REQUIRE(planning.gates.size() == 2);
        CHECK(std::tuple(planning.gates[0].metric, planning.gates[0].rule, planning.gates[0].limit) ==
              std::tuple("longest_standstill_s", bench::Rule::at_most, 10.0));
        CHECK(std::tuple(planning.gates[1].metric, planning.gates[1].rule, planning.gates[1].limit) ==
              std::tuple("longest_wait_cycle_s", bench::Rule::at_most, 1.0));
        for (const auto &variant : planning_adapter.variants()) {
            CAPTURE(variant.name);
            CHECK(i4sim::guaranteed_avoidance(variant.settings));
            CHECK(variant.settings.heatmap == (variant.name == "heat"));
            CHECK(variant.settings.make_way == (variant.name == "policies"));
        }
        const auto [graph, graph_adapter] = load("planning-graph.json");
        CHECK(graph.matrix.scenarios == planning.matrix.scenarios);
        CHECK(graph.matrix.seeds == planning.matrix.seeds);
        CHECK(graph.seconds == planning.seconds);
        CHECK(graph.warmup_seconds == planning.warmup_seconds);
        REQUIRE(graph.baseline);
        CHECK(graph.matrix.variants[*graph.baseline] == "policies");
        REQUIRE(graph.gates.size() == planning.gates.size() + 1);
        for (std::size_t g = 0; g < planning.gates.size(); ++g)
            CHECK(std::tuple(graph.gates[g].metric, graph.gates[g].rule, graph.gates[g].limit) ==
                  std::tuple(planning.gates[g].metric, planning.gates[g].rule, planning.gates[g].limit));
        CHECK(std::tuple(graph.gates.back().metric, graph.gates.back().rule, graph.gates.back().floor,
                         graph.gates.back().margin) ==
              std::tuple("stuck_movers", bench::Rule::not_worse, 0.5, 0.0));
        for (const auto &variant : graph_adapter.variants()) {
            CAPTURE(variant.name);
            CHECK(i4sim::guaranteed_avoidance(variant.settings));
            CHECK(variant.settings.make_way);
            const bool both = variant.name == "both";
            CHECK(variant.settings.planning.wait_for_graph == (both || variant.name == "graph"));
            CHECK(variant.settings.planning.detour_clearance == (both || variant.name == "detour"));
        }
        const auto [assignment, assignment_adapter] = load("planning-assignment.json");
        CHECK(assignment.matrix.scenarios == planning.matrix.scenarios);
        CHECK(assignment.matrix.seeds == planning.matrix.seeds);
        CHECK(assignment.seconds == planning.seconds);
        CHECK(assignment.warmup_seconds == planning.warmup_seconds);
        REQUIRE(assignment.baseline);
        CHECK(assignment.matrix.variants[*assignment.baseline] == "policies");
        for (const auto &variant : assignment_adapter.variants()) {
            CAPTURE(variant.name);
            CHECK(i4sim::guaranteed_avoidance(variant.settings));
            CHECK(variant.settings.make_way);
            CHECK(variant.settings.planning.wait_for_graph);
            CHECK(variant.settings.planning.detour_clearance);
            CHECK(variant.settings.planning.assignment == (variant.name == "assigned"
                                                               ? i4sim::WorkAssignment::together
                                                               : i4sim::WorkAssignment::nearest));
        }
        const auto [parking, parking_adapter] = load("demand-parking.json");
        CHECK(parking.matrix.scenarios == planning.matrix.scenarios);
        CHECK(parking.matrix.seeds == planning.matrix.seeds);
        CHECK(parking.seconds == planning.seconds);
        CHECK(parking.warmup_seconds == planning.warmup_seconds);
        REQUIRE(parking.baseline);
        CHECK(parking.matrix.variants[*parking.baseline] == "reservations");
        for (const auto &variant : parking_adapter.variants()) {
            CAPTURE(variant.name);
            CHECK(i4sim::guaranteed_avoidance(variant.settings));
            CHECK(i4sim::plans_drive(variant.settings));
            CHECK(variant.settings.planning.demand_parking == (variant.name == "demand"));
        }
        const auto [verdict, verdict_adapter] = load("default.json");
        CHECK(verdict.matrix.scenarios == planning.matrix.scenarios);
        CHECK(verdict.matrix.seeds == planning.matrix.seeds);
        CHECK(verdict.seconds == planning.seconds);
        CHECK(verdict.warmup_seconds == planning.warmup_seconds);
        REQUIRE(verdict.baseline);
        CHECK(verdict.matrix.variants ==
              std::vector<std::string>{"improved", "new-default", "astar", "heat"});
        CHECK(verdict.variant_settings[*verdict.baseline] == "{}");
        const auto &chosen = verdict_adapter.variants()[1].settings;
        CHECK(i4sim::guaranteed_avoidance(chosen));
        CHECK_FALSE(chosen.heatmap);
        CHECK(chosen.numerics.route_ties_by_travel);
        CHECK(chosen.planning.wait_for_graph);
        CHECK(chosen.planning.detour_clearance);
        CHECK(chosen.planning.assignment == i4sim::WorkAssignment::together);
        CHECK(chosen.planning.reservations);
        CHECK(chosen.planning.demand_parking);
        for (const auto &[name, added] : {std::tuple("default-shifted.json", R"({"shiftStarts":0.02})"),
                                          std::tuple("default-turned.json", R"({"rotate":180})")}) {
            CAPTURE(name);
            const auto other = std::get<0>(load(name));
            CHECK(other.matrix.seeds == verdict.matrix.seeds);
            CHECK(other.seconds == verdict.seconds);
            CHECK(other.warmup_seconds == verdict.warmup_seconds);
            REQUIRE(other.baseline);
            CHECK(other.matrix.variants == std::vector<std::string>{"improved", "new-default"});
            for (std::size_t v = 0; v < other.matrix.variants.size(); ++v) {
                const auto parts = i4sim::test::split_variant(other.variant_settings[v]);
                const auto plain = i4sim::test::split_variant(verdict.variant_settings[v]);
                CHECK(parts.transform == added);
                CHECK(std::tie(parts.motion, parts.numerics, parts.geometry, parts.planning) ==
                      std::tie(plain.motion, plain.numerics, plain.geometry, plain.planning));
            }
        }
        for (const char *name : {"default-steps.json", "default-mutation.json"}) {
            CAPTURE(name);
            const auto [steps, steps_adapter] = load(name);
            CHECK(steps.matrix.scenarios == verdict.matrix.scenarios);
            CHECK(steps.matrix.seeds == verdict.matrix.seeds);
            CHECK(steps.seconds == verdict.seconds);
            CHECK(std::tuple(steps.gates[0].metric, steps.gates[0].rule, steps.gates[0].limit) ==
                  std::tuple("contacts", bench::Rule::at_most, 0.0));
            CHECK(steps.variant_settings[0] == verdict.variant_settings[1]);
            const bool faulty = std::string_view(name) == "default-mutation.json";
            for (const auto &variant : steps_adapter.variants()) {
                CAPTURE(variant.name);
                CHECK((variant.settings.geometry.guarantee_mutation == kinetra::GuaranteeMutation::none) ==
                      (!faulty || variant.name == "steps-200"));
                CHECK(variant.name.ends_with("-" + std::to_string(variant.settings.steps_per_second)));
                CHECK(i4sim::guaranteed_avoidance(variant.settings));
                CHECK(variant.settings.planning.demand_parking);
                CHECK(variant.settings.numerics.route_ties_by_travel);
            }
        }
        const auto [shut_in, shut_in_adapter] = load("planning-shut-in.json");
        CHECK(shut_in.matrix.seeds == std::vector<std::uint32_t>{93, 107});
        for (const auto &variant : shut_in_adapter.variants())
            CHECK(variant.settings.steps_per_second == 1600);
    }
    const auto [standard, standard_adapter] = load("standard.json");
    CHECK(standard.warmup_seconds == 0);
    {
        std::ifstream in(experiments / "standard.recording.csv");
        std::string line;
        const auto next = [&] {
            if (!std::getline(in, line))
                return false;
            if (line.ends_with('\r'))
                line.pop_back();
            return true;
        };
        REQUIRE(next());
        CHECK(bench::unrecorded_columns(i4sim::test::BenchAdapter::columns, line) ==
              std::vector<std::string>{"border_stop_ticks",
                                       "infeasible_stop_ticks",
                                       "border_contact_ticks",
                                       "infeasible_solves",
                                       "unguarded_solves",
                                       "turning_per_meter",
                                       "peak_curvature",
                                       "path_length_ratio",
                                       "measured_legs",
                                       "smoothing_fallbacks",
                                       "longest_standstill_s",
                                       "wait_cycles",
                                       "late_wait_cycles",
                                       "longest_wait_cycle_s",
                                       "seals",
                                       "late_seals",
                                       "longest_seal_s",
                                       "cycle_wait_mover_s",
                                       "seal_wait_mover_s",
                                       "turn_wait_mover_s",
                                       "processing_wait_mover_s",
                                       "congestion_wait_mover_s",
                                       "unnamed_wait_mover_s",
                                       "replan_timers",
                                       "route_recovery_timers",
                                       "corridor_recovery_timers",
                                       "right_of_way_timers",
                                       "make_way_timers",
                                       "stranded_timers",
                                       "passing_timers",
                                       "departure_timers",
                                       "measured_products",
                                       "empty_travel_m",
                                       "plan_goals",
                                       "plan_goals_without",
                                       "plans",
                                       "plans_start_taken",
                                       "plans_goal_taken",
                                       "plans_no_route",
                                       "planned_conflicts",
                                       "plan_arrivals",
                                       "plan_promised_s",
                                       "plan_driven_s",
                                       "plan_error_s",
                                       "plans_new_goal",
                                       "plans_left",
                                       "plans_retried",
                                       "plans_extended",
                                       "plans_displaced",
                                       "plans_rerouted",
                                       "plans_extend_failed",
                                       "plans_start_tight",
                                       "plans_goal_tight",
                                       "plan_ends_taken"});
        CHECK_NOTHROW(bench::compare_recordings(
            i4sim::test::BenchAdapter::columns, line + '\n',
            bench::recording_header(i4sim::test::BenchAdapter::columns) + '\n', true));
        const auto runs = kinetra::experiment_runs(standard.matrix);
        CHECK(runs.size() == 400);
        for (const auto &run : runs) {
            REQUIRE(next());
            CHECK(line.starts_with(standard.matrix.variants[run.variant] + ',' +
                                   standard.matrix.scenarios[run.scenario] + ',' + std::to_string(run.seed) +
                                   ','));
        }
        CHECK_FALSE(next());
    }
    const auto paths = std::get<0>(load("paths.json"));
    CHECK(paths.matrix.scenarios == standard.matrix.scenarios);
    CHECK(paths.matrix.seeds.size() == 30);
    CHECK(paths.gates.size() == 7);
    const auto [convergence_file, convergence] = load("convergence.json");
    CHECK(convergence_file.matrix.scenarios == standard.matrix.scenarios);
    std::vector<unsigned> steps;
    for (const auto &variant : convergence.variants()) {
        CAPTURE(variant.name);
        const auto &m = variant.settings;
        const i4sim::MotionSettings d;
        CHECK(m.profile == d.profile);
        CHECK(std::tuple(m.speed, m.acceleration_limit, m.horizon) ==
              std::tuple(d.speed, d.acceleration_limit, d.horizon));
        CHECK(std::tuple(m.path_planning, m.heatmap, m.route_recovery, m.parking_traffic, m.junction_traffic,
                         m.corridor_traffic, m.predictive_passing, m.make_way, m.departure_check,
                         m.right_of_way, m.safety_stop) ==
              std::tuple(d.path_planning, d.heatmap, d.route_recovery, d.parking_traffic, d.junction_traffic,
                         d.corridor_traffic, d.predictive_passing, d.make_way, d.departure_check,
                         d.right_of_way, d.safety_stop));
        steps.push_back(m.steps_per_second);
    }
    CHECK(steps == std::vector<unsigned>{400, 800, 1600});
    for (const char *name : {"convergence-200.json", "convergence-reciprocal-200.json"}) {
        CAPTURE(name);
        const auto [report_file, report] = load(name);
        CHECK(report_file.gates.empty());
        CHECK(report_file.matrix.scenarios == standard.matrix.scenarios);
        CHECK(report_file.matrix.seeds.size() == 30);
        REQUIRE(report.variants().size() == 2);
        CHECK(report.variants()[0].settings.steps_per_second == 200);
        CHECK(report.variants()[1].settings.steps_per_second == 1600);
        REQUIRE(report_file.baseline);
        CHECK(report_file.matrix.variants[*report_file.baseline] == "step-1600");
    }
    const auto [reciprocal_file, reciprocal] = load("convergence-reciprocal.json");
    CHECK(reciprocal_file.matrix.scenarios == standard.matrix.scenarios);
    REQUIRE(reciprocal.variants().size() == steps.size());
    for (std::size_t v = 0; v < steps.size(); ++v) {
        auto settings = reciprocal.variants()[v].settings;
        CHECK(settings.profile == i4sim::SteeringProfile::reciprocal);
        CHECK(settings.steps_per_second == steps[v]);
        settings.profile = convergence.variants()[v].settings.profile;
        CHECK(settings.safety_stop == convergence.variants()[v].settings.safety_stop);
        CHECK(settings.speed == convergence.variants()[v].settings.speed);
    }
    const std::vector<unsigned> report_steps{200, 400, 800, 1600};
    const auto [profiles_file, profiles] = load("convergence-profiles.json");
    CHECK(profiles_file.matrix.scenarios == standard.matrix.scenarios);
    const auto &variants = profiles.variants();
    REQUIRE(variants.size() == 6 * report_steps.size());
    for (std::size_t v = 0; v < variants.size(); ++v) {
        CAPTURE(variants[v].name);
        auto variant = variants[v].settings;
        CHECK(variant.steps_per_second == report_steps[v % report_steps.size()]);
        const auto &first = variants[v - v % report_steps.size()].settings;
        variant.steps_per_second = first.steps_per_second;
        CHECK(std::tuple(variant.profile, variant.speed, variant.acceleration_limit, variant.horizon) ==
              std::tuple(first.profile, first.speed, first.acceleration_limit, first.horizon));
        CHECK(std::tuple(variant.path_planning, variant.heatmap, variant.route_recovery,
                         variant.parking_traffic, variant.junction_traffic, variant.corridor_traffic,
                         variant.predictive_passing, variant.make_way, variant.departure_check,
                         variant.right_of_way, variant.safety_stop) ==
              std::tuple(first.path_planning, first.heatmap, first.route_recovery, first.parking_traffic,
                         first.junction_traffic, first.corridor_traffic, first.predictive_passing,
                         first.make_way, first.departure_check, first.right_of_way, first.safety_stop));
    }
    const i4sim::MotionSettings defaults;
    for (std::size_t v = 0; v < variants.size(); v += steps.size()) {
        const auto &first = variants[v].settings;
        CHECK((first.profile != defaults.profile || first.predictive_passing || !first.safety_stop));
    }
}

TEST_CASE("a comparison finds every changed column and missing run, and ignores the times") {
    const auto earlier = runs_csv({{1, 3, 0}, {2, 5, 0}});
    CHECK(bench::compare_runs(columns, earlier, earlier, true).empty());
    auto timed = earlier;
    timed.replace(timed.find(",12,3400,"), 9, ",99,1,");
    CHECK(bench::compare_runs(columns, earlier, timed, true).empty());
    CHECK(bench::compare_runs(columns, earlier, runs_csv({{1, 3, 0}, {2, 5, 0}}, "\"y, z\""), true).empty());

    const auto differences = bench::compare_runs(columns, earlier, runs_csv({{1, 3, 0}, {2, 6, 2}}), true);
    REQUIRE(differences.size() == 2);
    CHECK(differences[0] == "a/floor/2: completed 5 -> 6");
    CHECK(differences[1] == "a/floor/2: stops 0 -> 2");

    const auto part = runs_csv({{1, 3, 0}});
    CHECK(bench::compare_runs(columns, earlier, part, false).empty());
    const auto missing = bench::compare_runs(columns, earlier, part, true);
    REQUIRE(missing.size() == 1);
    CHECK(missing[0] == "a/floor/2: not run now");
    const auto extra = bench::compare_runs(columns, part, earlier, true);
    REQUIRE(extra.size() == 1);
    CHECK(extra[0] == "a/floor/2: not in the earlier output");

    CHECK_THROWS_AS(bench::compare_runs(columns, "mode,blueprint\n", earlier, true), std::runtime_error);
    CHECK_THROWS_AS(bench::compare_runs(columns, earlier + "a,b\n", earlier, true), std::runtime_error);
    std::string windows;
    for (const char c : earlier)
        windows += c == '\n' ? std::string("\r\n") : std::string(1, c);
    CHECK(bench::compare_runs(columns, windows, earlier, true).empty());
}

TEST_CASE("a recording holds each run's columns and the fingerprint of its event log") {
    const auto root = std::filesystem::temp_directory_path() / "kinetra_bench_recording";
    std::filesystem::remove_all(root);
    const std::vector<std::filesystem::path> files{"a/floor-1.csv", "a/floor-2.csv"};
    write(root / "first" / files[0], "tick,event\n1,start\n2,stop\n");
    write(root / "first" / files[1], "tick,event\n");
    std::vector<std::filesystem::path> logs{root / "first" / files[0], root / "first" / files[1]};
    const auto table = runs_csv({{1, 3, 0}, {2, 5, 0}});
    const auto recording = bench::recording(columns, table, logs);
    CHECK(recording == "mode,blueprint,seed,completed,stops,events,event_log\n"
                       "a,floor,1,3,0,2," +
                           fingerprint("tick,event\n1,start\n2,stop\n") + "\na,floor,2,5,0,0," +
                           fingerprint("tick,event\n") + "\n");
    CHECK(bench::compare_recordings(columns, recording, recording, true).empty());
    write(root / "second" / files[0], "tick,event\r\n1,start\r\n2,stop\r\n");
    write(root / "second" / files[1], "tick,event\n");
    std::vector<std::filesystem::path> second{root / "second" / files[0], root / "second" / files[1]};
    CHECK(bench::recording(columns, table, second) == recording);
    write(root / "second" / files[0], "tick,event\n1,start\n2,stop\n3,again\n");
    const auto changes =
        bench::compare_recordings(columns, recording, bench::recording(columns, table, second), true);
    REQUIRE(changes.size() == 2);
    CHECK(changes[0].starts_with("a/floor/1: events 2 -> 3"));
    CHECK(changes[1].starts_with("a/floor/1: event_log "));
    const auto part = bench::recording(columns, runs_csv({{2, 5, 0}}), std::vector{logs[1]});
    CHECK(bench::compare_recordings(columns, recording, part, false).empty());
    const auto missing = bench::compare_recordings(columns, recording, part, true);
    REQUIRE(missing.size() == 1);
    CHECK(missing[0] == "a/floor/1: not run now");
    const auto extra = bench::compare_recordings(columns, part, recording, true);
    REQUIRE(extra.size() == 1);
    CHECK(extra[0] == "a/floor/1: not in the recording");
    CHECK_THROWS_AS(bench::compare_recordings(columns, table, recording, true), std::runtime_error);
    CHECK_THROWS_AS(bench::recording(columns, recording, logs), std::runtime_error);
    CHECK_THROWS_AS(bench::recording(columns, table, std::vector{logs[0]}), std::runtime_error);
    CHECK_THROWS_AS(
        bench::recording(columns, table, std::vector<std::filesystem::path>{root / "none", logs[1]}),
        std::runtime_error);
    std::filesystem::remove_all(root);
}

TEST_CASE("an earlier table without the lab's newer columns compares in the columns it has") {
    constexpr std::string_view newer = "mode,blueprint,seed,completed,cuts,stops";
    const auto earlier = runs_csv({{1, 3, 0}, {2, 5, 0}});
    const std::string current = bench::runs_header(newer) + "\na,floor,1,3,7,0,12,3400,x\n"
                                                            "a,floor,2,6,8,0,12,3400,x\n";
    const auto differences = bench::compare_runs(newer, earlier, current, true);
    REQUIRE(differences.size() == 1);
    CHECK(differences[0] == "a/floor/2: completed 5 -> 6");
    CHECK(bench::unrecorded_columns(newer, earlier) == std::vector<std::string>{"cuts"});
    CHECK(bench::unrecorded_columns(newer, current).empty());
    const auto root = std::filesystem::temp_directory_path() / "kinetra_bench_partial";
    std::filesystem::remove_all(root);
    write(root / "log.csv", "tick,event\n");
    const std::vector<std::filesystem::path> logs{root / "log.csv", root / "log.csv"};
    const auto recorded = bench::recording(columns, earlier, logs);
    const auto now = bench::recording(newer, current, logs);
    const auto changes = bench::compare_recordings(newer, recorded, now, true);
    REQUIRE(changes.size() == 1);
    CHECK(changes[0] == "a/floor/2: completed 5 -> 6");
    CHECK(bench::unrecorded_columns(newer, recorded) == std::vector<std::string>{"cuts"});
    CHECK_THROWS_AS(bench::compare_runs(newer, current, earlier, true), std::runtime_error);
    CHECK_THROWS_AS(bench::compare_recordings(newer, now, recorded, true), std::runtime_error);
    for (const char *header :
         {"blueprint,seed,completed", "mode,blueprint,seed,other", "mode,blueprint,seed,stops,completed",
          "mode,blueprint,seed,completed,completed"}) {
        CAPTURE(header);
        CHECK_THROWS_AS(bench::compare_runs(newer, std::string(header) + "\n", current, true),
                        std::runtime_error);
    }
    std::filesystem::remove_all(root);
}

TEST_CASE("the event logs of two outputs compare byte for byte") {
    const auto root = std::filesystem::temp_directory_path() / "kinetra_bench_event_logs";
    std::filesystem::remove_all(root);
    const std::vector<std::filesystem::path> files{"a/floor-1.csv", "a/floor-2.csv"};
    for (const auto &file : files) {
        write(root / "first" / file, "tick,event\n1,start\n");
        write(root / "second" / file, "tick,event\n1,start\n");
    }
    CHECK(bench::compare_event_logs(files, root / "first", root / "second").empty());
    write(root / "second" / files[0], "tick,event\n1,start\nchanged\n");
    std::filesystem::remove(root / "first" / files[1]);
    const auto differences = bench::compare_event_logs(files, root / "first", root / "second");
    REQUIRE(differences.size() == 2);
    CHECK(differences[0] == "a/floor-1.csv: the event logs differ");
    CHECK(differences[1] == "a/floor-2.csv: no event log in the earlier output");
    std::filesystem::remove(root / "second" / files[0]);
    write(root / "first" / files[1], "tick,event\n1,start\n");
    const auto missing = bench::compare_event_logs(files, root / "first", root / "second");
    REQUIRE(missing.size() == 1);
    CHECK(missing[0] == "a/floor-1.csv: no event log in this output");
    std::filesystem::remove_all(root);
}
