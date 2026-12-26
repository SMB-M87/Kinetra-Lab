#include "demo/simulation.h"
#include "demo/testing/scenes.h"
#include "demo/testing/smoothed_paths.h"
#include "kinetra_lab/testing/test_support.h"

#include <kinetra/simulation/physics.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using demo::testing::max_penetration;
using demo::testing::tick;
using demo::testing::wall;
using kinetra::Body;
using kinetra::Vec2;

constexpr int arrival_tolerance_ticks = 6;
constexpr float approach_tolerance = 0.02f;
constexpr float divergence = 0.01f;
constexpr float arrival = 0.6f;
constexpr float chunk = demo::Terrain::chunk_size;

struct Trip {
    Vec2 from, to;
};

struct Scene {
    std::string_view name;
    std::vector<Body> inner;
    std::vector<Trip> trips;
    int ticks{2400};
};

struct Transform {
    int quarter_turns{};
    Vec2 offset{};
    bool reverse{};
};

Vec2 transformed(Vec2 point, const Transform &transform) {
    for (int turn = 0; turn < transform.quarter_turns; ++turn)
        point = {-point.y, point.x};
    return point + transform.offset;
}

Body transformed(Body body, const Transform &transform) {
    body.position = transformed(body.position, transform);
    if (transform.quarter_turns % 2 != 0)
        body.half_extents = {body.half_extents.y, body.half_extents.x};
    return body;
}

struct Outcome : kinetra_lab::testing::PassingTally {
    std::vector<int> arrival_ticks;
    int travel_ticks{};
    std::size_t deep_ticks{};
    float closest{std::numeric_limits<float>::infinity()};
    std::vector<std::vector<Vec2>> positions;
    Vec2 origin{};
    std::vector<kinetra::PassingEvent> events;
};

Outcome run(const Scene &scene, const Transform &transform, bool reciprocal) {
    std::vector walls{wall({0, -14.5f}, {23, 0.5f}), wall({0, 14.5f}, {23, 0.5f}),
                      wall({-22.5f, 0}, {0.5f, 14}), wall({22.5f, 0}, {0.5f, 14})};
    walls.insert(walls.end(), scene.inner.begin(), scene.inner.end());
    for (auto &body : walls)
        body = transformed(body, transform);
    const auto agents = scene.trips.size();
    std::vector<std::size_t> original(agents);
    for (std::size_t i = 0; i < agents; ++i)
        original[i] = transform.reverse ? agents - 1 - i : i;
    std::vector movers{transformed(demo::testing::mover({-20, -12}, 0.4f), transform)};
    for (std::size_t i = 0; i < agents; ++i)
        movers.push_back(transformed(demo::testing::mover(scene.trips[original[i]].from), transform));
    const auto area = demo::testing::arena_area;
    const auto a = transformed(area.min, transform), b = transformed(area.max, transform);
    demo::Simulation world(0, 7, demo::Scenario::gravity);
    world.arrange(std::move(movers), 0, std::move(walls),
                  {{std::min(a.x, b.x), std::min(a.y, b.y)}, {std::max(a.x, b.x), std::max(a.y, b.y)}});
    Outcome result;
    result.origin = world.origin();
    world.place_agents(world.bodies().movers().subspan(1), 7);
    world.set_reciprocal_avoidance(reciprocal);
    world.set_passing(true);
    std::vector<Vec2> goals(agents);
    for (std::size_t i = 0; i < agents; ++i) {
        goals[original[i]] = transformed(scene.trips[original[i]].to, transform) - result.origin;
        world.command_agent(i, goals[original[i]]);
    }
    result.arrival_ticks.assign(agents, -1);
    for (int t = 0; t < scene.ticks; ++t) {
        world.update(tick, {});
        const bool travelling =
            std::ranges::any_of(result.arrival_ticks, [](int arrived) { return arrived < 0; });
        result.travel_ticks += travelling;
        const auto events = world.passing().events();
        result.events.insert(result.events.end(), events.begin(), events.end());
        if (travelling) {
            for (const auto &event : world.passing().events())
                result.count(event);
            result.deep_ticks += demo::testing::deepest_overlap(world) > max_penetration;
        }
        auto &positions = result.positions.emplace_back(agents);
        for (std::size_t i = 0; i < agents; ++i)
            positions[original[i]] = demo::testing::position(world, i);
        for (std::size_t i = 0; i < agents; ++i) {
            if (result.arrival_ticks[i] < 0 && kinetra::distance(positions[i], goals[i]) < arrival)
                result.arrival_ticks[i] = t + 1;
            for (std::size_t j = i + 1; j < agents && travelling; ++j)
                result.closest = std::min(result.closest, kinetra::distance(positions[i], positions[j]));
        }
    }
    return result;
}

