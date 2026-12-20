#include "dotio/agent.h"
#include "dotio/control.h"
#include "dotio/replay.h"
#include "kinetra_lab/record.h"

#include <kinetra/control/episodes.h>
#include <kinetra/control/record.h>
#include <kinetra/control/value.h>

#include <doctest/doctest.h>

#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

std::vector<kinetra::EpisodeResult> episodes(dotio::AgentPolicy policy, dotio::Difficulty difficulty,
                                             const std::vector<std::uint64_t> &seeds, double cap_seconds,
                                             unsigned jobs = 1) {
    return kinetra::run_episodes(dotio::dotio_episodes(difficulty, policy), dotio::agent_policy(policy),
                                 dotio::agent_settings(seeds, cap_seconds, jobs));
}

kinetra::ControlValue body(float x, float y, float vx, float vy) {
    return kinetra::ControlObject{{"x", x}, {"y", y}, {"vx", vx}, {"vy", vy}, {"radius", 0.4}};
}

kinetra::ControlValue enemy(float x, float y, float vx, float vy, std::string state = "PURSUE") {
    auto fields = body(x, y, vx, vy).object();
    fields.push_back({"state", std::move(state)});
    return kinetra::ControlValue(std::move(fields));
}

kinetra::ControlValue seen(kinetra::ControlArray enemies, kinetra::ControlArray arrows) {
    auto player = body(0, 0, 0, 0).object();
    player.push_back({"bolt_speed", 0.25});
    return kinetra::ControlObject{{"player", kinetra::ControlValue(std::move(player))},
                                  {"enemies", std::move(enemies)},
                                  {"arrows", std::move(arrows)}};
}

std::string file_text(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

double median_seconds(const std::vector<kinetra::EpisodeResult> &results) {
    std::vector<dotio::AgentScore> scores;
    for (const auto &each : results)
        scores.push_back(dotio::agent_score(each));
    return dotio::score_summary(scores, dotio::AgentPolicy::idle, dotio::Difficulty::easy, 1)
        .at("median")
        .number();
}

}

TEST_CASE("rule weights read back what they write, and refuse an unknown or a missing name") {
    dotio::RuleWeights weights;
    weights.arrow_push = 2.5f;
    weights.aim_lead = 0.75f;
    CHECK(dotio::read_rule_weights(dotio::rule_weights_text(weights)) == weights);
    CHECK_THROWS_AS(dotio::read_rule_weights(R"({"arrow_push": 1, "speed": 2})"), std::invalid_argument);
    CHECK_THROWS_AS(dotio::read_rule_weights(R"({"arrow_push": 1})"), std::invalid_argument);
    for (const auto *difficulty : {"easy", "medium", "hard", "legendary"}) {
        CAPTURE(difficulty);
        const auto text = file_text(std::string(DOTIO_AGENT_DIR) + "/weights-" + difficulty + ".json");
        REQUIRE_FALSE(text.empty());
        CHECK_NOTHROW(dotio::read_rule_weights(text));
    }
}

TEST_CASE("a policy is named idle, flee or rules") {
    for (const auto policy : {dotio::AgentPolicy::idle, dotio::AgentPolicy::flee, dotio::AgentPolicy::rules})
        CHECK(dotio::parse_agent_policy(dotio::agent_policy_word(policy)) == policy);
    CHECK_THROWS_AS(dotio::parse_agent_policy("random"), std::invalid_argument);
}

TEST_CASE("flee steers away from the nearest threat, and stands when it sees none") {
    CHECK(dotio::flee_turn(seen({}, {})) == dotio::AgentTurn{});
    const auto turn = dotio::flee_turn(seen({enemy(3, 0, 0, 0), enemy(-6, 0, 0, 0)}, {body(0, 2, 0, -1)}));
    CHECK(turn.go.x == doctest::Approx(0));
    CHECK(turn.go.y == doctest::Approx(-1));
    CHECK_FALSE(turn.shoot);
}

TEST_CASE("the rules player shoots where the soonest enemy will be, and steers within the stick") {
    const dotio::RuleWeights weights;
    const auto still = dotio::rule_turn(seen({enemy(4, 0, 0, 0), enemy(0, 9, 0, 0)}, {}), weights, {});
    REQUIRE(still.shoot);
    CHECK(still.shoot->x == doctest::Approx(4));
    CHECK(still.shoot->y == doctest::Approx(0));
    CHECK(still.go.x < 0);

    const auto crossing = dotio::rule_turn(seen({enemy(5, 0, 0, 0.1f)}, {}), weights, {});
    REQUIRE(crossing.shoot);
    CHECK(crossing.shoot->y > 0);

    auto far = weights;
    far.shot_range = 1;
    CHECK_FALSE(dotio::rule_turn(seen({enemy(4, 0, 0, 0)}, {}), far, {}).shoot);

    const auto crowded = dotio::rule_turn(
        seen({enemy(0.5f, 0.5f, 0, 0, "KAMIKAZE"), enemy(-0.5f, 0.5f, 0, 0)}, {body(0, 1, 0, -2)}), weights,
        {1, 0});
    CHECK(crowded.go.x >= -1);
    CHECK(crowded.go.x <= 1);
    CHECK(crowded.go.y >= -1);
    CHECK(crowded.go.y <= 1);
    CHECK(crowded.go.y < 0);
}

