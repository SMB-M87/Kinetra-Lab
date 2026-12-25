#include "kinetra_lab/scene_file.h"

#include <doctest/doctest.h>

#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

using kinetra_lab::decode_scene;
using kinetra_lab::Document;
using kinetra_lab::encode_scene;
using kinetra_lab::MemoryStore;
using kinetra_lab::SceneFields;
using kinetra_lab::SceneProblem;
using kinetra_lab::StoreEntry;

std::vector<Document::Migration> only(auto migration) {
    std::vector<Document::Migration> migrations;
    migrations.emplace_back(std::move(migration));
    return migrations;
}

const std::vector<Document::Migration> renamed = only([](nlohmann::json data) {
    data["speed"] = data.at("pace");
    data.erase("pace");
    return data;
});

std::vector<SceneProblem> problems_of(const nlohmann::json &data) {
    std::vector<SceneProblem> problems;
    SceneFields fields(&data, "/data", problems);
    (void)fields.number("radius", 0.2, 2.0, 0.5);
    (void)fields.integer("count", 1, 200, 10);
    (void)fields.boolean("loop", false);
    (void)fields.text("label", 8, "");
    (void)fields.choice("mode", {"shuttle", "roam"}, 0);
    (void)fields.vec2("home", {{-22, -14}, {22, 14}}, {});
    for (const auto &agent : fields.array("agents", 0, 3)) {
        auto values = agent.object();
        (void)values.number("radius", 0.2, 2.0, 0.5);
        (void)values.array("stops", 1, 8);
        values.finish();
    }
    fields.finish();
    return problems;
}

}

TEST_CASE("A valid scene file decodes to its name, summary and data") {
    const auto text = encode_scene("demo.scene", 1, "Big maze", "Walls everywhere", {{"walls", 3}});
    const auto scene = decode_scene(text, "demo.scene");
    CHECK(scene.status == Document::Read::read);
    CHECK(scene.problems.empty());
    CHECK(scene.name == "Big maze");
    CHECK(scene.summary == "Walls everywhere");
    CHECK(scene.data == nlohmann::json{{"walls", 3}});
}

TEST_CASE("A scene file's text has a fixed key order and ends in a newline") {
    const auto text = encode_scene("dotio.balance", 2, "Fast", "", {{"speed", 1.5}, {"count", 4}});
    CHECK(text == "{\n"
                  "  \"format\": \"dotio.balance\",\n"
                  "  \"version\": 2,\n"
                  "  \"name\": \"Fast\",\n"
                  "  \"summary\": \"\",\n"
                  "  \"data\": {\n"
                  "    \"count\": 4,\n"
                  "    \"speed\": 1.5\n"
                  "  }\n"
                  "}\n");
    CHECK(encode_scene("dotio.balance", 2, "Fast", "", {{"count", 4}, {"speed", 1.5}}) == text);
}

TEST_CASE("Another format is unreadable and names both formats") {
    const auto scene =
        decode_scene(encode_scene("dotio.balance", 1, "A", "", nlohmann::json::object()), "demo.scene");
    CHECK(scene.status == Document::Read::unreadable);
    CHECK(scene.data.is_null());
    REQUIRE(scene.problems.size() == 1);
    CHECK(scene.problems[0] == SceneProblem{"/format", "\"dotio.balance\" is not \"demo.scene\""});
    CHECK(describe(scene.problems[0]) == "/format: \"dotio.balance\" is not \"demo.scene\"");
}

TEST_CASE("A newer version is reported as newer, with its name and without data") {
    const auto scene = decode_scene(encode_scene("demo.scene", 3, "Later", "From a newer build", {{"x", 1}}),
                                    "demo.scene", renamed);
    CHECK(scene.status == Document::Read::newer);
    CHECK(scene.data.is_null());
    CHECK(scene.name == "Later");
    REQUIRE(scene.problems.size() == 1);
    CHECK(scene.problems[0] == SceneProblem{"/version", "3 is newer than this build reads (2)"});
}

TEST_CASE("An older version is migrated to the current one") {
    const auto scene =
        decode_scene(encode_scene("demo.scene", 1, "Old", "", {{"pace", 2}}), "demo.scene", renamed);
    CHECK(scene.status == Document::Read::migrated);
    CHECK(scene.problems.empty());
    CHECK(scene.data == nlohmann::json{{"speed", 2}});
}

