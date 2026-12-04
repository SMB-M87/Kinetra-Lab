// Metamorphic relations of Demo on short scenarios (#243, step 11).
//
// Each case arranges a scene in the authored arena, as the passing suite does: the frame walls,
// inner walls, the player in a corner and agents commanded to their goals with PASSING on, under
// reciprocal avoidance and under legacy steering. It runs the scene as authored and transformed:
// turned by quarter turns about the arena's center, moved by whole terrain chunks (32 units), or
// with its agents added in reverse order, which reverses their order in the world. The
// transformed scene is the same scene, so the run must give the transformed outcome: each
// agent's arrival within 6 ticks (0.05 s, the i4sim convergence checks' tolerance), the same
// passing plans and their ends, no deep overlap, and the closest approach of two agents within
// 0.02 units. A quarter turn turns the arena's frame too, 28 units wide and 44 high.
//
// A relation that fails beyond its tolerance is a finding; such a case is named `finding:` and
// marked should_fail, with the run that shows it, until a change fixes it. KINETRA_PRINT_GOLDEN=1
// prints each scene's arrivals and closest approach, authored and transformed.
#include "demo/simulation.h"
#include "demo/testing/scenes.h"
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

/// Ticks within which an agent's arrival must agree: 0.05 s at 120 ticks per second.
constexpr int arrival_tolerance_ticks = 6;
/// World units within which the closest approach of two agents must agree.
constexpr float approach_tolerance = 0.02f;
/// World units by which an agent may leave its transformed authored position before the
/// report names the tick, for a reader who looks for where two runs part.
constexpr float divergence = 0.01f;
/// Distance from its goal within which an agent has arrived, as in the passing suite.
constexpr float arrival = 0.6f;
/// A terrain chunk's side in world units: a move by whole chunks keeps every chunk boundary.
constexpr float chunk = demo::Terrain::chunk_size;

/// One trip: an agent's start and goal.
struct Trip {
    Vec2 from, to;
};

/// An authored scene: inner walls and the agents' trips, run for a number of ticks.
struct Scene {
    std::string_view name;
    std::vector<Body> inner;
    std::vector<Trip> trips;
    int ticks{2400};
};

/// How a scene is transformed: turned clockwise as drawn by quarter turns about the arena's
/// center, the origin, then moved; its agents added in reverse order.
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

/// `body`, a disc or an axis-aligned box, transformed: a box turned by a quarter swaps its
/// half extents.
Body transformed(Body body, const Transform &transform) {
    body.position = transformed(body.position, transform);
    if (transform.quarter_turns % 2 != 0)
        body.half_extents = {body.half_extents.y, body.half_extents.x};
    return body;
}

/// What a run gives the comparison, per agent of the authored scene.
struct Outcome : kinetra_lab::testing::PassingTally {
    /// Per agent, the first tick after which it was within `arrival` of its goal; negative for
    /// one that never was.
    std::vector<int> arrival_ticks;
    /// Ticks until every agent arrived, or the whole run: the closest approach, the deep
    /// overlaps and the passing plans count over these.
    int travel_ticks{};
    std::size_t deep_ticks{};
    float closest{std::numeric_limits<float>::infinity()};
    /// Per tick, every agent's position, in the simulation's coordinates.
    std::vector<std::vector<Vec2>> positions;
    /// Where the simulation's origin lay in the world (demo::Simulation::origin()).
    Vec2 origin{};
    /// The passing events in the order the run recorded them.
    std::vector<kinetra::PassingEvent> events;
};

