#include "bench/experiment_file.h"
#include "bench/lab_metrics.h"
#include "bench/tuning.h"
#include "i4sim/testing/bench_adapter.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
std::string tuning_text(const std::string &extra = "") {
    return R"({"experiment": "smoke.json", "parameters": [{"name": "pursue", "path": "/forces/pursue", )"
           R"("min": 0.5, "max": 1.5}], "metric": "pursuit_s", "seed": 7, "generations": 2)" +
           extra + "}";
}

std::string fault(const std::string &text) {
    try {
        bench::parse_tuning_file(text);
    } catch (const std::runtime_error &e) {
        return e.what();
    }
    return "";
}

std::string parameter_fault(const std::string &parameter) {
    return fault(R"({"experiment": "x.json", "parameters": [)" + parameter +
                 R"(], "metric": "m", "seed": 1, "generations": 1})");
}

bench::ExperimentFile experiment(const std::string &extra = "") {
    return bench::parse_experiment_file(
        R"({"lab": "dotio", "seconds": 10, "budgetSeconds": 30, "scenarios": ["easy", "hard"], )"
        R"("seeds": [1, 2], "variants": {"steering": {"wander": "steering"}, "path": {"wander": "path"}})" +
        extra + "}");
}

bench::RunValues run(const std::string &variant, const std::string &scenario, std::uint32_t seed,
                     double value) {
    return {.variant = variant, .scenario = scenario, .seed = seed, .values = {value}, .replay = ""};
}

std::string training_fault(const std::string &tuning, const bench::ExperimentFile &file) {
    try {
        bench::training_experiment(bench::parse_tuning_file(tuning), file);
    } catch (const std::runtime_error &e) {
        return e.what();
    }
    return "";
}
}

TEST_CASE("a tuning file is read as written, with the held-out seeds 101 to 130 by default") {
    const auto plain = bench::parse_tuning_file(tuning_text());
    CHECK(plain.experiment == "smoke.json");
    CHECK_FALSE(plain.baseline);
    CHECK_FALSE(plain.scenarios);
    CHECK_FALSE(plain.seeds);
    REQUIRE(plain.validation_seeds.size() == 30);
    CHECK(plain.validation_seeds.front() == 101);
    CHECK(plain.validation_seeds.back() == 130);
    REQUIRE(plain.parameters.size() == 1);
    CHECK(plain.parameters[0].name == "pursue");
    CHECK(plain.parameters[0].path == "/forces/pursue");
    CHECK(plain.parameters[0].low == 0.5);
    CHECK(plain.parameters[0].high == 1.5);
    CHECK_FALSE(plain.parameters[0].logarithmic);
    CHECK_FALSE(plain.parameters[0].integer);
    CHECK_FALSE(plain.parameters[0].start);
    CHECK(plain.metric == "pursuit_s");
    CHECK(plain.constraints.empty());
    CHECK(plain.seed == 7);
    CHECK(plain.generations == 2);
    CHECK(plain.evaluations == 0);
    CHECK(plain.population == 0);
    CHECK(plain.initial_step == 0.3);

    const auto full = bench::parse_tuning_file(
        R"({"description": "d", "experiment": "e.json", "baseline": "steering", "scenarios": ["hard"], )"
        R"("seeds": {"from": 1, "count": 3}, "validationSeeds": [40, 41], "parameters": [)"
        R"({"name": "budget", "path": "/search/budget", "min": 100, "max": 10000, "scale": "log", )"
        R"("integer": true, "start": 2000}, {"name": "w_t", "path": "/weights/0", "min": 0, "max": 8}], )"
        R"("metric": "pursuit_s", "constraints": [{"metric": "stuck", "rule": "not_worse", "floor": 1, )"
        R"("relative": 0.1}, {"metric": "overlap_ticks", "rule": "at_most", "limit": 0}], "seed": 3, )"
        R"("evaluations": 40, "population": 8, "initialStep": 0.2})");
    CHECK(full.description == "d");
    CHECK(full.baseline == "steering");
    CHECK(full.scenarios == std::vector<std::string>{"hard"});
    CHECK(full.seeds == std::vector<std::uint32_t>{1, 2, 3});
    CHECK(full.validation_seeds == std::vector<std::uint32_t>{40, 41});
    REQUIRE(full.parameters.size() == 2);
    CHECK(full.parameters[0].logarithmic);
    CHECK(full.parameters[0].integer);
    CHECK(full.parameters[0].start == 2000);
    REQUIRE(full.constraints.size() == 2);
    CHECK(full.constraints[0].rule == bench::Rule::not_worse);
    CHECK(full.constraints[1].rule == bench::Rule::at_most);
    CHECK(full.generations == 0);
    CHECK(full.evaluations == 40);
    CHECK(full.population == 8);
    CHECK(full.initial_step == 0.2);
}

