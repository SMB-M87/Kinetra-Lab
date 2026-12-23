#include "demo/application.h"
#include "demo/presentation/scene_file.h"
#include "demo/scenario.h"
#include "demo/testing/scenes.h"
#include "kinetra_lab/scene_file.h"
#include "kinetra_lab/testing/test_support.h"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using demo::Application;
using demo::Scenario;
using nlohmann::json;

constexpr std::uint32_t seed = 42;
constexpr int ticks = 600;

std::vector<Scenario> authored_scenes() {
    std::vector<Scenario> scenes;
    for (std::size_t index = 1; index < demo::scenario_labels().size(); ++index)
        scenes.push_back(demo::scenario_at(index));
    return scenes;
}

std::uint64_t run(Application &application) {
    auto camera = demo::testing::session_camera();
    kinetra::Fingerprint fingerprint;
    for (int frame = 0; frame < ticks; ++frame) {
        application.advance(demo::testing::frame_seconds, {}, camera);
        demo::testing::add_motion(fingerprint, application.simulation());
    }
    return fingerprint.value();
}

std::vector<std::string> problems_of(const json &data) {
    const auto file = demo::read_scene(
        kinetra_lab::encode_scene(demo::scene_format, demo::scene_version, "Test", "", data));
    std::vector<std::string> lines;
    for (const auto &problem : file.problems)
        lines.push_back(kinetra_lab::describe(problem));
    return lines;
}

std::string read_text(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    REQUIRE(in);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

json one_wave() {
    return json::parse(R"({"rules": [{"at": 2, "every": 7, "times": 3,
        "enter": {"agents": 10, "area": [[-21, -6.5], [-17, 0.5]], "stops": [[0, 0], [19, -2]], "leave": false}}]})");
}

demo::SceneFile example(std::string_view name) {
    return demo::read_scene(read_text(std::string(KINETRA_DEMO_TEST_DATA) + "/" + std::string(name)));
}

bool has_problem(const std::vector<std::string> &lines, std::string_view where, std::string_view words) {
    return std::ranges::any_of(lines, [&](const std::string &line) {
        return line.starts_with(std::string(where) + ": ") && line.find(words) != std::string::npos;
    });
}

json two_agents() {
    return json::parse(R"({"agents": [[-8, 0], [8, 0]], "walls": [{"box": [0, 6], "half": [0.5, 5]}],
                           "script": {"shuttle": {"stops": [[[-8, 0], [8, 0]], [[8, 0], [-8, 0]]]}}})");
}

std::string listed(const demo::SceneFile &file) {
    std::string lines;
    for (const auto &problem : file.problems)
        lines += kinetra_lab::describe(problem) + "\n";
    return lines;
}

std::string joined(const std::vector<std::string> &lines) {
    std::string text;
    for (const auto &line : lines)
        text += line + "\n";
    return text;
}
}

TEST_CASE("every authored scene written as a file and read back runs as the code's world") {
    for (const auto scene : authored_scenes()) {
        const std::string name(demo::scenario_label(scene));
        CAPTURE(name);
        const auto text = demo::scene_json(demo::builtin_layout(scene), name, demo::scenario_summary(scene));
        const auto file = demo::read_scene(text);
        INFO(listed(file));
        REQUIRE(file.playable());
        CHECK(file.name == name);
        CHECK(file.summary == demo::scenario_summary(scene));
        CHECK(demo::scene_json(file.layout, name, demo::scenario_summary(scene)) == text);

        Application from_code(0, seed, scene);
        Application from_file(seed, file.layout, name);
        CHECK_FALSE(from_file.simulation().scenario().has_value());
        CHECK(from_file.simulation().name() == from_code.simulation().name());
        CHECK(from_file.gravity() == from_code.gravity());
        REQUIRE(from_file.simulation().bodies().world().bodies().size() ==
                from_code.simulation().bodies().world().bodies().size());
        CHECK(run(from_file) == run(from_code));
        CHECK(from_file.simulation().population().agents().size() ==
              from_code.simulation().population().agents().size());
    }
}