/// Runs `scene` transformed by `transform`, under reciprocal avoidance or legacy steering, with
/// the local origin (#244's step 9, NumericsSettings::local_origin) on or off. Goals, arrivals
/// and the closest approach are in the simulation's coordinates, relative to its origin.
Outcome run(const Scene &scene, const Transform &transform, bool reciprocal, bool local_origin = false) {
    std::vector walls{wall({0, -14.5f}, {23, 0.5f}), wall({0, 14.5f}, {23, 0.5f}),
                      wall({-22.5f, 0}, {0.5f, 14}), wall({22.5f, 0}, {0.5f, 14})};
    walls.insert(walls.end(), scene.inner.begin(), scene.inner.end());
    for (auto &body : walls)
        body = transformed(body, transform);
    const auto agents = scene.trips.size();
    // Agent i of the run is agent original[i] of the scene.
    std::vector<std::size_t> original(agents);
    for (std::size_t i = 0; i < agents; ++i)
        original[i] = transform.reverse ? agents - 1 - i : i;
    std::vector movers{transformed(demo::testing::mover({-20, -12}, 0.4f), transform)};
    for (std::size_t i = 0; i < agents; ++i)
        movers.push_back(transformed(demo::testing::mover(scene.trips[original[i]].from), transform));
    const auto area = demo::testing::arena_area;
    const auto a = transformed(area.min, transform), b = transformed(area.max, transform);
    demo::Simulation world(0, 7, demo::Scenario::gravity);
    world.tuning().motion.numerics.local_origin = local_origin;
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

/// The largest distance of an agent from its transformed authored position while the agents
/// travel, and the first tick at which it exceeds `divergence`, for a reader.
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

/// The agents' motion models a relation runs under.
enum class Models { both, reciprocal, legacy };

/// Requires of `scene` that its run transformed by `transform` gives its authored run, within
/// the tolerances, under the motion models `models`, with the local origin on or off.
void check_relation(std::string_view name, const Scene &scene, const Transform &transform,
                    Models models = Models::both, bool local_origin = false) {
    for (const bool reciprocal : {true, false}) {
        if ((models == Models::reciprocal && !reciprocal) || (models == Models::legacy && reciprocal))
            continue;
        const auto base = run(scene, {}, reciprocal, local_origin);
        const auto other = run(scene, transform, reciprocal, local_origin);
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

/// Two agents head-on in the open.
Scene head_on() {
    return {"head-on", {}, {{{-12, 0}, {12, 0}}, {{12, 0}, {-12, 0}}}};
}

/// One agent against two in a column.
Scene column() {
    return {"column", {}, {{{-14, 0}, {14, 0}}, {{12, 0}, {-12, 0}}, {{15, 0}, {-15, 0}}}};
}

/// Two agents crossing at right angles.
Scene crossing() {
    return {"crossing", {}, {{{-12, 0}, {12, 0}}, {{0, -10}, {0, 10}}}};
}

/// Two streams of three agents through a doorway, as Demo's Doorway showcase.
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

/// Checks `transform` on every scene, but the doorway under legacy steering, whose run parts
/// under any transform (a finding below).
void check_every_scene(std::string_view name, const Transform &transform) {
    for (const auto &scene : {head_on(), column(), crossing()})
        check_relation(name, scene, transform);
    check_relation(name, doorway(), transform, Models::reciprocal);
}
} // namespace

TEST_CASE("the scene transforms turn about the arena's center and move by whole chunks") {
    CHECK(transformed(Vec2{1, 2}, Transform{1}) == Vec2{-2, 1});
    CHECK(transformed(Vec2{1, 2}, Transform{2}) == Vec2{-1, -2});
    CHECK(transformed(Vec2{1, 2}, Transform{0, {chunk, 2 * chunk}}) == Vec2{33, 66});
    const auto box = transformed(wall({3, 4}, {1, 2}), Transform{1});
    CHECK(box.position == Vec2{-4, 3});
    CHECK(box.half_extents == Vec2{2, 1});
}

TEST_CASE("scenes turned by a quarter") {
    check_every_scene("quarter turn", {1});
}

TEST_CASE("scenes turned by a half") {
    check_every_scene("half turn", {2});
}

TEST_CASE("scenes turned by three quarters") {
    check_every_scene("three quarter turns", {3});
}

TEST_CASE("scenes moved by one and two chunks") {
    check_every_scene("near move", {0, {chunk, 2 * chunk}});
}

TEST_CASE("scenes with their agents added in reverse order") {
    check_every_scene("reverse order", {0, {}, true});
}

// Power-of-two scaling (#243, step 10, design D13): a scene with every length and speed
// multiplied by 2^k, the simulation's `length_scale` and the tuning with them, runs bit for bit
// scaled: every position, velocity and acceleration times 2^k, every angle, turn and passing
// event the same. Unlike the relations above it is exact. Base and scaled run both run at run
// time: from literals the compiler could compute one beforehand, and Clang fuses a product and
// a sum otherwise than at run time (Kinetra's tests/scaling.h).
namespace {
/// `value`, read back through a volatile, so that the compiler cannot compute at compile time
/// what depends on it.
float opaque(float value) {
    volatile float stored = value;
    return stored;
}

/// `body` with every length and speed times `factor`; angle, turn and materials stay.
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

/// The bodies of a scaled run, per tick and mover: position, velocity, acceleration, angle and
/// turn; and its passing events.
struct ScaledRun {
    std::vector<Vec2> positions, velocities, accelerations;
    std::vector<float> angles, turns;
    std::vector<kinetra::PassingEvent> events;
};

/// How the agents of a scaled scene move and look.
struct ScaledModel {
    bool reciprocal{true};
    demo::WanderMode wander{demo::WanderMode::steering};
    /// Agents alternate a disc, a box and a pentagon rather than all discs.
    bool mixed_shapes{};
    /// The numerical foundation's relative rounding guards (#244, step 4), which no length
    /// scales.
    bool relative_guards{};
};

/// Runs `scene` with every length and speed times `factor`.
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
    tuning.wander.mode = model.wander;
    tuning.wander.range *= factor;
    tuning.wander.reach *= factor;
    tuning.motion.numerics.relative_guards = model.relative_guards;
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
        const auto events = world.passing().events();
        result.events.insert(result.events.end(), events.begin(), events.end());
    }
    return result;
}

/// Whether `a` and `b` have the same bits: unlike ==, it tells -0 from +0.
bool same_bits(float a, float b) {
    return std::bit_cast<std::uint32_t>(a) == std::bit_cast<std::uint32_t>(b);
}

/// The first index at which `scaled` is not `base` times `factor` bit for bit, if any.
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

/// Requires the run of `scene` scaled by 2^-2, 2^3 and 2^10 to be its run at scale 1, scaled.
void check_scaling(const Scene &scene, const ScaledModel &model) {
    const auto base = run_scaled(scene, model, opaque(1));
    const auto movers = scene.trips.size() + 1;
    for (const float factor : {opaque(0.25f), opaque(8.f), opaque(1024.f)}) {
        std::ostringstream name;
        name << scene.name << (model.reciprocal ? " under reciprocal avoidance" : " under legacy steering")
             << (model.mixed_shapes ? " with mixed shapes" : "")
             << (model.wander == demo::WanderMode::route ? " wandering by route" : "")
             << (model.relative_guards ? " with relative guards" : "") << " scaled by " << factor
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
        report(first_changed(other.angles, base.angles), "angle");
        report(first_changed(other.turns, base.turns), "turn");
        REQUIRE(other.events.size() == base.events.size());
        for (std::size_t i = 0; i < base.events.size(); ++i) {
            const auto &a = base.events[i];
            const auto &b = other.events[i];
            CHECK((b.kind == a.kind && b.plan == a.plan && b.movers == a.movers && b.outcome == a.outcome));
        }
    }
}
} // namespace