TEST_CASE("A failed migration is a problem at the data") {
    const auto scene =
        decode_scene(encode_scene("demo.scene", 1, "Old", "", {{"tempo", 2}}), "demo.scene", renamed);
    CHECK(scene.status == Document::Read::unreadable);
    CHECK(scene.data.is_null());
    REQUIRE(scene.problems.size() == 1);
    CHECK(scene.problems[0].where == "/data");
    CHECK(scene.problems[0].message.starts_with("could not be updated from version 1: "));
}

TEST_CASE("A migration that leaves no object is a problem at the data") {
    const auto flattens = only([](const nlohmann::json &) { return nlohmann::json(3); });
    const auto scene =
        decode_scene(encode_scene("demo.scene", 1, "Old", "", {{"pace", 2}}), "demo.scene", flattens);
    CHECK(scene.status == Document::Read::unreadable);
    CHECK(scene.data.is_null());
    CHECK(scene.problems ==
          std::vector<SceneProblem>{
              {"/data", "is a number after the update from version 1, expected an object"}});
}

TEST_CASE("Broken JSON is one problem with its line and column") {
    const auto scene = decode_scene("{\n  \"format\": \"demo.scene\",\n  \"version\": }", "demo.scene");
    CHECK(scene.status == Document::Read::unreadable);
    REQUIRE(scene.problems.size() == 1);
    CHECK(scene.problems[0].where.empty());
    CHECK(scene.problems[0].message.starts_with("is not valid JSON: line 3, column 14: "));
    CHECK(decode_scene("", "demo.scene").status == Document::Read::unreadable);
    CHECK(decode_scene("{\"a\": 1e400}", "demo.scene").problems.size() == 1);
    CHECK(decode_scene("[1, 2]", "demo.scene").problems[0] ==
          SceneProblem{"", "an array, expected an object"});
}

TEST_CASE("The envelope's own problems") {
    SUBCASE("no format or version") {
        CHECK(decode_scene("{}", "demo.scene").problems[0] ==
              SceneProblem{"/format", "is missing, expected \"demo.scene\""});
        const auto scene = decode_scene(R"({"format": "demo.scene", "version": 0})", "demo.scene");
        CHECK(scene.status == Document::Read::unreadable);
        CHECK(scene.problems == std::vector<SceneProblem>{{"/version", "0 is not a version (1 or more)"}});
    }
    SUBCASE("no data, or data that is no object") {
        auto scene = decode_scene(R"({"format": "demo.scene", "version": 1, "name": "A"})", "demo.scene");
        CHECK(scene.status == Document::Read::unreadable);
        CHECK(scene.problems == std::vector<SceneProblem>{{"/data", "is missing"}});
        scene =
            decode_scene(R"({"format": "demo.scene", "version": 1, "name": "A", "data": []})", "demo.scene");
        CHECK(scene.problems == std::vector<SceneProblem>{{"/data", "an array, expected an object"}});
    }
    SUBCASE("a missing name, a summary of the wrong type and an unknown field leave the data readable") {
        const auto scene = decode_scene(
            R"({"format": "demo.scene", "version": 1, "summary": 3, "data": {}, "author": "me"})",
            "demo.scene");
        CHECK(scene.status == Document::Read::read);
        CHECK(scene.data == nlohmann::json::object());
        CHECK(scene.problems == std::vector<SceneProblem>{{"/name", "is missing"},
                                                          {"/summary", "a number, expected text"},
                                                          {"/author", "is not a known field"}});
    }
    SUBCASE("an empty or overlong name") {
        CHECK(decode_scene(encode_scene("demo.scene", 1, "", "", nlohmann::json::object()), "demo.scene")
                  .problems == std::vector<SceneProblem>{{"/name", "is empty"}});
        const auto scene = decode_scene(
            encode_scene("demo.scene", 1, std::string(61, 'a'), "", nlohmann::json::object()), "demo.scene");
        CHECK(scene.problems == std::vector<SceneProblem>{{"/name", "is 61 bytes long, at most 60"}});
        CHECK(scene.name.empty());
    }
}