std::string describe(const Outcome &outcome) {
    std::ostringstream text;
    text << std::fixed << std::setprecision(4);
    for (const auto arrival_tick : outcome.arrival_ticks)
        text << arrival_tick << ' ';
    text << "| closest " << outcome.closest << " | formed " << outcome.formed << " crossings "
         << outcome.crossings << " completed " << outcome.completed << " obstructed " << outcome.obstructed
         << " other " << outcome.other_ends << " | deep ticks " << outcome.deep_ticks;
    return text.str();
}

std::string describe_parting(const Outcome &base, const Outcome &other, const Transform &transform) {
    float farthest = 0;
    std::optional<std::size_t> first;
    const auto end = std::size_t(std::max(base.travel_ticks, other.travel_ticks));
    for (std::size_t t = 0; t < std::min(end, base.positions.size()); ++t)
        for (std::size_t agent = 0; agent < base.positions[t].size(); ++agent) {
            const float apart =
                kinetra::distance(other.positions[t][agent] + other.origin,
                                  transformed(base.positions[t][agent] + base.origin, transform));
            farthest = std::max(farthest, apart);
            if (apart > divergence && !first)
                first = t + 1;
        }
    std::ostringstream text;
    text << std::fixed << std::setprecision(4) << "farthest apart " << farthest << " while travelling";
    if (first)
        text << ", more than " << divergence << " from tick " << *first;
    return text.str();
}

enum class Models { both, reciprocal, legacy };

void check_relation(std::string_view name, const Scene &scene, const Transform &transform,
                    Models models = Models::both) {
    for (const bool reciprocal : {true, false}) {
        if ((models == Models::reciprocal && !reciprocal) || (models == Models::legacy && reciprocal))
            continue;
        const auto base = run(scene, {}, reciprocal);
        const auto other = run(scene, transform, reciprocal);
        std::ostringstream report;
        report << name << " on " << scene.name
               << (reciprocal ? " under reciprocal avoidance" : " under legacy steering")
               << "\n    authored:    " << describe(base) << "\n    transformed: " << describe(other)
               << "\n    " << describe_parting(base, other, transform);
        if (demo::testing::print_golden())
            MESSAGE(report.str());
        INFO(report.str());
        REQUIRE(std::ranges::none_of(base.arrival_ticks, [](int arrived) { return arrived < 0; }));
        for (std::size_t agent = 0; agent < base.arrival_ticks.size(); ++agent)
            CHECK_MESSAGE(
                (other.arrival_ticks[agent] >= 0 &&
                 std::abs(other.arrival_ticks[agent] - base.arrival_ticks[agent]) <= arrival_tolerance_ticks),
                "Agent " << agent << " arrives at another tick");
        CHECK(other.formed == base.formed);
        CHECK(other.crossings == base.crossings);
        CHECK(other.completed == base.completed);
        CHECK(other.obstructed == base.obstructed);
        CHECK(other.other_ends == base.other_ends);
        CHECK(other.deep_ticks == 0);
        CHECK_MESSAGE(std::abs(other.closest - base.closest) <= approach_tolerance,
                      "The closest approach differs");
    }
}

Scene head_on() {
    return {"head-on", {}, {{{-12, 0}, {12, 0}}, {{12, 0}, {-12, 0}}}};
}

Scene column() {
    return {"column", {}, {{{-14, 0}, {14, 0}}, {{12, 0}, {-12, 0}}, {{15, 0}, {-15, 0}}}};
}

