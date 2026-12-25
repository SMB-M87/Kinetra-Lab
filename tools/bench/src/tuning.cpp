#include "bench/tuning.h"
#include "bench/tables.h"
#include "experiment_fields.h"

#include <kinetra/simulation/detail/portable_math.h>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>

namespace bench {
using detail::Json;

namespace {
constexpr double ranking_bound = 1e6;
constexpr double constraint_penalty = 1e7;

constexpr std::uint32_t validation_from = 101, validation_count = 30;

bool valid_name(std::string_view name) {
    return !name.empty() && std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
               c == '_';
    });
}

std::string number_text(double value) {
    return Json(value).dump();
}

double finite_number(const Json &value, const std::string &what) {
    if (!value.is_number() || !std::isfinite(value.get<double>()))
        throw std::runtime_error(what + " must be a finite number");
    return value.get<double>();
}

std::size_t whole_number(const Json &value, const std::string &what) {
    if (!value.is_number_unsigned())
        throw std::runtime_error(what + " must be a whole number of zero or more");
    return value.get<std::size_t>();
}

Json::json_pointer pointer(const std::string &path, const std::string &what) {
    if (path.empty() || path.front() != '/')
        throw std::runtime_error(what + " must be a JSON pointer such as \"/forces/pursue\"");
    try {
        return Json::json_pointer(path);
    } catch (const nlohmann::json::exception &) {
        throw std::runtime_error(what + " must be a JSON pointer such as \"/forces/pursue\"");
    }
}

Parameter parse_parameter(const Json &entry, const std::vector<Parameter> &earlier) {
    if (!entry.is_object())
        throw std::runtime_error("Every parameter must be an object {\"name\", \"path\", \"min\", \"max\"}");
    for (auto it = entry.begin(); it != entry.end(); ++it)
        if (it.key() != "name" && it.key() != "path" && it.key() != "min" && it.key() != "max" &&
            it.key() != "scale" && it.key() != "integer" && it.key() != "start")
            throw std::runtime_error("Unknown property in a parameter: " + it.key());
    if (!entry.contains("name") || !entry.at("name").is_string() ||
        !valid_name(entry.at("name").get<std::string>()))
        throw std::runtime_error("A parameter's name uses letters, digits, - and _");
    Parameter parameter;
    parameter.name = entry.at("name").get<std::string>();
    const std::string where = "The parameter " + parameter.name;
    if (!entry.contains("path") || !entry.at("path").is_string())
        throw std::runtime_error(where + ": path must be a JSON pointer such as \"/forces/pursue\"");
    parameter.path = entry.at("path").get<std::string>();
    pointer(parameter.path, where + ": path");
    if (!entry.contains("min") || !entry.contains("max"))
        throw std::runtime_error(where + " needs min and max");
    parameter.low = finite_number(entry.at("min"), where + ": min");
    parameter.high = finite_number(entry.at("max"), where + ": max");
    if (!(parameter.low < parameter.high))
        throw std::runtime_error(where + ": min must be below max");
    if (entry.contains("scale")) {
        const auto &scale = entry.at("scale");
        if (!scale.is_string() || (scale != "linear" && scale != "log"))
            throw std::runtime_error(where + ": scale must be \"linear\" or \"log\"");
        parameter.logarithmic = scale == "log";
        if (parameter.logarithmic && !(parameter.low > 0))
            throw std::runtime_error(where + ": a logarithmic scale needs a positive min");
    }
    if (entry.contains("integer")) {
        if (!entry.at("integer").is_boolean())
            throw std::runtime_error(where + ": integer must be true or false");
        parameter.integer = entry.at("integer").get<bool>();
        if (parameter.integer && std::ceil(parameter.low) > std::floor(parameter.high))
            throw std::runtime_error(where + ": an integer parameter needs a whole number from min to max");
    }
    if (entry.contains("start")) {
        const double start = finite_number(entry.at("start"), where + ": start");
        if (start < parameter.low || start > parameter.high)
            throw std::runtime_error(where + ": start must lie from min to max");
        parameter.start = start;
    }
    for (const auto &other : earlier) {
        if (other.name == parameter.name)
            throw std::runtime_error("Duplicate parameter: " + parameter.name);
        if (other.path == parameter.path)
            throw std::runtime_error("Two parameters set " + parameter.path);
    }
    return parameter;
}

