#include "bench/experiment_file.h"
#include "experiment_fields.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <limits>
#include <set>
#include <stdexcept>

namespace bench {
using detail::Json;

namespace {
constexpr std::uint64_t largest_seed = std::numeric_limits<std::uint32_t>::max();

const Json &member(const Json &root, const char *key) {
    if (!root.contains(key))
        throw std::runtime_error(std::string("An experiment needs ") + key);
    return root.at(key);
}

double positive_number(const Json &value, const char *key) {
    if (!value.is_number() || !std::isfinite(value.get<double>()) || value.get<double>() <= 0)
        throw std::runtime_error(std::string(key) + " must be a positive number");
    return value.get<double>();
}

bool valid_variant_name(std::string_view name) {
    return !name.empty() && std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
               c == '_';
    });
}

std::string lowered(std::string_view text) {
    std::string lower;
    for (const char c : text)
        lower += char(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    return lower;
}

std::uint32_t seed_value(const Json &entry) {
    if (!entry.is_number_unsigned() || entry.get<std::uint64_t>() > largest_seed)
        throw std::runtime_error("Every seed must be a whole number from 0 to 4294967295");
    return entry.get<std::uint32_t>();
}

}

namespace detail {
std::vector<std::uint32_t> parse_seeds(const Json &seeds) {
    std::vector<std::uint32_t> list;
    if (seeds.is_object()) {
        for (auto it = seeds.begin(); it != seeds.end(); ++it)
            if (it.key() != "from" && it.key() != "count")
                throw std::runtime_error("Unknown property in the seed range: " + it.key());
        if (!seeds.contains("from") || !seeds.contains("count"))
            throw std::runtime_error("A seed range needs from and count");
        const auto from = seed_value(seeds.at("from"));
        const auto &count = seeds.at("count");
        if (!count.is_number_unsigned() || count.get<std::uint64_t>() == 0 ||
            from + count.get<std::uint64_t>() - 1 > largest_seed)
            throw std::runtime_error("A seed range's count must be at least 1 and end at 4294967295 at most");
        for (std::uint64_t i = 0; i < count.get<std::uint64_t>(); ++i)
            list.push_back(std::uint32_t(from + i));
        return list;
    }
    if (!seeds.is_array() || seeds.empty())
        throw std::runtime_error(
            "seeds must be a list of at least one seed or a range {\"from\", \"count\"}");
    for (const auto &entry : seeds) {
        const auto seed = seed_value(entry);
        if (std::find(list.begin(), list.end(), seed) != list.end())
            throw std::runtime_error("Duplicate seed: " + std::to_string(seed));
        list.push_back(seed);
    }
    return list;
}

std::vector<std::string> parse_scenarios(const Json &scenarios, const std::string &what) {
    if (!scenarios.is_array() || scenarios.empty())
        throw std::runtime_error(what + " must be a list of at least one scenario");
    std::vector<std::string> list;
    for (const auto &entry : scenarios) {
        if (!entry.is_string() || entry.get<std::string>().empty())
            throw std::runtime_error("Every scenario must be a nonempty name");
        if (std::find(list.begin(), list.end(), entry.get<std::string>()) != list.end())
            throw std::runtime_error("Duplicate scenario: " + entry.get<std::string>());
        list.push_back(entry.get<std::string>());
    }
    return list;
}

void require_scenarios(const std::vector<Gate> &gates, const std::vector<std::string> &known) {
    for (const auto &gate : gates)
        if (gate.scenarios)
            for (const auto &name : *gate.scenarios)
                if (std::find(known.begin(), known.end(), name) == known.end())
                    throw std::runtime_error("The gate " + gate.metric + " names the scenario " + name +
                                             ", which does not run here");
}
}