TEST_CASE("the README's example scene file plays") {
    const auto file = demo::read_scene(read_text(std::string(KINETRA_DEMO_TEST_DATA) + "/two-groups.json"));
    INFO(listed(file));
    REQUIRE(file.playable());
    CHECK(file.name == "Two groups");
    CHECK(file.layout.homes.size() == 8);
    Application application(seed, file.layout, file.name);
    auto camera = demo::testing::session_camera();
    for (int frame = 0; frame < ticks; ++frame) {
        application.advance(demo::testing::frame_seconds, {}, camera);
        demo::testing::require_crowd_invariants(application.simulation(), frame);
    }
}

TEST_CASE("a broken scene file lists every problem with its place") {
    const auto file = demo::read_scene(read_text(std::string(KINETRA_DEMO_TEST_DATA) + "/broken.json"));
    std::vector<std::string> lines;
    for (const auto &problem : file.problems)
        lines.push_back(kinetra_lab::describe(problem));
    INFO(joined(lines));
    CHECK_FALSE(file.playable());
    CHECK(has_problem(lines, "/data/radius", "0.05 is below 0.2"));
    CHECK(has_problem(lines, "/data/agents/1", "[30,0] is outside"));
    CHECK(has_problem(lines, "/data/colour", "is not a known field"));
    CHECK(has_problem(lines, "/data/script/shuttle/stops", "has 1 elements, at least 2"));
    CHECK(has_problem(lines, "/data/rules/0/times", "needs every"));
    CHECK(has_problem(lines, "/data/rules/0/enter/agents", "60 is above 50"));
    CHECK(lines.size() == 6);
}

TEST_CASE("a scene file's limits are problems") {
    CHECK(problems_of(two_agents()).empty());

    SUBCASE("more agents than the most") {
        auto data = two_agents();
        data.erase("script");
        data["agents"] = json::array();
        for (std::size_t agent = 0; agent <= demo::scene_most_agents; ++agent)
            data["agents"].push_back({0, 0});
        CHECK(has_problem(problems_of(data), "/data/agents", "has 201 elements, at most 200"));
    }
    SUBCASE("more walls than the most") {
        auto data = two_agents();
        data["walls"] = json::array();
        for (std::size_t wall = 0; wall <= demo::scene_most_walls; ++wall)
            data["walls"].push_back({{"circle", {0, 10}}, {"radius", 1}});
        CHECK(has_problem(problems_of(data), "/data/walls", "has 201 elements, at most 200"));
    }
    SUBCASE("a home outside the field") {
        auto data = two_agents();
        data["agents"][1] = {8, 15};
        CHECK(has_problem(problems_of(data), "/data/agents/1", "is outside [-22, -14] to [22, 14]"));
    }
    SUBCASE("the player outside the field") {
        auto data = two_agents();
        data["player"] = {-23, 0};
        CHECK(has_problem(problems_of(data), "/data/player", "is outside"));
    }
    SUBCASE("a missing stop") {
        auto data = two_agents();
        data["script"]["shuttle"]["stops"].erase(1);
        CHECK(has_problem(problems_of(data), "/data/script/shuttle/stops", "has 1 elements, at least 2"));
    }
    SUBCASE("an agent with one stop") {
        auto data = two_agents();
        data["script"]["shuttle"]["stops"][0] = {{-8, 0}};
        CHECK(has_problem(problems_of(data), "/data/script/shuttle/stops/0", "at least 2"));
    }
    SUBCASE("a radius out of range") {
        auto data = two_agents();
        data["radius"] = 2.5;
        CHECK(has_problem(problems_of(data), "/data/radius", "2.5 is above 2"));
    }
    SUBCASE("a negative pause") {
        auto data = two_agents();
        data["script"]["shuttle"]["pause"] = -1;
        CHECK(has_problem(problems_of(data), "/data/script/shuttle/pause", "-1 is below 0"));
    }
    SUBCASE("an unknown turn") {
        auto data = two_agents();
        data["script"]["shuttle"]["turn"] = "sometimes";
        CHECK(has_problem(problems_of(data), "/data/script/shuttle/turn", "together"));
    }
    SUBCASE("a script of none of the three") {
        auto data = two_agents();
        data["script"] = {{"dance", json::object()}};
        const auto lines = problems_of(data);
        CHECK(has_problem(lines, "/data/script", "needs one of shuttle, roam or follow"));
        CHECK(has_problem(lines, "/data/script/dance", "is not a known field"));
    }
    SUBCASE("two scripts") {
        auto data = two_agents();
        data["script"]["roam"] = {{"area", {{-5, -5}, {5, 5}}}};
        CHECK(has_problem(problems_of(data), "/data/script/roam", "is not a known field"));
    }
    SUBCASE("a wall of no shape") {
        auto data = two_agents();
        data["walls"][0] = {{"half", {1, 1}}};
        CHECK(has_problem(problems_of(data), "/data/walls/0", "needs a box"));
    }
    SUBCASE("a roam area upside down") {
        auto data = two_agents();
        data["script"] = {{"roam", {{"area", {{5, 5}, {-5, -5}}}, {"pause", 1}}}};
        CHECK(has_problem(problems_of(data), "/data/script/roam/area", "lower left corner first"));
    }
    SUBCASE("a follow script's lures and slots") {
        auto data = two_agents();
        data["script"] = {
            {"follow",
             {{"lures", {{{"loop", {{0, 0}, {0, 0}}}, {"speed", 0}}}},
              {"slots", {{{"lure", 0}, {"offset", {1, 0}}}, {{"lure", 1}, {"offset", {-1, 0}}}}}}}};
        const auto lines = problems_of(data);
        INFO(joined(lines));
        CHECK(has_problem(lines, "/data/script/follow/lures/0/loop", "has no length"));
        CHECK(has_problem(lines, "/data/script/follow/lures/0/speed", "must be above 0"));
        CHECK(has_problem(lines, "/data/script/follow/slots/1/lure", "1 is above 0"));
    }
    SUBCASE("a file of another lab") {
        const auto file =
            demo::read_scene(kinetra_lab::encode_scene("dotio.balance", 1, "Test", "", two_agents()));
        CHECK_FALSE(file.playable());
    }
}

