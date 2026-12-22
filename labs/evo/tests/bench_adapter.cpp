#include "evo/testing/bench_adapter.h"
#include "evo/graduates.h"
#include "evo/observatory.h"
#include "evo/open_world.h"

#include <kinetra/experiment/statistics.h>
#include <kinetra/simulation/geometry.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace evo::testing {
namespace {
constexpr double most_ticks = 100'000'000;
constexpr int own_hunters = 8;
constexpr std::array<std::string_view, 4> tribes{"meadow", "maze", "rift", "open"};

struct NumberField {
    std::string_view name;
    float WorldSettings::*field;
};
constexpr std::array number_fields{
    NumberField{"foodPerSecond", &WorldSettings::food_per_second},
    NumberField{"restCost", &WorldSettings::rest_cost},
    NumberField{"speedCost", &WorldSettings::speed_cost},
    NumberField{"lifespan", &WorldSettings::lifespan},
    NumberField{"mutationStrength", &WorldSettings::mutation_strength},
    NumberField{"mutationAdaptation", &WorldSettings::mutation_adaptation},
    NumberField{"imitationRate", &WorldSettings::imitation_rate},
    NumberField{"experienceRate", &WorldSettings::experience_rate},
    NumberField{"rewardRate", &WorldSettings::reward_rate},
    NumberField{"diligenceDrift", &WorldSettings::diligence_drift},
    NumberField{"bodyDrift", &WorldSettings::body_drift},
    NumberField{"temperamentDrift", &WorldSettings::temperament_drift},
};

BenchScenario scenario_of(const std::string &name) {
    std::string known;
    for (const auto configuration : configurations) {
        if (scenario_name(configuration) == name)
            return {name, configuration};
        known += (known.empty() ? "" : ", ") + scenario_name(configuration);
    }
    throw std::runtime_error("Unknown scenario " + name + "; Evo's experiments know " + known);
}

void parse_rules(const std::string &where, const nlohmann::json &json, BenchVariant &variant) {
    if (!json.is_object())
        throw std::runtime_error(where + " must be a JSON object");
    for (const auto &[key, value] : json.items()) {
        const auto rule = rule_named(key);
        if (!rule || rule == LiveRule::speed)
            throw std::runtime_error("Unknown property in " + where + ": " + key +
                                     "; known are food, mutation and hunters");
        if (!value.is_number() && !value.is_string())
            throw std::runtime_error(where + "." + key + " must be a number or a word");
        try {
            variant.rules.emplace_back(*rule, rule_value(*rule, value.is_string()
                                                                    ? value.get<std::string>()
                                                                    : number_word(value.get<float>())));
        } catch (const std::invalid_argument &error) {
            throw std::runtime_error(where + "." + key + ": " + error.what());
        }
    }
}

template <class Value>
Value chosen(const std::string &where, const nlohmann::json &json,
             std::initializer_list<std::pair<std::string_view, Value>> choices) {
    std::string known;
    for (const auto &[name, value] : choices) {
        if (json == name)
            return value;
        known += (known.empty() ? "" : " or ") + ('"' + std::string(name) + '"');
    }
    throw std::runtime_error(where + " must be " + known);
}

void parse_founding(const std::string &where, const nlohmann::json &json, BenchVariant &variant) {
    if (!json.is_object())
        throw std::runtime_error(where + " must be a JSON object");
    for (const auto &[key, value] : json.items()) {
        const auto field = where + "." + key;
        if (key == "ecology") {
            variant.ecology =
                chosen<Ecology>(field, value, {{"pieces", Ecology::pieces}, {"flow", Ecology::flow}});
        } else if (key == "movement") {
            variant.movement =
                chosen<Movement>(field, value, {{"glide", Movement::glide}, {"body", Movement::body}});
        } else if (key == "brain") {
            variant.brain =
                chosen<BrainKind>(field, value, {{"reflex", BrainKind::reflex}, {"mind", BrainKind::mind}});
        } else if (key == "night") {
            variant.night = chosen<NightSettings>(field, value,
                                                  {{"on", {.on = true}},
                                                   {"unsheltered", {.on = true, .shelter = false}},
                                                   {"off", {.on = false}}});
        } else {
            const auto number = std::ranges::find(number_fields, key, &NumberField::name);
            if (number == number_fields.end()) {
                std::string known = "ecology, movement, brain, night";
                for (const auto &each : number_fields)
                    known += ", " + std::string(each.name);
                throw std::runtime_error("Unknown property in " + where + ": " + key + "; known are " +
                                         known);
            }
            if (!value.is_number() || !std::isfinite(value.get<float>()))
                throw std::runtime_error(field + " must be a finite number");
            variant.numbers.emplace_back(number->field, value.get<float>());
        }
    }
}

BenchVariant parse_variant(const std::string &name, const std::string &text) {
    const std::string where = "variants." + name;
    const auto json = nlohmann::json::parse(text, nullptr, false);
    if (json.is_discarded() || !json.is_object())
        throw std::runtime_error(where + " must be a JSON object");
    BenchVariant variant;
    variant.name = name;
    for (const auto &[key, value] : json.items()) {
        if (key == "rules")
            parse_rules(where + ".rules", value, variant);
        else if (key == "founding")
            parse_founding(where + ".founding", value, variant);
        else
            throw std::runtime_error("Unknown property in " + where + ": " + key +
                                     "; known are rules and founding");
    }
    return variant;
}

WorldSettings founded_settings(const BenchScenario &scenario, const BenchVariant &variant) {
    auto settings = scenario_settings(scenario.configuration);
    settings.ecology = variant.ecology.value_or(settings.ecology);
    settings.movement = variant.movement.value_or(settings.movement);
    settings.brain_kind = variant.brain.value_or(settings.brain_kind);
    if (variant.night) {
        settings.night = *variant.night;
        if (settings.night.on)
            settings.hunter_rescue_below = 0;
    }
    for (const auto &[field, value] : variant.numbers)
        settings.*field = value;
    return settings;
}

WorldRules ruled(const WorldSettings &settings, const BenchVariant &variant) {
    auto rules = own_rules(settings);
    for (const auto &[rule, value] : variant.rules)
        rules = with_rule(rules, rule, value);
    return rules;
}

void check(const BenchScenario &scenario, const BenchVariant &variant) {
    const auto where = "variants." + variant.name + " in " + scenario.name + ": ";
    try {
        const auto settings = founded_settings(scenario, variant);
        validate(settings);
        check_rules(ruled(settings, variant), own_rules(settings));
        if (!settings.night.on && std::ranges::any_of(variant.rules, [](const auto &rule) {
                return rule.first == LiveRule::hunters;
            }))
            throw std::invalid_argument("hunters: this world has no nights");
    } catch (const std::invalid_argument &error) {
        throw std::runtime_error(where + error.what());
    }
}

class EventLines final : public ObservationSink {
  public:
    explicit EventLines(std::ostream &out) : out_(out) {}