Scene crossing() {
    return {"crossing", {}, {{{-12, 0}, {12, 0}}, {{0, -10}, {0, 10}}}};
}

Scene doorway() {
    std::vector<Trip> trips;
    for (const float side : {-1.f, 1.f})
        for (int row = 0; row < 3; ++row) {
            const Vec2 home{side * (9.f + 2.f * float(row)), 1.8f * float(row - 1)};
            trips.push_back({home, {-home.x, home.y}});
        }
    return {
        "doorway", {wall({0, -8.5f}, {0.7f, 5.5f}), wall({0, 8.5f}, {0.7f, 5.5f})}, std::move(trips), 3600};
}

void check_every_scene(std::string_view name, const Transform &transform) {
    for (const auto &scene : {head_on(), column(), crossing()})
        check_relation(name, scene, transform);
    check_relation(name, doorway(), transform, Models::reciprocal);
}
}

TEST_CASE("the scene transforms turn about the arena's center and move by whole chunks") {
    CHECK(transformed(Vec2{1, 2}, Transform{1}) == Vec2{-2, 1});
    CHECK(transformed(Vec2{1, 2}, Transform{2}) == Vec2{-1, -2});
    CHECK(transformed(Vec2{1, 2}, Transform{0, {chunk, 2 * chunk}}) == Vec2{33, 66});
    const auto box = transformed(wall({3, 4}, {1, 2}), Transform{1});
    CHECK(box.position == Vec2{-4, 3});
    CHECK(box.half_extents == Vec2{2, 1});
}

TEST_CASE("scenes turned by a quarter" * doctest::test_suite("long")) {
    check_every_scene("quarter turn", {1});
}

TEST_CASE("scenes turned by a half" * doctest::test_suite("long")) {
    check_every_scene("half turn", {2});
}

TEST_CASE("scenes turned by three quarters" * doctest::test_suite("long")) {
    check_every_scene("three quarter turns", {3});
}

TEST_CASE("scenes moved by one and two chunks" * doctest::test_suite("long")) {
    check_every_scene("near move", {0, {chunk, 2 * chunk}});
}

TEST_CASE("scenes with their agents added in reverse order" * doctest::test_suite("long")) {
    check_every_scene("reverse order", {0, {}, true});
}

