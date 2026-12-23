#include "dotio/agent.h"
#include "dotio/application.h"
#include "dotio/control.h"
#include "dotio/replay.h"
#include "dotio/round.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/control/record.h>
#include <kinetra/experiment/statistics.h>

#include <algorithm>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace dotio {

static_assert(agent_cap_seconds * Application::real_time_ups <= replay_longest_ticks);

namespace {

std::uint32_t dotio_seed(std::uint64_t seed) {
    if (seed > std::numeric_limits<std::uint32_t>::max())
        throw std::invalid_argument("A Dotio seed is at most " +
                                    std::to_string(std::numeric_limits<std::uint32_t>::max()));
    return static_cast<std::uint32_t>(seed);
}

class AgentEpisode final : public kinetra::EpisodeRun {
  public:
    AgentEpisode(std::uint64_t seed, Difficulty difficulty, AgentPolicy policy)
        : AgentEpisode(std::make_unique<ControlledRun>(dotio_seed(seed), difficulty), seed, difficulty,
                       policy) {}

    kinetra::ControlTarget target() override { return run_->target(); }
    void frame() override { run_->frame(); }
    std::uint64_t fingerprint() const override { return run_->fingerprint(); }
    std::unique_ptr<kinetra::EpisodeRun> branch(std::uint64_t dice) const override {
        return std::unique_ptr<kinetra::EpisodeRun>(
            new AgentEpisode(run_->branch(static_cast<std::uint32_t>(dice)), seed_, difficulty_, policy_));
    }
    kinetra::RunRecord header() const override {
        return {.kind = std::string(record_kind),
                .version = record_version,
                .seed = seed_,
                .config = {{"difficulty", std::string(difficulty_word(difficulty_))},
                           {"policy", std::string(agent_policy_word(policy_))},
                           {"view", std::string(agent_view)}}};
    }

  private:
    AgentEpisode(std::unique_ptr<ControlledRun> run, std::uint64_t seed, Difficulty difficulty,
                 AgentPolicy policy)
        : run_(std::move(run)), seed_(seed), difficulty_(difficulty), policy_(policy) {}

    std::unique_ptr<ControlledRun> run_;
    std::uint64_t seed_;
    Difficulty difficulty_;
    AgentPolicy policy_;
};

std::string hex_text(std::uint64_t value) {
    std::ostringstream out;
    out << std::hex << std::setw(16) << std::setfill('0') << value;
    return out.str();
}

}

kinetra::EpisodeFactory dotio_episodes(Difficulty difficulty, AgentPolicy policy) {
    return [difficulty, policy](std::uint64_t seed) -> std::unique_ptr<kinetra::EpisodeRun> {
        return std::make_unique<AgentEpisode>(seed, difficulty, policy);
    };
}

kinetra::EpisodeSettings agent_settings(std::span<const std::uint64_t> seeds, double cap_seconds,
                                        unsigned jobs, std::uint64_t decision_ticks) {
    if (!(cap_seconds * double(Application::real_time_ups) >= 1))
        throw std::invalid_argument("An episode's cap is one tick or more: 1/" +
                                    std::to_string(Application::real_time_ups) + " of a second");
    if (cap_seconds > double(agent_cap_seconds))
        throw std::invalid_argument("An episode's cap is at most " + std::to_string(agent_cap_seconds) +
                                    " seconds, the longest run a replay holds");
    return {.seeds = {seeds.begin(), seeds.end()},
            .tick_cap = static_cast<std::uint64_t>(cap_seconds * double(Application::real_time_ups)),
            .decision_ticks = decision_ticks,
            .jobs = jobs,
            .record = true,
            .checkpoint_ticks = Application::real_time_ups};
}

AgentScore agent_score(const kinetra::EpisodeResult &result) {
    const auto &outcome = result.outcome;
    return {.seed = result.seed,
            .seconds = outcome.number("seconds").value_or(0),
            .kills = static_cast<int>(outcome.number("kills").value_or(0)),
            .reason = result.capped ? "cap" : outcome.reason,
            .counts = outcome.number("counts").value_or(0) > 0,
            .capped = result.capped,
            .ticks = result.ticks,
            .fingerprint = result.fingerprint};
}