TEST_CASE("an invalid tuning file names its fault") {
    CHECK(fault("[").starts_with("Not a JSON tuning file"));
    CHECK(fault("[]") == "A tuning file must be a JSON object");
    CHECK(fault(tuning_text(R"(, "budget": 3)")) == "Unknown property in the tuning file: budget");
    CHECK(fault(R"({"parameters": []})") == "A tuning file needs experiment");
    CHECK(fault(tuning_text(R"(, "baseline": 3)")) == "baseline must name a variant");
    CHECK(fault(tuning_text(R"(, "scenarios": ["hard", "hard"])")) == "Duplicate scenario: hard");
    CHECK(fault(tuning_text(R"(, "scenarios": [])")) == "scenarios must be a list of at least one scenario");
    CHECK(fault(tuning_text(R"(, "seeds": [1, 101])")) ==
          "The validation seed 101 is a training seed; held-out seeds must be fresh");
    CHECK(fault(tuning_text(R"(, "validationSeeds": [3, 3])")) == "Duplicate seed: 3");
    CHECK(fault(R"({"experiment": "x", "parameters": [], "metric": "m", "seed": 1, "generations": 1})") ==
          "parameters must be a list of at least one parameter");
    CHECK(fault(R"({"experiment": "x", "parameters": [{"name": "a", "path": "/a", "min": 0, "max": 1}], )"
                R"("metric": "", "seed": 1, "generations": 1})") == "metric must name a metric of the lab");
    CHECK(fault(R"({"experiment": "x", "parameters": [{"name": "a", "path": "/a", "min": 0, "max": 1}], )"
                R"("metric": "m", "generations": 1})") == "A tuning file needs seed");
    CHECK(fault(R"({"experiment": "x", "parameters": [{"name": "a", "path": "/a", "min": 0, "max": 1}], )"
                R"("metric": "m", "seed": 1})") ==
          "A tuning needs a budget: generations or evaluations above zero");
    CHECK(fault(tuning_text(R"(, "population": 1)")) == "population must be at least 2");
    CHECK(fault(tuning_text(R"(, "population": 8, "evaluations": 4)")) ==
          "evaluations must be at least the population");
    CHECK(fault(tuning_text(R"(, "initialStep": 0)")) == "initialStep must lie above 0 and at most 1");
    CHECK(fault(tuning_text(R"(, "initialStep": 2)")) == "initialStep must lie above 0 and at most 1");
    CHECK(fault(tuning_text(R"(, "constraints": {})")) == "constraints must be a list of gates");
    CHECK(fault(tuning_text(R"(, "constraints": [{"metric": "stuck", "rule": "maybe"}])"))
              .starts_with("The gate stuck: a gate's rule must be"));
    CHECK(fault(tuning_text(R"(, "constraints": [{"metric": "stuck", "margin": 0, "scenarios": []}])")) ==
          "The gate stuck: scenarios, when not \"each\", must be a list of at least one scenario");
    CHECK(parameter_fault("3") == "Every parameter must be an object {\"name\", \"path\", \"min\", \"max\"}");
    CHECK(parameter_fault(R"({"name": "a b", "path": "/a", "min": 0, "max": 1})") ==
          "A parameter's name uses letters, digits, - and _");
    CHECK(parameter_fault(R"({"name": "a", "path": "/a", "min": 0, "max": 1, "step": 1})") ==
          "Unknown property in a parameter: step");
    CHECK(parameter_fault(R"({"name": "a", "path": "forces", "min": 0, "max": 1})") ==
          R"(The parameter a: path must be a JSON pointer such as "/forces/pursue")");
    CHECK(parameter_fault(R"({"name": "a", "path": "/a~2", "min": 0, "max": 1})") ==
          R"(The parameter a: path must be a JSON pointer such as "/forces/pursue")");
    CHECK(parameter_fault(R"({"name": "a", "path": "/a", "max": 1})") == "The parameter a needs min and max");
    CHECK(parameter_fault(R"({"name": "a", "path": "/a", "min": 1, "max": 1})") ==
          "The parameter a: min must be below max");
    CHECK(parameter_fault(R"({"name": "a", "path": "/a", "min": "0", "max": 1})") ==
          "The parameter a: min must be a finite number");
    CHECK(parameter_fault(R"({"name": "a", "path": "/a", "min": 0, "max": 1, "scale": "log"})") ==
          "The parameter a: a logarithmic scale needs a positive min");
    CHECK(parameter_fault(R"({"name": "a", "path": "/a", "min": 1, "max": 2, "scale": "square"})") ==
          R"(The parameter a: scale must be "linear" or "log")");
    CHECK(parameter_fault(R"({"name": "a", "path": "/a", "min": 0.2, "max": 0.8, "integer": true})") ==
          "The parameter a: an integer parameter needs a whole number from min to max");
    CHECK(parameter_fault(R"({"name": "a", "path": "/a", "min": 0, "max": 1, "integer": 1})") ==
          "The parameter a: integer must be true or false");
    CHECK(parameter_fault(R"({"name": "a", "path": "/a", "min": 0, "max": 1, "start": 2})") ==
          "The parameter a: start must lie from min to max");
    CHECK(fault(R"({"experiment": "x", "parameters": [{"name": "a", "path": "/a", "min": 0, "max": 1}, )"
                R"({"name": "a", "path": "/b", "min": 0, "max": 1}], "metric": "m", "seed": 1, )"
                R"("generations": 1})") == "Duplicate parameter: a");
    CHECK(fault(R"({"experiment": "x", "parameters": [{"name": "a", "path": "/a", "min": 0, "max": 1}, )"
                R"({"name": "b", "path": "/a", "min": 0, "max": 1}], "metric": "m", "seed": 1, )"
                R"("generations": 1})") == "Two parameters set /a");
    CHECK(fault(tuning_text()) == "");
}