namespace {
float opaque(float value) {
    volatile float stored = value;
    return stored;
}

Body scaled(Body body, float factor) {
    body.position = body.position * factor;
    body.velocity = body.velocity * factor;
    body.acceleration = body.acceleration * factor;
    body.half_extents = body.half_extents * factor;
    body.radius *= factor;
    for (auto &vertex : body.vertices)
        vertex = vertex * factor;
    return body;
}

struct ScaledRun {
    std::vector<Vec2> positions, velocities, accelerations, steering_points;
    std::vector<float> angles, turns;
    std::vector<kinetra::PassingEvent> events;
    std::ptrdiff_t on_field{};
};

struct ScaledModel {
    bool reciprocal{true};
    demo::WanderMode wander{demo::WanderMode::steering};
    bool mixed_shapes{};
    demo::PathSettings paths{};
};

ScaledRun run_scaled(const Scene &scene, const ScaledModel &model, float factor) {
    std::vector walls{wall({0, -14.5f}, {23, 0.5f}), wall({0, 14.5f}, {23, 0.5f}),
                      wall({-22.5f, 0}, {0.5f, 14}), wall({22.5f, 0}, {0.5f, 14})};
    walls.insert(walls.end(), scene.inner.begin(), scene.inner.end());
    for (auto &body : walls)
        body = scaled(body, factor);
    std::vector movers{scaled(demo::testing::mover({-20, -12}, 0.4f), factor)};
    for (std::size_t i = 0; i < scene.trips.size(); ++i) {
        auto body = demo::testing::mover(scene.trips[i].from);
        if (model.mixed_shapes && i % 3 == 1) {
            body.shape = kinetra::Shape::box;
            body.half_extents = {0.45f, 0.3f};
        } else if (model.mixed_shapes && i % 3 == 2) {
            const auto position = body.position;
            body = kinetra::regular_polygon(5, 0.45f);
            body.position = position;
            body.motion = kinetra::Motion::controlled;
            body.friction = 0;
        }
        movers.push_back(scaled(body, factor));
    }
    const auto area = demo::testing::arena_area;
    demo::Simulation world(0, 7, demo::Scenario::gravity, factor);
    auto &tuning = world.tuning();
    tuning.motion.max_speed *= factor;
    tuning.motion.max_acceleration *= factor;
    tuning.motion.clearance *= factor;
    tuning.motion.separation_radius *= factor;
    tuning.paths = model.paths;
    tuning.wander.mode = model.wander;
    tuning.wander.range *= factor;
    tuning.wander.reach *= factor;
    world.arrange(std::move(movers), 0, std::move(walls), {area.min * factor, area.max * factor});
    world.place_agents(world.bodies().movers().subspan(1), 7);
    world.set_reciprocal_avoidance(model.reciprocal);
    world.set_passing(true);
    for (std::size_t i = 0; i < scene.trips.size(); ++i)
        world.command_agent(i, scene.trips[i].to * factor);
    ScaledRun result;
    for (int t = 0; t < scene.ticks; ++t) {
        world.update(tick, {});
        for (const auto mover : world.bodies().movers()) {
            const auto &body = world.bodies().body(mover);
            result.positions.push_back(body.position);
            result.velocities.push_back(body.velocity);
            result.accelerations.push_back(body.acceleration);
            result.angles.push_back(body.angle);
            result.turns.push_back(body.angular_velocity);
        }
        result.steering_points.push_back(world.bodies().body(world.bodies().player()).position);
        for (const auto &agent : world.population().agents())
            result.steering_points.push_back(world.steering_point(agent));
        result.on_field += std::ranges::count_if(world.population().agents(), &demo::Agent::on_field);
        const auto events = world.passing().events();
        result.events.insert(result.events.end(), events.begin(), events.end());
    }
    return result;
}

bool same_bits(float a, float b) {
    return std::bit_cast<std::uint32_t>(a) == std::bit_cast<std::uint32_t>(b);
}

std::optional<std::size_t> first_unscaled(std::span<const Vec2> scaled, std::span<const Vec2> base,
                                          float factor) {
    for (std::size_t i = 0; i < base.size(); ++i)
        if (!same_bits(scaled[i].x, base[i].x * factor) || !same_bits(scaled[i].y, base[i].y * factor))
            return i;
    return std::nullopt;
}

std::optional<std::size_t> first_changed(std::span<const float> other, std::span<const float> base) {
    for (std::size_t i = 0; i < base.size(); ++i)
        if (!same_bits(other[i], base[i]))
            return i;
    return std::nullopt;
}

void check_scaling(const Scene &scene, const ScaledModel &model) {
    const auto base = run_scaled(scene, model, opaque(1));
    const auto movers = scene.trips.size() + 1;
    for (const float factor : {opaque(0.25f), opaque(8.f), opaque(1024.f)}) {
        std::ostringstream name;
        name << scene.name << (model.reciprocal ? " under reciprocal avoidance" : " under legacy steering")
             << (model.mixed_shapes ? " with mixed shapes" : "")
             << (model.wander == demo::WanderMode::route ? " wandering by route" : "")
             << (model.paths.pursuit ? " on smoothed routes" : "") << " scaled by " << factor
             << " (mover 0 is the player)";
        INFO(name.str());
        const auto other = run_scaled(scene, model, factor);
        REQUIRE(other.positions.size() == base.positions.size());
        const auto report = [&](std::optional<std::size_t> index, std::string_view what) {
            CHECK_MESSAGE(!index, "Mover " << *index % movers << " changes its " << what << " at tick "
                                           << *index / movers + 1);
        };
        report(first_unscaled(other.positions, base.positions, factor), "scaled position");
        report(first_unscaled(other.velocities, base.velocities, factor), "scaled velocity");
        report(first_unscaled(other.accelerations, base.accelerations, factor), "scaled acceleration");
        report(first_unscaled(other.steering_points, base.steering_points, factor), "scaled steering point");
        report(first_changed(other.angles, base.angles), "angle");
        report(first_changed(other.turns, base.turns), "turn");
        CHECK(other.on_field == base.on_field);
        REQUIRE(other.events.size() == base.events.size());
        for (std::size_t i = 0; i < base.events.size(); ++i) {
            const auto &a = base.events[i];
            const auto &b = other.events[i];
            CHECK((b.kind == a.kind && b.plan == a.plan && b.movers == a.movers && b.outcome == a.outcome));
        }
    }
    CHECK((base.on_field > 0) == model.paths.flow_fields);
}
}