TEST_CASE("scenes scaled by a power of two run bit for bit scaled") {
    for (const auto &scene : {head_on(), column(), crossing(), doorway()})
        for (const bool reciprocal : {true, false}) {
            check_scaling(scene, {.reciprocal = reciprocal});
            check_scaling(scene, {.reciprocal = reciprocal, .mixed_shapes = true});
        }
    check_scaling(doorway(), {.wander = demo::WanderMode::route});
}

TEST_CASE("with relative rounding guards, unscaled, scenes scaled by a power of two run bit for bit scaled") {
    for (const auto &scene : {head_on(), column(), crossing(), doorway()})
        for (const bool reciprocal : {true, false})
            check_scaling(scene, {.reciprocal = reciprocal, .mixed_shapes = true, .relative_guards = true});
    check_scaling(doorway(), {.wander = demo::WanderMode::route, .relative_guards = true});
}

// Findings: relations that fail beyond their tolerance today. Each is marked should_fail, so
// that the change that fixes it drops the mark. KINETRA_PRINT_GOLDEN=1 and -tc='<name>' replay
// one with its arrivals, closest approach and the tick where the runs part.

TEST_CASE("finding: the doorway under legacy steering parts under every turn, a move and a reorder" *
          doctest::should_fail()) {
    // Under reciprocal avoidance every turn keeps the agents within 0.0001 units of their turned
    // paths, and under legacy steering the head-on, column and crossing scenes within 0.003. The doorway
    // under legacy steering does not: a turn changes its arrivals by up to 425 ticks and its passing plans, a
    // move by a chunk by 16 ticks, a reorder by 8. Its six agents jostle in the doorway, so the run amplifies
    // any change in the order of the world's work.
    for (const Transform transform :
         {Transform{1}, Transform{2}, Transform{3}, Transform{0, {chunk, 2 * chunk}}, Transform{0, {}, true}})
        check_relation("legacy doorway", doorway(), transform, Models::legacy);
}

TEST_CASE("finding: 1024 chunks from the origin every scene arrives late" * doctest::should_fail()) {
    // At 32,768 units floats step by 1/256 of a unit, more than the 0.001 contact slop: the
    // agents part from their authored paths from the 14th tick, arrive 6 to 112 ticks late, and
    // the crossing's closest approach changes by 0.58 units. With the local origin (#381, the
    // case below) the relation holds bit for bit; the mark goes when #244's last step turns
    // that switch on for good.
    for (const auto &scene : {head_on(), column(), crossing(), doorway()})
        check_relation("far move", scene, {0, {1024 * chunk, 0}});
}