TEST_CASE("a parameter maps the unit cube to its range, linear, logarithmic or whole") {
    bench::Parameter linear;
    linear.low = 0.5;
    linear.high = 1.5;
    CHECK(linear.value(0) == 0.5);
    CHECK(linear.value(1) == 1.5);
    CHECK(linear.value(0.5) == 1);
    CHECK(linear.value(-0.2) == 0.5);
    CHECK(linear.value(1.2) == 1.5);
    CHECK(linear.unit(1) == 0.5);
    CHECK(linear.unit(0.85) == doctest::Approx(0.35));
    CHECK(linear.unit(9) == 1);

    bench::Parameter logarithmic = linear;
    logarithmic.low = 100;
    logarithmic.high = 10000;
    logarithmic.logarithmic = true;
    CHECK(logarithmic.value(0) == doctest::Approx(100));
    CHECK(logarithmic.value(0.5) == doctest::Approx(1000));
    CHECK(logarithmic.value(1) == doctest::Approx(10000));
    CHECK(logarithmic.value(1) <= 10000);
    CHECK(logarithmic.unit(1000) == doctest::Approx(0.5));
    for (const double at : {0.0, 0.1, 0.37, 0.8, 1.0})
        CHECK(logarithmic.unit(logarithmic.value(at)) == doctest::Approx(at));

    bench::Parameter whole = linear;
    whole.low = 0.5;
    whole.high = 4.5;
    whole.integer = true;
    CHECK(whole.value(0) == 1);
    CHECK(whole.value(1) == 4);
    CHECK(whole.value(0.5) == 3);
    CHECK(whole.value(0.4) == 2);
}

TEST_CASE("the training experiment holds the baseline alone on the tuning's scenarios and seeds") {
    const auto file = experiment(R"(, "baseline": "path", "gates": [{"metric": "stuck", "margin": 0.1}])");
    const auto plain = bench::training_experiment(bench::parse_tuning_file(tuning_text()), file);
    CHECK(plain.matrix.variants == std::vector<std::string>{"path"});
    CHECK(plain.variant_settings == std::vector<std::string>{R"({"wander":"path"})"});
    CHECK(plain.baseline == 0u);
    CHECK(plain.matrix.scenarios == file.matrix.scenarios);
    CHECK(plain.matrix.seeds == file.matrix.seeds);
    CHECK(plain.gates.size() == 1);

    const auto chosen =
        bench::training_experiment(bench::parse_tuning_file(tuning_text(
                                       R"(, "baseline": "steering", "scenarios": ["hard"], "seeds": [5])")),
                                   file);
    CHECK(chosen.matrix.variants == std::vector<std::string>{"steering"});
    CHECK(chosen.matrix.scenarios == std::vector<std::string>{"hard"});
    CHECK(chosen.matrix.seeds == std::vector<std::uint32_t>{5});

    CHECK(training_fault(tuning_text(), experiment()) ==
          "Neither the tuning file nor the experiment names a baseline");
    CHECK(training_fault(tuning_text(R"(, "baseline": "legacy")"), file) ==
          "The baseline legacy is no variant of the experiment");
    CHECK(training_fault(tuning_text(R"(, "scenarios": ["nightmare"])"), file) ==
          "The scenario nightmare is no scenario of the experiment");
    CHECK(training_fault(tuning_text(R"(, "validationSeeds": [2, 3])"), file) ==
          "The validation seed 2 is a training seed; held-out seeds must be fresh");
    const auto tuned = bench::parse_experiment_file(
        R"({"lab": "dotio", "seconds": 1, "scenarios": ["easy"], "seeds": [1], "variants": {"tuned": {}}, )"
        R"("baseline": "tuned"})");
    CHECK(training_fault(tuning_text(), tuned) ==
          "The baseline may not be called tuned, the validation's name for the result");
}

TEST_CASE("a candidate's variant is the baseline's with each parameter at its place") {
    const auto file = experiment(R"(, "baseline": "path")");
    const auto tuning = bench::parse_tuning_file(
        R"({"experiment": "x", "parameters": [{"name": "pursue", "path": "/forces/pursue", "min": 0, )"
        R"("max": 3}, {"name": "budget", "path": "/search/budget", "min": 1, "max": 100, "integer": true}], )"
        R"("metric": "m", "seed": 1, "generations": 1})");
    const auto training = bench::training_experiment(tuning, file);
    const std::vector<double> values{1.25, 40};
    const auto variant = bench::variant_with(training, tuning.parameters, values);
    CHECK(variant == R"({"wander":"path","forces":{"pursue":1.25},"search":{"budget":40}})");
    CHECK(bench::value_at(variant, "/forces/pursue") == 1.25);
    CHECK(bench::value_at(variant, "/search/budget") == 40);
    CHECK_FALSE(bench::value_at(variant, "/forces/attack"));
    CHECK_FALSE(bench::value_at(variant, "/wander"));
    CHECK(bench::readable_variant(R"({"forces":{"pursue":1.25}})") ==
          "{\n  \"forces\": {\n    \"pursue\": 1.25\n  }\n}\n");

    auto through = tuning;
    through.parameters[0].path = "/wander/force";
    try {
        bench::variant_with(training, through.parameters, values);
        FAIL("a path through a string was taken");
    } catch (const std::runtime_error &e) {
        CHECK(std::string(e.what()) ==
              "The parameter pursue: /wander/force runs through a value of the baseline that is no object");
    }
}

TEST_CASE("the validation runs the tuned variant against the baseline on the held-out seeds") {
    const auto text =
        R"({"lab": "dotio", "seconds": 10, "budgetSeconds": 30, "scenarios": ["easy", "hard"], "seeds": [1, 2], )"
        R"("variants": {"steering": {}, "path": {"wander": "path"}}, "gates": [{"metric": "stuck", "margin": 0.1}]})";
    const auto file = bench::parse_experiment_file(text);
    const auto tuning = bench::parse_tuning_file(
        tuning_text(R"(, "description": "pursue", "baseline": "steering", "scenarios": ["hard"], )"
                    R"("validationSeeds": [101, 102])"));
    const auto validation = bench::parse_experiment_file(bench::validation_experiment(
        tuning, bench::training_experiment(tuning, file), text, R"({"forces":{"pursue":0.6}})"));
    CHECK(validation.lab == "dotio");
    CHECK(validation.seconds == 10);
    CHECK_FALSE(validation.budget_seconds);
    CHECK(validation.description ==
          "Validation of the tuning pursue: tuned against steering on held-out seeds");
    CHECK(validation.matrix.scenarios == std::vector<std::string>{"hard"});
    CHECK(validation.matrix.seeds == std::vector<std::uint32_t>{101, 102});
    CHECK(validation.matrix.variants == std::vector<std::string>{"steering", "tuned"});
    CHECK(validation.variant_settings[1] == R"({"forces":{"pursue":0.6}})");
    CHECK(validation.baseline == 0u);
    REQUIRE(validation.gates.size() == 1);
    CHECK(validation.gates[0].metric == "stuck");
}