std::string seeds_text(std::span<const std::uint32_t> seeds) {
    bool consecutive = seeds.size() > 2;
    for (std::size_t i = 1; i < seeds.size() && consecutive; ++i)
        consecutive = seeds[i] == seeds[i - 1] + 1;
    if (consecutive)
        return std::to_string(seeds.front()) + "–" + std::to_string(seeds.back());
    std::string text;
    for (const auto seed : seeds)
        text += (text.empty() ? "" : ", ") + std::to_string(seed);
    return text;
}

std::string readable(double value) {
    std::ostringstream out;
    out << std::setprecision(4) << value;
    return out.str();
}

std::string direction_text(Direction direction) {
    return direction == Direction::lower_is_better ? "lower is better" : "higher is better";
}

bool better_value(double candidate, double baseline, Direction direction) {
    return direction == Direction::lower_is_better ? candidate < baseline : candidate > baseline;
}

std::string optional_text(const std::optional<double> &value) {
    return value ? readable(*value) : std::string("(lab's default)");
}

std::string failed_text(std::span<const std::string> failed) {
    if (failed.empty())
        return "passes every constraint";
    std::string text = "fails ";
    for (std::size_t i = 0; i < failed.size(); ++i)
        text += (i > 0 ? ", `" : "`") + failed[i] + "`";
    return text;
}
}

double Parameter::value(double at) const {
    const double unit_value = std::clamp(at, 0.0, 1.0);
    double scaled = logarithmic
                        ? kinetra::detail::portable_exp(kinetra::detail::portable_log(low) +
                                                        unit_value * (kinetra::detail::portable_log(high) -
                                                                      kinetra::detail::portable_log(low)))
                        : low + unit_value * (high - low);
    scaled = std::clamp(scaled, low, high);
    if (integer)
        scaled = std::clamp(std::round(scaled), std::ceil(low), std::floor(high));
    return scaled;
}

double Parameter::unit(double at) const {
    const double clamped = std::clamp(at, low, high);
    const double position =
        logarithmic ? (kinetra::detail::portable_log(clamped) - kinetra::detail::portable_log(low)) /
                          (kinetra::detail::portable_log(high) - kinetra::detail::portable_log(low))
                    : (clamped - low) / (high - low);
    return std::clamp(position, 0.0, 1.0);
}