namespace {
double gate_amount(const Json &gate, const char *key, const std::string &what) {
    if (!gate.contains(key) || !gate.at(key).is_number() || !std::isfinite(gate.at(key).get<double>()) ||
        gate.at(key).get<double>() < 0)
        throw std::runtime_error(what + " must be a number of zero or more");
    return gate.at(key).get<double>();
}

}

namespace detail {
Gate parse_gate(const Json &gate, const std::vector<Gate> &earlier) {
    if (!gate.is_object())
        throw std::runtime_error("Every gate must be an object {\"metric\", \"margin\"}");
    for (auto it = gate.begin(); it != gate.end(); ++it)
        if (it.key() != "metric" && it.key() != "margin" && it.key() != "rule" && it.key() != "floor" &&
            it.key() != "relative" && it.key() != "limit" && it.key() != "scenarios")
            throw std::runtime_error("Unknown property in a gate: " + it.key());
    if (!gate.contains("metric") || !gate.at("metric").is_string() ||
        gate.at("metric").get<std::string>().empty())
        throw std::runtime_error("A gate's metric must name a metric");
    Gate read{.metric = gate.at("metric").get<std::string>()};
    const std::string rule =
        gate.contains("rule") && gate.at("rule").is_string() ? gate.at("rule").get<std::string>() : "";
    if (gate.contains("rule") && rule != "equivalent" && rule != "not_worse" && rule != "at_most" &&
        rule != "better")
        throw std::runtime_error("The gate " + read.metric +
                                 ": a gate's rule must be \"equivalent\", \"not_worse\", \"at_most\" or "
                                 "\"better\"");
    if (rule != "at_most" && gate.contains("limit"))
        throw std::runtime_error("The gate " + read.metric + ": a limit belongs to the rule at_most");
    if (rule == "at_most") {
        if (gate.contains("margin") || gate.contains("floor") || gate.contains("relative"))
            throw std::runtime_error("The gate " + read.metric +
                                     " under the rule at_most takes a limit, not margin, floor or relative");
        read.rule = Rule::at_most;
        read.limit = gate_amount(gate, "limit", "The gate " + read.metric + ": an at_most gate's limit");
    } else if (rule == "not_worse") {
        if (gate.contains("margin"))
            throw std::runtime_error("The gate " + read.metric +
                                     " under the rule not_worse takes floor and relative, not margin");
        read.rule = Rule::not_worse;
        read.floor = gate_amount(gate, "floor", "The gate " + read.metric + ": a not_worse gate's floor");
        read.margin =
            gate_amount(gate, "relative", "The gate " + read.metric + ": a not_worse gate's relative");
        if (read.floor == 0 && read.margin == 0)
            throw std::runtime_error("The gate " + read.metric +
                                     " under the rule not_worse needs a floor or a relative above zero");
    } else {
        if (gate.contains("floor") || gate.contains("relative"))
            throw std::runtime_error("The gate " + read.metric +
                                     ": floor and relative belong to the rule not_worse; an equivalence "
                                     "or better gate takes a margin");
        read.margin = gate_amount(gate, "margin", "A gate's margin");
        if (rule == "better")
            read.rule = Rule::better;
    }
    if (gate.contains("scenarios")) {
        if (read.rule == Rule::at_most)
            throw std::runtime_error(
                "The gate " + read.metric +
                " under the rule at_most already holds in every run; leave out scenarios");
        const auto &scenarios = gate.at("scenarios");
        read.scenarios = scenarios == "each"
                             ? std::vector<std::string>{}
                             : detail::parse_scenarios(scenarios, "The gate " + read.metric +
                                                                      ": scenarios, when not \"each\",");
    }
    if (std::any_of(earlier.begin(), earlier.end(), [&](const Gate &other) {
            return other.metric == read.metric && other.scenarios.has_value() == read.scenarios.has_value();
        }))
        throw std::runtime_error("Duplicate gate: " + read.metric);
    return read;
}
}

