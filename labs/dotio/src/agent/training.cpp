#include "dotio/agent.h"

#include <kinetra/control/episodes.h>
#include <kinetra/control/value.h>
#include <kinetra/experiment/cma_es.h>
#include <kinetra/experiment/statistics.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace dotio {

namespace {

std::string stop_word(kinetra::CmaEsStop stop) {
    switch (stop) {
    case kinetra::CmaEsStop::degenerate:
        return "degenerate";
    case kinetra::CmaEsStop::step_size:
        return "step_size";
    case kinetra::CmaEsStop::values:
        return "values";
    case kinetra::CmaEsStop::generations:
        return "generations";
    case kinetra::CmaEsStop::evaluations:
        return "evaluations";
    }
    return "unknown";
}

}

std::vector<double> rule_weights_point(const RuleWeights &weights) {
    std::vector<double> point;
    for (const auto &each : rule_weight_fields)
        point.push_back(std::clamp(double(weights.*(each.member)) / double(each.most), 0.0, 1.0));
    return point;
}

RuleWeights rule_weights_at(std::span<const double> point) {
    if (point.size() != rule_weight_fields.size())
        throw std::invalid_argument("A point of rule weights has " +
                                    std::to_string(rule_weight_fields.size()) + " parts, not " +
                                    std::to_string(point.size()));
    RuleWeights weights;
    for (std::size_t i = 0; i < point.size(); ++i)
        weights.*(rule_weight_fields[i].member) =
            float(std::clamp(point[i], 0.0, 1.0)) * rule_weight_fields[i].most;
    return weights;
}

double training_mean_seconds(const AgentTraining &training, const RuleWeights &weights) {
    auto settings = agent_settings(training.seeds, training.cap_seconds, training.jobs);
    settings.record = false;
    const auto results = kinetra::run_episodes(dotio_episodes(training.difficulty, AgentPolicy::rules),
                                               agent_policy(AgentPolicy::rules, weights), settings);
    std::vector<double> seconds;
    for (const auto &each : results)
        seconds.push_back(agent_score(each).seconds);
    return kinetra::describe(seconds).mean;
}

TrainedWeights train_rule_weights(const AgentTraining &training,
                                  const std::function<void(const TrainingGeneration &)> &each_generation) {
    if (training.seeds.empty())
        throw std::invalid_argument("Training needs one seed or more");
    if (training.generations == 0)
        throw std::invalid_argument("Training runs one generation or more");
    kinetra::CmaEs search({.dimension = rule_weight_fields.size(),
                           .initial_mean = rule_weights_point(training.start),
                           .initial_step = training.step,
                           .population = training.population,
                           .seed = training.search_seed,
                           .max_generations = training.generations});
    TrainedWeights trained{.weights = training.start};
    trained.start_mean_seconds = training_mean_seconds(training, training.start);
    trained.mean_seconds = trained.start_mean_seconds;
    double best_mean = trained.start_mean_seconds;
    RuleWeights best = training.start;
    while (!search.stopped()) {
        std::vector<double> values;
        TrainingGeneration generation{.generation = search.generation() + 1};
        for (const auto &candidate : search.ask()) {
            const auto weights = rule_weights_at(candidate);
            const auto mean = training_mean_seconds(training, weights);
            values.push_back(-mean);
            if (mean > best_mean) {
                best_mean = mean;
                best = weights;
            }
        }
        search.tell(values);
        std::vector<double> means;
        for (const double value : values)
            means.push_back(-value);
        const auto described = kinetra::describe(means);
        generation.best_mean = best_mean;
        generation.generation_best = described.maximum;
        generation.generation_median = described.median;
        generation.step = search.step_size();
        generation.best = best;
        if (each_generation)
            each_generation(generation);
    }
    const auto mean_weights = rule_weights_at(search.mean());
    if (const auto mean = training_mean_seconds(training, mean_weights); mean > trained.mean_seconds) {
        trained.mean_seconds = mean;
        trained.weights = mean_weights;
    }
    trained.best_candidate_mean_seconds = best_mean;
    trained.generations = search.generation();
    trained.evaluations = search.evaluations();
    trained.stop = stop_word(*search.stopped());
    return trained;
}

kinetra::ControlValue generation_value(const TrainingGeneration &generation, Difficulty difficulty) {
    return kinetra::ControlObject{{"difficulty", std::string(difficulty_word(difficulty))},
                                  {"generation", std::uint64_t(generation.generation)},
                                  {"best_mean", generation.best_mean},
                                  {"generation_best", generation.generation_best},
                                  {"generation_median", generation.generation_median},
                                  {"step", generation.step},
                                  {"best", kinetra::parse_json(rule_weights_text(generation.best))}};
}

}
