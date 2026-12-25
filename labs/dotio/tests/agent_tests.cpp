#include "dotio/agent.h"
#include "dotio/control.h"
#include "dotio/ghost.h"
#include "dotio/replay.h"
#include "kinetra_lab/record.h"

#include <kinetra/control/episodes.h>
#include <kinetra/control/record.h>
#include <kinetra/control/value.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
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
        CHECK(dotio::read_rule_weights(text) ==
              dotio::committed_rule_weights(dotio::parse_difficulty(difficulty)));
    }
}

TEST_CASE("a policy is named idle, flee, rules or lookahead") {
    for (const auto policy : {dotio::AgentPolicy::idle, dotio::AgentPolicy::flee, dotio::AgentPolicy::rules,
                              dotio::AgentPolicy::lookahead})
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

TEST_CASE("an episode of each policy gives the same result from the same seed, on one thread or four" *
          doctest::test_suite("long")) {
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

TEST_CASE("an agent's episode record fixes the view and replays to the same fingerprints" *
          doctest::test_suite("long")) {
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

TEST_CASE("the replay of an episode opens in Dotio's replay window and plays to its end" *
          doctest::test_suite("long")) {
    const auto result = episodes(dotio::AgentPolicy::rules, dotio::Difficulty::legendary, {1005}, 20).front();
    auto opening = dotio::open_replay(dotio::watchable_replay(result, dotio::Difficulty::legendary));
    REQUIRE(opening.replay);
    CHECK(opening.replay->seed == 1005);
    CHECK(opening.replay->difficulty == dotio::Difficulty::legendary);
    dotio::ReplayPlayer player(std::move(*opening.replay));
    for (int frame = 0; frame < 100000 && !player.finished(); ++frame)
        player.step();
    CHECK(player.finished());
    CHECK_FALSE(player.divergence());
    CHECK(dotio::round_outcome(player.shown().simulation()).number("seconds") ==
          result.outcome.number("seconds"));
}

TEST_CASE(
    "a round with a hunter in it replays to its end, also after a jump back over its coming, and plays as "
    "the ghost of the best run (#479)" *
    doctest::test_suite("long")) {
    constexpr auto difficulty = dotio::Difficulty::medium;
    const double first = dotio::settings_for(difficulty).first_hunter_seconds;
    const auto results = episodes(dotio::AgentPolicy::rules, difficulty, {2001}, first + 5);
    const auto lasting = std::ranges::find_if(
        results, [first](const auto &each) { return *each.outcome.number("seconds") > first + 1; });
    REQUIRE(lasting != results.end());
    const auto text = dotio::watchable_replay(*lasting, difficulty);
    const auto opened = [&text] {
        auto opening = dotio::open_replay(text);
        REQUIRE(opening.replay);
        return std::move(*opening.replay);
    };
    dotio::ReplayPlayer player(opened());
    std::uint64_t called = 0, came = 0;
    const auto to_the_end = [&] {
        for (int frame = 0; frame < 100000 && !player.finished(); ++frame) {
            player.step();
            const auto &world = player.shown().simulation();
            if (!called && world.hunts().call())
                called = player.shown().ticks_total();
            if (!came && world.hunter())
                came = player.shown().ticks_total();
        }
        CHECK(player.finished());
        CHECK_FALSE(player.divergence());
    };
    to_the_end();
    REQUIRE(called > 0);
    CHECK(double(came - called) / 60 == doctest::Approx(12).epsilon(0.02));
    const auto fingerprint = player.shown().fingerprint();
    player.seek(called - 1);
    while (player.seeking())
        player.advance(0);
    CHECK_FALSE(player.shown().simulation().hunts().call());
    CHECK_FALSE(player.shown().simulation().hunter());
    to_the_end();
    CHECK(player.shown().fingerprint() == fingerprint);

    dotio::Ghost ghost;
    ghost.start(opened());
    dotio::Application beside(std::uint32_t(lasting->seed), dotio::Balance(difficulty));
    beside.simulation().set_after_death(dotio::AfterDeath::wait);
    beside.debug = beside.invulnerable = true;
    kinetra::Camera2D view;
    view.viewport = {1280, 720};
    while (beside.ticks_total() < came + 60) {
        beside.advance(1.0 / 60, {}, view);
        ghost.follow(beside);
    }
    CHECK(ghost.shown());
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

TEST_CASE("flee outlives idle on EASY over eight seeds" * doctest::test_suite("long")) {
    const std::vector<std::uint64_t> seeds{1, 2, 3, 4, 5, 6, 7, 8};
    const auto idle = episodes(dotio::AgentPolicy::idle, dotio::Difficulty::easy, seeds, 60, 4);
    const auto flee = episodes(dotio::AgentPolicy::flee, dotio::Difficulty::easy, seeds, 60, 4);
    CHECK(median_seconds(flee) > median_seconds(idle));
}

namespace {

dotio::RuleWeights still_weights() {
    dotio::RuleWeights weights;
    weights.momentum = 0;
    weights.crowd_push = 0;
    weights.enemy_push = 0;
    weights.kamikaze_push = 0;
    return weights;
}

dotio::AgentScore score_of(std::uint64_t seed, double seconds, bool capped) {
    return {.seed = seed, .seconds = seconds, .reason = capped ? "cap" : "arrow", .capped = capped};
}

}

TEST_CASE("the rules player aims where a bolt at bolt_speed meets a moving enemy, scaled by aim_lead") {
    auto weights = still_weights();
    const auto full = dotio::rule_turn(seen({enemy(5, 0, 0, 0.1f)}, {}), weights, {});
    REQUIRE(full.shoot);
    const float time = 5 / std::sqrt(0.25f * 0.25f - 0.1f * 0.1f);
    CHECK(full.shoot->x == doctest::Approx(5));
    CHECK(full.shoot->y == doctest::Approx(0.1 * time));
    CHECK(std::hypot(full.shoot->x, full.shoot->y) == doctest::Approx(0.25 * time));

    weights.aim_lead = 0.5f;
    const auto half = dotio::rule_turn(seen({enemy(5, 0, 0, 0.1f)}, {}), weights, {});
    REQUIRE(half.shoot);
    CHECK(half.shoot->x == doctest::Approx(5));
    CHECK(half.shoot->y == doctest::Approx(0.05 * time));
}

TEST_CASE("the rules player aims at the enemy its bolt reaches first, not the nearest one") {
    const auto turn =
        dotio::rule_turn(seen({enemy(6, 0, 0, 0), enemy(0, 7, 0, -0.3f)}, {}), still_weights(), {});
    REQUIRE(turn.shoot);
    const double time = 7 / (0.25 + 0.3);
    CHECK(turn.shoot->x == doctest::Approx(0));
    CHECK(turn.shoot->y == doctest::Approx(7 - 0.3 * time));
}

TEST_CASE("the rules player holds its fire at an enemy that outruns the bolt") {
    CHECK_FALSE(dotio::rule_turn(seen({enemy(4, 0, 1, 0)}, {}), still_weights(), {}).shoot);
    CHECK_FALSE(dotio::rule_turn(seen({}, {}), dotio::RuleWeights{}, {}).shoot);
}

TEST_CASE("a KAMIKAZE pushes the rules player away harder than a pursuer at the same distance") {
    dotio::RuleWeights weights;
    weights.momentum = 0;
    weights.urgency = 0.1f;
    weights.shot_range = 0;
    const auto pursuer = dotio::rule_turn(seen({enemy(3, 0, 0, 0)}, {}), weights, {});
    const auto kamikaze = dotio::rule_turn(seen({enemy(3, 0, 0, 0, "KAMIKAZE")}, {}), weights, {});
    CHECK(pursuer.go.x < 0);
    CHECK(pursuer.go.y == doctest::Approx(0));
    CHECK(kamikaze.go.x < pursuer.go.x);
    CHECK(kamikaze.go.y == doctest::Approx(0));
    CHECK(kamikaze.go.x >= -1);
}

TEST_CASE("an enemy beyond every reach does not move the rules player") {
    dotio::RuleWeights weights;
    weights.momentum = 0;
    const auto turn = dotio::rule_turn(seen({enemy(weights.crowd_reach + 1, 0, 0, 0)}, {}), weights, {});
    CHECK(turn.go == kinetra::Vec2{});
}

TEST_CASE("with no threat the rules player keeps its momentum, and stands when the push is under calm") {
    dotio::RuleWeights weights;
    weights.momentum = 0.2f;
    weights.urgency = 1;
    weights.calm = 0.05f;
    const auto kept = dotio::rule_turn(seen({}, {}), weights, {1, 0});
    CHECK(kept.go.x == doctest::Approx(0.2));
    CHECK(kept.go.y == doctest::Approx(0));
    weights.calm = 0.3f;
    CHECK(dotio::rule_turn(seen({}, {}), weights, {1, 0}).go == kinetra::Vec2{});
}

TEST_CASE("a turn stops the stick with go 0 0, aims again when the aim moves, and shoots without a go") {
    const dotio::AgentTurn aiming{.go = {0.5f, -1}, .shoot = kinetra::Vec2{3, 2}};
    CHECK(dotio::turn_lines({.go = {}, .shoot = kinetra::Vec2{3, 2}}, aiming) ==
          std::vector<std::string>{"go 0 0"});
    CHECK(dotio::turn_lines({.go = {0.5f, -1}, .shoot = kinetra::Vec2{4, 2}}, aiming) ==
          std::vector<std::string>{"shoot 4 2"});
    CHECK(dotio::turn_lines({.go = {}, .shoot = kinetra::Vec2{-1.5f, 0}}, std::nullopt) ==
          std::vector<std::string>{"shoot -1.5 0"});
    CHECK(dotio::turn_lines({.go = {}, .shoot = std::nullopt}, aiming) ==
          std::vector<std::string>{"go 0 0", "cease"});
}

TEST_CASE("rule weights refuse a weight that is not a number, and a file that is not an object") {
    auto fields = kinetra::parse_json(dotio::rule_weights_text({})).object();
    fields.front().value = std::string("9");
    CHECK_THROWS(dotio::read_rule_weights(kinetra::to_json(kinetra::ControlValue(std::move(fields)))));
    CHECK_THROWS(dotio::read_rule_weights("[1, 2]"));
    CHECK_THROWS(dotio::read_rule_weights(""));
    CHECK(dotio::read_rule_weights(dotio::rule_weights_text({})) == dotio::RuleWeights{});
}

TEST_CASE("a capped episode scores as the cap, and one that died keeps its reason") {
    kinetra::EpisodeResult capped{.seed = 7, .capped = true, .ticks = 600};
    capped.outcome.reason = "arrow";
    capped.outcome.numbers = {{"seconds", 10.0}, {"kills", 3.0}, {"counts", 1.0}};
    const auto score = dotio::agent_score(capped);
    CHECK(score.reason == "cap");
    CHECK(score.capped);
    CHECK(score.seconds == doctest::Approx(10));
    CHECK(score.kills == 3);
    CHECK(score.counts);
    CHECK(score.ticks == 600);

    kinetra::EpisodeResult died{.seed = 8};
    died.outcome.reason = "kamikaze";
    died.outcome.numbers = {{"seconds", 4.5}, {"counts", 0.0}};
    const auto lost = dotio::agent_score(died);
    CHECK(lost.reason == "kamikaze");
    CHECK_FALSE(lost.capped);
    CHECK_FALSE(lost.counts);
    CHECK(lost.kills == 0);
}

TEST_CASE("the summary's numbers and its best and worst seed follow the episodes' seconds") {
    const std::vector<dotio::AgentScore> scores{score_of(11, 5, false), score_of(12, 1, false),
                                                score_of(13, 3, false), score_of(14, 9, true),
                                                score_of(15, 7, false)};
    const auto summary = dotio::score_summary(scores, dotio::AgentPolicy::rules, dotio::Difficulty::hard, 9);
    CHECK(summary.at("policy").text() == "rules");
    CHECK(summary.at("difficulty").text() == "hard");
    CHECK(summary.at("episodes").integer() == 5);
    CHECK(summary.at("cap_seconds").number() == doctest::Approx(9));
    CHECK(summary.at("median").number() == doctest::Approx(5));
    CHECK(summary.at("p10").number() == doctest::Approx(1.8));
    CHECK(summary.at("minimum").number() == doctest::Approx(1));
    CHECK(summary.at("best").number() == doctest::Approx(9));
    CHECK(summary.at("mean").number() == doctest::Approx(5));
    CHECK(summary.at("capped").integer() == 1);
    CHECK(summary.at("best_seed").integer() == 14);
    CHECK(summary.at("worst_seed").integer() == 12);
    CHECK_THROWS_AS(dotio::score_summary({}, dotio::AgentPolicy::rules, dotio::Difficulty::hard, 9),
                    std::invalid_argument);
}

TEST_CASE("the settings cap an episode at the seconds asked, up to twenty minutes") {
    const std::vector<std::uint64_t> seeds{3, 4};
    const auto longest = dotio::agent_settings(seeds, 1200, 2, 9);
    CHECK(longest.tick_cap == 72000);
    CHECK(longest.decision_ticks == 9);
    CHECK(longest.jobs == 2);
    CHECK(longest.seeds == seeds);
    CHECK(longest.record);
    CHECK(dotio::agent_settings(seeds, 2.5, 1).tick_cap == 150);
    CHECK(dotio::agent_settings(seeds, 2.5, 1).decision_ticks == dotio::agent_decision_ticks);
    CHECK_THROWS_AS(dotio::agent_settings(seeds, -1, 1), std::invalid_argument);
    CHECK_THROWS_AS(dotio::agent_settings(seeds, std::nan(""), 1), std::invalid_argument);
}

TEST_CASE("a capped episode runs to the cap, and its record opens with the view") {
    const auto result = episodes(dotio::AgentPolicy::rules, dotio::Difficulty::easy, {1001}, 5).front();
    CHECK(result.capped);
    CHECK(result.ticks == 300);
    const auto score = dotio::agent_score(result);
    CHECK(score.reason == "cap");
    CHECK(score.seconds == doctest::Approx(5).epsilon(0.02));
    CHECK(score.counts);
    std::istringstream in(result.record);
    const auto record = kinetra::read_run_record(in, dotio::record_kind);
    REQUIRE_FALSE(record.commands.empty());
    CHECK(record.commands.front().line == "view " + std::string(dotio::agent_view));
}

TEST_CASE("the rules player outlives flee by half again on LEGENDARY over eight seeds" *
          doctest::test_suite("long")) {
    const std::vector<std::uint64_t> seeds{1001, 1002, 1003, 1004, 1005, 1006, 1007, 1008};
    const auto settings = dotio::agent_settings(seeds, 60, 4);
    const auto flee = episodes(dotio::AgentPolicy::flee, dotio::Difficulty::legendary, seeds, 60, 4);
    const auto rules = kinetra::run_episodes(
        dotio::dotio_episodes(dotio::Difficulty::legendary, dotio::AgentPolicy::rules),
        dotio::agent_policy(
            dotio::AgentPolicy::rules,
            dotio::read_rule_weights(file_text(std::string(DOTIO_AGENT_DIR) + "/weights-legendary.json"))),
        settings);
    CHECK(median_seconds(rules) > 1.5 * median_seconds(flee));
    int kills = 0;
    for (const auto &each : rules)
        kills += dotio::agent_score(each).kills;
    CHECK(kills > 0);
}

TEST_CASE("a cap under one tick or past what a replay holds is refused with its own reason") {
    const std::vector<std::uint64_t> seeds{3};
    CHECK(dotio::agent_settings(seeds, 0.02, 1).tick_cap == 1);
    CHECK_THROWS_WITH_AS(dotio::agent_settings(seeds, 0.001, 1), doctest::Contains("one tick or more"),
                         std::invalid_argument);
    CHECK_THROWS_WITH_AS(dotio::agent_settings(seeds, 0, 1), doctest::Contains("one tick or more"),
                         std::invalid_argument);
    CHECK_THROWS_WITH_AS(dotio::agent_settings(seeds, 1200.01, 1), doctest::Contains("a replay holds"),
                         std::invalid_argument);
    CHECK(dotio::agent_settings(seeds, double(dotio::agent_cap_seconds), 1).tick_cap <=
          dotio::replay_longest_ticks);
}

TEST_CASE("a replay that cannot be made is an error that names the seed") {
    kinetra::RunRecord header{
        .kind = std::string(dotio::record_kind), .version = dotio::record_version, .seed = 1005};
    std::ostringstream out;
    kinetra::write_run_record(out, header);
    const kinetra::EpisodeResult empty{.seed = 1005, .record = out.str()};
    CHECK_THROWS_WITH_AS(dotio::watchable_replay(empty, dotio::Difficulty::legendary),
                         doctest::Contains("No replay of seed 1005"), std::runtime_error);
}

TEST_CASE("a replay that diverges from its episode before the last frame is an error that names the frame" *
          doctest::test_suite("long")) {
    const auto result = episodes(dotio::AgentPolicy::rules, dotio::Difficulty::legendary, {1005}, 20).front();
    CHECK_NOTHROW(dotio::watchable_replay(result, dotio::Difficulty::legendary));
    std::istringstream in(result.record);
    auto record = kinetra::read_run_record(in, dotio::record_kind);
    REQUIRE(record.frames.size() >= 3);
    record.frames[record.frames.size() / 2].state.fingerprint ^= 1;
    std::ostringstream out;
    kinetra::write_run_record(out, record);
    auto diverged = result;
    diverged.record = out.str();
    CHECK_THROWS_WITH_AS(
        dotio::watchable_replay(diverged, dotio::Difficulty::legendary),
        doctest::Contains("No replay of seed 1005: the replay diverged from the episode at frame " +
                          std::to_string(record.frames[record.frames.size() / 2].frame) + " (fingerprint)"),
        std::runtime_error);
}

TEST_CASE("a replay that ends another round than the episode scored is an error" *
          doctest::test_suite("long")) {
    auto result = episodes(dotio::AgentPolicy::rules, dotio::Difficulty::legendary, {1005}, 20).front();
    for (auto &each : result.outcome.numbers)
        if (each.name == "seconds")
            each.value += 1;
    CHECK_THROWS_WITH_AS(dotio::watchable_replay(result, dotio::Difficulty::legendary),
                         doctest::Contains("No replay of seed 1005: the replay ended another round"),
                         std::runtime_error);
}

TEST_CASE("a round still running counts until it uses invulnerability or a balance change") {
    dotio::ControlledRun clean(1001, dotio::Difficulty::easy);
    for (int frame = 0; frame < 30; ++frame)
        clean.frame();
    const auto open = dotio::round_outcome(clean.application().simulation());
    REQUIRE_FALSE(open.ended);
    CHECK(open.number("counts").value_or(-1) == 1);

    dotio::ControlledRun shielded(1001, dotio::Difficulty::easy);
    shielded.application().debug = true;
    shielded.application().invulnerable = true;
    shielded.frame();
    shielded.application().debug = false;
    shielded.application().invulnerable = false;
    shielded.frame();
    CHECK(dotio::round_outcome(shielded.application().simulation()).number("counts").value_or(-1) == 0);

    dotio::ControlledRun tuned(1001, dotio::Difficulty::easy);
    tuned.frame();
    tuned.application().simulation().settings().enemy_hits += 1;
    CHECK(dotio::round_outcome(tuned.application().simulation()).number("counts").value_or(-1) == 0);
    tuned.application().simulation().end_round(dotio::DeathCause::arrow, {});
    const auto ended = dotio::round_outcome(tuned.application().simulation());
    REQUIRE(ended.ended);
    CHECK(ended.number("counts").value_or(-1) == 0);
}

namespace {

dotio::AgentTraining short_training(unsigned jobs) {
    return {.difficulty = dotio::Difficulty::legendary,
            .seeds = {1, 2},
            .cap_seconds = 8,
            .generations = 2,
            .population = 4,
            .step = 0.2,
            .search_seed = 7,
            .jobs = jobs,
            .start = {}};
}

}

TEST_CASE("a point of rule weights is each weight over its most, and a point outside the cube is clamped") {
    const dotio::RuleWeights weights;
    const auto point = dotio::rule_weights_point(weights);
    REQUIRE(point.size() == dotio::rule_weight_fields.size());
    const auto back = dotio::rule_weights_at(point);
    for (std::size_t i = 0; i < point.size(); ++i) {
        const auto &field = dotio::rule_weight_fields[i];
        CHECK(point[i] > 0);
        CHECK(point[i] < 1);
        CHECK(back.*(field.member) == doctest::Approx(weights.*(field.member)));
    }
    std::vector<double> outside(point.size(), 2.0);
    outside.front() = -1;
    const auto clamped = dotio::rule_weights_at(outside);
    CHECK(clamped.*(dotio::rule_weight_fields.front().member) == 0);
    CHECK(clamped.*(dotio::rule_weight_fields.back().member) == dotio::rule_weight_fields.back().most);
    CHECK_THROWS_WITH_AS(dotio::rule_weights_at(std::vector<double>(3, 0.5)), doctest::Contains("not 3"),
                         std::invalid_argument);
}

TEST_CASE("a weights file reads back the weights it was written from") {
    dotio::RuleWeights weights;
    weights.arrow_side = 0.123f;
    weights.shot_range = 17.25f;
    const auto text = dotio::rule_weights_file(weights);
    CHECK(text.front() == '{');
    CHECK(text.back() == '\n');
    CHECK(dotio::read_rule_weights(text) == weights);
}

TEST_CASE(
    "training gives the same weights from the same settings, on one thread or two, and never loses ground" *
    doctest::test_suite("long")) {
    std::vector<dotio::TrainingGeneration> seen;
    const auto one =
        dotio::train_rule_weights(short_training(1), [&seen](const auto &each) { seen.push_back(each); });
    const auto two = dotio::train_rule_weights(short_training(2));
    CHECK(one.weights == two.weights);
    CHECK(one.mean_seconds == two.mean_seconds);
    CHECK(one.generations == 2);
    CHECK(one.evaluations == 8);
    CHECK(one.stop == "generations");
    CHECK(one.mean_seconds >= one.start_mean_seconds);
    CHECK(one.start_mean_seconds == dotio::training_mean_seconds(short_training(1), {}));
    CHECK(one.mean_seconds == dotio::training_mean_seconds(short_training(1), one.weights));
    REQUIRE(seen.size() == 2);
    CHECK(seen[0].generation == 1);
    CHECK(seen[1].best_mean >= seen[0].best_mean);
    CHECK(seen[1].generation_best >= seen[1].generation_median);
    CHECK(one.best_candidate_mean_seconds == seen[1].best_mean);
    CHECK(one.best_candidate_mean_seconds >= one.start_mean_seconds);
    const auto line = kinetra::to_json(dotio::generation_value(seen[1], dotio::Difficulty::legendary));
    CHECK(line.find("\"generation\":2,") != std::string::npos);
    CHECK(dotio::read_rule_weights(kinetra::to_json(kinetra::parse_json(line).at("best"))) == seen[1].best);
}

TEST_CASE("training refuses no seeds and no generations") {
    auto none = short_training(1);
    none.seeds.clear();
    CHECK_THROWS_WITH_AS(dotio::train_rule_weights(none), doctest::Contains("one seed"),
                         std::invalid_argument);
    auto idle = short_training(1);
    idle.generations = 0;
    CHECK_THROWS_WITH_AS(dotio::train_rule_weights(idle), doctest::Contains("one generation"),
                         std::invalid_argument);
}

TEST_CASE(
    "the recorded check table names every difficulty on the four check seeds, and one that looks ahead") {
    const auto lines = dotio::committed_check_lines();
    const auto ruled = dotio::difficulty_count * dotio::agent_check_seeds.size();
    REQUIRE(lines.size() == ruled + 1);
    CHECK(kinetra::parse_json(lines.back()).at("policy").text() == "lookahead");
    CHECK(kinetra::parse_json(lines.back()).at("ticks").integer() ==
          std::int64_t(dotio::agent_check_lookahead_seconds * 60));
    for (std::size_t i = 0; i < ruled; ++i) {
        const auto value = kinetra::parse_json(lines[i]);
        const auto difficulty = static_cast<dotio::Difficulty>(i / dotio::agent_check_seeds.size());
        CHECK(value.at("difficulty").text() == dotio::difficulty_word(difficulty));
        CHECK(std::uint64_t(value.at("seed").integer()) ==
              dotio::agent_check_seeds[i % dotio::agent_check_seeds.size()]);
        CHECK(value.at("policy").text() == "rules");
    }
}

TEST_CASE("a wall within wall_reach pushes the rules player away from it, one beyond does not") {
    auto weights = still_weights();
    weights.calm = 0;
    const auto with_wall = [](double x) {
        auto value = seen({}, {});
        auto object = value.object();
        object.push_back({"walls", kinetra::ControlArray{kinetra::ControlObject{{"x", x}, {"y", 0.0}}}});
        return kinetra::ControlValue(std::move(object));
    };
    const auto near = dotio::rule_turn(with_wall(1.5), weights, {});
    CHECK(near.go.x < 0);
    CHECK(near.go.y == 0);
    CHECK(dotio::rule_turn(with_wall(double(weights.wall_reach) + 0.5), weights, {}).go == kinetra::Vec2{});
    weights.wall_push = 0;
    CHECK(dotio::rule_turn(with_wall(1.5), weights, {}).go == kinetra::Vec2{});
}

namespace {

kinetra::ControlValue seen_with_walls(kinetra::ControlArray enemies, kinetra::ControlArray walls) {
    auto object = seen(std::move(enemies), {}).object();
    object.push_back({"walls", std::move(walls)});
    return kinetra::ControlValue(std::move(object));
}

kinetra::ControlValue wall_at(double x, double y) {
    return kinetra::ControlObject{{"x", x}, {"y", y}};
}

}

TEST_CASE("the committed weights of every difficulty lie inside the search's cube, so their point gives them "
          "back") {
    for (std::size_t each = 0; each < dotio::difficulty_count; ++each) {
        const auto difficulty = static_cast<dotio::Difficulty>(each);
        CAPTURE(dotio::difficulty_word(difficulty));
        const auto weights = dotio::committed_rule_weights(difficulty);
        const auto back = dotio::rule_weights_at(dotio::rule_weights_point(weights));
        for (const auto &field : dotio::rule_weight_fields) {
            CAPTURE(field.name);
            CHECK(weights.*(field.member) >= 0);
            CHECK(weights.*(field.member) <= field.most);
            CHECK(back.*(field.member) == doctest::Approx(weights.*(field.member)));
        }
    }
}

TEST_CASE("a wall at exactly wall_reach still pushes the rules player, and a wall under it is ignored") {
    auto weights = still_weights();
    weights.calm = 0;
    const auto edge =
        dotio::rule_turn(seen_with_walls({}, {wall_at(0, double(weights.wall_reach))}), weights, {});
    CHECK(edge.go.x == 0);
    CHECK(edge.go.y < 0);

    weights.enemy_push = 1;
    const kinetra::ControlArray enemies{enemy(3, 0, 0, 0)};
    const auto alone = dotio::rule_turn(seen_with_walls(enemies, {}), weights, {});
    REQUIRE(alone.go.x < 0);
    const auto under = dotio::rule_turn(seen_with_walls(enemies, {wall_at(0, 0)}), weights, {});
    CHECK(under == alone);
}

TEST_CASE("of two walls on either side, the nearer one pushes the rules player harder") {
    auto weights = still_weights();
    weights.calm = 0;
    const auto turn = dotio::rule_turn(seen_with_walls({}, {wall_at(1, 0), wall_at(-2, 0)}), weights, {});
    CHECK(turn.go.x < 0);
    CHECK(turn.go.y == 0);
    const auto even = dotio::rule_turn(seen_with_walls({}, {wall_at(2, 0), wall_at(-2, 0)}), weights, {});
    CHECK(even.go == kinetra::Vec2{});
}

TEST_CASE("an observation without walls turns as one that sees no walls") {
    auto weights = still_weights();
    weights.enemy_push = 1;
    const kinetra::ControlArray enemies{enemy(3, 1, 0, 0)};
    const auto without = seen(enemies, {});
    REQUIRE(without.find("walls") == nullptr);
    CHECK(dotio::rule_turn(without, weights, {}) ==
          dotio::rule_turn(seen_with_walls(enemies, {}), weights, {}));
}

namespace {

kinetra::ControlValue with(const kinetra::ControlValue &value, kinetra::ControlObject more) {
    auto fields = value.object();
    for (auto &field : more)
        fields.push_back(std::move(field));
    return kinetra::ControlValue(std::move(fields));
}

kinetra::ControlValue seen_as(kinetra::ControlArray enemies, kinetra::ControlObject player,
                              kinetra::ControlArray spots = {}) {
    const auto me = with(body(0, 0, 0, 0), std::move(player));
    return kinetra::ControlObject{{"player", with(me, {{"bolt_speed", 0.25}})},
                                  {"enemies", std::move(enemies)},
                                  {"arrows", kinetra::ControlArray{}},
                                  {"spots", std::move(spots)}};
}

kinetra::ControlValue spot_at(double x, double y, int watchers) {
    return kinetra::ControlObject{{"x", x}, {"y", y}, {"watchers", watchers}};
}

}

TEST_CASE("the rules player holds its fire at an enemy behind a wall, unless it is within blind_range") {
    dotio::RuleWeights weights;
    weights.blind_range = 0;
    const auto hidden = with(enemy(4, 0, 0, 0), {{"sight", false}});
    CHECK_FALSE(dotio::rule_turn(seen({hidden}, {}), weights, {}).shoot);
    CHECK(dotio::rule_turn(seen({with(enemy(4, 0, 0, 0), {{"sight", true}})}, {}), weights, {}).shoot);
    weights.blind_range = 5;
    CHECK(dotio::rule_turn(seen({hidden}, {}), weights, {}).shoot);
}

TEST_CASE("the rules player prefers a wounded enemy over a nearer healthy one, by wounded_first") {
    dotio::RuleWeights weights;
    const kinetra::ControlArray enemies{with(enemy(4, 0, 0, 0), {{"hits", 4}}),
                                        with(enemy(0, 6, 0, 0), {{"hits", 1}})};
    weights.wounded_first = 1;
    const auto wounded = dotio::rule_turn(seen(enemies, {}), weights, {});
    REQUIRE(wounded.shoot);
    CHECK(wounded.shoot->y == doctest::Approx(6));
    weights.wounded_first = 0;
    const auto nearest = dotio::rule_turn(seen(enemies, {}), weights, {});
    REQUIRE(nearest.shoot);
    CHECK(nearest.shoot->x == doctest::Approx(4));
}

TEST_CASE("under mana_reserve the rules player only takes a finishing shot") {
    dotio::RuleWeights weights;
    weights.mana_reserve = 30;
    const auto turn = [&](double mana, int hits) {
        return dotio::rule_turn(
            seen_as({with(enemy(4, 0, 0, 0), {{"hits", hits}})}, {{"mana", mana}, {"max_mana", 100}}),
            weights, {});
    };
    CHECK_FALSE(turn(29, 2).shoot);
    CHECK(turn(29, 1).shoot);
    CHECK(turn(30, 2).shoot);
}

TEST_CASE("the rules player steps to the spot fewer enemies watch, more so with little mana") {
    auto weights = still_weights();
    weights.urgency = 0.1f;
    weights.crowd_reach = 0;
    weights.enemy_reach = 0;
    weights.cover_push = 1;
    weights.cover_low = 2;
    const auto turn = [&](double mana, int watchers) {
        return dotio::rule_turn(
            seen_as({enemy(20, 0, 0, 0)}, {{"mana", mana}, {"max_mana", 100}}, {spot_at(0, 4, watchers)}),
            weights, {});
    };
    CHECK(turn(100, 0).go.y == doctest::Approx(0.1));
    CHECK(turn(0, 0).go.y == doctest::Approx(0.3));
    CHECK(turn(100, 1).go == kinetra::Vec2{});
}

TEST_CASE("a hurt rules player goes to a RECOVER enemy, a healthy one does not") {
    auto weights = still_weights();
    weights.urgency = 0.1f;
    weights.crowd_reach = 0;
    weights.enemy_reach = 0;
    weights.recover_pull = 10;
    const auto turn = [&](double health, const std::string &state) {
        return dotio::rule_turn(
            seen_as({enemy(5, 0, 0, 0, state)}, {{"health", health}, {"max_health", 100}}), weights, {});
    };
    CHECK(turn(50, "RECOVER").go.x == doctest::Approx(0.1));
    CHECK(turn(100, "RECOVER").go == kinetra::Vec2{});
    CHECK(turn(50, "PURSUE").go == kinetra::Vec2{});
}

namespace {

kinetra::ControlValue shot_at(kinetra::ControlArray arrows, kinetra::ControlArray spots) {
    const auto me = with(body(0, 0, 0, 0), {{"bolt_speed", 0.25}, {"top_speed", 0.16}, {"settle_ticks", 4}});
    return kinetra::ControlObject{{"player", me},
                                  {"enemies", kinetra::ControlArray{}},
                                  {"arrows", std::move(arrows)},
                                  {"spots", std::move(spots)}};
}

dotio::RuleWeights only_paths() {
    auto weights = still_weights();
    weights.arrow_push = 0;
    return weights;
}

}

TEST_CASE("the rules player leaves an arrow's path towards the side that is open") {
    const auto arrow = body(-12, 0, 0.68f, 0);
    const auto up = dotio::rule_turn(shot_at({arrow}, {spot_at(0, 4, 0)}), only_paths(), {});
    CHECK(up.go.x == doctest::Approx(0));
    CHECK(up.go.y == doctest::Approx(1));
    const auto down =
        dotio::rule_turn(shot_at({arrow}, {spot_at(0, -4, 0), spot_at(4, 0, 0)}), only_paths(), {});
    CHECK(down.go.y == doctest::Approx(-1));
}

TEST_CASE("the rules player stands while no arrow's path meets it, and with nowhere to go") {
    const kinetra::ControlArray open{spot_at(0, 4, 0), spot_at(0, -4, 0)};
    CHECK(dotio::rule_turn(shot_at({body(-12, 3, 0.68f, 0)}, open), only_paths(), {}).go == kinetra::Vec2{});
    CHECK(dotio::rule_turn(shot_at({body(-12, 0, -0.68f, 0)}, open), only_paths(), {}).go == kinetra::Vec2{});
    CHECK(dotio::rule_turn(shot_at({body(-12, 0, 0.68f, 0)}, {}), only_paths(), {}).go == kinetra::Vec2{});
}

TEST_CASE("without path_push the rules player does not weigh its directions") {
    auto weights = only_paths();
    weights.path_push = 0;
    const auto turn = dotio::rule_turn(shot_at({body(-12, 0, 0.68f, 0)}, {spot_at(0, 4, 0)}), weights, {});
    CHECK(turn.go == kinetra::Vec2{});
}

TEST_CASE("a diagonal way out holds the stick in its corner, where Dotio's player is at top speed") {
    const auto side = std::sqrt(0.5);
    const auto turn = dotio::rule_turn(shot_at({body(-12, 0, 0.68f, 0)}, {spot_at(4 * side, 4 * side, 0)}),
                                       only_paths(), {});
    CHECK(turn.go.x == doctest::Approx(1));
    CHECK(turn.go.y == doctest::Approx(1));
}

namespace {

kinetra::ControlValue round_state(double health, double mana, int kills, bool over) {
    return kinetra::ControlObject{{"player", kinetra::ControlObject{{"health", health},
                                                                    {"max_health", 100.0},
                                                                    {"mana", mana},
                                                                    {"max_mana", 100.0}}},
                                  {"round", kinetra::ControlObject{{"kills", kills}, {"over", over}}}};
}

kinetra::ControlValue sighted(float x, float y, bool sight) {
    auto fields = enemy(x, y, 0, 0).object();
    fields.push_back({"sight", sight});
    return kinetra::ControlValue(std::move(fields));
}

}

TEST_CASE("a future is worth more alive than dead, later than sooner, and with more health, mana and kills") {
    const dotio::LookAhead look;
    const auto now = round_state(50, 50, 4, false);
    const auto worth = [&](const kinetra::ControlValue &after, std::uint64_t ticks) {
        return dotio::branch_worth(now, after, ticks, look);
    };
    const auto all = look.horizon_ticks;
    CHECK(worth(round_state(1, 0, 4, false), all) > worth(round_state(0, 100, 9, true), all));
    CHECK(worth(round_state(0, 0, 4, true), all / 2) > worth(round_state(0, 0, 4, true), all / 3));
    const auto plain = worth(round_state(50, 50, 4, false), all);
    CHECK(worth(round_state(60, 50, 4, false), all) > plain);
    CHECK(worth(round_state(50, 60, 4, false), all) > plain);
    CHECK(worth(round_state(50, 50, 5, false), all) > plain);
}

TEST_CASE("the tried moves are standing still and the eight directions at full stick") {
    const auto moves = dotio::tried_moves();
    REQUIRE(moves.size() == 9);
    CHECK(moves.front() == kinetra::Vec2{});
    for (std::size_t i = 1; i < moves.size(); ++i)
        CHECK(std::max(std::abs(moves[i].x), std::abs(moves[i].y)) == doctest::Approx(1));
}

TEST_CASE("the tried shots are at the enemies in sight, the soonest hit first, up to the number asked") {
    const auto view =
        seen({sighted(6, 0, true), sighted(1, 0, false), sighted(0, 3, true), sighted(-9, 0, true)}, {});
    const auto aims = dotio::tried_shots(view, 2);
    REQUIRE(aims.size() == 2);
    CHECK(aims[0].y == doctest::Approx(3));
    CHECK(aims[1].x == doctest::Approx(6));
    CHECK(dotio::tried_shots(view, 9).size() == 3);
    CHECK(dotio::tried_shots(view, 0).empty());
}

TEST_CASE("a player that looks ahead plays the same round on one thread or two, and its record replays" *
          doctest::test_suite("long")) {
    const auto one = episodes(dotio::AgentPolicy::lookahead, dotio::Difficulty::legendary, {5, 6}, 3);
    CHECK(episodes(dotio::AgentPolicy::lookahead, dotio::Difficulty::legendary, {5, 6}, 3, 2) == one);
    REQUIRE(one[0].ticks == 180);
    CHECK_FALSE(dotio::watchable_replay(one[0], dotio::Difficulty::legendary).empty());
}

TEST_CASE("looking ahead without dice, a move or a horizon is refused") {
    for (const auto &look : {dotio::LookAhead{.dice = 0}, dotio::LookAhead{.hold_ticks = 0},
                             dotio::LookAhead{.horizon_ticks = 0}}) {
        const auto seeds = std::vector<std::uint64_t>{1};
        CHECK_THROWS_AS(kinetra::run_episodes(
                            dotio::dotio_episodes(dotio::Difficulty::easy, dotio::AgentPolicy::lookahead),
                            dotio::agent_policy(dotio::AgentPolicy::lookahead, {}, look),
                            dotio::agent_settings(seeds, 1, 1)),
                        std::invalid_argument);
    }
}

namespace {

struct ToyLife {
    kinetra::Vec2 go{};
    std::optional<kinetra::Vec2> aim{};
    std::uint64_t tick{};
};

struct ToyFirst {
    kinetra::Vec2 go{};
    std::optional<kinetra::Vec2> aim{};
};

struct ToyState {
    double health = 50;
    double mana = 50;
    int kills{};
    bool over{};
};

using ToyFuture = std::function<ToyState(const ToyFirst &first, std::uint64_t tick, std::uint64_t dice)>;

class ToyRound final : public kinetra::EpisodeChannel {
  public:
    ToyRound(ToyFuture future, kinetra::ControlArray enemies, ToyLife life = {}, std::uint64_t dice = 0)
        : future_(std::move(future)), enemies_(std::move(enemies)), life_(life), dice_(dice) {}

    std::string execute(std::string_view line) override {
        std::istringstream words{std::string(line)};
        std::string command;
        words >> command;
        if (command == "go")
            words >> life_.go.x >> life_.go.y;
        else if (command == "shoot")
            words >> life_.aim.emplace().x >> life_.aim->y;
        else if (command == "cease")
            life_.aim.reset();
        else if (command == "step")
            step(words);
        else
            throw std::runtime_error("no such command in the toy round: " + command);
        return R"({"ok":true})";
    }
    kinetra::ControlValue query(std::string_view) const override {
        const auto now = first_ ? future_(*first_, life_.tick, dice_) : ToyState{};
        const auto state = round_state(now.health, now.mana, now.kills, now.over);
        return kinetra::ControlObject{
            {"player", with(body(0, 0, 0, 0), with(state.at("player"), {{"bolt_speed", 0.25}}).object())},
            {"enemies", enemies_},
            {"arrows", kinetra::ControlArray{}},
            {"round", state.at("round")}};
    }
    std::uint64_t seed() const override { return 1; }
    std::uint64_t tick() const override { return life_.tick; }
    std::unique_ptr<kinetra::EpisodeChannel> branch(std::uint64_t dice) const override {
        auto made = std::make_unique<ToyRound>(future_, enemies_, life_, dice);
        made->steps_ = std::make_shared<std::vector<std::uint64_t>>();
        branches_->push_back(made->steps_);
        return made;
    }

    const std::vector<std::shared_ptr<std::vector<std::uint64_t>>> &branches() const { return *branches_; }

  private:
    void step(std::istringstream &words) {
        std::uint64_t ticks{};
        words >> ticks;
        if (!first_)
            first_ = ToyFirst{life_.go, life_.aim};
        life_.tick += ticks;
        steps_->push_back(ticks);
    }

    using Steps = std::shared_ptr<std::vector<std::uint64_t>>;
    ToyFuture future_;
    kinetra::ControlArray enemies_;
    ToyLife life_;
    std::uint64_t dice_;
    std::optional<ToyFirst> first_{};
    Steps steps_ = std::make_shared<std::vector<std::uint64_t>>();
    std::shared_ptr<std::vector<Steps>> branches_ = std::make_shared<std::vector<Steps>>();
};

dotio::AgentTurn looked(const ToyRound &round, const std::vector<std::uint64_t> &dice = {1},
                        const dotio::LookAhead &look = {},
                        const std::optional<dotio::AgentTurn> &held = std::nullopt) {
    return dotio::look_ahead_turn(round, round.query("observe"), still_weights(), held, look, dice);
}

constexpr kinetra::Vec2 east{1, 0}, west{-1, 0};

}

TEST_CASE("looking ahead takes the one move of the nine that survives") {
    for (const auto way_out : dotio::tried_moves()) {
        CAPTURE(way_out.x);
        CAPTURE(way_out.y);
        const ToyRound round([way_out](const ToyFirst &first, std::uint64_t,
                                       std::uint64_t) { return ToyState{.over = first.go != way_out}; },
                             {});
        CHECK(looked(round).go == way_out);
    }
}

TEST_CASE("looking ahead weighs a move over every future it was given dice for") {
    const ToyRound round(
        [](const ToyFirst &first, std::uint64_t, std::uint64_t dice) {
            if (first.go == east)
                return ToyState{.health = 100, .mana = 100, .over = dice == 2};
            return first.go == west ? ToyState{.health = 60} : ToyState{.over = true};
        },
        {});
    CHECK(looked(round, {1}).go == east);
    CHECK(looked(round, {1, 2}).go == west);
    CHECK(looked(round, {2, 1}).go == west);
}

TEST_CASE("looking ahead plays each future to its horizon and no further, the tried move held first") {
    struct Lengths {
        std::uint64_t hold, horizon;
        std::vector<std::uint64_t> steps;
    };
    for (const auto &each : {Lengths{6, 60, std::vector<std::uint64_t>(10, 6)}, Lengths{6, 20, {6, 6, 6, 2}},
                             Lengths{30, 10, {10}}, Lengths{1, 1, {1}}, Lengths{12, 18, {12, 6}},
                             Lengths{12, 42, {12, 12, 12, 6}}, Lengths{3, 10, {3, 3, 3, 1}}}) {
        CAPTURE(each.hold);
        CAPTURE(each.horizon);
        const ToyRound round([](const ToyFirst &, std::uint64_t, std::uint64_t) { return ToyState{}; }, {});
        looked(round, {1}, {.hold_ticks = each.hold, .horizon_ticks = each.horizon});
        REQUIRE(round.branches().size() >= dotio::tried_moves().size());
        for (const auto &steps : round.branches())
            CHECK(*steps == each.steps);
    }
}

TEST_CASE(
    "when every future is lost, looking ahead takes the one that lives longest and counts no next life") {
    const ToyRound round(
        [](const ToyFirst &first, std::uint64_t tick, std::uint64_t) {
            const bool over = tick >= (first.go == east ? 48u : 12u);
            return ToyState{.health = over ? 100. : 50., .kills = over ? 9 : 0, .over = over};
        },
        {});
    CHECK(looked(round).go == east);
    for (const auto &steps : round.branches()) {
        std::uint64_t lived = 0;
        for (const auto ticks : *steps)
            lived += ticks;
        CHECK((lived == 12 || lived == 48));
    }
}

TEST_CASE("looking ahead starts each future from what the player holds, and lets go of it") {
    const dotio::AgentTurn held{.go = east, .shoot = kinetra::Vec2{3, 3}};
    for (const auto way_out : {east, west, kinetra::Vec2{}}) {
        CAPTURE(way_out.x);
        const ToyRound round(
            [way_out](const ToyFirst &first, std::uint64_t, std::uint64_t) {
                return ToyState{.over = first.go != way_out || first.aim.has_value()};
            },
            {}, {.go = held.go, .aim = held.shoot});
        const auto turn = looked(round, {1}, {}, held);
        CHECK(turn.go == way_out);
        CHECK_FALSE(turn.shoot);
    }
}

TEST_CASE("looking ahead holds its fire where the shot is not worth its mana, and shoots who it can kill") {
    const kinetra::ControlArray enemies{sighted(3, 0, true), sighted(0, 5, true)};
    const ToyRound costly([](const ToyFirst &first, std::uint64_t,
                             std::uint64_t) { return ToyState{.mana = first.aim ? 40. : 50.}; },
                          enemies);
    CHECK_FALSE(looked(costly).shoot);

    const ToyRound second(
        [](const ToyFirst &first, std::uint64_t, std::uint64_t) {
            return ToyState{.kills = first.aim && first.aim->y > 4 ? 1 : 0};
        },
        enemies);
    const auto turn = looked(second);
    REQUIRE(turn.shoot);
    CHECK(turn.shoot->x == doctest::Approx(0));
    CHECK(turn.shoot->y == doctest::Approx(5));
}

TEST_CASE("the rules player does not run into an arrow's path that misses it where it stands") {
    auto weights = only_paths();
    weights.momentum = 1;
    weights.urgency = 1;
    weights.calm = 0;
    const auto turn = [&](kinetra::ControlArray arrows) {
        return dotio::rule_turn(shot_at(std::move(arrows), {spot_at(4, 0, 0)}), weights, east);
    };
    CHECK(turn({}).go == east);
    CHECK(turn({body(2.56f, 12.8f, 0, -0.64f)}).go == kinetra::Vec2{});
}

TEST_CASE("the rules player takes no cover from an enemy that stands frozen") {
    auto weights = still_weights();
    weights.urgency = 0.1f;
    weights.crowd_reach = 0;
    weights.enemy_reach = 0;
    weights.cover_push = 1;
    const auto turn = [&](bool frozen) {
        return dotio::rule_turn(seen_as({with(enemy(20, 0, 0, 0), {{"sight", true}, {"frozen", frozen}})},
                                        {{"mana", 100}, {"max_mana", 100}}, {spot_at(0, 4, 0)}),
                                weights, {});
    };
    CHECK(turn(false).go.y == doctest::Approx(0.1));
    CHECK(turn(true).go == kinetra::Vec2{});
}
