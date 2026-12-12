// Dotio's balance as a scene file (dotio/presentation/balance_file.h): every built-in balance
// round-trips unchanged, every limit of dotio::validate() is a problem naming its field, an unknown
// name is a problem, and a missing field takes its base difficulty's value. Without a window.
#include "dotio/application.h"
#include "dotio/presentation/balance_file.h"
#include "dotio/presentation/session.h"

#include "kinetra_lab/scene_file.h"
#include "kinetra_lab/storage.h"

#include <doctest/doctest.h>

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

using dotio::Balance;
using dotio::Difficulty;
using kinetra_lab::SceneProblem;

/// The text of a balance file whose data is the default MEDIUM balance's, with `path` (a JSON
/// pointer below `data`) set to `value`.
std::string medium_with(const std::string &path, const nlohmann::json &value) {
    auto data = dotio::balance_data(Balance(Difficulty::medium));
    data[nlohmann::json::json_pointer(path)] = value;
    return kinetra_lab::encode_scene(dotio::balance_format, dotio::balance_version, "Changed", "", data);
}

/// The problems of the MEDIUM balance with `path` set to `value`.
std::vector<SceneProblem> problems_with(const std::string &path, const nlohmann::json &value) {
    return dotio::read_balance(medium_with(path, value)).problems;
}

} // namespace

TEST_CASE("Every built-in balance written and read back is the same balance") {
    for (const auto difficulty : {Difficulty::easy, Difficulty::medium, Difficulty::hard}) {
        CAPTURE(static_cast<int>(difficulty));
        const Balance balance(difficulty);
        const auto decoded = dotio::read_balance(dotio::balance_file(balance, "Built-in", "As shipped"));
        CHECK(decoded.problems.empty());
        CHECK(decoded.playable());
        CHECK(decoded.name == "Built-in");
        CHECK(decoded.summary == "As shipped");
        CHECK(decoded.balance.difficulty == difficulty);
        CHECK(decoded.balance.settings == balance.settings);
        CHECK(decoded.balance.tuning == balance.tuning);
    }
}

TEST_CASE("A changed balance round-trips, every tuning value included") {
    Balance balance(Difficulty::hard);
    balance.settings.active_spawn_limit = 30;
    balance.settings.movement_multiplier = 1.37f;
    balance.settings.projectile_speed = 0.1f;
    balance.tuning.wander = dotio::WanderMode::path;
    balance.tuning.wander_force = 0.3f;
    balance.tuning.attack_force = 2.9f;
    balance.tuning.pursue_force = 0;
    balance.tuning.recover_force = 3;
    balance.tuning.kamikaze_force = 1.234567f;
    balance.tuning.strength = dotio::max_strength;
    const auto decoded = dotio::read_balance(dotio::balance_file(balance, "Mine"));
    CHECK(decoded.problems.empty());
    CHECK(decoded.balance.settings == balance.settings);
    CHECK(decoded.balance.tuning == balance.tuning);
}

TEST_CASE("A balance file writes floats as their shortest decimal") {
    const auto text = dotio::balance_file(Balance(Difficulty::medium), "Medium");
    CHECK(text.find("\"movementMultiplier\": 1.0") != std::string::npos);
    CHECK(text.find("\"prediction\": 0.8,") != std::string::npos);
    CHECK(text.find("\"attack\": 0.85,") != std::string::npos);
    CHECK(text.find("\"format\": \"dotio.balance\"") != std::string::npos);
}

TEST_CASE("A missing field takes its base difficulty's value") {
    const auto decoded = dotio::read_balance(
        R"({"format": "dotio.balance", "version": 1, "name": "Fewer", "data": {"base": "hard",
            "settings": {"activeSpawnLimit": 4}}})");
    CHECK(decoded.problems.empty());
    auto expected = Balance(Difficulty::hard);
    expected.settings.active_spawn_limit = 4;
    CHECK(decoded.balance.difficulty == Difficulty::hard);
    CHECK(decoded.balance.settings == expected.settings);
    CHECK(decoded.balance.tuning == dotio::EnemyTuning{});

    const auto empty =
        dotio::read_balance(R"({"format": "dotio.balance", "version": 1, "name": "Empty", "data": {}})");
    CHECK(empty.problems.empty());
    CHECK(empty.balance.difficulty == Difficulty::medium);
    CHECK(empty.balance.settings == Balance(Difficulty::medium).settings);
}

