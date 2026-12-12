#include "demo/presentation/scene_file.h"

#include "demo/simulation.h"

#include <kinetra/simulation/math.h>

#include <charconv>
#include <cstddef>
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

/// Where every point of a scene lies: the field inside the frame walls.
constexpr Aabb field = Simulation::scenario_area;
/// A wall's half size, a slot's offset: at most the field's own size.
constexpr Aabb sizes{{0.01f, 0.01f}, {44, 28}};
constexpr Aabb offsets{{-44, -28}, {44, 28}};
/// The longest pause at a stop or point, in seconds; the fastest lure, in units per second;
/// the farthest a lure starts along its loop, in world units.
constexpr double longest_pause = 60;
constexpr double fastest_lure = 30;
constexpr double farthest_start = 10000;
/// The most points of a shuttle's stops or a lure's loop, and the most lures.
constexpr std::size_t most_points = 256;
constexpr std::size_t most_lures = 64;
constexpr std::string_view turns[] = {"together", "alone"};

/// `value` as the shortest decimal that reads back to the same float: 0.55f is written 0.55,
/// not as the double it widens to.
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
    if (wall.shape == Wall::Shape::box)
        return {{"box", point(wall.center)}, {"half", point(wall.half_size)}};
    return {{"circle", point(wall.center)}, {"radius", number(wall.radius)}};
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
                return {{"roam",
                         {{"area", json::array({point(script.area.min), point(script.area.max)})},
                          {"pause", number(script.pause)}}}};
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

/// The points of `value`, an array of `fewest` to `most` points inside the field.
std::vector<Vec2> read_points(const SceneValue &value, std::size_t fewest, std::size_t most = most_points) {
    std::vector<Vec2> read;
    for (const auto &element : value.array(fewest, most))
        read.push_back(element.vec2(field, {}));
    return read;
}

float read_pause(SceneFields &fields) {
    return float(fields.number("pause", 0, longest_pause, 0));
}

ShuttlePlan read_shuttle(SceneFields fields, std::size_t agents) {
    ShuttlePlan plan;
    // One list of stops per agent, each of two or more: what Showcase::shuttle() takes.
    for (const auto &stops : fields.array("stops", agents, agents))
        plan.stops.push_back(read_points(stops, 2));
    plan.turn = fields.choice("turn", {turns[0], turns[1]}, 0) == 0 ? Turn::together : Turn::alone;
    plan.pause = read_pause(fields);
    fields.finish();
    return plan;
}

RoamPlan read_roam(SceneFields fields) {
    RoamPlan plan;
    const auto area = fields.field("area");
    const auto corners = read_points(area, 2, 2);
    if (corners.size() == 2) {
        plan.area = {corners[0], corners[1]};
        if (!(corners[0].x < corners[1].x && corners[0].y < corners[1].y))
            area.problem("needs its lower left corner first, then its upper right one");
    }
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
    // A second script besides the first is a field not asked for.
    fields.finish();
    return plan;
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
    fields.finish();
    return wall;
}
} // namespace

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
    return kinetra_lab::encode_scene(scene_format, scene_version, name, summary, data);
}

SceneLayout read_scene_data(const json &data, std::vector<SceneProblem> &problems) {
    SceneFields fields(&data, "/data", problems);
    SceneLayout layout;
    layout.player = fields.vec2("player", field, layout.player);
    layout.radius =
        float(fields.number("radius", scene_smallest_radius, scene_largest_radius, layout.radius));
    layout.props = fields.boolean("props", false);
    for (const auto &wall : fields.array("walls", 0, scene_most_walls))
        layout.walls.push_back(read_wall(wall));
    for (const auto &home : fields.array("agents", 0, scene_most_agents))
        layout.homes.push_back(home.vec2(field, {}));
    layout.script = read_script(fields.field("script"), layout.homes.size());
    fields.finish();
    return layout;
}

SceneFile read_scene(std::string_view text) {
    auto decoded = kinetra_lab::decode_scene(text, scene_format);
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

} // namespace demo
