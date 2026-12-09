#include "evo/school/demo_teacher.h"

#include "encounter.h"

#include "demo/input/commands.h"
#include "demo/simulation.h"
#include "demo/world/motion_aids.h"
#include "demo/zoom.h"

#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/view/camera.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <vector>

namespace evo::school {
namespace {
/// Lessons per simulated second, as a creature decides ten times a second.
constexpr std::uint64_t lessons_per_second = 10;
/// Below this share of the top speed, before and after, an agent stands and teaches nothing.
constexpr float idle_share = 0.02f;
/// A creature's hunger sense while it watches a teacher, who has none: halfway.
constexpr float school_hunger = 0.5f;

/// What an agent sensed at the start of a lesson, kept until its end.
struct Pending {
    std::size_t agent;
    Senses senses;
    Objects objects;
    kinetra::Vec2 velocity, facing;
    std::optional<std::size_t> encounter;
};

/// The camera of a new Demo session, which decides the area Demo keeps awake.
kinetra::Camera2D session_camera() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = demo::initial_zoom;
    return camera;
}

/// What `agent` senses, and the objects near it into `objects`: its fellow agents are its kin.
/// With `aids`, what its steering took into account in the last tick, the slot of the neighbor
/// its avoidance answered into `encounter`: the moving neighbor that stood where the aid saw it.
Senses senses_of(const demo::Simulation &scene, const demo::Agent &agent, kinetra::Vec2 facing,
                 SenseRange range, Objects &objects, const demo::MotionAids *aids,
                 std::optional<std::size_t> &encounter) {
    const auto &bodies = scene.bodies();
    const auto &body = bodies.body(agent.body());
    Sensor sensor;
    sensor.position = body.position;
    sensor.velocity = body.velocity;
    sensor.facing = facing;
    sensor.radius = kinetra::bounding_radius(body);
    sensor.max_speed = scene.tuning().motion.max_speed;
    sensor.hunger = school_hunger;
    sensor.attractor = agent.route().empty() ? agent.goal() : agent.route().front();
    const float reach = range.radii * sensor.radius + sensor.radius;
    std::vector<Neighbor> neighbors;
    std::vector<kinetra::ConvexShape> obstacles;
    const auto &world = bodies.world();
    for (std::size_t index = 0; index < world.bodies().size(); ++index) {
        const auto handle = world.handle(index);
        if (handle == agent.body())
            continue;
        const auto &other = world.bodies()[index];
        const float radius = kinetra::bounding_radius(other);
        if (kinetra::distance(other.position, body.position) - radius >= reach)
            continue;
        if (bodies.moves(handle))
            neighbors.push_back({other.position, radius, false, 0, std::nullopt, other.velocity, true});
        else
            obstacles.push_back(kinetra::convex_shape(other));
    }
    const auto senses = sense(sensor, neighbors, obstacles, range, nullptr, &objects);
    encounter.reset();
    if (aids && aids->encounter) {
        // The neighbor has moved for a tick since its aid saw it: the one now nearest that
        // place, if that place still lies within its body.
        const auto seen = aids->encounter->neighbor;
        const auto nearest = std::ranges::min_element(neighbors, {}, [&](const Neighbor &neighbor) {
            return kinetra::distance(neighbor.position, seen);
        });
        if (nearest != neighbors.end() && kinetra::distance(nearest->position, seen) < nearest->radius)
            encounter = encounter_slot(objects, sensor, range, nearest->position, nearest->radius);
    }
    return senses;
}
} // namespace

Lessons watch_demo(const DemoCourse &course, SenseRange range) {
    if (!(course.seconds > 0) || !std::isfinite(course.seconds))
        throw std::invalid_argument("A course needs a positive number of seconds");
    for (const float factor : {course.speed, course.separation, course.horizon})
        if (!(factor > 0) || !std::isfinite(factor))
            throw std::invalid_argument("A course's factors must be finite and positive");
    // Large: a world, a population and their navigation.
    const auto scenario = demo::parse_scenario(course.scenario);
    const auto scene = std::make_unique<demo::Simulation>(
        scenario == demo::Scenario::terrain ? course.agents : 0, course.seed, scenario);
    auto &tuned = scene->tuning().motion;
    tuned.max_speed *= course.speed;
    tuned.separation_weight *= course.separation;
    tuned.horizon *= course.horizon;
    // Recording changes no motion (demo::MotionAids).
    if (course.encounters)
        scene->record_aids(kinetra::AidedBodies::all);
    auto camera = session_camera();
    const float dt = static_cast<float>(1.0 / static_cast<double>(demo::real_time_ups));
    const std::uint64_t window = demo::real_time_ups / lessons_per_second;
    const float window_seconds = static_cast<float>(window) * dt;
    const auto ticks = static_cast<std::uint64_t>(course.seconds * static_cast<double>(demo::real_time_ups));
    const auto &motion = scene->tuning().motion;

    Lessons lessons;
    std::vector<Pending> pending;
    std::vector<kinetra::Vec2> facings;
    for (std::uint64_t tick = 0; tick <= ticks; ++tick) {
        if (tick % window == 0) {
            const auto agents = scene->population().agents();
            // A population that changed leaves no agent to finish a lesson with.
            if (agents.size() != facings.size()) {
                pending.clear();
                facings.assign(agents.size(), kinetra::Vec2{1, 0});
            }
            for (const auto &start : pending) {
                const auto &agent = agents[start.agent];
                const auto velocity = scene->bodies().body(agent.body()).velocity;
                const float idle = motion.max_speed * idle_share;
                if (!agent.active() ||
                    (kinetra::length(start.velocity) < idle && kinetra::length(velocity) < idle))
                    continue;
                const auto made = to_body((velocity - start.velocity) / window_seconds, start.facing) /
                                  motion.max_acceleration;
                lessons.push_back({start.senses,
                                   {std::clamp(made.x, -1.f, 1.f), std::clamp(made.y, -1.f, 1.f)},
                                   start.objects,
                                   start.encounter});
            }
            pending.clear();
            for (std::size_t index = 0; index < agents.size(); ++index) {
                const auto &agent = agents[index];
                if (!agent.active())
                    continue;
                const auto velocity = scene->bodies().body(agent.body()).velocity;
                facings[index] = facing(velocity, motion.max_speed, facings[index]);
                Objects objects;
                std::optional<std::size_t> encounter;
                const auto *aids = course.encounters ? scene->record().aids(agent.body()) : nullptr;
                const auto senses = senses_of(*scene, agent, facings[index], range, objects, aids, encounter);
                pending.push_back({index, senses, objects, velocity, facings[index], encounter});
            }
        }
        // A frame of a Demo session without input: the camera follows, the simulation streams
        // around it and runs one tick.
        scene->follow(camera);
        scene->stream(camera);
        scene->update(dt, demo::PlayerControl{});
    }
    return lessons;
}

std::span<const std::string_view> demo_scenarios() {
    // Gravity is left out: its falling shapes have no agent to watch.
    static constexpr std::array<std::string_view, 11> scenarios{
        "terrain",    "maze",  "doorway", "corridor", "crossing", "circle",
        "bottleneck", "chaos", "fleet",   "swarm",    "rally"};
    return scenarios;
}

} // namespace evo::school