TEST_CASE("A deeply nested format or version is a problem and not a crash") {
    constexpr std::size_t deep = 1'000'000;
    const auto nested = std::string(deep, '[') + std::string(deep, ']');
    const auto format = decode_scene("{\"format\": " + nested + "}", "demo.scene");
    CHECK(format.status == Document::Read::unreadable);
    CHECK(format.problems == std::vector<SceneProblem>{{"/format", "an array is not \"demo.scene\""}});
    const auto version =
        decode_scene("{\"format\": \"demo.scene\", \"version\": " + nested + "}", "demo.scene");
    CHECK(version.status == Document::Read::unreadable);
    CHECK(version.problems ==
          std::vector<SceneProblem>{{"/version", "an array is not a version (1 or more)"}});
}

TEST_CASE("Deep nesting anywhere in a scene file is a problem that names the kind, never a crash") {
    constexpr std::size_t deep = 200'000;
    const auto list = std::string(deep, '[') + std::string(deep, ']');
    std::string object;
    for (std::size_t each = 0; each < deep; ++each)
        object += "{\"a\":";
    object += "1" + std::string(deep, '}');
    const auto file = [](const std::string &format, const std::string &version, const std::string &name,
                         const std::string &rest) {
        return "{\"format\": " + format + ", \"version\": " + version + ", \"name\": " + name + rest + "}";
    };
    const std::string known = "\"demo.scene\"", data = ", \"data\": {}";
    const std::vector<std::pair<std::string, std::string>> nestings{{list, "an array"},
                                                                    {object, "an object"}};
    for (const auto &[nested, kind] : nestings) {
        CAPTURE(kind);
        const std::vector<std::pair<std::string, std::string>> broken{
            {"/format", file(nested, "1", "\"a\"", data)},
            {"/version", file(known, nested, "\"a\"", data)},
            {"/name", file(known, "1", nested, data)},
            {"/summary", file(known, "1", "\"a\"", ", \"summary\": " + nested + data)},
        };
        for (const auto &[where, text] : broken) {
            CAPTURE(where);
            const auto scene = decode_scene(text, "demo.scene");
            REQUIRE_FALSE(scene.problems.empty());
            CHECK(scene.problems.front().where == where);
            CHECK(scene.problems.front().message.starts_with(kind));
            CHECK(scene.problems.front().message.size() < 100);
        }
        const auto unknown =
            decode_scene(file(known, "1", "\"a\"", ", \"more\": " + nested + data), "demo.scene");
        REQUIRE(unknown.problems.size() == 1);
        CHECK(unknown.problems.front().message.size() < 100);
    }
    const auto rows = decode_scene(file(known, "1", "\"a\"", ", \"data\": " + list), "demo.scene");
    CHECK(rows.status == Document::Read::unreadable);
    CHECK(rows.problems == std::vector<SceneProblem>{{"/data", "an array, expected an object"}});
}

TEST_CASE("Decoding never touches a store") {
    MemoryStore store;
    store.write("demo/scenes/broken.json", "{");
    const auto scenes = kinetra_lab::user_scenes(store, "demo", "demo.scene");
    REQUIRE(scenes.size() == 1);
    CHECK(store.entries() == std::vector<StoreEntry>{{"demo/scenes/broken.json", 1}});
}

TEST_CASE("Every problem of a file is listed, each with its JSON pointer") {
    const auto problems =
        problems_of({{"radius", 0.05}, {"count", 2.5}, {"mode", "fast"}, {"agents", {{{"radius", 3}}}}});
    CHECK(problems == std::vector<SceneProblem>{
                          {"/data/radius", "0.05 is below 0.2"},
                          {"/data/count", "2.5 is not a whole number"},
                          {"/data/mode", "\"fast\" is not one of \"shuttle\", \"roam\""},
                          {"/data/agents/0/radius", "3 is above 2"},
                          {"/data/agents/0/stops", "is missing"},
                      });
}

TEST_CASE("Missing optional fields take their defaults without a problem") {
    const nlohmann::json data = nlohmann::json::object();
    std::vector<SceneProblem> problems;
    SceneFields fields(&data, "/data", problems);
    CHECK(fields.number("radius", 0.2, 2.0, 0.5) == 0.5);
    CHECK(fields.integer("count", 1, 200, 10) == 10);
    CHECK(fields.boolean("loop", true));
    CHECK(fields.text("label", 8, "none") == "none");
    CHECK(fields.choice("mode", {"shuttle", "roam"}, 1) == 1);
    CHECK(fields.vec2("home", {{-1, -1}, {1, 1}}, {0.5F, 0.25F}).x == doctest::Approx(0.5));
    CHECK(fields.array("agents", 0, 3).empty());
    CHECK_FALSE(fields.has("radius"));
    fields.finish();
    CHECK(problems.empty());
}