TuningFile parse_tuning_file(std::string_view text) {
    Json root;
    try {
        root = Json::parse(text);
    } catch (const nlohmann::json::exception &e) {
        throw std::runtime_error(std::string("Not a JSON tuning file: ") + e.what());
    }
    if (!root.is_object())
        throw std::runtime_error("A tuning file must be a JSON object");
    static const std::set<std::string> known{
        "description",     "experiment",  "baseline",   "scenarios",   "seeds",
        "validationSeeds", "parameters",  "metric",     "constraints", "seed",
        "generations",     "evaluations", "population", "initialStep"};
    for (auto it = root.begin(); it != root.end(); ++it)
        if (!known.contains(it.key()))
            throw std::runtime_error("Unknown property in the tuning file: " + it.key());
    const auto member = [&](const char *key) -> const Json & {
        if (!root.contains(key))
            throw std::runtime_error(std::string("A tuning file needs ") + key);
        return root.at(key);
    };
    TuningFile file;
    if (root.contains("description")) {
        if (!root.at("description").is_string())
            throw std::runtime_error("description must be a string");
        file.description = root.at("description").get<std::string>();
    }
    if (!member("experiment").is_string() || root.at("experiment").get<std::string>().empty())
        throw std::runtime_error("experiment must name an experiment file");
    file.experiment = root.at("experiment").get<std::string>();
    if (root.contains("baseline")) {
        if (!root.at("baseline").is_string() || root.at("baseline").get<std::string>().empty())
            throw std::runtime_error("baseline must name a variant");
        file.baseline = root.at("baseline").get<std::string>();
    }
    if (root.contains("scenarios"))
        file.scenarios = detail::parse_scenarios(root.at("scenarios"));
    if (root.contains("seeds"))
        file.seeds = detail::parse_seeds(root.at("seeds"));
    if (root.contains("validationSeeds")) {
        file.validation_seeds = detail::parse_seeds(root.at("validationSeeds"));
    } else {
        for (std::uint32_t i = 0; i < validation_count; ++i)
            file.validation_seeds.push_back(validation_from + i);
    }
    if (file.seeds)
        for (const auto seed : file.validation_seeds)
            if (std::find(file.seeds->begin(), file.seeds->end(), seed) != file.seeds->end())
                throw std::runtime_error("The validation seed " + std::to_string(seed) +
                                         " is a training seed; held-out seeds must be fresh");
    const auto &parameters = member("parameters");
    if (!parameters.is_array() || parameters.empty())
        throw std::runtime_error("parameters must be a list of at least one parameter");
    for (const auto &entry : parameters)
        file.parameters.push_back(parse_parameter(entry, file.parameters));
    if (!member("metric").is_string() || root.at("metric").get<std::string>().empty())
        throw std::runtime_error("metric must name a metric of the lab");
    file.metric = root.at("metric").get<std::string>();
    if (root.contains("constraints")) {
        const auto &constraints = root.at("constraints");
        if (!constraints.is_array())
            throw std::runtime_error("constraints must be a list of gates");
        for (const auto &gate : constraints)
            file.constraints.push_back(detail::parse_gate(gate, file.constraints));
    }
    const auto &seed = member("seed");
    if (!seed.is_number_unsigned() || seed.get<std::uint64_t>() > 4294967295ull)
        throw std::runtime_error("seed must be a whole number from 0 to 4294967295");
    file.seed = seed.get<std::uint32_t>();
    if (root.contains("generations"))
        file.generations = whole_number(root.at("generations"), "generations");
    if (root.contains("evaluations"))
        file.evaluations = whole_number(root.at("evaluations"), "evaluations");
    if (file.generations == 0 && file.evaluations == 0)
        throw std::runtime_error("A tuning needs a budget: generations or evaluations above zero");
    if (root.contains("population")) {
        file.population = whole_number(root.at("population"), "population");
        if (file.population < 2)
            throw std::runtime_error("population must be at least 2");
    }
    if (file.evaluations > 0 && file.population > 0 && file.evaluations < file.population)
        throw std::runtime_error("evaluations must be at least the population");
    if (root.contains("initialStep")) {
        file.initial_step = finite_number(root.at("initialStep"), "initialStep");
        if (!(file.initial_step > 0) || file.initial_step > 1)
            throw std::runtime_error("initialStep must lie above 0 and at most 1");
    }
    return file;
}

TuningFile load_tuning_file(const std::filesystem::path &path) {
    try {
        return parse_tuning_file(read_file(path));
    } catch (const std::exception &e) {
        throw std::runtime_error(path.string() + ": " + e.what());
    }
}

ExperimentFile training_experiment(const TuningFile &tuning, const ExperimentFile &experiment) {
    const auto &variants = experiment.matrix.variants;
    std::size_t baseline = 0;
    if (tuning.baseline) {
        const auto match = std::find(variants.begin(), variants.end(), *tuning.baseline);
        if (match == variants.end())
            throw std::runtime_error("The baseline " + *tuning.baseline + " is no variant of the experiment");
        baseline = std::size_t(match - variants.begin());
    } else if (experiment.baseline) {
        baseline = *experiment.baseline;
    } else {
        throw std::runtime_error("Neither the tuning file nor the experiment names a baseline");
    }
    if (variants[baseline] == "tuned")
        throw std::runtime_error(
            "The baseline may not be called tuned, the validation's name for the result");
    ExperimentFile training = experiment;
    training.matrix.variants = {variants[baseline]};
    training.variant_settings = {experiment.variant_settings[baseline]};
    training.baseline = 0;
    if (tuning.scenarios) {
        for (const auto &scenario : *tuning.scenarios)
            if (std::find(experiment.matrix.scenarios.begin(), experiment.matrix.scenarios.end(), scenario) ==
                experiment.matrix.scenarios.end())
                throw std::runtime_error("The scenario " + scenario + " is no scenario of the experiment");
        training.matrix.scenarios = *tuning.scenarios;
    }
    if (tuning.seeds)
        training.matrix.seeds = *tuning.seeds;
    for (const auto seed : tuning.validation_seeds)
        if (std::find(training.matrix.seeds.begin(), training.matrix.seeds.end(), seed) !=
            training.matrix.seeds.end())
            throw std::runtime_error("The validation seed " + std::to_string(seed) +
                                     " is a training seed; held-out seeds must be fresh");
    const auto &trained = training.matrix.scenarios;
    detail::require_scenarios(tuning.constraints, trained);
    for (const auto &gate : experiment.gates)
        if (gate.scenarios && !gate.scenarios->empty() &&
            std::none_of(trained.begin(), trained.end(), [&](const std::string &scenario) {
                return std::find(gate.scenarios->begin(), gate.scenarios->end(), scenario) !=
                       gate.scenarios->end();
            }))
            throw std::runtime_error(
                "The experiment's gate " + gate.metric +
                " names no scenario of the tuning, so the validation could not judge it");
    return training;
}

