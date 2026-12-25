#include "demo/presentation/scene_file.h"

#include "demo/simulation.h"
#include "demo/world/rule_runner.h"

#include <kinetra/simulation/math.h>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace demo {
namespace {
using kinetra::Aabb;
using kinetra::Vec2;
using kinetra_lab::SceneFields;
using kinetra_lab::SceneProblem;
using kinetra_lab::SceneValue;
using nlohmann::json;

constexpr Aabb field = Simulation::scenario_area;
constexpr Aabb sizes{{0.01f, 0.01f}, {44, 28}};
constexpr Aabb offsets{{-44, -28}, {44, 28}};
constexpr double longest_pause = 60;
constexpr double fastest_lure = 30;
constexpr double farthest_start = 10000;
constexpr std::size_t most_points = 256;
constexpr std::size_t most_lures = 64;
constexpr Vec2 nowhere{std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::quiet_NaN()};
constexpr std::string_view turns[] = {"together", "alone"};

json number(float value) {
    char text[32];
    const auto written = std::to_chars(std::begin(text), std::end(text), value);
    return json::parse(std::string_view(text, std::size_t(written.ptr - text)));
}

json point(Vec2 value) {
    return json::array({number(value.x), number(value.y)});
}

json points(const std::vector<Vec2> &values) {
    auto list = json::array();
    for (const auto value : values)
        list.push_back(point(value));
    return list;
}

json wall_json(const Wall &wall) {
    json written = wall.shape == Wall::Shape::box
                       ? json{{"box", point(wall.center)}, {"half", point(wall.half_size)}}
                       : json{{"circle", point(wall.center)}, {"radius", number(wall.radius)}};
    if (!wall.name.empty())
        written["name"] = wall.name;
    return written;
}

json area_json(Aabb area) {
    return json::array({point(area.min), point(area.max)});
}

json script_json(const ScriptPlan &plan) {
    return std::visit(
        [](const auto &script) -> json {
            using Plan = std::decay_t<decltype(script)>;
            if constexpr (std::is_same_v<Plan, ShuttlePlan>) {
                auto stops = json::array();
                for (const auto &agent : script.stops)
                    stops.push_back(points(agent));
                return {{"shuttle",
                         {{"stops", std::move(stops)},
                          {"turn", std::string(turns[script.turn == Turn::together ? 0 : 1])},
                          {"pause", number(script.pause)}}}};
            } else if constexpr (std::is_same_v<Plan, RoamPlan>) {
                return {{"roam", {{"area", area_json(script.area)}, {"pause", number(script.pause)}}}};
            } else {
                auto lures = json::array();
                for (const auto &lure : script.lures)
                    lures.push_back({{"loop", points(lure.loop)},
                                     {"speed", number(lure.speed)},
                                     {"start", number(lure.start)}});
                auto slots = json::array();
                for (const auto &slot : script.slots)
                    slots.push_back({{"lure", slot.lure}, {"offset", point(slot.offset)}});
                return {
                    {"follow",
                     {{"lures", std::move(lures)}, {"slots", std::move(slots)}, {"rotate", script.rotate}}}};
            }
        },
        plan);
}

json rule_json(const RulePlan &rule) {
    json written{{"at", number(rule.at)}};
    if (rule.open) {
        written["open"] = rule.open->wall;
        written["for"] = number(rule.open->seconds);
    } else {
        written["enter"] = {{"agents", rule.enter.agents},
                            {"area", area_json(rule.enter.area)},
                            {"stops", points(rule.enter.stops)},
                            {"leave", rule.enter.leave}};
    }
    if (rule.every > 0) {
        written["every"] = number(rule.every);
        if (rule.times > 0)
            written["times"] = rule.times;
    }
    return written;
}

std::vector<Vec2> read_points(const SceneValue &value, std::size_t fewest) {
    std::vector<Vec2> read;
    for (const auto &element : value.array(fewest, most_points))
        read.push_back(element.vec2(field, {}));
    return read;
}

std::optional<Aabb> read_area(const SceneValue &value) {
    const auto corners = value.array(2, 2);
    if (corners.size() != 2)
        return std::nullopt;
    const Aabb area{corners[0].vec2(field, nowhere), corners[1].vec2(field, nowhere)};
    if (!kinetra::finite(area.min) || !kinetra::finite(area.max))
        return std::nullopt;
    if (!(area.min.x < area.max.x && area.min.y < area.max.y)) {
        value.problem("needs its lower left corner first, then its upper right one");
        return std::nullopt;
    }
    return area;
}

float read_pause(SceneFields &fields) {
    return float(fields.number("pause", 0, longest_pause, 0));
}

ShuttlePlan read_shuttle(SceneFields fields, std::size_t agents) {
    ShuttlePlan plan;
    for (const auto &stops : fields.array("stops", agents, agents))
        plan.stops.push_back(read_points(stops, 2));
    plan.turn = fields.choice("turn", {turns[0], turns[1]}, 0) == 0 ? Turn::together : Turn::alone;
    plan.pause = read_pause(fields);
    fields.finish();
    return plan;
}

RoamPlan read_roam(SceneFields fields) {
    RoamPlan plan;
    plan.area = read_area(fields.field("area")).value_or(Aabb{});
    plan.pause = read_pause(fields);
    fields.finish();
    return plan;
}

FollowPlan read_follow(SceneFields fields, std::size_t agents) {
    FollowPlan plan;
    for (const auto &value : fields.array("lures", 1, most_lures)) {
        auto lure_fields = value.object();
        Lure lure;
        const auto loop = lure_fields.field("loop");
        lure.loop = read_points(loop, 2);
        if (loop.present() && lure.loop.size() >= 2 && !(kinetra::loop_length(lure.loop) > 0))
            loop.problem("has no length: its points are all the same");
        const auto speed = lure_fields.field("speed");
        lure.speed = float(speed.number(0, fastest_lure, 1));
        if (speed.present() && !(lure.speed > 0))
            speed.problem("must be above 0");
        lure.start = float(lure_fields.number("start", 0, farthest_start, 0));
        lure_fields.finish();
        plan.lures.push_back(std::move(lure));
    }
    const int last_lure = plan.lures.empty() ? 0 : int(plan.lures.size()) - 1;
    for (const auto &value : fields.array("slots", agents, agents)) {
        auto slot_fields = value.object();
        Slot slot;
        slot.lure = std::size_t(slot_fields.integer("lure", 0, last_lure, 0));
        slot.offset = slot_fields.vec2("offset", offsets, {});
        slot_fields.finish();
        plan.slots.push_back(slot);
    }
    plan.rotate = fields.boolean("rotate", false);
    fields.finish();
    return plan;
}

std::optional<ScriptPlan> read_script(const SceneValue &value, std::size_t agents) {
    if (!value.present())
        return std::nullopt;
    auto fields = value.object();
    std::optional<ScriptPlan> plan;
    if (fields.has("shuttle"))
        plan = read_shuttle(fields.object("shuttle"), agents);
    else if (fields.has("roam"))
        plan = read_roam(fields.object("roam"));
    else if (fields.has("follow"))
        plan = read_follow(fields.object("follow"), agents);
    else if (value.raw()->is_object())
        value.problem("needs one of shuttle, roam or follow");
    fields.finish();
    return plan;
}

EnterPlan read_enter(const SceneValue &value, float radius,
                     const std::optional<std::vector<kinetra::Body>> &walls) {
    EnterPlan plan;
    auto fields = value.object();
    if (!value.raw()->is_object())
        return plan;
    const auto agents = fields.field("agents");
    if (!agents.present())
        agents.problem("is missing");
    plan.agents = std::size_t(agents.integer(1, scene_most_entering, 1));
    const auto area = fields.field("area");
    if (const auto read = read_area(area)) {
        plan.area = *read;
        if (walls && !entrance_open(plan, radius, *walls))
            area.problem("has no room for an agent of radius " + number(radius).dump() + ": walls fill it");
    }
    plan.stops = read_points(fields.field("stops"), 1);
    plan.leave = fields.boolean("leave", true);
    fields.finish();
    return plan;
}

OpenPlan read_open(SceneFields &fields, float every, const std::optional<std::vector<std::string>> &names) {
    OpenPlan plan;
    const auto wall = fields.field("open");
    plan.wall = wall.text(kinetra_lab::scene_name_longest, "");
    const bool read = *wall.raw() == plan.wall;
    if (read && names && (plan.wall.empty() || std::ranges::find(*names, plan.wall) == names->end()))
        wall.problem("names no wall: " + json(plan.wall).dump());
    const auto lasts = fields.field("for");
    if (!lasts.present())
        lasts.problem("is missing: how many seconds the wall is away");
    plan.seconds = float(lasts.number(0, scene_longest_time, 1));
    if (!(plan.seconds > 0))
        lasts.problem("must be above 0");
    else if (every > 0 && plan.seconds > every && lasts.raw()->is_number())
        lasts.problem(number(plan.seconds).dump() + " is longer than every, " + number(every).dump());
    return plan;
}

RulePlan read_rule(const SceneValue &value, float radius,
                   const std::optional<std::vector<kinetra::Body>> &walls,
                   const std::optional<std::vector<std::string>> &names) {
    RulePlan rule;
    auto fields = value.object();
    rule.at = float(fields.number("at", 0, scene_longest_time, 0));
    const auto every = fields.field("every");
    if (every.present())
        rule.every = float(every.number(scene_shortest_interval, scene_longest_time, 0));
    const auto times = fields.field("times");
    if (times.present()) {
        rule.times = std::uint64_t(times.integer(1, scene_most_times, 1));
        if (!every.present())
            times.problem("needs every: without it the rule runs once");
    }
    const bool enters = fields.has("enter"), opens = fields.has("open");
    if (enters)
        rule.enter = read_enter(fields.field("enter"), radius, walls);
    if (opens)
        rule.open = read_open(fields, rule.every, names);
    else if (enters && fields.has("for"))
        fields.field("for").problem("is not a known field beside enter: it goes with open");
    if (enters && opens)
        value.problem("has two actions, enter and open: give each a rule of its own");
    else if (!enters && !opens && value.raw()->is_object())
        value.problem("needs an action: enter ({\"agents\": n, \"area\": [[x, y], [x, y]], \"stops\": "
                      "[[x, y]]}) or open (\"the name of a wall\", with \"for\": seconds)");
    fields.finish();
    return rule;
}

Wall read_wall(const SceneValue &value) {
    auto fields = value.object();
    Wall wall;
    if (fields.has("box")) {
        wall = Wall::box(fields.vec2("box", field, {}), fields.vec2("half", sizes, {1, 1}));
    } else if (fields.has("circle")) {
        wall = Wall::circle(fields.vec2("circle", field, {}),
                            float(fields.number("radius", sizes.min.x, sizes.max.y, 1)));
    } else if (value.raw()->is_object()) {
        value.problem("needs a box ({\"box\": [x, y], \"half\": [w, h]}) or a circle ({\"circle\": [x, y], "
                      "\"radius\": r})");
    }
    if (const auto name = fields.field("name"); name.present()) {
        wall.name = name.text(kinetra_lab::scene_name_longest, "");
        if (*name.raw() == "")
            name.problem("is empty");
    }
    fields.finish();
    return wall;
}

std::optional<std::vector<std::string>>
read_names(const SceneValue &list, const std::vector<SceneValue> &values, const std::vector<Wall> &walls) {
    std::vector<std::string> names;
    bool known = !list.present() || (list.raw()->is_array() && list.raw()->size() == values.size());
    for (std::size_t i = 0; i < walls.size(); ++i) {
        const auto &name = walls[i].name;
        const auto first = std::size_t(std::ranges::find(names, name) - names.begin());
        names.push_back(name);
        if (!name.empty() && first < i)
            values[i].object().field("name").problem("is also the name of wall " + std::to_string(first));
        known = known && !(name.empty() && values[i].raw()->is_object() && values[i].raw()->contains("name"));
    }
    return known ? std::optional(std::move(names)) : std::nullopt;
}

void require_outside_doors(SceneFields &fields, const SceneLayout &layout) {
    constexpr float touching = kinetra::ContactSettings{}.penetration_slop;
    const auto doors = scene_doors(layout);
    const auto check = [&](const SceneValue &value, const kinetra::Body &body, const std::string &what) {
        for (const auto &door : doors)
            if (!clear_of(door.body, body, touching))
                value.problem(what + " in the wall " + json(door.name).dump() + ", which opens and closes");
    };
    check(fields.field("player"), player_body(layout.player), "stands");
    for (const auto &prop : scene_props(layout))
        check(fields.field("props"), prop, "puts a prop at " + point(prop.position).dump());
    const auto agents = fields.array("agents", 0, scene_most_agents);
    for (std::size_t i = 0; i < agents.size(); ++i)
        check(agents[i], agent_body(layout.homes[i], layout.radius), "stands");
}
}

