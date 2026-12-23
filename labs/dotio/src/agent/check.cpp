#include "dotio/agent.h"
#include "dotio/difficulty.h"

#include <kinetra/control/episodes.h>
#include <kinetra/control/value.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dotio {

std::vector<std::string> agent_check_lines(unsigned jobs) {
    std::vector<std::string> lines;
    const auto play = [&](AgentPolicy policy, Difficulty difficulty, std::span<const std::uint64_t> seeds,
                          double cap_seconds) {
        for (const auto &result : kinetra::run_episodes(
                 dotio_episodes(difficulty, policy), agent_policy(policy, committed_rule_weights(difficulty)),
                 agent_settings(seeds, cap_seconds, jobs)))
            lines.push_back(kinetra::to_json(score_value(agent_score(result), policy, difficulty)));
    };
    for (std::size_t each = 0; each < difficulty_count; ++each)
        play(AgentPolicy::rules, static_cast<Difficulty>(each), agent_check_seeds, agent_check_cap_seconds);
    play(AgentPolicy::lookahead, Difficulty::legendary, std::span(agent_check_seeds).first(1),
         agent_check_lookahead_seconds);
    return lines;
}

std::vector<std::string> committed_check_lines() {
    std::vector<std::string> lines;
    std::string_view rest = committed_check_text();
    while (!rest.empty()) {
        const auto end = rest.find('\n');
        const auto line = rest.substr(0, end);
        if (!line.empty())
            lines.emplace_back(line);
        rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end + 1);
    }
    return lines;
}

}