std::string variant_with(const ExperimentFile &training, std::span<const Parameter> parameters,
                         std::span<const double> values) {
    auto variant = Json::parse(training.variant_settings.at(*training.baseline));
    for (std::size_t i = 0; i < parameters.size(); ++i) {
        const auto &parameter = parameters[i];
        try {
            auto &slot = variant[pointer(parameter.path, "The parameter " + parameter.name + ": path")];
            if (parameter.integer)
                slot = static_cast<long long>(values[i]);
            else
                slot = values[i];
        } catch (const nlohmann::json::exception &) {
            throw std::runtime_error("The parameter " + parameter.name + ": " + parameter.path +
                                     " runs through a value of the baseline that is no object");
        }
    }
    return variant.dump();
}

std::string readable_variant(std::string_view variant_settings) {
    return Json::parse(variant_settings).dump(2) + "\n";
}

std::optional<double> value_at(std::string_view variant_settings, std::string_view path) {
    const auto variant = Json::parse(variant_settings);
    const auto at = pointer(std::string(path), "path");
    if (!variant.contains(at) || !variant.at(at).is_number())
        return std::nullopt;
    return variant.at(at).get<double>();
}

std::string validation_experiment(const TuningFile &tuning, const ExperimentFile &training,
                                  std::string_view experiment_text, std::string_view tuned_settings) {
    auto experiment = Json::parse(experiment_text);
    const auto &baseline = training.matrix.variants.at(*training.baseline);
    experiment["description"] = "Validation of the tuning " +
                                (tuning.description.empty() ? tuning.experiment : tuning.description) +
                                ": tuned against " + baseline + " on held-out seeds";
    experiment["scenarios"] = training.matrix.scenarios;
    experiment["seeds"] = tuning.validation_seeds;
    Json variants = Json::object();
    variants[baseline] = Json::parse(training.variant_settings.at(*training.baseline));
    variants["tuned"] = Json::parse(tuned_settings);
    experiment["variants"] = variants;
    experiment["baseline"] = baseline;
    experiment.erase("budgetSeconds");
    if (experiment.contains("gates"))
        for (auto &gate : experiment.at("gates")) {
            if (!gate.contains("scenarios") || !gate.at("scenarios").is_array())
                continue;
            Json kept = Json::array();
            for (const auto &name : gate.at("scenarios"))
                if (std::find(training.matrix.scenarios.begin(), training.matrix.scenarios.end(),
                              name.get<std::string>()) != training.matrix.scenarios.end())
                    kept.push_back(name);
            gate["scenarios"] = kept;
        }
    return experiment.dump(2) + "\n";
}

std::vector<std::string> unjudged_gates(const ExperimentFile &experiment, const ExperimentFile &training) {
    std::vector<std::string> gates;
    for (const auto &gate : experiment.gates) {
        if (!gate.scenarios)
            continue;
        const auto unjudged =
            unjudged_scenarios(*gate.scenarios, experiment.matrix.scenarios, training.matrix.scenarios);
        if (!unjudged.empty())
            gates.push_back("`" + gate.metric + "` per scenario, " + unjudged_text(unjudged));
    }
    return gates;
}