TEST_CASE("a candidate's score is its worst seed as a share of the baseline's mean, the worst scenario's") {
    const std::vector<bench::RunValues> baseline{run("b", "easy", 1, 2), run("b", "easy", 2, 4),
                                                 run("b", "hard", 1, 10), run("b", "hard", 2, 10)};
    const std::vector<bench::RunValues> candidate{run("c", "easy", 1, 3), run("c", "easy", 2, 3.6),
                                                  run("c", "hard", 1, 9), run("c", "hard", 2, 8)};
    const auto lower = bench::score_runs(baseline, candidate, 0, bench::Direction::lower_is_better);
    REQUIRE(lower.scenarios.size() == 2);
    CHECK(lower.scenarios[0].scenario == "easy");
    CHECK(lower.scenarios[0].seed == 2);
    CHECK(lower.scenarios[0].value == 3.6);
    CHECK(lower.scenarios[0].share == doctest::Approx(1.2));
    CHECK(lower.scenarios[1].seed == 1);
    CHECK(lower.scenarios[1].share == doctest::Approx(0.9));
    CHECK(lower.worst == 0);
    CHECK(lower.score == doctest::Approx(1.2));
    const auto higher = bench::score_runs(baseline, candidate, 0, bench::Direction::higher_is_better);
    CHECK(higher.scenarios[0].seed == 1);
    CHECK(higher.scenarios[1].seed == 2);
    CHECK(higher.worst == 1);
    CHECK(higher.score == doctest::Approx(0.8));
    const std::vector<bench::RunValues> tied{run("c", "easy", 4, 5), run("c", "easy", 3, 5)};
    CHECK(bench::score_runs(baseline, tied, 0, bench::Direction::lower_is_better).scenarios[0].seed == 4);
    const std::vector<bench::RunValues> zero{run("b", "easy", 1, 0), run("b", "easy", 2, 0)};
    CHECK_THROWS_WITH_AS(bench::score_runs(zero, tied, 0, bench::Direction::lower_is_better),
                         "The baseline's mean of the tuned metric is zero on every scenario, so no share of "
                         "it can be taken",
                         std::runtime_error);
    std::vector<bench::RunValues> partly{run("b", "easy", 1, 0), run("b", "easy", 2, 0),
                                         run("b", "hard", 1, 10), run("b", "hard", 2, 10)};
    const auto unscored = bench::score_runs(partly, candidate, 0, bench::Direction::lower_is_better);
    REQUIRE(unscored.scenarios.size() == 2);
    CHECK_FALSE(unscored.scenarios[0].scored);
    CHECK(unscored.scenarios[0].seed == 2);
    CHECK(unscored.scenarios[0].value == 3.6);
    CHECK(unscored.scenarios[0].share == 0);
    CHECK(unscored.scenarios[1].scored);
    CHECK(unscored.worst == 1);
    CHECK(unscored.score == doctest::Approx(0.9));
    CHECK_THROWS_AS(bench::score_runs(baseline, {}, 0, bench::Direction::lower_is_better),
                    std::runtime_error);
    const std::vector<bench::RunValues> elsewhere{run("c", "medium", 1, 1)};
    CHECK_THROWS_WITH_AS(bench::score_runs(baseline, elsewhere, 0, bench::Direction::lower_is_better),
                         "The baseline has no run on medium", std::runtime_error);
}

TEST_CASE("a candidate that fails a constraint ranks after every one that passes, by the number it fails") {
    using bench::Direction;
    CHECK(bench::ranking_value(0.1, Direction::lower_is_better, 1) >
          bench::ranking_value(50, Direction::lower_is_better, 0));
    CHECK(bench::ranking_value(0.1, Direction::lower_is_better, 2) >
          bench::ranking_value(50, Direction::lower_is_better, 1));
    CHECK(bench::ranking_value(0.9, Direction::lower_is_better, 0) <
          bench::ranking_value(1.1, Direction::lower_is_better, 0));
    CHECK(bench::ranking_value(1.1, Direction::higher_is_better, 0) <
          bench::ranking_value(0.9, Direction::higher_is_better, 0));
    CHECK(bench::ranking_value(9, Direction::higher_is_better, 1) >
          bench::ranking_value(0.01, Direction::higher_is_better, 0));
    CHECK(bench::ranking_value(1e12, Direction::lower_is_better, 0) <
          bench::ranking_value(0, Direction::lower_is_better, 1));
    CHECK(std::isfinite(bench::ranking_value(1e300, Direction::higher_is_better, 3)));

    std::vector<bench::TuningRow> rows(5);
    const std::vector<std::pair<double, std::size_t>> told{{0.0, 0}, {0.5, 1}, {0.9, 0}, {0.7, 0}, {0.7, 0}};
    for (std::size_t r = 0; r < rows.size(); ++r) {
        rows[r].generation = r == 0 ? 0 : 1;
        rows[r].ranking = bench::ranking_value(told[r].first, Direction::lower_is_better, told[r].second);
    }
    CHECK(bench::best_row(rows) == 3);
    rows[3].ranking = bench::ranking_value(0.7, Direction::lower_is_better, 2);
    rows[4].ranking = rows[3].ranking;
    rows[2].ranking = bench::ranking_value(0.9, Direction::lower_is_better, 1);
    CHECK(bench::best_row(rows) == 1);
    CHECK_THROWS_AS(bench::best_row(std::span(rows).first(1)), std::invalid_argument);
}