TEST_CASE("a layout whose script does not fit its agents throws before a world is built") {
    auto layout = demo::read_scene(kinetra_lab::encode_scene(demo::scene_format, demo::scene_version, "Test",
                                                             "", two_agents()))
                      .layout;
    layout.homes.push_back({0, -8});
    const auto build = [&] { const demo::Simulation simulation(layout, seed, "Test"); };
    CHECK_THROWS_AS(build(), std::invalid_argument);
}

TEST_CASE("a version 1 scene file reads as before, and a version 3 one says that it is newer (#911)") {
    REQUIRE(demo::scene_migrations().size() + 1 == std::size_t(demo::scene_version));
    const auto text = read_text(std::string(KINETRA_DEMO_TEST_DATA) + "/two-groups.json");
    REQUIRE(json::parse(text)["version"] == 1);
    const auto old = demo::read_scene(text);
    INFO(listed(old));
    REQUIRE(old.playable());
    CHECK(old.layout.rules.empty());
    auto current = json::parse(text);
    current["version"] = 2;
    const auto raised = demo::read_scene(current.dump());
    REQUIRE(raised.playable());
    CHECK(demo::scene_json(raised.layout, "Same", "") == demo::scene_json(old.layout, "Same", ""));
    CHECK(json::parse(demo::scene_json(old.layout, "Same", ""))["data"] == current["data"]);
    Application first(seed, old.layout, old.name), second(seed, raised.layout, raised.name);
    CHECK(run(first) == run(second));

    current["version"] = 3;
    const auto newer = demo::read_scene(current.dump());
    CHECK(newer.problems ==
          std::vector<kinetra_lab::SceneProblem>{{"/version", "3 is newer than this build reads (2)"}});
}