Score score_runs(std::span<const RunValues> baseline, std::span<const RunValues> candidate,
                 std::size_t metric, Direction direction) {
    if (candidate.empty())
        throw std::runtime_error("A candidate without runs has no score");
    std::map<std::string, std::pair<double, std::size_t>> sums;
    for (const auto &run : baseline) {
        auto &[sum, count] = sums[run.scenario];
        sum += run.values.at(metric);
        ++count;
    }
    Score score;
    for (const auto &run : candidate) {
        const double value = run.values.at(metric);
        auto match = std::find_if(score.scenarios.begin(), score.scenarios.end(),
                                  [&](const WorstSeed &worst) { return worst.scenario == run.scenario; });
        if (match == score.scenarios.end()) {
            score.scenarios.push_back({.scenario = run.scenario,
                                       .seed = run.seed,
                                       .value = value,
                                       .has_data = run.has_data(metric)});
            continue;
        }
        match->has_data = match->has_data || run.has_data(metric);
        if (better_value(match->value, value, direction)) {
            match->seed = run.seed;
            match->value = value;
        }
    }
    std::optional<std::size_t> worst_scored;
    for (std::size_t s = 0; s < score.scenarios.size(); ++s) {
        auto &worst = score.scenarios[s];
        const auto sum = sums.find(worst.scenario);
        if (sum == sums.end())
            throw std::runtime_error("The baseline has no run on " + worst.scenario);
        const double mean = sum->second.first / double(sum->second.second);
        if (mean == 0) {
            worst.scored = false;
            continue;
        }
        worst.share = worst.value / mean;
        if (!worst_scored || better_value(score.scenarios[*worst_scored].share, worst.share, direction))
            worst_scored = s;
    }
    if (!worst_scored)
        throw std::runtime_error("The baseline's mean of the tuned metric is zero on every scenario, so no "
                                 "share of it can be taken");
    score.worst = *worst_scored;
    score.score = score.scenarios[score.worst].share;
    return score;
}

std::vector<std::string> failed_constraints(const Objective &constraints, std::span<const RunValues> baseline,
                                            std::span<const RunValues> candidate) {
    const std::string baseline_name = baseline.empty() ? "" : baseline.front().variant;
    std::vector<RunValues> both(baseline.begin(), baseline.end());
    both.insert(both.end(), candidate.begin(), candidate.end());
    const auto result = compare(constraints, pair_variants(both, baseline_name)).at(0);
    std::vector<std::string> failed;
    for (const auto t : result.failed_gates)
        failed.push_back(constraints.metrics[constraints.tiers[t].metric].name);
    for (const auto g : result.failed_scenario_gates) {
        const auto &gate = constraints.scenario_gates[g];
        const auto failing = failing_scenarios(gate, result);
        for (const auto *row : failing)
            failed.push_back(constraints.metrics[gate.metric].name + ':' + row->scenario);
        if (failing.empty())
            failed.push_back(constraints.metrics[gate.metric].name);
    }
    return failed;
}

std::vector<std::string> unmeasured_scenarios(const Metric &metric, const Score &score) {
    std::vector<std::string> names;
    if (metric.direction == Direction::lower_is_better)
        for (const auto &worst : score.scenarios)
            if (worst.scored && worst.value == 0 && (!metric.zero_means_none() || !worst.has_data))
                names.push_back(worst.scenario);
    return names;
}

double ranking_value(double score, Direction direction, std::size_t failed) {
    const double oriented = direction == Direction::lower_is_better ? score : -score;
    return std::clamp(oriented, -ranking_bound, ranking_bound) + constraint_penalty * double(failed);
}

std::string constraint_name(const Gate &gate) {
    std::string name = "`" + gate.metric + "`";
    if (!gate.scenarios)
        return name;
    name += " in each scenario";
    std::string names;
    for (const auto &scenario : *gate.scenarios)
        names += (names.empty() ? "" : ", ") + scenario;
    return names.empty() ? name : name + " of (" + names + ")";
}

void TimeBudget::ran(std::size_t runs, double seconds) {
    if (runs > 0)
        seconds_per_run_ = std::max(seconds_per_run_, seconds / double(runs));
}

bool TimeBudget::fits(std::size_t runs, double elapsed) const {
    return !seconds_ || elapsed + needed(runs) <= *seconds_;
}