TEST_CASE("tuning.csv holds every candidate exactly, and the report concludes from the validation") {
    bench::Parameter pursue;
    pursue.name = "pursue";
    pursue.path = "/forces/pursue";
    pursue.low = 0.5;
    pursue.high = 1.5;
    const std::vector<bench::Parameter> parameters{pursue};
    const std::vector<bench::RunValues> baseline_runs{run("b", "hard", 1, 3), run("b", "hard", 2, 1)};
    const std::vector<bench::RunValues> tuned_runs{run("c", "hard", 1, 1.5), run("c", "hard", 2, 1)};
    std::vector<bench::TuningRow> rows(2);
    rows[0].values = {std::nullopt};
    rows[0].score = bench::score_runs(baseline_runs, baseline_runs, 0, bench::Direction::lower_is_better);
    rows[1].generation = 1;
    rows[1].candidate = 1;
    rows[1].values = {0.1 + 0.2};
    rows[1].score = bench::score_runs(baseline_runs, tuned_runs, 0, bench::Direction::lower_is_better);
    rows[1].failed = {"stuck", "invariants"};
    rows[1].ranking = bench::ranking_value(rows[1].score.score, bench::Direction::lower_is_better, 2);
    CHECK(
        bench::tuning_csv(parameters, rows) ==
        "generation,candidate,pursue,score,worst_scenario,worst_seed,worst_value,failed_constraints,ranking\n"
        "0,0,,1.5,hard,1,3.0,,\n"
        "1,1,0.30000000000000004,0.75,hard,1,1.5,stuck;invariants,20000000.75\n");

    const std::vector<std::uint32_t> seeds{101, 102, 103};
    bench::TuningReport report{.title = "Tuning: pursue",
                               .tuning_file = "tune.json",
                               .experiment_file = "smoke.json",
                               .baseline = "steering",
                               .metric = {.name = "pursuit_s", .label = "seconds per ended pursuit"},
                               .parameters = parameters,
                               .constraints = {},
                               .stop = "its generations",
                               .generations = 1,
                               .evaluations = 1,
                               .baseline_row = &rows[0],
                               .best = &rows[1],
                               .tuned_settings = R"({"forces":{"pursue":0.3}})",
                               .validation_seeds = seeds,
                               .validation_baseline = rows[0].score,
                               .validation_tuned = rows[1].score,
                               .gate_status = 0,
                               .validation_report = "validation/report.md"};
    CHECK(bench::tuning_status(report) == 1);
    CHECK(bench::tuning_markdown(report).find("fails a constraint in training") != std::string::npos);
    rows[1].failed.clear();
    CHECK(bench::tuning_status(report) == 0);
    const auto passed = bench::tuning_markdown(report);
    CHECK(passed.find("Seeds 101–103 (3)") != std::string::npos);
    CHECK(passed.find("| hard | 1 | 3 | 1 | 1.5 | yes |") != std::string::npos);
    CHECK(passed.find("**Conclusion:** the tuned variant passes") != std::string::npos);
    CHECK(passed.find("\"pursue\": 0.3") != std::string::npos);
    CHECK(passed.find("not judged") == std::string::npos);
    report.unjudged_gates = {"`stuck` per scenario, not judged: easy (did not run)"};
    const auto partly = bench::tuning_markdown(report);
    CHECK(partly.find("passes: `validation/report.md`; `stuck` per scenario, not judged: easy (did not "
                      "run).\n") != std::string::npos);
    CHECK(partly.find("and the comparison on held-out seeds; `stuck` per scenario, not judged: easy (did not "
                      "run).\n") != std::string::npos);
    CHECK(bench::tuning_status(report) == 0);
    report.gate_status = 3;
    CHECK(bench::tuning_markdown(report).find(
              "held-out seeds is inconclusive; `stuck` per scenario, not judged: easy (did not run).\n") !=
          std::string::npos);
    report.unjudged_gates.clear();
    report.gate_status = 3;
    CHECK(bench::tuning_status(report) == 3);
    report.gate_status = 1;
    CHECK(bench::tuning_status(report) == 1);
    report.gate_status = std::nullopt;
    CHECK(bench::tuning_status(report) == 0);
    CHECK(bench::tuning_markdown(report).find("only the worst seeds decide") != std::string::npos);
    for (auto &worst : report.validation_tuned.scenarios)
        worst.value = 0;
    CHECK(bench::tuning_status(report) == 1);
    CHECK(bench::tuning_markdown(report).find("| no, not measured |") != std::string::npos);
    CHECK(bench::tuning_markdown(report).find("it measures nothing of the tuned metric on the held-out") !=
          std::string::npos);
    report.metric.zero_is_none = true;
    CHECK(bench::tuning_status(report) == 0);
    report.validation_tuned = report.validation_baseline;
    CHECK(bench::tuning_status(report) == 1);
    CHECK(bench::tuning_markdown(report).find("not better in every scored scenario") != std::string::npos);
}