TEST_CASE("scenes scaled by a power of two run bit for bit scaled" * doctest::test_suite("long")) {
    for (const auto &scene : {head_on(), column(), crossing(), doorway()})
        for (const bool reciprocal : {true, false}) {
            check_scaling(scene, {.reciprocal = reciprocal});
            check_scaling(scene, {.reciprocal = reciprocal, .mixed_shapes = true});
        }
    check_scaling(doorway(), {.wander = demo::WanderMode::route});
}

TEST_CASE("scenes on smoothed routes and pursuit scaled by a power of two run bit for bit scaled (#247)" *
          doctest::test_suite("long")) {
    for (const auto &scene : {crossing(), doorway()})
        for (const bool mixed_shapes : {false, true})
            check_scaling(scene, {.mixed_shapes = mixed_shapes, .paths = demo::testing::smoothed_paths});
    check_scaling(doorway(), {.wander = demo::WanderMode::route, .paths = demo::testing::smoothed_paths});
}

TEST_CASE("a doorway on flow fields scaled by a power of two runs bit for bit scaled (#247)" *
          doctest::test_suite("long")) {
    auto paths = demo::testing::smoothed_paths;
    paths.flow_fields = true;
    check_scaling(doorway(), {.paths = {.flow_fields = true}});
    check_scaling(doorway(), {.mixed_shapes = true, .paths = paths});
}

TEST_CASE("finding: the doorway under legacy steering parts under every turn and a reorder" *
          doctest::should_fail() * doctest::test_suite("long")) {
    for (const Transform transform : {Transform{1}, Transform{2}, Transform{3}, Transform{0, {}, true}})
        check_relation("legacy doorway", doorway(), transform, Models::legacy);
}

TEST_CASE("1024 chunks from the origin every scene keeps the relation" * doctest::test_suite("long")) {
    for (const auto &scene : {head_on(), column(), crossing()})
        check_relation("far move", scene, {0, {1024 * chunk, 0}});
    check_relation("far move", doorway(), {0, {1024 * chunk, 0}}, Models::reciprocal);
}

TEST_CASE("scenes moved by whole chunks run bit for bit as unmoved" * doctest::test_suite("long")) {
    for (const auto &scene : {head_on(), column(), crossing(), doorway()})
        for (const bool reciprocal : {true, false}) {
            const auto base = run(scene, {}, reciprocal);
            CHECK(base.origin == Vec2{});
            for (const Transform transform :
                 {Transform{0, {chunk, 2 * chunk}}, Transform{0, {1024 * chunk, 0}},
                  Transform{0, {-3000 * chunk, 0}}}) {
                if (scene.name == "doorway" && transform.offset.y != 0)
                    continue;
                CAPTURE(scene.name);
                CAPTURE(reciprocal);
                CAPTURE(transform.offset.x);
                const auto other = run(scene, transform, reciprocal);
                CHECK(other.origin == transform.offset);
                CHECK(other.arrival_ticks == base.arrival_ticks);
                CHECK(std::bit_cast<std::uint32_t>(other.closest) ==
                      std::bit_cast<std::uint32_t>(base.closest));
                REQUIRE(other.positions.size() == base.positions.size());
                std::optional<std::size_t> parted;
                for (std::size_t t = 0; t < base.positions.size() && !parted; ++t)
                    for (std::size_t agent = 0; agent < base.positions[t].size(); ++agent)
                        if (std::bit_cast<std::uint64_t>(other.positions[t][agent]) !=
                            std::bit_cast<std::uint64_t>(base.positions[t][agent]))
                            parted = t + 1;
                CHECK_MESSAGE(!parted, "The runs part at tick " << *parted);
                REQUIRE(other.events.size() == base.events.size());
                for (std::size_t i = 0; i < base.events.size(); ++i) {
                    const auto &a = base.events[i];
                    const auto &b = other.events[i];
                    CHECK((b.kind == a.kind && b.plan == a.plan && b.movers == a.movers &&
                           b.outcome == a.outcome));
                }
            }
        }
}

