#include "dotio/agent.h"
#include "dotio/difficulty.h"
#include "kinetra_lab/arguments.h"
#include "kinetra_lab/storage.h"
#include "seed_range.h"

#include <kinetra/control/value.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace {

constexpr std::string_view usage =
    "Usage: kinetra_dotio_agent_train [--difficulty easy|medium|hard|legendary] [--seeds A-B] "
    "[--cap-seconds N] [--generations N] [--population N] [--step S] [--search-seed N] [--jobs J] "
    "[--start hand-set|committed|FILE] [--out DIR]";

struct Options {
    dotio::AgentTraining training{};
    std::uint64_t first_seed{1}, last_seed{16};
    std::string start{"hand-set"};
    std::optional<std::string> out;
};

std::string text_of(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("Cannot read " + kinetra_lab::utf8_text(path.u8string()));
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

dotio::RuleWeights start_weights(const std::string &start, dotio::Difficulty difficulty) {
    if (start == "hand-set")
        return {};
    if (start == "committed")
        return dotio::committed_rule_weights(difficulty);
    return dotio::read_rule_weights(text_of(kinetra_lab::utf8_path(start)));
}

Options parse(const std::vector<std::string> &arguments) {
    Options options;
    auto &training = options.training;
    for (std::size_t i = 1; i < arguments.size(); ++i) {
        const std::string &option = arguments[i];
        if (i + 1 >= arguments.size())
            throw std::invalid_argument(std::string(usage));
        const std::string &value = arguments[++i];
        if (option == "--difficulty")
            training.difficulty = dotio::parse_difficulty(value);
        else if (option == "--seeds")
            std::tie(options.first_seed, options.last_seed) = dotio::seed_range(value);
        else if (option == "--cap-seconds")
            training.cap_seconds = kinetra_lab::number_argument<double>(value, "Invalid cap: " + value);
        else if (option == "--generations")
            training.generations =
                kinetra_lab::number_argument<std::size_t>(value, "Invalid generations: " + value, 1, 100000);
        else if (option == "--population")
            training.population =
                kinetra_lab::number_argument<std::size_t>(value, "Invalid population: " + value, 2, 10000);
        else if (option == "--step")
            training.step = kinetra_lab::number_argument<double>(value, "Invalid step: " + value, 0.001, 1);
        else if (option == "--search-seed")
            training.search_seed =
                kinetra_lab::number_argument<std::uint32_t>(value, "Invalid search seed: " + value);
        else if (option == "--jobs")
            training.jobs = kinetra_lab::number_argument<unsigned>(value, "Invalid jobs: " + value, 1, 256);
        else if (option == "--start")
            options.start = value;
        else if (option == "--out")
            options.out = value;
        else
            throw std::invalid_argument(std::string(usage));
    }
    for (auto seed = options.first_seed; seed <= options.last_seed; ++seed)
        training.seeds.push_back(seed);
    training.start = start_weights(options.start, training.difficulty);
    return options;
}

void write_text(const std::filesystem::path &path, std::string_view text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
    if (!out)
        throw std::runtime_error("Cannot write " + kinetra_lab::utf8_text(path.u8string()));
}

int run(const Options &options) {
    const auto &training = options.training;
    std::ostringstream log;
    const auto trained =
        dotio::train_rule_weights(training, [&](const dotio::TrainingGeneration &generation) {
            const auto line = kinetra::to_json(dotio::generation_value(generation, training.difficulty));
            log << line << '\n';
            std::cout << line << '\n';
            std::cout.flush();
        });
    const kinetra::ControlObject summary{
        {"difficulty", std::string(dotio::difficulty_word(training.difficulty))},
        {"seeds", std::to_string(options.first_seed) + '-' + std::to_string(options.last_seed)},
        {"cap_seconds", training.cap_seconds},
        {"start", options.start},
        {"start_mean", trained.start_mean_seconds},
        {"mean", trained.mean_seconds},
        {"best_candidate_mean", trained.best_candidate_mean_seconds},
        {"generations", std::uint64_t(trained.generations)},
        {"evaluations", std::uint64_t(trained.evaluations)},
        {"stop", trained.stop},
        {"weights", kinetra::parse_json(dotio::rule_weights_text(trained.weights))}};
    const auto summary_line = kinetra::to_json(kinetra::ControlValue(summary));
    log << summary_line << '\n';
    std::cout << summary_line << '\n';
    if (!options.out)
        return 0;
    const auto folder = kinetra_lab::utf8_path(*options.out);
    std::filesystem::create_directories(folder);
    const auto word = std::string(dotio::difficulty_word(training.difficulty));
    write_text(folder / ("weights-" + word + ".json"), dotio::rule_weights_file(trained.weights));
    write_text(folder / ("training-" + word + ".jsonl"), log.str());
    return 0;
}

}

int main(int argc, char **argv) {
    try {
        return run(parse(kinetra_lab::utf8_arguments(argc, argv)));
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
