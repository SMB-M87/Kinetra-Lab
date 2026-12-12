// Demo's scene file (#502, step 4): every authored scene written as a file and read back builds
// the world the code builds, body for body; a broken file lists every problem with its place.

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
/// Ticks each pair of worlds runs side by side: ten seconds.
constexpr int ticks = 600;

/// The scenes with a fixed layout, GRAVITY to RALLY: every scenario but TERRAIN.
std::vector<Scenario> authored_scenes() {
    std::vector<Scenario> scenes;
    for (std::size_t index = 1; index < demo::scenario_labels().size(); ++index)
        scenes.push_back(demo::scenario_at(index));
    return scenes;
}

/// The fingerprint of every moving body of `application`'s world, frame after frame, for
/// `ticks` frames of one tick each.
std::uint64_t run(Application &application) {
    auto camera = demo::testing::session_camera();
    kinetra_lab::testing::Fingerprint fingerprint;
    for (int frame = 0; frame < ticks; ++frame) {
        application.advance(demo::testing::frame_seconds, {}, camera);
        demo::testing::add_motion(fingerprint, application.simulation());
    }
    return fingerprint.value();
}

/// The problems of a scene file holding `data`, each as `where: message`.
std::vector<std::string> problems_of(const json &data) {
    const auto file = demo::read_scene(
        kinetra_lab::encode_scene(demo::scene_format, demo::scene_version, "Test", "", data));
    std::vector<std::string> lines;
    for (const auto &problem : file.problems)
        lines.push_back(kinetra_lab::describe(problem));
    return lines;
}

/// Whether one of `lines` starts with `where` and holds `words`.
bool has_problem(const std::vector<std::string> &lines, std::string_view where, std::string_view words) {
    return std::ranges::any_of(lines, [&](const std::string &line) {
        return line.starts_with(std::string(where) + ": ") && line.find(words) != std::string::npos;
    });
}

/// A valid scene of two agents that shuttle between two stops each.
json two_agents() {
    return json::parse(R"({"agents": [[-8, 0], [8, 0]], "walls": [{"box": [0, 6], "half": [0.5, 5]}],
                           "script": {"shuttle": {"stops": [[[-8, 0], [8, 0]], [[8, 0], [-8, 0]]]}}})");
}

/// The problems of `file`, one per line, for a failing check's message.
std::string listed(const demo::SceneFile &file) {
    std::string lines;
    for (const auto &problem : file.problems)
        lines += kinetra_lab::describe(problem) + "\n";
    return lines;
}

/// `lines` one per line, for a failing check's message.
std::string joined(const std::vector<std::string> &lines) {
    std::string text;
    for (const auto &line : lines)
        text += line + "\n";
    return text;
}

std::string read_text(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    REQUIRE(in);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}
} // namespace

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
        // Written again, the layout read gives the same text: no number moved.
        CHECK(demo::scene_json(file.layout, name, demo::scenario_summary(scene)) == text);

        Application from_code(0, seed, scene);
        Application from_file(seed, file.layout, name);
        CHECK_FALSE(from_file.simulation().scenario().has_value());
        CHECK(from_file.simulation().name() == from_code.simulation().name());
        CHECK(from_file.gravity() == from_code.gravity());
        REQUIRE(from_file.simulation().bodies().world().bodies().size() ==
                from_code.simulation().bodies().world().bodies().size());
        // Bit for bit the same motion for ten seconds, so every recorded fingerprint of the
        // scene (scene_characterization_tests.cpp) holds for the file too.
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
    CHECK(lines.size() == 4);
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