TEST_CASE("a scenario without the tuned metric stays out of the score and may not get worse when validated") {
    using bench::Direction;
    const std::vector<bench::RunValues> baseline{run("b", "circle", 101, 0), run("b", "circle", 102, 0),
                                                 run("b", "maze", 101, 2), run("b", "maze", 102, 4)};
    const auto validation_baseline = bench::score_runs(baseline, baseline, 0, Direction::lower_is_better);
    const auto with = [&](double circle, double maze) {
        const std::vector<bench::RunValues> tuned{run("t", "circle", 101, 0), run("t", "circle", 102, circle),
                                                  run("t", "maze", 101, 1), run("t", "maze", 102, maze)};
        return bench::worst_seeds_better(validation_baseline,
                                         bench::score_runs(baseline, tuned, 0, Direction::lower_is_better),
                                         Direction::lower_is_better);
    };
    CHECK(with(0, 3));
    CHECK_FALSE(with(1, 3));
    CHECK_FALSE(with(0, 4));

    bench::Parameter bias;
    bias.name = "bias";
    bias.path = "/motion/passingBias";
    bias.high = 0.2;
    const std::vector<bench::Parameter> parameters{bias};
    const std::vector<bench::RunValues> tuned_runs{run("t", "circle", 101, 0), run("t", "circle", 102, 0),
                                                   run("t", "maze", 101, 1), run("t", "maze", 102, 3)};
    std::vector<bench::TuningRow> rows(2);
    rows[0].values = {std::nullopt};
    rows[0].score = validation_baseline;
    rows[1].generation = 1;
    rows[1].candidate = 1;
    rows[1].values = {0.1};
    rows[1].score = bench::score_runs(baseline, tuned_runs, 0, Direction::lower_is_better);
    const std::vector<std::uint32_t> seeds{101, 102};
    const bench::TuningReport report{.title = "Tuning: bias",
                                     .tuning_file = "tune.json",
                                     .experiment_file = "motion.json",
                                     .baseline = "reciprocal",
                                     .metric = {.name = "contact_episodes", .label = "contact episodes"},
                                     .parameters = parameters,
                                     .constraints = {},
                                     .stop = "its generations",
                                     .generations = 1,
                                     .evaluations = 1,
                                     .baseline_row = &rows[0],
                                     .best = &rows[1],
                                     .tuned_settings = R"({"motion":{"passingBias":0.1}})",
                                     .validation_seeds = seeds,
                                     .validation_baseline = rows[0].score,
                                     .validation_tuned = rows[1].score,
                                     .gate_status = 0,
                                     .validation_report = "validation/report.md"};
    CHECK(bench::tuning_status(report) == 0);
    const auto text = bench::tuning_markdown(report);
    CHECK(text.find("| circle | 101 | 0 | none | 101 | 0 | none |") != std::string::npos);
    CHECK(text.find("The baseline's mean is zero on circle: no share is taken there") != std::string::npos);
    CHECK(text.find("| circle | 101 | 0 | 101 | 0 | not worse, unscored |") != std::string::npos);
    CHECK(text.find("| maze | 102 | 4 | 102 | 3 | yes |") != std::string::npos);
}

TEST_CASE("the bundled smoke tuning and its experiment load") {
    const std::filesystem::path file =
        std::filesystem::path(KINETRA_BENCH_TOOL_DIR) / "tests" / "tune-smoke.json";
    const auto tuning = bench::load_tuning_file(file);
    const auto experiment = bench::load_experiment_file(file.parent_path() / tuning.experiment);
    const auto training = bench::training_experiment(tuning, experiment);
    CHECK(experiment.lab == "dotio");
    CHECK(training.matrix.variants == std::vector<std::string>{"steering"});
    CHECK(training.matrix.scenarios == std::vector<std::string>{"hard"});
    CHECK(tuning.generations == 2);
    REQUIRE(tuning.parameters.size() == 1);
    CHECK(tuning.parameters[0].path == "/forces/pursue");
    CHECK(tuning.constraints.size() == 1);
}

TEST_CASE("a constraint per scenario names scenarios of the tuning, and the validation keeps the rest") {
    const auto constrained = [](const std::string &scenarios) {
        return tuning_text(R"(, "baseline": "steering", "scenarios": ["hard"], "constraints": [)"
                           R"({"metric": "stuck", "margin": 0.1, "scenarios": )" +
                           scenarios + "}]");
    };
    const auto each = bench::parse_tuning_file(constrained(R"("each")"));
    REQUIRE(each.constraints.size() == 1);
    REQUIRE(each.constraints[0].scenarios);
    CHECK(bench::constraint_name(each.constraints[0]) == "`stuck` in each scenario");
    const auto named = bench::parse_tuning_file(constrained(R"(["hard", "easy"])"));
    CHECK(bench::constraint_name(named.constraints.at(0)) == "`stuck` in each scenario of (hard, easy)");
    CHECK(bench::constraint_name({.metric = "stuck", .margin = 0.1}) == "`stuck`");

    CHECK(training_fault(constrained(R"("each")"), experiment()).empty());
    CHECK(training_fault(constrained(R"(["hard"])"), experiment()).empty());
    CHECK(training_fault(constrained(R"(["hard", "easy"])"), experiment()) ==
          "The gate stuck names the scenario easy, which does not run here");

    const auto gated = [](const std::string &scenarios) {
        return R"({"lab": "dotio", "seconds": 10, "scenarios": ["easy", "hard"], "seeds": [1], )"
               R"("variants": {"steering": {}}, "gates": [{"metric": "stuck", "margin": 0.1}, )"
               R"({"metric": "stuck", "margin": 0.1, "scenarios": )" +
               scenarios + "}]}";
    };
    CHECK(
        training_fault(constrained(R"("each")"), bench::parse_experiment_file(gated(R"(["easy"])"))) ==
        "The experiment's gate stuck names no scenario of the tuning, so the validation could not judge it");
    const auto validated = [&](const std::string &scenarios) {
        const auto text = gated(scenarios);
        const auto training = bench::training_experiment(each, bench::parse_experiment_file(text));
        return bench::parse_experiment_file(bench::validation_experiment(each, training, text, "{}")).gates;
    };
    const auto unjudged = [&](const std::string &scenarios) {
        const auto whole = bench::parse_experiment_file(gated(scenarios));
        return bench::unjudged_gates(whole, bench::training_experiment(each, whole));
    };
    const std::vector<std::string> easy{"`stuck` per scenario, not judged: easy (did not run)"};
    CHECK(unjudged(R"(["easy", "hard"])") == easy);
    CHECK(unjudged(R"("each")") == easy);
    CHECK(unjudged(R"(["hard"])").empty());
    const auto kept = validated(R"(["easy", "hard"])");
    REQUIRE(kept.size() == 2);
    CHECK_FALSE(kept[0].scenarios);
    CHECK(kept[1].scenarios == std::vector<std::string>{"hard"});
    const auto every = validated(R"("each")");
    REQUIRE(every.at(1).scenarios);
    CHECK(every[1].scenarios->empty());
}