std::size_t best_row(std::span<const TuningRow> rows) {
    if (rows.size() < 2)
        throw std::invalid_argument("A tuning without a candidate has no best one");
    std::size_t best = 1;
    for (std::size_t r = 2; r < rows.size(); ++r)
        if (rows[r].ranking < rows[best].ranking)
            best = r;
    return best;
}

std::string tuning_csv(std::span<const Parameter> parameters, std::span<const TuningRow> rows) {
    std::ostringstream out;
    out << "generation,candidate";
    for (const auto &parameter : parameters)
        out << ',' << parameter.name;
    out << ",score,worst_scenario,worst_seed,worst_value,failed_constraints,ranking\n";
    for (const auto &row : rows) {
        out << row.generation << ',' << row.candidate;
        for (const auto &value : row.values)
            out << ',' << (value ? number_text(*value) : "");
        const auto &worst = row.score.scenarios.at(row.score.worst);
        out << ',' << number_text(row.score.score) << ',';
        write_csv_field(out, worst.scenario);
        out << ',' << worst.seed << ',' << number_text(worst.value) << ',';
        std::string failed;
        for (const auto &name : row.failed)
            failed += (failed.empty() ? "" : ";") + name;
        write_csv_field(out, failed);
        out << ',' << (row.generation == 0 ? "" : number_text(row.ranking)) << '\n';
    }
    return out.str();
}

bool worst_seeds_better(const Score &baseline, const Score &tuned, Direction direction) {
    if (baseline.scenarios.size() != tuned.scenarios.size() || tuned.scenarios.empty())
        return false;
    for (std::size_t s = 0; s < tuned.scenarios.size(); ++s) {
        const double tuned_value = tuned.scenarios[s].value, baseline_value = baseline.scenarios[s].value;
        if (baseline.scenarios[s].scored ? !better_value(tuned_value, baseline_value, direction)
                                         : better_value(baseline_value, tuned_value, direction))
            return false;
    }
    return true;
}

int tuning_status(const TuningReport &report) {
    if (!report.best->failed.empty() ||
        !unmeasured_scenarios(report.metric, report.validation_tuned).empty() ||
        !worst_seeds_better(report.validation_baseline, report.validation_tuned, report.metric.direction))
        return 1;
    return report.gate_status.value_or(0);
}