TEST_CASE("the rules of a scene file become the layout's, with the defaults of what is left out (#911)") {
    const auto file = example("waves.json");
    INFO(listed(file));
    REQUIRE(file.playable());
    const auto &rules = file.layout.rules;
    REQUIRE(rules.size() == 3);
    CHECK(rules[0].at == 0);
    CHECK(rules[0].every == 7);
    CHECK(rules[0].times == 0);
    CHECK(rules[0].enter.agents == 10);
    CHECK(rules[0].enter.area.min == kinetra::Vec2{-21, -6.5f});
    CHECK(rules[0].enter.area.max == kinetra::Vec2{-17, 0.5f});
    CHECK(rules[0].enter.stops == std::vector<kinetra::Vec2>{{0, 0}, {19, -2}});
    CHECK(rules[0].enter.leave);
    CHECK(rules[1].at == 2);
    CHECK(rules[1].every == 4.5f);
    CHECK(rules[1].times == 3);
    CHECK(rules[2].every == 0);
    CHECK(rules[2].times == 0);
    CHECK_FALSE(rules[2].enter.leave);

    const auto again = demo::read_scene(demo::scene_json(file.layout, file.name, file.summary));
    INFO(listed(again));
    REQUIRE(again.playable());
    REQUIRE(again.layout.rules.size() == rules.size());
    for (std::size_t i = 0; i < rules.size(); ++i) {
        CAPTURE(i);
        const auto &[at, every, times, enter] = again.layout.rules[i];
        CHECK(at == rules[i].at);
        CHECK(every == rules[i].every);
        CHECK(times == rules[i].times);
        CHECK(enter.agents == rules[i].enter.agents);
        CHECK(enter.area.min == rules[i].enter.area.min);
        CHECK(enter.area.max == rules[i].enter.area.max);
        CHECK(enter.stops == rules[i].enter.stops);
        CHECK(enter.leave == rules[i].enter.leave);
    }
    Application first(seed, file.layout, file.name), second(seed, again.layout, again.name);
    CHECK(run(first) == run(second));
}

TEST_CASE("the waves of a scene file enter and leave at their seconds (#911)") {
    const auto file = example("waves.json");
    REQUIRE(file.playable());
    Application application(seed, file.layout, file.name);
    auto camera = demo::testing::session_camera();
    const auto agents = [&] { return application.simulation().population().agents().size(); };
    double seconds = 0;
    const auto run_until = [&](double end) {
        for (; seconds < end; seconds += demo::testing::frame_seconds)
            application.advance(demo::testing::frame_seconds, {}, camera);
    };
    run_until(0.25);
    CHECK(agents() == 10);
    run_until(0.75);
    CHECK(agents() == 12);
    run_until(2.25);
    CHECK(agents() == 16);
    run_until(6.75);
    CHECK(agents() == 20);
    run_until(7.25);
    CHECK(agents() > 20);
    run_until(34);
    const std::size_t entered = 5 * 10 + 3 * 4 + 2;
    CHECK(application.simulation().rules().travellers().size() == agents());
    CHECK(agents() >= 2);
    CHECK(agents() < entered);
}

TEST_CASE("a scene file without rules has no rules written, and an empty list is none (#911)") {
    CHECK_FALSE(json::parse(demo::scene_json({}, "None", ""))["data"].contains("rules"));
    CHECK(problems_of({{"rules", json::array()}}).empty());
}