    void open(std::string_view) override {}
    void line(std::string_view file, std::string_view text) override {
        if (file == "run.json" || file == "lineage.jsonl" || file == "events.jsonl")
            out_ << text << '\n';
    }
    void flush() override {}
    void close() override {}

  private:
    std::ostream &out_;
};

void write_file(const std::filesystem::path &path, const std::string &text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
    if (!out)
        throw std::runtime_error("Cannot write " + path.string());
}

std::string hex(std::uint64_t value) {
    std::ostringstream out;
    out << std::hex << std::setw(16) << std::setfill('0') << value;
    return out.str();
}

std::string exact(double value) {
    std::ostringstream out;
    out << std::setprecision(17) << value;
    return out.str();
}

std::size_t column(std::string_view name) {
    std::size_t index = 0, start = 0;
    const auto names = BenchAdapter::columns;
    while (true) {
        const auto end = names.find(',', start);
        if (names.substr(start, end - start) == name)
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
    const auto &field = fields[name == "ticks_per_second" ? compared_columns + 1 : column(name)];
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

struct Statistic {
    std::string_view label, column;
    double (*value)(const PopulationRun &);
};
constexpr std::array statistics{
    Statistic{"Grazers, mean over the run", "mean_grazers",
              [](const PopulationRun &r) { return r.mean_grazers(); }},
    Statistic{"Grazers at the end", "grazers", [](const PopulationRun &r) { return double(r.grazers); }},
    Statistic{"Fewest grazers", "fewest_grazers",
              [](const PopulationRun &r) { return double(r.fewest_grazers); }},
    Statistic{"Ticks without a grazer", "empty_ticks",
              [](const PopulationRun &r) { return double(r.empty_ticks); }},
    Statistic{"Hunters at the end", "hunters", [](const PopulationRun &r) { return double(r.hunters); }},
    Statistic{"Births", "births", [](const PopulationRun &r) { return double(r.births); }},
    Statistic{"Starved", "starved", [](const PopulationRun &r) { return double(r.starved); }},
    Statistic{"Died of age", "aged", [](const PopulationRun &r) { return double(r.aged); }},
    Statistic{"Caught", "caught", [](const PopulationRun &r) { return double(r.caught); }},
    Statistic{"Food eaten", "eaten", [](const PopulationRun &r) { return double(r.eaten); }},
    Statistic{"Mean generation", "mean_generation",
              [](const PopulationRun &r) { return r.mean_generation(); }},
    Statistic{"Crafts known", "crafts", [](const PopulationRun &r) { return double(r.crafts); }},
    Statistic{"Camps", "camps", [](const PopulationRun &r) { return double(r.camps); }},
    Statistic{"Time per tick (µs)", "tick_us",
              [](const PopulationRun &r) { return r.ticks > 0 ? 1e6 * r.seconds / double(r.ticks) : 0; }},
};

void count_living(const World &world, PopulationRun &run) {
    std::uint64_t grazers = 0, hunters = 0;
    for (const auto &creature : world.creatures()) {
        if (!kinetra::finite(creature.position) || !kinetra::finite(creature.velocity))
            throw std::runtime_error("Nonfinite motion of creature " + std::to_string(creature.id) +
                                     " after tick " + std::to_string(world.ticks()));
        ++(creature.role == Role::hunter ? hunters : grazers);
    }
    run.grazers = grazers;
    run.hunters = hunters;
    run.fewest_grazers = std::min(run.fewest_grazers, grazers);
    run.most_grazers = std::max(run.most_grazers, grazers);
    run.grazer_ticks += grazers;
    run.hunter_ticks += hunters;
    run.empty_ticks += grazers == 0;
}

void finish(const World &world, PopulationRun &run) {
    const auto &tally = world.tally();
    run.births = tally.births;
    run.starved = tally.starved;
    run.aged = tally.aged;
    run.caught = tally.caught;
    run.rescued = tally.rescued;
    run.eaten = tally.eaten;
    std::uint8_t know_how = 0;
    for (const auto &creature : world.creatures()) {
        run.generations += creature.generation;
        run.max_generation = std::max(run.max_generation, std::uint64_t{creature.generation});
        if (creature.role == Role::grazer)
            know_how = static_cast<std::uint8_t>(know_how | creature.know_how);
    }
    run.crafts = static_cast<std::uint64_t>(std::ranges::count_if(
        ladder, [&](Craft craft) { return (know_how & static_cast<std::uint8_t>(craft)) != 0; }));
    run.camps = world.camps().size();
    run.food = world.food().size();
    run.fingerprint = world.fingerprint();
}
}

double PopulationRun::mean_grazers() const {
    return ticks > 0 ? double(grazer_ticks) / double(ticks) : 0;
}

double PopulationRun::mean_generation() const {
    const auto living = grazers + hunters;
    return living > 0 ? double(generations) / double(living) : 0;
}

std::string scenario_name(Configuration configuration) {
    auto name = written_name(configuration_label(configuration));
    name.front() = static_cast<char>(std::tolower(static_cast<unsigned char>(name.front())));
    std::ranges::replace(name, ' ', '-');
    return name;
}

WorldSettings scenario_settings(Configuration configuration) {
    WorldSettings settings;
    settings.movement = default_movement;
    switch (configuration) {
    case Configuration::one_line:
        return one_line_settings();
    case Configuration::river:
        return river_settings();
    case Configuration::open_world:
        settings.habitat = Habitat::open;
        settings.settling = true;
        break;
    case Configuration::maze_with_hunters:
        settings.hunters = own_hunters;
        [[fallthrough]];
    case Configuration::maze:
        settings.habitat = Habitat::maze;
        break;
    case Configuration::rift_with_tools:
        settings.tools = true;
        [[fallthrough]];
    case Configuration::rift:
        settings.habitat = Habitat::rift;
        break;
    case Configuration::meadow_with_camps:
        settings.hunters = own_hunters;
        [[fallthrough]];
    case Configuration::settlers:
        settings.settling = true;
        break;
    case Configuration::meadow_with_hunters:
        settings.hunters = own_hunters;
        break;
    case Configuration::meadow:
        break;
    }
    return settings;
}

World found(const BenchScenario &scenario, const BenchVariant &variant, std::uint32_t seed) {
    const auto settings = founded_settings(scenario, variant);
    auto founders = graduate_founders(stored_schools());
    if (settings.hunters > 0)
        founders.push_back(stored_open_world_hunter());
    World world(settings, seed, founders);
    world.set_rules(ruled(settings, variant));
    return world;
}

PopulationRun play_population(const BenchScenario &scenario, const BenchVariant &variant, std::uint32_t seed,
                              std::uint64_t ticks, std::ostream *events) {
    auto world = found(scenario, variant, seed);
    std::optional<EventLines> lines;
    std::optional<Observatory> observatory;
    if (events)
        observatory.emplace(lines.emplace(*events), world, tribes);
    PopulationRun run;
    run.fewest_grazers = std::numeric_limits<std::uint64_t>::max();
    for (; run.ticks < ticks; ++run.ticks) {
        const auto started = std::chrono::steady_clock::now();
        world.tick();
        const std::chrono::duration<double> took = std::chrono::steady_clock::now() - started;
        run.seconds += took.count();
        count_living(world, run);
        if (observatory)
            observatory->observe(world);
    }
    finish(world, run);
    return run;
}

std::vector<double> BenchMetrics::values(std::span<const std::string> fields) const {
    if (fields.size() != runs_columns)
        throw std::runtime_error("A line of runs.csv has " + std::to_string(fields.size()) + " fields, not " +
                                 std::to_string(runs_columns));
    std::vector<double> values;
    for (const auto &metric : metrics)
        values.push_back(number_field(fields, metric.name));
    return values;
}

BenchAdapter::BenchAdapter(const kinetra::Experiment &experiment,
                           std::span<const std::string> variant_settings, double seconds) {
    if (variant_settings.size() != experiment.variants.size())
        throw std::invalid_argument("Every variant needs its settings");
    for (const auto &name : experiment.scenarios)
        scenarios_.push_back(scenario_of(name));
    for (std::size_t v = 0; v < experiment.variants.size(); ++v)
        variants_.push_back(parse_variant(experiment.variants[v], variant_settings[v]));
    for (const auto &variant : variants_)
        for (const auto &scenario : scenarios_)
            check(scenario, variant);
    const double ticks = seconds * ticks_per_second(WorldSettings{});
    if (!(ticks > 0) || ticks > most_ticks)
        throw std::runtime_error("seconds must give 1 to 100000000 ticks");
    ticks_ = std::max<std::uint64_t>(1, std::uint64_t(std::ceil(ticks - 1e-9 * ticks)));
}

PopulationRun BenchAdapter::run(const kinetra::ExperimentRun &run,
                                const std::optional<std::filesystem::path> &event_log) const {
    const auto &variant = variants_.at(run.variant);
    const auto &scenario = scenarios_.at(run.scenario);
    if (!event_log)
        return play_population(scenario, variant, run.seed, ticks_);
    std::ostringstream events;
    auto result = play_population(scenario, variant, run.seed, ticks_, &events);
    write_file(*event_log, events.str());
    return result;
}

void BenchAdapter::write_values(std::ostream &out, const PopulationRun &r) const {
    out << r.ticks << ',' << r.grazers << ',' << r.hunters << ',' << r.fewest_grazers << ',' << r.most_grazers
        << ',' << exact(r.mean_grazers()) << ',' << r.grazer_ticks << ',' << r.hunter_ticks << ','
        << r.empty_ticks << ',' << r.births << ',' << r.starved << ',' << r.aged << ',' << r.caught << ','
        << r.rescued << ',' << r.eaten << ',' << exact(r.mean_generation()) << ',' << r.max_generation << ','
        << r.crafts << ',' << r.camps << ',' << r.food << ',' << hex(r.fingerprint);
}

std::filesystem::path BenchAdapter::event_file(const kinetra::ExperimentRun &run) const {
    return std::filesystem::path(variants_.at(run.variant).name) /
           (scenarios_.at(run.scenario).name + '-' + std::to_string(run.seed) + ".jsonl");
}

void BenchAdapter::report(std::ostream &out, const std::optional<std::filesystem::path> &output,
                          std::span<const kinetra::ExperimentRun> runs,
                          std::span<const PopulationRun> results) const {
    const auto mean = [&](std::size_t variant, std::size_t scenario, const Statistic &statistic) {
        std::vector<double> values;
        for (std::size_t i = 0; i < runs.size(); ++i)
            if (runs[i].variant == variant && runs[i].scenario == scenario)
                values.push_back(statistic.value(results[i]));
        char text[32];
        std::snprintf(text, sizeof text, "%.3f", kinetra::describe(values).mean);
        return std::string(text);
    };
    const auto runs_of = [&](std::size_t variant, std::size_t scenario) {
        return std::ranges::count_if(runs, [&](const kinetra::ExperimentRun &run) {
            return run.variant == variant && run.scenario == scenario;
        });
    };
    std::ostringstream csv;
    csv << "variant,scenario,runs";
    for (const auto &statistic : statistics)
        csv << ',' << statistic.column;
    csv << '\n';
    for (std::size_t v = 0; v < variants_.size(); ++v) {
        std::vector<std::size_t> scenarios;
        for (std::size_t s = 0; s < scenarios_.size(); ++s)
            if (runs_of(v, s) > 0)
                scenarios.push_back(s);
        if (scenarios.empty())
            continue;
        out << "\nVariant " << variants_[v].name << ", " << runs_of(v, scenarios.front())
            << " seeds per scenario, means\n\n| Statistic |";
        for (const auto s : scenarios)
            out << ' ' << scenarios_[s].name << " |";
        out << "\n| --- |";
        for (std::size_t i = 0; i < scenarios.size(); ++i)
            out << " --- |";
        out << '\n';
        for (const auto &statistic : statistics) {
            out << "| " << statistic.label << " |";
            for (const auto s : scenarios)
                out << ' ' << mean(v, s, statistic) << " |";
            out << '\n';
        }
        for (const auto s : scenarios) {
            csv << variants_[v].name << ',' << scenarios_[s].name << ',' << runs_of(v, s);
            for (const auto &statistic : statistics)
                csv << ',' << mean(v, s, statistic);
            csv << '\n';
        }
    }
    if (output)
        write_file(*output / "statistics.csv", csv.str());
}
}