std::string tuning_markdown(const TuningReport &report) {
    const auto direction = report.metric.direction;
    std::ostringstream out;
    out << "# " << report.title << "\n\n";
    out << "- Tuning file `" << report.tuning_file << "`, experiment `" << report.experiment_file
        << "`, baseline `" << report.baseline << "`.\n";
    out << "- Tuned metric `" << report.metric.name << "`, " << report.metric.label << ", "
        << direction_text(direction)
        << ". A candidate's score is its worst training seed per scenario as a share of the baseline's "
           "mean there, the worst over the scenarios (D10 of #248).\n";
    out << "- Constraints: ";
    if (report.constraints.empty())
        out << "none";
    for (std::size_t i = 0; i < report.constraints.size(); ++i)
        out << (i > 0 ? ", " : "") << report.constraints[i];
    out << "; a candidate that fails one ranks after every candidate that passes them all.\n";
    out << "- Search: CMA-ES, " << report.generations << " generations, " << report.evaluations
        << " evaluations; stopped on " << report.stop << ".\n\n";

    out << "## Parameters\n\n| Parameter | Path | Range | Scale | Baseline | Tuned |\n| --- | --- | --- | "
           "--- | "
           "--- | --- |\n";
    for (std::size_t i = 0; i < report.parameters.size(); ++i) {
        const auto &parameter = report.parameters[i];
        out << "| " << parameter.name << " | `" << parameter.path << "` | " << readable(parameter.low)
            << " to " << readable(parameter.high) << " | "
            << (parameter.logarithmic ? "logarithmic" : "linear") << (parameter.integer ? ", integer" : "")
            << " | " << optional_text(report.baseline_row->values[i]) << " | "
            << optional_text(report.best->values[i]) << " |\n";
    }

    out << "\n## Training\n\nThe best candidate, generation " << report.best->generation << " candidate "
        << report.best->candidate << ", has the score " << readable(report.best->score.score)
        << " (the baseline " << readable(report.baseline_row->score.score) << ") and "
        << failed_text(report.best->failed) << ".\n\n";
    out << "| Scenario | Baseline's worst seed | Value | Share | Tuned's worst seed | Value | Share |\n"
           "| --- | --- | --- | --- | --- | --- | --- |\n";
    for (std::size_t s = 0; s < report.best->score.scenarios.size(); ++s) {
        const auto &tuned = report.best->score.scenarios[s];
        const auto &baseline = report.baseline_row->score.scenarios.at(s);
        const auto share = [](const WorstSeed &worst) {
            return worst.scored ? readable(worst.share) : std::string("none");
        };
        out << "| " << tuned.scenario << " | " << baseline.seed << " | " << readable(baseline.value) << " | "
            << share(baseline) << " | " << tuned.seed << " | " << readable(tuned.value) << " | "
            << share(tuned) << " |\n";
    }
    std::string unscored;
    for (const auto &worst : report.best->score.scenarios)
        if (!worst.scored)
            unscored += (unscored.empty() ? "" : ", ") + worst.scenario;
    if (!unscored.empty())
        out << "\nThe baseline's mean is zero on " << unscored
            << ": no share is taken there, so these scenarios stay out of the score, their runs judge the "
               "constraints, and their worst held-out seed may not get worse.\n";

    out << "\n## Validation on held-out seeds\n\nSeeds " << seeds_text(report.validation_seeds) << " ("
        << report.validation_seeds.size() << "), which the search never saw.\n\n";
    const auto unmeasured = unmeasured_scenarios(report.metric, report.validation_tuned);
    out << "| Scenario | Baseline's worst seed | Value | Tuned's worst seed | Value | Better |\n"
           "| --- | --- | --- | --- | --- | --- |\n";
    for (std::size_t s = 0; s < report.validation_tuned.scenarios.size(); ++s) {
        const auto &tuned = report.validation_tuned.scenarios[s];
        const auto &baseline = report.validation_baseline.scenarios.at(s);
        out << "| " << tuned.scenario << " | " << baseline.seed << " | " << readable(baseline.value) << " | "
            << tuned.seed << " | " << readable(tuned.value) << " | "
            << (std::find(unmeasured.begin(), unmeasured.end(), tuned.scenario) != unmeasured.end()
                    ? "no, not measured"
                : better_value(tuned.value, baseline.value, direction) ? "yes"
                : baseline.scored                                      ? "no"
                : better_value(baseline.value, tuned.value, direction) ? "no, worse"
                                                                       : "not worse, unscored")
            << " |\n";
    }
    out << '\n';
    std::string unjudged;
    for (const auto &gate : report.unjudged_gates)
        unjudged += "; " + gate;
    if (report.gate_status)
        out << "The comparison of `tuned` with `" << report.baseline
            << "` on these seeds, by the experiment's "
            << "gates or the lab's tiers, "
            << (*report.gate_status == 0   ? "passes"
                : *report.gate_status == 3 ? "is inconclusive"
                                           : "fails")
            << ": `" << report.validation_report << "`" << unjudged << ".\n\n";
    else
        out << "The experiment has nothing to compare by (Dotio without gates), so only the worst seeds "
               "decide.\n\n";
    const int status = tuning_status(report);
    out << "**Conclusion:** "
        << (status != 0 ? "the tuned variant does not pass"
            : report.gate_status
                ? "the tuned variant passes: every constraint in training, a better worst "
                  "held-out seed in every scored scenario and the comparison on held-out seeds" +
                      unjudged + "."
                : "the tuned variant passes: every constraint in training and a better worst "
                  "held-out seed in every scored scenario.")
        << (status == 0                    ? ""
            : !report.best->failed.empty() ? ": it fails a constraint in training."
            : !unmeasured.empty() ? ": it measures nothing of the tuned metric on the held-out seeds."
            : !worst_seeds_better(report.validation_baseline, report.validation_tuned, direction)
                ? ": its worst held-out seed is not better in every scored scenario, or worse in another."
            : status == 3 ? ": the comparison on held-out seeds is inconclusive" + unjudged + "."
                          : ": the comparison on held-out seeds fails" + unjudged + ".")
        << "\n\n## The tuned variant\n\n```json\n"
        << Json::parse(report.tuned_settings).dump(2) << "\n```\n";
    return out.str();
}
}
