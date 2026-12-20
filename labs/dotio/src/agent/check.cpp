#include "dotio/agent.h"
#include "dotio/difficulty.h"

#include <kinetra/control/episodes.h>
#include <kinetra/control/value.h>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace dotio {

std::vector<std::string> agent_check_lines(unsigned jobs) {
    std::vector<std::string> lines;
    for (std::size_t each = 0; each < difficulty_count; ++each) {
        const auto difficulty = static_cast<Difficulty>(each);
        const auto settings = agent_settings(agent_check_seeds, agent_check_cap_seconds, jobs);
        const auto results =
            kinetra::run_episodes(dotio_episodes(difficulty, AgentPolicy::rules),
                                  agent_policy(AgentPolicy::rules, committed_rule_weights(difficulty)), settings);
        for (const auto &result : results)
            lines.push_back(kinetra::to_json(score_value(agent_score(result), AgentPolicy::rules, difficulty)));
    }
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