TEST_CASE("a time budget lets runs start only while the slowest pace seen leaves time for them") {
    bench::TimeBudget budget{10.0};
    CHECK(budget.fits(1000, 10));
    CHECK_FALSE(budget.fits(1, 10.5));
    budget.ran(4, 2);
    CHECK(budget.needed(6) == 3);
    CHECK(budget.fits(6, 7));
    CHECK_FALSE(budget.fits(6, 7.5));
    budget.ran(10, 1);
    CHECK(budget.needed(6) == 3);
    budget.ran(0, 100);
    CHECK(budget.needed(6) == 3);
    budget.ran(2, 2);
    CHECK(budget.needed(6) == 6);
    CHECK_FALSE(budget.fits(6, 7));

    bench::TimeBudget endless{std::nullopt};
    endless.ran(1, 1000);
    CHECK(endless.fits(1000000, 1e9));
}

TEST_CASE("a constraint on a count that is best at zero passes a candidate as clean as a clean baseline") {
    using bench::Direction;
    using bench::Rule;
    const bench::Objective contacts{.metrics = {{"contacts", "contacts", Direction::lower_is_better,
                                                 bench::Pooling::difference, false, 0, true}},
                                    .tiers = {},
                                    .gates = {}};
    const auto runs = [](const std::string &variant, double circle, double maze, double maze_first) {
        std::vector<bench::RunValues> list;
        for (std::uint32_t seed = 1; seed <= 12; ++seed) {
            list.push_back(run(variant, "circle", seed, circle));
            list.push_back(run(variant, "maze", seed, seed == 1 ? maze_first : maze));
        }
        return list;
    };
    const auto baseline = runs("baseline", 3, 0, 0);
    const auto failed = [&](Rule rule, double margin, double floor,
                            const std::vector<bench::RunValues> &candidate) {
        return bench::failed_constraints(bench::with_scenario_gate(contacts, "contacts", margin, rule, floor),
                                         baseline, candidate);
    };
    using Names = std::vector<std::string>;
    const auto clean = runs("candidate-1", 3, 0, 0), dirty = runs("candidate-1", 3, 2, 2),
               single = runs("candidate-1", 3, 0, 1), cleaner = runs("candidate-1", 1, 0, 0);
    CHECK(failed(Rule::not_worse, 0.05, 0, clean).empty());
    CHECK(failed(Rule::not_worse, 0.05, 1, clean).empty());
    CHECK(failed(Rule::equivalent, 0.05, 0, clean).empty());
    CHECK(failed(Rule::better, 0.05, 0, cleaner) == Names{"contacts:maze"});

    CHECK(failed(Rule::not_worse, 0.05, 0, dirty) == Names{"contacts:maze"});
    CHECK(failed(Rule::not_worse, 0.05, 1, dirty) == Names{"contacts:maze"});
    CHECK(failed(Rule::not_worse, 0.05, 0, single) == Names{"contacts:maze"});
    CHECK(failed(Rule::not_worse, 0.05, 1, single).empty());

    const auto all_clean = runs("baseline", 0, 0, 0), copy = runs("candidate-1", 0, 0, 0);
    const auto pooled = bench::with_gate(contacts, "contacts", 0.05, Rule::not_worse);
    CHECK(bench::failed_constraints(pooled, all_clean, copy).empty());
    CHECK(bench::failed_constraints(pooled, all_clean, dirty) == Names{"contacts"});
    const auto limit = bench::with_gate(contacts, "contacts", 0, Rule::at_most, 0, 0);
    CHECK(bench::failed_constraints(limit, all_clean, copy).empty());
    CHECK(bench::failed_constraints(limit, all_clean, single) == Names{"contacts"});
    const auto gain_asked = bench::with_gate(contacts, "contacts", 0.05, Rule::better);
    CHECK(bench::failed_constraints(gain_asked, all_clean, copy) == Names{"contacts"});
}