std::vector<kinetra_lab::Document::Migration> scene_migrations() {
    std::vector<kinetra_lab::Document::Migration> migrations;
    migrations.emplace_back([](json data) { return data; });
    return migrations;
}

std::string scene_json(const SceneLayout &layout, std::string_view name, std::string_view summary) {
    auto walls = json::array();
    for (const auto &wall : layout.walls)
        walls.push_back(wall_json(wall));
    json data{{"player", point(layout.player)},
              {"radius", number(layout.radius)},
              {"props", layout.props},
              {"walls", std::move(walls)},
              {"agents", points(layout.homes)}};
    if (layout.script)
        data["script"] = script_json(*layout.script);
    if (!layout.rules.empty()) {
        auto rules = json::array();
        for (const auto &rule : layout.rules)
            rules.push_back(rule_json(rule));
        data["rules"] = std::move(rules);
    }
    return kinetra_lab::encode_scene(scene_format, scene_version, name, summary, data);
}

SceneLayout read_scene_data(const json &data, std::vector<SceneProblem> &problems) {
    SceneFields fields(&data, "/data", problems);
    SceneLayout layout;
    const std::size_t problems_at_start = problems.size();
    layout.player = fields.vec2("player", field, layout.player);
    const std::size_t problems_before = problems.size();
    layout.radius =
        float(fields.number("radius", scene_smallest_radius, scene_largest_radius, layout.radius));
    layout.props = fields.boolean("props", false);
    const auto wall_values = fields.array("walls", 0, scene_most_walls);
    for (const auto &wall : wall_values)
        layout.walls.push_back(read_wall(wall));
    const auto names = read_names(fields.field("walls"), wall_values, layout.walls);
    const auto walls = problems.size() == problems_before
                           ? std::optional<std::vector<kinetra::Body>>(scene_walls(layout))
                           : std::nullopt;
    for (const auto &home : fields.array("agents", 0, scene_most_agents))
        layout.homes.push_back(home.vec2(field, {}));
    layout.script = read_script(fields.field("script"), layout.homes.size());
    for (const auto &rule : fields.array("rules", 0, scene_most_rules))
        layout.rules.push_back(read_rule(rule, layout.radius, walls, names));
    if (problems.size() == problems_at_start)
        require_outside_doors(fields, layout);
    fields.finish();
    return layout;
}

SceneFile read_scene(std::string_view text) {
    auto decoded = kinetra_lab::decode_scene(text, scene_format, scene_migrations());
    SceneFile file{.name = std::move(decoded.name),
                   .summary = std::move(decoded.summary),
                   .layout = {},
                   .problems = std::move(decoded.problems)};
    if (decoded.data.is_object())
        file.layout = read_scene_data(decoded.data, file.problems);
    else if (file.problems.empty())
        file.problems.push_back({"", "The file holds no Demo scene"});
    return file;
}

}
