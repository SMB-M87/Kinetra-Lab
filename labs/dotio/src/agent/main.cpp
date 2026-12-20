#include "dotio/agent.h"
#include "dotio/difficulty.h"
#include "kinetra_lab/arguments.h"
#include "kinetra_lab/storage.h"

#include <kinetra/control/episodes.h>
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
#include <vector>

namespace {

constexpr std::string_view usage =
    "Usage: kinetra_dotio_agent [--policy idle|flee|rules] "
    "[--weights FILE, rules only; default the committed weights-<difficulty>.json] "
    "[--difficulty easy|medium|hard|legendary] [--seeds A-B] [--cap-seconds N] [--decision-ticks N] "
    "[--jobs J] [--out DIR]";

struct Options {
    dotio::AgentPolicy policy{dotio::AgentPolicy::rules};
    std::optional<std::string> weights;
    dotio::Difficulty difficulty{dotio::Difficulty::legendary};
    std::uint64_t first_seed{1001}, last_seed{1032};
    double cap_seconds{double(dotio::agent_cap_seconds)};
    std::uint64_t decision_ticks{dotio::agent_decision_ticks};
    unsigned jobs{1};
    std::optional<std::string> out;
};

void parse_seeds(std::string_view text, Options &options) {
    const auto dash = text.find('-');
    const auto first = text.substr(0, dash);
    const auto last = dash == std::string_view::npos ? first : text.substr(dash + 1);
    options.first_seed =
        kinetra_lab::number_argument<std::uint64_t>(first, "Invalid seeds: " + std::string(text));
    options.last_seed =
        kinetra_lab::number_argument<std::uint64_t>(last, "Invalid seeds: " + std::string(text));
    if (options.last_seed < options.first_seed || options.last_seed - options.first_seed >= 100000)
        throw std::invalid_argument("Invalid seeds: " + std::string(text));
}

Options parse(const std::vector<std::string> &arguments) {
    Options options;
    for (std::size_t i = 1; i < arguments.size(); ++i) {
        const std::string &option = arguments[i];
        if (i + 1 >= arguments.size())
            throw std::invalid_argument(std::string(usage));
        const std::string &value = arguments[++i];
        if (option == "--policy")
            options.policy = dotio::parse_agent_policy(value);
        else if (option == "--weights")
            options.weights = value;
        else if (option == "--difficulty")
            options.difficulty = dotio::parse_difficulty(value);
        else if (option == "--seeds")
            parse_seeds(value, options);
        else if (option == "--cap-seconds")
            options.cap_seconds = kinetra_lab::number_argument<double>(value, "Invalid cap: " + value);
        else if (option == "--decision-ticks")
            options.decision_ticks = kinetra_lab::number_argument<std::uint64_t>(
                value, "Invalid decision ticks: " + value, 1, 600);
        else if (option == "--jobs")
            options.jobs = kinetra_lab::number_argument<unsigned>(value, "Invalid jobs: " + value, 1, 256);
        else if (option == "--out")
            options.out = value;
        else
            throw std::invalid_argument(std::string(usage));
    }
    if (options.weights && options.policy != dotio::AgentPolicy::rules)
        throw std::invalid_argument("--weights FILE goes only with --policy rules");
    return options;
}

std::string text_of(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("Cannot read " + kinetra_lab::utf8_text(path.u8string()));
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write_text(const std::filesystem::path &path, std::string_view text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
    if (!out)
        throw std::runtime_error("Cannot write " + kinetra_lab::utf8_text(path.u8string()));
}

std::string named(const Options &options, std::string_view part) {
    return std::string(dotio::agent_policy_word(options.policy)) + '-' +
           std::string(dotio::difficulty_word(options.difficulty)) + '-' + std::string(part);
}

struct Watchable {
    std::filesystem::path path;
    std::string text;
};

Watchable watchable(const std::filesystem::path &folder, const Options &options,
                    const kinetra::EpisodeResult &result, std::string_view which) {
    return {folder / named(options, std::string(which) + '-' + std::to_string(result.seed) + ".txt"),
            dotio::watchable_replay(result, options.difficulty)};
}

int run(const Options &options) {
    const auto weights = options.weights
                             ? dotio::read_rule_weights(text_of(kinetra_lab::utf8_path(*options.weights)))
                             : dotio::committed_rule_weights(options.difficulty);
    std::vector<std::uint64_t> seeds;
    for (auto seed = options.first_seed; seed <= options.last_seed; ++seed)
        seeds.push_back(seed);
    const auto settings =
        dotio::agent_settings(seeds, options.cap_seconds, options.jobs, options.decision_ticks);
    const auto results = kinetra::run_episodes(dotio::dotio_episodes(options.difficulty, options.policy),
                                               dotio::agent_policy(options.policy, weights), settings);

    std::vector<dotio::AgentScore> scores;
    std::ostringstream lines;
    for (const auto &result : results) {
        scores.push_back(dotio::agent_score(result));
        lines << kinetra::to_json(dotio::score_value(scores.back(), options.policy, options.difficulty))
              << '\n';
    }
    const auto summary = kinetra::to_json(
        dotio::score_summary(scores, options.policy, options.difficulty, options.cap_seconds));
    std::cout << lines.str() << summary << '\n';
    if (!options.out)
        return 0;

    const auto folder = kinetra_lab::utf8_path(*options.out);
    std::filesystem::create_directories(folder / "records");
    write_text(folder / named(options, "episodes.jsonl"), lines.str());
    write_text(folder / named(options, "summary.json"), summary + '\n');
    for (const auto &result : results)
        write_text(folder / "records" / named(options, std::to_string(result.seed) + ".run"), result.record);
    const auto summary_value = kinetra::parse_json(summary);
    const auto best_seed = std::uint64_t(summary_value.at("best_seed").integer());
    const auto worst_seed = std::uint64_t(summary_value.at("worst_seed").integer());
    std::vector<Watchable> replays;
    for (const auto &result : results) {
        if (result.seed == best_seed)
            replays.push_back(watchable(folder, options, result, "best"));
        if (result.seed == worst_seed && worst_seed != best_seed)
            replays.push_back(watchable(folder, options, result, "worst"));
    }
    for (const auto &each : replays)
        write_text(each.path, each.text);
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