TEST_CASE(
    "a constraint on a metric whose zero can mean not measured fails a candidate without a measurement") {
    using bench::Direction;
    using bench::Rule;
    const bench::Objective pursuits{
        .metrics = {{"pursuit_s", "pursuits", Direction::lower_is_better, bench::Pooling::difference}},
        .tiers = {},
        .gates = {}};
    const auto runs = [](const std::string &variant, double easy, double hard) {
        std::vector<bench::RunValues> list;
        for (std::uint32_t seed = 1; seed <= 12; ++seed) {
            list.push_back(run(variant, "easy", seed, easy));
            list.push_back(run(variant, "hard", seed, hard));
        }
        return list;
    };
    using Names = std::vector<std::string>;
    const auto baseline = runs("baseline", 3, 5), nothing = runs("baseline", 0, 0),
               only_easy = runs("baseline", 3, 0);
    const auto copy = runs("candidate-1", 3, 5), lost_hard = runs("candidate-1", 3, 0),
               lost = runs("candidate-1", 0, 0);
    for (const auto floor : {0.0, 10.0}) {
        CAPTURE(floor);
        const auto pooled = bench::with_gate(pursuits, "pursuit_s", 0.05, Rule::not_worse, floor);
        const auto each = bench::with_scenario_gate(pursuits, "pursuit_s", 0.05, Rule::not_worse, floor);
        CHECK(bench::failed_constraints(pooled, baseline, copy).empty());
        CHECK(bench::failed_constraints(each, baseline, copy).empty());
        CHECK(bench::failed_constraints(pooled, nothing, lost) == Names{"pursuit_s"});
        CHECK(bench::failed_constraints(each, nothing, lost) == Names{"pursuit_s"});
        CHECK(bench::failed_constraints(pooled, baseline, lost_hard) == Names{"pursuit_s"});
        CHECK(bench::failed_constraints(each, baseline, lost_hard) == Names{"pursuit_s:hard"});
        CHECK(bench::failed_constraints(pooled, only_easy, lost_hard).empty());
        CHECK(bench::failed_constraints(each, only_easy, lost_hard).empty());
    }
    const auto limit = bench::with_gate(pursuits, "pursuit_s", 0, Rule::at_most, 0, 10);
    CHECK(bench::failed_constraints(limit, baseline, copy).empty());
    CHECK(bench::failed_constraints(limit, nothing, lost) == Names{"pursuit_s"});
    CHECK(bench::failed_constraints(limit, baseline, lost_hard) == Names{"pursuit_s"});
    CHECK(bench::failed_constraints(limit, only_easy, copy).empty());
}

TEST_CASE("a candidate that measures nothing of the tuned metric is named, a count of none is not") {
    using bench::Direction;
    const std::vector<bench::RunValues> baseline{run("b", "easy", 1, 2), run("b", "hard", 1, 4),
                                                 run("b", "open", 1, 0)};
    const std::vector<bench::RunValues> candidate{run("c", "easy", 1, 2), run("c", "hard", 1, 0),
                                                  run("c", "open", 1, 0)};
    const auto score = bench::score_runs(baseline, candidate, 0, Direction::lower_is_better);
    bench::Metric metric{"pursuit_s", "pursuits", Direction::lower_is_better};
    CHECK(bench::unmeasured_scenarios(metric, score) == std::vector<std::string>{"hard"});
    metric.zero_is_none = true;
    CHECK(bench::unmeasured_scenarios(metric, score).empty());
    metric.zero_is_none = false;
    metric.direction = Direction::higher_is_better;
    CHECK(bench::unmeasured_scenarios(metric, score).empty());
}

TEST_CASE("the tuned metric keeps what its zero means in the lab's table") {
    using Metrics = i4sim::test::BenchMetrics;
    const auto objective = bench::objective_of<Metrics>({}, 60);
    REQUIRE(objective.metrics.size() == Metrics::metrics.size());
    const std::vector<bench::RunValues> baseline{run("b", "small", 1, 2)}, clean{run("c", "small", 1, 0)};
    const auto score = bench::score_runs(baseline, clean, 0, bench::Direction::lower_is_better);
    for (std::size_t m = 0; m < Metrics::metrics.size(); ++m) {
        const auto &declared = Metrics::metrics[m];
        CAPTURE(declared.name);
        const auto [index, tuned] = bench::tuned_metric<Metrics>(std::string(declared.name), 60);
        CHECK(index == m);
        CHECK(tuned.zero_goal == (declared.zero == Metrics::Zero::goal));
        CHECK(tuned.zero_is_none == (declared.zero == Metrics::Zero::none));
        CHECK(tuned.pooling == objective.metrics[m].pooling);
        CHECK(tuned.continuity == objective.metrics[m].continuity);
        const bool rejected = declared.lower_is_better && declared.zero == Metrics::Zero::not_measured;
        CHECK(bench::unmeasured_scenarios(tuned, score).empty() != rejected);
    }
    CHECK_THROWS_AS(bench::tuned_metric<Metrics>("no_such_metric", 60), std::runtime_error);
}

TEST_CASE("a run of i4sim without a goal has no waiting per goal hour, one in which nobody waits has zero") {
    using Metrics = i4sim::test::BenchMetrics;
    const Metrics metrics(std::vector<std::string>{"a"}, std::vector<std::string>{"{}"});
    const std::string columns(i4sim::test::BenchAdapter::columns);
    const auto table = [&](const std::string &goal_seconds) {
        std::string line = "a,floor,1", name;
        std::istringstream names(columns.substr(columns.find("seed,") + 5));
        while (std::getline(names, name, ','))
            line += name == "active_goal_mover_s" ? "," + goal_seconds : ",0";
        return bench::runs_header(columns) + '\n' + line + ",12,3400,x\n";
    };
    const auto tuned = bench::tuned_metric<Metrics>("waiting_s_per_goal_h", 60);
    const auto unmeasured = [&](const std::string &goal_seconds) {
        const auto clean = bench::run_values(metrics, columns, table(goal_seconds), "runs.csv");
        auto waited = clean;
        waited[0].values[tuned.first] = 5;
        return bench::unmeasured_scenarios(
            tuned.second, bench::score_runs(waited, clean, tuned.first, tuned.second.direction));
    };
    CHECK(unmeasured("720").empty());
    CHECK(unmeasured("0") == std::vector<std::string>{"floor"});
}