TEST_CASE("every mistake in a rule is a problem with its place (#911)") {
    const auto broken = [](auto change) {
        auto data = one_wave();
        change(data["rules"][0], data);
        return problems_of(data);
    };
    const auto only = [](const std::vector<std::string> &lines, std::string_view where,
                         std::string_view words) {
        INFO(joined(lines));
        CHECK(lines.size() == 1);
        CHECK(has_problem(lines, where, words));
    };
    CHECK(problems_of(one_wave()).empty());

    SUBCASE("more rules than the most") {
        const auto with = [&](std::size_t rules) {
            return broken([&](json &rule, json &data) { data["rules"] = json(rules, rule); });
        };
        CHECK(with(demo::scene_most_rules).empty());
        only(with(demo::scene_most_rules + 1), "/data/rules", "has 33 elements, at most 32");
    }
    SUBCASE("the size of a group") {
        const auto with = [&](const json &agents) {
            return broken([&](json &rule, json &) { rule["enter"]["agents"] = agents; });
        };
        CHECK(with(1).empty());
        CHECK(with(50).empty());
        only(with(51), "/data/rules/0/enter/agents", "51 is above 50");
        only(with(0), "/data/rules/0/enter/agents", "0 is below 1");
        only(with(2.5), "/data/rules/0/enter/agents", "2.5 is not a whole number");
        only(broken([](json &rule, json &) { rule["enter"].erase("agents"); }), "/data/rules/0/enter/agents",
             "is missing");
    }
    SUBCASE("the times") {
        const auto with = [&](std::string_view name, const json &value) {
            return broken([&](json &rule, json &) { rule[std::string(name)] = value; });
        };
        CHECK(with("at", 0).empty());
        CHECK(with("at", 3600).empty());
        only(with("at", -1), "/data/rules/0/at", "-1 is below 0");
        only(with("at", 3601), "/data/rules/0/at", "3601 is above 3600");
        CHECK(with("every", 1).empty());
        CHECK(with("every", 3600).empty());
        only(with("every", 0.99), "/data/rules/0/every", "0.99 is below 1");
        only(with("every", 0), "/data/rules/0/every", "0 is below 1");
        only(with("every", 3601), "/data/rules/0/every", "3601 is above 3600");
        CHECK(with("times", 10000).empty());
        only(with("times", 0), "/data/rules/0/times", "0 is below 1");
        only(with("times", 10001), "/data/rules/0/times", "10001 is above 10000");
        only(broken([](json &rule, json &) { rule.erase("every"); }), "/data/rules/0/times", "needs every");
        CHECK(broken([](json &rule, json &) { rule.erase("times"); }).empty());
    }
    SUBCASE("the area") {
        const auto with = [&](const json &area) {
            return broken([&](json &rule, json &) { rule["enter"]["area"] = area; });
        };
        const auto place = "/data/rules/0/enter/area";
        CHECK(with({{-22, -14}, {22, 14}}).empty());
        only(with({{-17, 0.5}, {-21, -6.5}}), place, "lower left corner first");
        only(with({{-21, 0.5}, {-17, -6.5}}), place, "lower left corner first");
        only(with({{-21, 0}, {-17, 0}}), place, "lower left corner first");
        only(with({{-23, -6.5}, {-17, 0.5}}), "/data/rules/0/enter/area/0", "is outside [-22, -14]");
        only(with({{-21, -6.5}, {-17, 14.5}}), "/data/rules/0/enter/area/1", "is outside [-22, -14]");
        only(with({{-21, -6.5}}), place, "has 1 elements, at least 2");
        only(with(3), place, "expected an array");
        only(broken([](json &rule, json &) { rule["enter"].erase("area"); }), place, "is missing");
    }
    SUBCASE("the stops") {
        const auto with = [&](const json &stops) {
            return broken([&](json &rule, json &) { rule["enter"]["stops"] = stops; });
        };
        only(with(json::array()), "/data/rules/0/enter/stops", "has 0 elements, at least 1");
        only(with({{0, 0}, {30, 0}}), "/data/rules/0/enter/stops/1", "[30,0] is outside");
        only(broken([](json &rule, json &) { rule["enter"].erase("stops"); }), "/data/rules/0/enter/stops",
             "is missing");
    }
    SUBCASE("whether the group leaves") {
        only(broken([](json &rule, json &) { rule["enter"]["leave"] = "no"; }), "/data/rules/0/enter/leave",
             "expected true or false");
    }
    SUBCASE("a rule without an action, or with one that is not known") {
        only(broken([](json &rule, json &) { rule.erase("enter"); }), "/data/rules/0", "needs an action");
        const auto lines = broken([](json &rule, json &) {
            rule.erase("enter");
            rule["open"] = "south";
        });
        INFO(joined(lines));
        CHECK(lines.size() == 2);
        CHECK(has_problem(lines, "/data/rules/0", "needs an action"));
        CHECK(has_problem(lines, "/data/rules/0/open", "is not a known field"));
    }
    SUBCASE("an unknown field") {
        only(broken([](json &rule, json &) { rule["for"] = 3; }), "/data/rules/0/for",
             "is not a known field");
        only(broken([](json &rule, json &) { rule["enter"]["speed"] = 3; }), "/data/rules/0/enter/speed",
             "is not a known field");
    }
    SUBCASE("a value of another kind") {
        only(broken([](json &, json &data) { data["rules"] = 3; }), "/data/rules", "expected an array");
        only(broken([](json &rule, json &) { rule = 3; }), "/data/rules/0", "expected an object");
        only(broken([](json &rule, json &) { rule["enter"] = 3; }), "/data/rules/0/enter",
             "expected an object");
    }
    SUBCASE("two rules with a mistake each") {
        const auto lines = broken([](json &rule, json &data) {
            rule["at"] = -1;
            data["rules"].push_back(rule);
        });
        CHECK(lines.size() == 2);
        CHECK(has_problem(lines, "/data/rules/0/at", "below 0"));
        CHECK(has_problem(lines, "/data/rules/1/at", "below 0"));
    }
}