namespace {
struct TerrainRun {
    std::vector<std::vector<Vec2>> positions, velocities;
    std::vector<Vec2> origins;
    float largest{};
};

void take_player(demo::Simulation &scene, kinetra::Camera2D &camera, Vec2 to) {
    const Vec2 local = to - scene.origin();
    scene.set_following(false);
    camera.position = local;
    scene.stream(camera);
    bool moved = false;
    for (int k = 0; k < 40 && !moved; ++k)
        moved = scene.teleport(local + Vec2{0, float(k % 2 ? k : -k) * 0.5f});
    REQUIRE(moved);
    scene.set_following(true);
    scene.follow(camera);
    scene.stream(camera);
}

TerrainRun travel(std::span<const Vec2> stops, int ticks) {
    demo::Simulation scene(8, 42);
    auto camera = demo::testing::session_camera();
    TerrainRun run;
    for (const auto stop : stops) {
        take_player(scene, camera, stop);
        for (int t = 0; t < ticks; ++t) {
            scene.follow(camera);
            scene.stream(camera);
            scene.update(tick, {});
            auto &positions = run.positions.emplace_back();
            auto &velocities = run.velocities.emplace_back();
            for (const auto mover : scene.bodies().movers()) {
                positions.push_back(scene.bodies().body(mover).position);
                velocities.push_back(scene.bodies().body(mover).velocity);
                run.largest =
                    std::max({run.largest, std::abs(positions.back().x), std::abs(positions.back().y)});
            }
            for (const auto &body : scene.streamer().loaded())
                run.largest = std::max({run.largest, std::abs(body.position.x), std::abs(body.position.y)});
            run.origins.push_back(scene.origin());
        }
    }
    return run;
}
}

TEST_CASE("a Terrain run far out that rebased on its way runs bit for bit as one that did not" *
          doctest::test_suite("long")) {
    constexpr int ticks = 240;
    const Vec2 far{1024 * chunk + 40, -18};
    const std::vector<Vec2> direct{far};
    const std::vector<Vec2> detour{{600, -18}, {-20000, 5000}, far};
    const auto at_once = travel(direct, ticks);
    const auto rebased = travel(detour, ticks);
    const Vec2 corner{1025 * chunk, -chunk};
    CHECK(at_once.origins.back() == corner);
    CHECK(rebased.origins.back() == corner);
    CHECK(rebased.origins[ticks - 1] == Vec2{576, -chunk});
    CHECK(rebased.origins[2 * ticks - 1] == Vec2{-20000, 4992});
    const auto from = rebased.positions.size() - at_once.positions.size();
    std::optional<std::size_t> parted;
    for (std::size_t t = 0; t < at_once.positions.size() && !parted; ++t) {
        const auto &a = at_once.positions[t], &b = rebased.positions[from + t];
        const auto &va = at_once.velocities[t], &vb = rebased.velocities[from + t];
        if (a.size() != b.size())
            parted = t + 1;
        for (std::size_t i = 0; i < a.size() && !parted; ++i)
            if (std::bit_cast<std::uint64_t>(a[i]) != std::bit_cast<std::uint64_t>(b[i]) ||
                std::bit_cast<std::uint64_t>(va[i]) != std::bit_cast<std::uint64_t>(vb[i]))
                parted = t + 1;
    }
    CHECK_MESSAGE(!parted, "The runs part at tick " << *parted << " after arriving far out");
    const float limit = float(demo::Simulation::rebase_chunks) * chunk;
    CHECK(at_once.largest < limit);
}