ExperimentFile parse_experiment_file(std::string_view text) {
    Json root;
    try {
        root = Json::parse(text);
    } catch (const nlohmann::json::exception &e) {
        throw std::runtime_error(std::string("Not a JSON experiment: ") + e.what());
    }
    if (!root.is_object())
        throw std::runtime_error("An experiment must be a JSON object");
    for (auto it = root.begin(); it != root.end(); ++it)
        if (it.key() != "lab" && it.key() != "description" && it.key() != "seconds" &&
            it.key() != "budgetSeconds" && it.key() != "warmupSeconds" && it.key() != "scenarios" &&
            it.key() != "seeds" && it.key() != "variants" && it.key() != "baseline" && it.key() != "gates")
            throw std::runtime_error(
                "Unknown property in the experiment: " + it.key() +
                (it.key() == "gate" ? "; gates are a list: \"gates\": [{\"metric\", \"margin\"}]" : ""));
    ExperimentFile file;
    const auto &lab = member(root, "lab");
    if (!lab.is_string() || lab.get<std::string>().empty())
        throw std::runtime_error("lab must name a lab");
    file.lab = lab.get<std::string>();
    if (root.contains("description")) {
        if (!root.at("description").is_string())
            throw std::runtime_error("description must be a string");
        file.description = root.at("description").get<std::string>();
    }
    file.seconds = positive_number(member(root, "seconds"), "seconds");
    if (root.contains("budgetSeconds"))
        file.budget_seconds = positive_number(root.at("budgetSeconds"), "budgetSeconds");
    if (root.contains("warmupSeconds")) {
        const auto &warmup = root.at("warmupSeconds");
        if (!warmup.is_number() || !std::isfinite(warmup.get<double>()) || warmup.get<double>() < 0 ||
            warmup.get<double>() >= file.seconds)
            throw std::runtime_error("warmupSeconds must be a number from 0 to less than seconds");
        file.warmup_seconds = warmup.get<double>();
    }

    file.matrix.scenarios = detail::parse_scenarios(member(root, "scenarios"));
    file.matrix.seeds = detail::parse_seeds(member(root, "seeds"));

    const auto &variants = member(root, "variants");
    if (!variants.is_object() || variants.empty())
        throw std::runtime_error("variants must be an object of at least one named variant");
    std::set<std::string> lower_names;
    for (auto it = variants.begin(); it != variants.end(); ++it) {
        if (!valid_variant_name(it.key()))
            throw std::runtime_error("Variant names use letters, digits, - and _: " + it.key());
        if (!lower_names.insert(lowered(it.key())).second)
            throw std::runtime_error("Duplicate variant: " + it.key());
        if (!it.value().is_object())
            throw std::runtime_error("variants." + it.key() + " must be an object");
        file.matrix.variants.push_back(it.key());
        file.variant_settings.push_back(it.value().dump());
    }
    if (root.contains("baseline")) {
        const auto &baseline = root.at("baseline");
        const auto &names = file.matrix.variants;
        const auto match = baseline.is_string()
                               ? std::find(names.begin(), names.end(), baseline.get<std::string>())
                               : names.end();
        if (match == names.end())
            throw std::runtime_error("baseline must name a variant");
        file.baseline = std::size_t(match - names.begin());
    }
    if (root.contains("gates")) {
        const auto &gates = root.at("gates");
        if (!gates.is_array() || gates.empty())
            throw std::runtime_error("gates must be a list of at least one gate {\"metric\", \"margin\"}");
        for (const auto &gate : gates)
            file.gates.push_back(detail::parse_gate(gate, file.gates));
        detail::require_scenarios(file.gates, file.matrix.scenarios);
    }
    return file;
}

ExperimentFile load_experiment_file(const std::filesystem::path &path) {
    try {
        return parse_experiment_file(read_file(path));
    } catch (const std::exception &e) {
        throw std::runtime_error(path.string() + ": " + e.what());
    }
}

std::string read_file(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("Cannot open " + path.string());
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
}