TEST_CASE("Valid fields read as given") {
    const nlohmann::json data = {{"radius", 1},
                                 {"count", 3.0},
                                 {"loop", true},
                                 {"label", "slow"},
                                 {"mode", "roam"},
                                 {"home", {-22, 14}},
                                 {"agents", {{{"stops", {1}}}}}};
    std::vector<SceneProblem> problems;
    SceneFields fields(&data, "/data", problems);
    CHECK(fields.number("radius", 0.2, 2.0, 0.5) == 1.0);
    CHECK(fields.integer("count", 1, 200, 10) == 3);
    CHECK(fields.boolean("loop", false));
    CHECK(fields.text("label", 8, "") == "slow");
    CHECK(fields.choice("mode", {"shuttle", "roam"}, 0) == 1);
    const auto home = fields.vec2("home", {{-22, -14}, {22, 14}}, {});
    CHECK(home.x == doctest::Approx(-22));
    CHECK(home.y == doctest::Approx(14));
    const auto agents = fields.array("agents", 1, 3);
    REQUIRE(agents.size() == 1);
    auto agent = agents[0].object();
    CHECK(agent.array("stops", 1, 8).size() == 1);
    agent.finish();
    fields.finish();
    CHECK(problems.empty());
}

TEST_CASE("Wrong types, non-finite numbers and shapes are problems") {
    const nlohmann::json data = {{"radius", "big"},        {"count", 300},    {"loop", 1},
                                 {"label", "too long!"},   {"mode", 2},       {"home", {30, 0}},
                                 {"agents", {1, 2, 3, 4}}, {"a/b~c", nullptr}};
    std::vector<SceneProblem> problems;
    SceneFields fields(&data, "/data", problems);
    CHECK(fields.number("radius", 0.2, 2.0, 0.5) == 0.5);
    CHECK(fields.integer("count", 1, 200, 10) == 10);
    CHECK_FALSE(fields.boolean("loop", false));
    CHECK(fields.text("label", 8, "") == "");
    CHECK(fields.choice("mode", {"shuttle", "roam"}, 0) == 0);
    (void)fields.vec2("home", {{-22, -14}, {22, 14}}, {});
    CHECK(fields.array("agents", 0, 3).empty());
    fields.finish();
    CHECK(problems == std::vector<SceneProblem>{
                          {"/data/radius", "a string, expected a number"},
                          {"/data/count", "300 is above 200"},
                          {"/data/loop", "a number, expected true or false"},
                          {"/data/label", "is 9 bytes long, at most 8"},
                          {"/data/mode", "a number, expected one of \"shuttle\", \"roam\""},
                          {"/data/home", "[30,0] is outside [-22, -14] to [22, 14]"},
                          {"/data/agents", "has 4 elements, at most 3"},
                          {"/data/a~1b~0c", "is not a known field"},
                      });

    problems.clear();
    const nlohmann::json odd = {{"home", {1}}, {"far", std::numeric_limits<double>::infinity()}, {"sub", 4}};
    SceneFields more(&odd, "", problems);
    (void)more.vec2("home", {{-1, -1}, {1, 1}}, {});
    (void)more.number("far", 0, 1, 0);
    auto sub = more.object("sub");
    (void)sub.number("x", 0, 1, 0);
    sub.finish();
    more.finish();
    CHECK(problems == std::vector<SceneProblem>{{"/home", "is not a point [x, y] of two numbers"},
                                                {"/far", "is not a finite number"},
                                                {"/sub", "a number, expected an object"}});
}

TEST_CASE("An array with too few elements is a problem, and its elements are still read") {
    const nlohmann::json data = {{"stops", nlohmann::json::array({0.5})}};
    std::vector<SceneProblem> problems;
    SceneFields fields(&data, "/data/agents/3", problems);
    const auto stops = fields.array("stops", 2, 8);
    REQUIRE(stops.size() == 1);
    CHECK(stops[0].where() == "/data/agents/3/stops/0");
    CHECK(stops[0].number(0, 1, 0) == 0.5);
    CHECK(problems == std::vector<SceneProblem>{{"/data/agents/3/stops", "has 1 elements, at least 2"}});
}