// The local origin (#244's step 9, #381): arrange() simulates a layout relative to the corner
// of the chunk that holds its center, so a layout moved by whole chunks gives the simulation the
// unmoved layout's coordinates. Its run is then the unmoved run bit for bit, in the simulation's
// coordinates, wherever it lies, as long as its world coordinates hold its positions exactly.

TEST_CASE("with a local origin, 1024 chunks from the origin every scene keeps the relation") {
    for (const auto &scene : {head_on(), column(), crossing()})
        check_relation("far move with a local origin", scene, {0, {1024 * chunk, 0}}, Models::both, true);
    check_relation("far move with a local origin", doorway(), {0, {1024 * chunk, 0}}, Models::reciprocal,
                   true);
}

TEST_CASE("with a local origin, scenes moved by whole chunks run bit for bit as unmoved") {
    // The doorway under legacy steering too, which parts under a move without the local origin
    // (the finding above). The offsets keep every coordinate of the scenes exact in the world:
    // whole and half units move exactly, but the doorway's rows at 1.8 units from its axis do
    // not once moved along y, so the doorway moves along x only.
    for (const auto &scene : {head_on(), column(), crossing(), doorway()})
        for (const bool reciprocal : {true, false}) {
            const auto base = run(scene, {}, reciprocal, true);
            CHECK(base.origin == Vec2{});
            for (const Transform transform :
                 {Transform{0, {chunk, 2 * chunk}}, Transform{0, {1024 * chunk, 0}},
                  Transform{0, {-3000 * chunk, 0}}}) {
                if (scene.name == "doorway" && transform.offset.y != 0)
                    continue;
                CAPTURE(scene.name);
                CAPTURE(reciprocal);
                CAPTURE(transform.offset.x);
                const auto other = run(scene, transform, reciprocal, true);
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

// The floating origin (#244's step 9, #381): in Terrain, under the local origin, stream() moves
// the origin to the player's chunk once the player is more than rebase_chunks chunks from it,
// so a run far out computes near its own origin. Terrain is seeded by its chunks, so a moved
// run is another run; what a run that rebased on its way must give is the run that got there
// without: once the player is far out, both stand in the same chunks with the same terrain and
// agents, in the same simulation coordinates.
namespace {
/// A Terrain run's movers per tick, in the simulation's coordinates, and its origins.
struct TerrainRun {
    std::vector<std::vector<Vec2>> positions, velocities;
    std::vector<Vec2> origins;
    /// The largest coordinate of a mover or a loaded terrain body, in the simulation's
    /// coordinates, after the player first reached a stop.
    float largest{};
};

/// Takes the player of `scene` to a free point near the world point `to`, through a ghost
/// camera there, as a teleport click does, then streams around it.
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

/// Terrain from seed 42 with 8 agents, the player taken to each of `stops` in turn and left
/// there for `ticks` ticks, with the local origin on or off.
TerrainRun travel(std::span<const Vec2> stops, int ticks, bool local_origin) {
    demo::Simulation scene(8, 42);
    scene.tuning().motion.numerics.local_origin = local_origin;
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
} // namespace

TEST_CASE("with a local origin, a Terrain run far out that rebased on its way runs bit for bit as one that "
          "did not") {
    // 1,024 chunks out, at once or by way of a stop past the limit and one 625 chunks the other
    // way, where the origin moves twice. Arriving far out evicts every mover but the player and
    // the terrain, so both runs then hold the same bodies in the same order.
    constexpr int ticks = 240;
    const Vec2 far{1024 * chunk + 40, -18};
    const std::vector<Vec2> direct{far};
    const std::vector<Vec2> detour{{600, -18}, {-20000, 5000}, far};
    const auto at_once = travel(direct, ticks, true);
    const auto rebased = travel(detour, ticks, true);
    const Vec2 corner{1025 * chunk, -chunk};
    CHECK(at_once.origins.back() == corner);
    CHECK(rebased.origins.back() == corner);
    // The detour's origin moved at each stop.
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
    // Far out the simulation computes near its own origin: within the area it keeps around the
    // player, where floats step by at most 1/32,768 of a unit. Without the local origin it
    // computes 32,768 units out, where they step by 1/256.
    const float limit = float(demo::Simulation::rebase_chunks) * chunk;
    CHECK(at_once.largest < limit);
    CHECK(travel(direct, 1, false).largest > 1024 * chunk);
}