TEST_CASE("an arrow that closes in pushes the rules player out of its line, one that leaves does not") {
    dotio::RuleWeights weights;
    weights.momentum = 0;
    weights.arrow_side = 1;
    const auto closing = dotio::rule_turn(seen({}, {body(-3, 0.1f, 1, 0)}), weights, {});
    CHECK(closing.go.y < 0);
    CHECK(closing.go.x == doctest::Approx(0).epsilon(0.05));
    const auto leaving = dotio::rule_turn(seen({}, {body(-3, 0.1f, -1, 0)}), weights, {});
    CHECK(leaving.go == kinetra::Vec2{});
}

TEST_CASE("a turn sends only what changed, and cease once it stops shooting") {
    const dotio::AgentTurn aiming{.go = {0.5f, -1}, .shoot = kinetra::Vec2{3, 2}};
    CHECK(dotio::turn_lines(aiming, std::nullopt) == std::vector<std::string>{"go 0.5 -1", "shoot 3 2"});
    CHECK(dotio::turn_lines(aiming, aiming).empty());
    CHECK(dotio::turn_lines({.go = {0.5f, -1}, .shoot = std::nullopt}, aiming) ==
          std::vector<std::string>{"cease"});
    CHECK(dotio::turn_lines({}, std::nullopt).empty());
    CHECK(dotio::decimal_text(0.1f) == "0.1");
}

TEST_CASE("an episode of each policy gives the same result from the same seed, on one thread or four") {
    for (const auto policy :
         {dotio::AgentPolicy::idle, dotio::AgentPolicy::flee, dotio::AgentPolicy::rules}) {
        CAPTURE(dotio::agent_policy_word(policy));
        const std::vector<std::uint64_t> seeds{1001, 1002, 1001, 1003};
        const auto one = episodes(policy, dotio::Difficulty::legendary, seeds, 15);
        const auto four = episodes(policy, dotio::Difficulty::legendary, seeds, 15, 4);
        CHECK(one == four);
        CHECK(one[0] == one[2]);
        CHECK(one[0].fingerprint != one[1].fingerprint);
        for (const auto &each : one)
            CHECK((each.capped || each.outcome.ended));
    }
}

TEST_CASE("an agent's episode record fixes the view and replays to the same fingerprints") {
    const auto result = episodes(dotio::AgentPolicy::rules, dotio::Difficulty::hard, {1004}, 15).front();
    std::istringstream in(result.record);
    const auto record = kinetra::read_run_record(in, dotio::record_kind);
    CHECK(record.setting("difficulty") == "hard");
    CHECK(record.setting("policy") == "rules");
    CHECK(record.setting("view") == std::string(dotio::agent_view));
    REQUIRE_FALSE(record.commands.empty());
    CHECK(record.commands.front().line == "view " + std::string(dotio::agent_view));
    dotio::ControlledRun run(1004, dotio::Difficulty::hard);
    const auto replayed = kinetra_lab::replay_run(run, record, std::nullopt, nullptr);
    CHECK(replayed.passed());
    CHECK(run.fingerprint() == result.fingerprint);
}

TEST_CASE("the replay of an episode opens in Dotio's replay window and plays to its end") {
    const auto result = episodes(dotio::AgentPolicy::rules, dotio::Difficulty::legendary, {1005}, 20).front();
    const auto text = dotio::watchable_replay(result, dotio::Difficulty::legendary);
    REQUIRE(text);
    auto opening = dotio::open_replay(*text);
    REQUIRE(opening.replay);
    CHECK(opening.replay->seed == 1005);
    CHECK(opening.replay->difficulty == dotio::Difficulty::legendary);
    dotio::ReplayPlayer player(std::move(*opening.replay));
    for (int frame = 0; frame < 100000 && !player.finished(); ++frame)
        player.step();
    CHECK(player.finished());
    CHECK_FALSE(player.divergence());
}

TEST_CASE("an episode's score and the summary name the seconds, the reason and the seeds") {
    const auto results = episodes(dotio::AgentPolicy::idle, dotio::Difficulty::legendary, {1001, 1002}, 10);
    std::vector<dotio::AgentScore> scores;
    for (const auto &each : results)
        scores.push_back(dotio::agent_score(each));
    for (const auto &score : scores) {
        CHECK(score.seconds > 0);
        CHECK(score.seconds <= 10.1);
        CHECK((score.reason == "cap") == score.capped);
    }
    const auto line =
        dotio::score_value(scores.front(), dotio::AgentPolicy::idle, dotio::Difficulty::legendary);
    CHECK(line.at("seed").integer() == 1001);
    CHECK(line.at("fingerprint").text().size() == 16);
    const auto summary =
        dotio::score_summary(scores, dotio::AgentPolicy::idle, dotio::Difficulty::legendary, 10);
    CHECK(summary.at("episodes").integer() == 2);
    CHECK(summary.at("best").number() >= summary.at("median").number());
    CHECK(summary.at("median").number() >= summary.at("p10").number());
    CHECK(summary.at("p10").number() >= summary.at("minimum").number());
    CHECK_THROWS_AS(dotio::agent_settings(std::vector<std::uint64_t>{1}, 0, 1), std::invalid_argument);
    CHECK_THROWS_AS(dotio::agent_settings(std::vector<std::uint64_t>{1}, 1201, 1), std::invalid_argument);
}

TEST_CASE("flee outlives idle on EASY over eight seeds") {
    const std::vector<std::uint64_t> seeds{1, 2, 3, 4, 5, 6, 7, 8};
    const auto idle = episodes(dotio::AgentPolicy::idle, dotio::Difficulty::easy, seeds, 60, 4);
    const auto flee = episodes(dotio::AgentPolicy::flee, dotio::Difficulty::easy, seeds, 60, 4);
    CHECK(median_seconds(flee) > median_seconds(idle));
}