TEST_CASE("A scene's slug and entry") {
    CHECK(kinetra_lab::scene_slug("Big Maze #2") == "big-maze-2");
    CHECK(kinetra_lab::scene_slug("  --Rally--  ") == "rally");
    CHECK(kinetra_lab::scene_slug("Café crème") == "caf-cr-me");
    CHECK(kinetra_lab::scene_slug("") == "scene");
    CHECK(kinetra_lab::scene_slug("!!!") == "scene");
    CHECK(kinetra_lab::scene_slug(std::string(50, 'a')) == std::string(40, 'a'));
    CHECK(kinetra_lab::scene_slug(std::string(39, 'a') + " b") == std::string(39, 'a'));
    CHECK(kinetra_lab::scene_entry("demo", "Big Maze #2") == "demo/scenes/big-maze-2.json");
    CHECK_THROWS_AS((void)kinetra_lab::scene_entry("", "a"), std::invalid_argument);
    CHECK_THROWS_AS((void)kinetra_lab::scene_entry("a/b", "a"), std::invalid_argument);
    CHECK_THROWS_AS((void)kinetra_lab::scene_entry("Demo", "a"), std::invalid_argument);
}

TEST_CASE("A person's scenes of one lab are listed by name, with their problems") {
    MemoryStore store;
    store.write("demo/scenes/zeta.json", encode_scene("demo.scene", 1, "Alpha", "First", {{"walls", 1}}));
    store.write("demo/scenes/beta.json", "{ not json");
    store.write("demo/scenes/unnamed.json",
                R"({"format": "demo.scene", "version": 1, "data": {"walls": 2}})");
    store.write("demo/scenes/old.json.unreadable", encode_scene("demo.scene", 1, "Old", "", {}));
    store.write("demo/scenes/deeper/c.json", encode_scene("demo.scene", 1, "Deeper", "", {}));
    store.write("demo/scenes/notes.txt", "hello");
    store.write("demo/record.json", encode_scene("demo.scene", 1, "Record", "", {}));
    store.write("dotio/scenes/fast.json", encode_scene("dotio.balance", 1, "Fast", "", {}));

    const auto scenes = kinetra_lab::user_scenes(store, "demo", "demo.scene");
    REQUIRE(scenes.size() == 3);
    CHECK(scenes[0].name == "Alpha");
    CHECK(scenes[0].entry == "demo/scenes/zeta.json");
    CHECK(scenes[0].summary == "First");
    CHECK(scenes[0].problems.empty());
    CHECK(scenes[1].name == "beta");
    CHECK(scenes[1].problems.size() == 1);
    CHECK(scenes[2].name == "unnamed");
    CHECK(scenes[2].problems == std::vector<SceneProblem>{{"/name", "is missing"}});

    SUBCASE("with the lab's own check of the data") {
        const auto checked =
            kinetra_lab::user_scenes(store, "demo", "demo.scene", {},
                                     [](const nlohmann::json &data, std::vector<SceneProblem> &problems) {
                                         SceneFields fields(&data, "/data", problems);
                                         (void)fields.integer("walls", 0, 1, 0);
                                         fields.finish();
                                     });
        CHECK(checked[0].problems.empty());
        CHECK(checked[1].problems.size() == 1);
        CHECK(checked[2].problems ==
              std::vector<SceneProblem>{{"/name", "is missing"}, {"/data/walls", "2 is above 1"}});
    }
    SUBCASE("with a check that throws") {
        const auto checked = kinetra_lab::user_scenes(
            store, "demo", "demo.scene", {},
            [](const nlohmann::json &, std::vector<SceneProblem> &) { throw std::logic_error("no walls"); });
        REQUIRE(checked.size() == 3);
        CHECK(checked[0].problems == std::vector<SceneProblem>{{"/data", "could not be checked: no walls"}});
        CHECK(checked[1].problems.size() == 1);
    }
    CHECK(kinetra_lab::user_scenes(store, "evo", "evo.world").empty());
}