TEST_CASE("Every value out of validate's range is a problem naming its field") {
    struct Case {
        const char *path;
        nlohmann::json value;
        SceneProblem problem;
    };
    const std::vector<Case> cases{
        {"/settings/activeSpawnLimit", -1, {"/data/settings/activeSpawnLimit", "-1 is below 0"}},
        {"/settings/spawnRateMultiplier", -0.5, {"/data/settings/spawnRateMultiplier", "-0.5 is below 0"}},
        {"/settings/crowdLoadMultiplier", -1, {"/data/settings/crowdLoadMultiplier", "-1 is below 0"}},
        {"/settings/spawnSpacing", -10, {"/data/settings/spawnSpacing", "-10 is below 0"}},
        {"/settings/movementMultiplier", 9, {"/data/settings/movementMultiplier", "9 is above 4"}},
        {"/settings/movementMultiplier", -1, {"/data/settings/movementMultiplier", "-1 is below 0"}},
        {"/settings/fireIntervalMultiplier", -2, {"/data/settings/fireIntervalMultiplier", "-2 is below 0"}},
        {"/settings/projectileSpeed", 0, {"/data/settings/projectileSpeed", "0 is not above 0"}},
        {"/settings/projectileSpeed", 1e-50, {"/data/settings/projectileSpeed", "1e-50 is not above 0"}},
        {"/settings/projectileSpeed", -3, {"/data/settings/projectileSpeed", "-3 is below 0"}},
        {"/settings/prediction", -0.1, {"/data/settings/prediction", "-0.1 is below 0"}},
        {"/settings/pursuitCycles", 0, {"/data/settings/pursuitCycles", "0 is below 1"}},
        {"/settings/enemyHits", 0, {"/data/settings/enemyHits", "0 is below 1"}},
        {"/tuning/forces/wander", 3.5, {"/data/tuning/forces/wander", "3.5 is above 3"}},
        {"/tuning/forces/attack", -1, {"/data/tuning/forces/attack", "-1 is below 0"}},
        {"/tuning/forces/pursue", 4, {"/data/tuning/forces/pursue", "4 is above 3"}},
        {"/tuning/forces/recover", 10, {"/data/tuning/forces/recover", "10 is above 3"}},
        {"/tuning/forces/kamikaze", -0.2, {"/data/tuning/forces/kamikaze", "-0.2 is below 0"}},
        {"/tuning/strength", 5, {"/data/tuning/strength", "5 is above 4"}},
        {"/tuning/strength", -1, {"/data/tuning/strength", "-1 is below 0"}},
    };
    for (const auto &each : cases) {
        CAPTURE(each.path);
        CAPTURE(each.value.dump());
        const auto problems = problems_with(each.path, each.value);
        REQUIRE(problems.size() == 1);
        CHECK(problems[0].where == each.problem.where);
        CHECK(problems[0].message == each.problem.message);
    }
}

TEST_CASE("Names and kinds a balance file does not know are problems") {
    CHECK(problems_with("/base", "brutal").size() == 1);
    CHECK(problems_with("/base", "brutal")[0].where == "/data/base");
    CHECK(problems_with("/tuning/wander", "drift")[0].where == "/data/tuning/wander");
    CHECK(problems_with("/settings/enemyHits", 1.5)[0].where == "/data/settings/enemyHits");
    CHECK(problems_with("/settings/prediction", "fast")[0].where == "/data/settings/prediction");
    CHECK(problems_with("/settings", 3)[0].where == "/data/settings");
    CHECK(problems_with("/tuning/paths", nlohmann::json::object()) ==
          std::vector<SceneProblem>{{"/data/tuning/paths", "is not a known field"}});
    CHECK(problems_with("/settings/warp", 2) ==
          std::vector<SceneProblem>{{"/data/settings/warp", "is not a known field"}});
    CHECK(problems_with("/tuning/forces/flee", 1) ==
          std::vector<SceneProblem>{{"/data/tuning/forces/flee", "is not a known field"}});
}

TEST_CASE("A file with several problems lists them all, and the envelope's too") {
    auto data = dotio::balance_data(Balance(Difficulty::easy));
    data["settings"]["movementMultiplier"] = 9;
    data["tuning"]["strength"] = 7;
    data["warp"] = true;
    const auto decoded = dotio::read_balance(
        kinetra_lab::encode_scene(dotio::balance_format, dotio::balance_version, "", "", data));
    CHECK_FALSE(decoded.playable());
    CHECK(decoded.problems == std::vector<SceneProblem>{{"/name", "is empty"},
                                                        {"/data/settings/movementMultiplier", "9 is above 4"},
                                                        {"/data/tuning/strength", "7 is above 4"},
                                                        {"/data/warp", "is not a known field"}});
}

TEST_CASE("Another format, a newer file and broken JSON are not played") {
    CHECK_FALSE(dotio::read_balance(kinetra_lab::encode_scene("demo.scene", 1, "Demo", "", {})).playable());
    CHECK_FALSE(
        dotio::read_balance(kinetra_lab::encode_scene(dotio::balance_format, 2, "Next", "", {})).playable());
    CHECK_FALSE(dotio::read_balance("{ \"format\": ").playable());
}

TEST_CASE("A person's balances are listed with their problems") {
    kinetra_lab::MemoryStore store;
    Balance fast(Difficulty::hard);
    fast.settings.movement_multiplier = 2;
    store.write(kinetra_lab::scene_entry(dotio::scene_lab, "Fast"), dotio::balance_file(fast, "Fast"));
    store.write(kinetra_lab::scene_entry(dotio::scene_lab, "Wrong"), medium_with("/settings/enemyHits", 0));
    const auto scenes = kinetra_lab::user_scenes(store, dotio::scene_lab, dotio::balance_format,
                                                 dotio::balance_migrations(), dotio::check_balance);
    REQUIRE(scenes.size() == 2);
    CHECK(scenes[0].entry == "dotio/scenes/wrong.json");
    CHECK(scenes[0].problems == std::vector<SceneProblem>{{"/data/settings/enemyHits", "0 is below 1"}});
    CHECK(scenes[1].name == "Fast");
    CHECK(scenes[1].problems.empty());
}

TEST_CASE("A session runs a file's balance and knows it is a person's own") {
    Balance balance(Difficulty::easy);
    balance.settings.active_spawn_limit = 3;
    balance.tuning.attack_force = 2;
    const auto own = dotio::create_session(7, balance, true);
    CHECK(own->own_scene());
    CHECK(own->application().simulation().difficulty_settings() == balance.settings);
    CHECK(own->application().simulation().enemy_tuning() == balance.tuning);

    const auto built_in = dotio::create_session(7, dotio::default_difficulty);
    CHECK_FALSE(built_in->own_scene());
    CHECK(built_in->application().simulation().difficulty_settings() == Balance(Difficulty::medium).settings);

    balance.settings.enemy_hits = 0;
    CHECK_THROWS_AS((void)dotio::create_session(7, balance, true), std::invalid_argument);
}