TEST_CASE("an entrance that walls fill is a problem, and one with a single free place is not (#911)") {
    const auto place = "/data/rules/0/enter/area";
    const auto words = "has no room for an agent of radius 0.55: walls fill it";
    auto data = one_wave();
    const auto agents_let_in = [&] {
        const auto file = demo::read_scene(
            kinetra_lab::encode_scene(demo::scene_format, demo::scene_version, "Test", "", data));
        auto layout = file.layout;
        layout.rules.at(0).at = 0;
        demo::Simulation simulation(layout, seed, "Test");
        for (int i = 0; i < 10; ++i)
            simulation.update(demo::testing::tick, {});
        return simulation.population().agents().size();
    };
    SUBCASE("one wall over the whole entrance") {
        data["walls"] = {{{"box", {-19, -3}}, {"half", {3, 4}}}};
        CHECK(has_problem(problems_of(data), place, words));
        CHECK(agents_let_in() == 0);
        data["walls"][0]["half"] = {3, 2};
        CHECK(problems_of(data).empty());
        CHECK(agents_let_in() > 0);
    }
    SUBCASE("walls that leave gaps smaller than an agent") {
        data["walls"] = json::array();
        for (int column = -21; column <= -17; ++column)
            data["walls"].push_back({{"box", {column, -3}}, {"half", {0.2, 4}}});
        CHECK(has_problem(problems_of(data), place, words));
        CHECK(agents_let_in() == 0);
    }
    SUBCASE("the ramps that come with the props") {
        data["rules"][0]["enter"]["area"] = {{-8.5, 0.8}, {-7.5, 1.2}};
        CHECK(problems_of(data).empty());
        data["props"] = true;
        CHECK(has_problem(problems_of(data), place, words));
        CHECK(agents_let_in() == 0);
    }
    SUBCASE("a strip along the edge that is narrower than an agent") {
        data["rules"][0]["enter"]["area"] = {{-22, -6.5}, {-21.5, 0.5}};
        CHECK(has_problem(problems_of(data), place, words));
        CHECK(agents_let_in() == 0);
    }
    SUBCASE("a wall or a radius that is not known yet says nothing about the entrance") {
        data["walls"] = {{{"box", {-19, -3}}, {"half", {3, 0}}}};
        CHECK(problems_of(data).size() == 1);
        data["walls"] = {{{"box", {-19, -3}}, {"half", {3, 4}}}};
        data["radius"] = 9;
        CHECK(problems_of(data).size() == 1);
    }
}

TEST_CASE("what reads without a problem also runs, at the limits of the file too (#911)") {
    auto data = one_wave();
    auto rule = data["rules"][0];
    rule["enter"]["stops"] = json(256, json::array({22, 14}));
    rule["times"] = 10000;
    for (const double at : {0.0, 3600.0})
        for (const double every : {1.0, 3600.0})
            for (const double radius : {0.2, 2.0}) {
                CAPTURE(at);
                CAPTURE(every);
                CAPTURE(radius);
                rule["at"] = at;
                rule["every"] = every;
                data["radius"] = radius;
                data["rules"] = json(demo::scene_most_rules, rule);
                data["agents"] = json(at > 0 ? demo::scene_most_agents : 0, json::array({10, 10}));
                const auto file = demo::read_scene(
                    kinetra_lab::encode_scene(demo::scene_format, demo::scene_version, "Test", "", data));
                INFO(listed(file));
                REQUIRE(file.playable());
                REQUIRE(file.layout.rules.size() == demo::scene_most_rules);
                REQUIRE(file.layout.rules.back().enter.stops.size() == 256);
                demo::Simulation simulation(file.layout, seed, "Test");
                CHECK_NOTHROW(simulation.update(demo::testing::tick, {}));
            }
}