kinetra::ControlValue score_value(const AgentScore &score, AgentPolicy policy, Difficulty difficulty) {
    return kinetra::ControlObject{{"policy", std::string(agent_policy_word(policy))},
                                  {"difficulty", std::string(difficulty_word(difficulty))},
                                  {"seed", score.seed},
                                  {"seconds", score.seconds},
                                  {"kills", score.kills},
                                  {"reason", score.reason},
                                  {"counts", score.counts},
                                  {"capped", score.capped},
                                  {"ticks", score.ticks},
                                  {"fingerprint", hex_text(score.fingerprint)}};
}

kinetra::ControlValue score_summary(std::span<const AgentScore> scores, AgentPolicy policy,
                                    Difficulty difficulty, double cap_seconds) {
    if (scores.empty())
        throw std::invalid_argument("A summary needs one episode or more");
    std::vector<double> seconds;
    for (const auto &each : scores)
        seconds.push_back(each.seconds);
    const auto described = kinetra::describe(seconds);
    const auto by_seconds = [](const AgentScore &a, const AgentScore &b) { return a.seconds < b.seconds; };
    const auto best = std::max_element(scores.begin(), scores.end(), by_seconds);
    const auto worst = std::min_element(scores.begin(), scores.end(), by_seconds);
    const auto capped =
        std::count_if(scores.begin(), scores.end(), [](const AgentScore &each) { return each.capped; });
    return kinetra::ControlObject{{"policy", std::string(agent_policy_word(policy))},
                                  {"difficulty", std::string(difficulty_word(difficulty))},
                                  {"episodes", described.count},
                                  {"cap_seconds", cap_seconds},
                                  {"median", described.median},
                                  {"p10", kinetra::quantile(seconds, 0.1)},
                                  {"minimum", described.minimum},
                                  {"best", described.maximum},
                                  {"mean", described.mean},
                                  {"capped", capped},
                                  {"best_seed", best->seed},
                                  {"worst_seed", worst->seed}};
}

std::string watchable_replay(const kinetra::EpisodeResult &result, Difficulty difficulty) {
    std::istringstream in(result.record);
    const auto record = kinetra::read_run_record(in, record_kind);
    const auto seed = dotio_seed(result.seed);
    ControlledRun run(seed, difficulty);
    auto &live = run.application();
    live.simulation().set_after_death(AfterDeath::wait);
    ReplayRecorder recorder;
    kinetra::ControlInterpreter interpreter(run.target());
    run.time().set_paused(true);
    const kinetra::ReplayTarget target{.interpreter = &interpreter,
                                       .frame =
                                           [&](std::uint64_t) {
                                               recorder.before_frame(live, seed, difficulty);
                                               run.frame();
                                               recorder.after_frame(live);
                                           },
                                       .tick = [&run] { return run.ticks(); },
                                       .fingerprint = [&run] { return run.fingerprint(); }};
    const auto replayed = kinetra::replay(record, target, {.stop_at_divergence = false});
    const auto refused = [&result](const std::string &why) {
        return std::runtime_error("No replay of seed " + std::to_string(result.seed) + ": " + why);
    };
    if (const auto &divergence = replayed.divergence;
        divergence && !(result.outcome.ended && divergence->frame &&
                        *divergence->frame + 1 == replayed.frames && divergence->reason == "fingerprint"))
        throw refused(
            "the replay diverged from the episode " +
            (divergence->frame ? "at frame " + std::to_string(*divergence->frame) : "at its start") + " (" +
            divergence->reason + ")");
    if (run.target().outcome() != result.outcome)
        throw refused("the replay ended another round than the episode scored");
    auto text = recorder.finish(live, "");
    if (!text)
        throw refused(recorder.why_dropped().empty() ? std::string("the episode ran no frame")
                                                     : recorder.why_dropped());
    return std::move(*text);
}

}
