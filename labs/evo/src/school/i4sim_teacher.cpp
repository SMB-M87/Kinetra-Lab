#include "evo/school/i4sim_teacher.h"

#include "i4sim/blueprint/scenario.h"

#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/physics.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace evo::school {
namespace {

constexpr unsigned lessons_per_second = 10;
constexpr unsigned showcase_seconds = 20;
/// Factory movers have no hunger. The same midpoint is used for Demo and Dotio.
constexpr float school_hunger = 0.5f;

std::string_view blueprint_name(I4simShowcase showcase) {
    switch (showcase) {
    case I4simShowcase::junction_crossing:
        return "junction-crossing.json";
    case I4simShowcase::corridor_passing:
        return "corridor-passing.json";
    case I4simShowcase::predictive_passing:
        return "predictive-passing.json";
    case I4simShowcase::h_crossing:
        return "h-crossing.json";
    }
    throw std::invalid_argument("Unknown i4sim showcase");
}

kinetra::Vec2 velocity_of(const i4sim::Mover &mover, float tick_rate) {
    // i4sim stores velocity in millimeters per tick, with Y down.
    return kinetra::flip_y(mover.body.velocity) * tick_rate;
}

/// What mover `index` senses, and the objects near it into `objects`: the other movers are
/// its kin.
Senses senses_of(const i4sim::Simulation &simulation, std::size_t index, const Sensor &sensor,
                 SenseRange range, float tick_rate, Objects &objects) {
    const auto &movers = simulation.fleet().movers;
    const float reach = (range.radii + 1) * sensor.radius;
    std::vector<Neighbor> neighbors;
    for (std::size_t other = 0; other < movers.size(); ++other) {
        if (other == index)
            continue;
        const auto &body = movers[other].body;
        const auto center = kinetra::flip_y(body.position);
        const float radius = kinetra::bounding_radius(body);
        if (kinetra::distance(center, sensor.position) - radius < reach)
            neighbors.push_back(
                {center, radius, false, 0, std::nullopt, velocity_of(movers[other], tick_rate), true});
    }

    const auto &floor = simulation.floor_plan();
    const auto center = movers[index].body.position;
    const auto area = kinetra::Aabb{center, center}.expanded({reach, reach});
    std::vector<kinetra::ConvexShape> obstacles;
    for (const auto border : floor.border_index().query(area)) {
        // The floor exposes axis-aligned wall boxes. Mirror their centers into Evo's Y-up frame.
        auto wall = floor.border_walls()[border];
        wall.position = kinetra::flip_y(wall.position);
        obstacles.push_back(kinetra::convex_shape(wall));
    }
    return sense(sensor, neighbors, obstacles, range, nullptr, &objects);
}

struct Observation {
    std::size_t index;
    Senses senses;
    Objects objects;
    kinetra::Vec2 velocity, facing;
};

void observe(const i4sim::Simulation &simulation, float tick_rate, SenseRange range,
             std::vector<kinetra::Vec2> &facings, std::vector<Observation> &observations) {
    observations.clear();
    const auto &movers = simulation.fleet().movers;
    const auto speed = static_cast<float>(simulation.motion_settings().speed);
    for (std::size_t index = 0; index < movers.size(); ++index) {
        const auto &mover = movers[index];
        if (!mover.moving())
            continue;
        const auto velocity = velocity_of(mover, tick_rate);
        facings[index] = facing(velocity, speed, facings[index]);
        const auto route = mover.route.route();
        const auto target = route.empty() ? mover.destination : route.front();
        const Sensor sensor{kinetra::flip_y(mover.body.position),
                            velocity,
                            facings[index],
                            kinetra::bounding_radius(mover.body),
                            speed,
                            school_hunger,
                            kinetra::flip_y(target)};
        Objects objects;
        const auto senses = senses_of(simulation, index, sensor, range, tick_rate, objects);
        observations.push_back({index, senses, objects, velocity, sensor.facing});
    }
}

} // namespace

Lessons watch_i4sim(I4simShowcase showcase, std::uint32_t seed, unsigned seconds, SenseRange range) {
    if (seconds == 0)
        throw std::invalid_argument("An i4sim course needs a positive number of seconds");
    const auto path = i4sim::default_blueprint_directory() / "showcase" / blueprint_name(showcase);
    i4sim::Simulation simulation(i4sim::load_blueprint(path), seed);
    const auto scenario = i4sim::load_scenario(path);
    if (!scenario || scenario->repeat != i4sim::ScenarioRepeat::shuttle)
        throw std::runtime_error("Expected a shuttle scenario in " + path.string());
    i4sim::apply_scenario(*scenario, simulation);
    simulation.run();

    const auto &motion = simulation.motion_settings();
    const auto tick_rate = static_cast<float>(motion.steps_per_second);
    // A decision covers a tenth of a second, rounded to the nearest whole factory tick.
    const auto window = std::max(1u, (motion.steps_per_second + lessons_per_second / 2) / lessons_per_second);
    const auto velocity_limit =
        static_cast<float>(motion.acceleration_limit) * (static_cast<float>(window) / tick_rate);
    const auto ticks = static_cast<std::uint64_t>(seconds) * motion.steps_per_second;
    const auto &movers = simulation.fleet().movers;
    std::vector<kinetra::Vec2> facings(movers.size(), {1, 0});
    std::vector<Observation> observations;
    Lessons lessons;
    while (simulation.running() && simulation.ticks() + window <= ticks) {
        observe(simulation, tick_rate, range, facings, observations);
        const auto end = simulation.ticks() + window;
        while (simulation.running() && simulation.ticks() < end)
            simulation.tick();
        if (simulation.ticks() != end)
            break;
        // Movers with a route can be stopped by traffic. Their zero actions carry information.
        for (const auto &start : observations) {
            const auto delta = velocity_of(movers[start.index], tick_rate) - start.velocity;
            const auto made = to_body(delta, start.facing) / velocity_limit;
            lessons.push_back({start.senses,
                               {std::clamp(made.x, -1.f, 1.f), std::clamp(made.y, -1.f, 1.f)},
                               start.objects});
        }
    }
    return lessons;
}

Lessons watch_i4sim_showcases(std::uint32_t seed, SenseRange range) {
    constexpr std::array showcases{I4simShowcase::junction_crossing, I4simShowcase::corridor_passing,
                                   I4simShowcase::predictive_passing};
    Lessons lessons;
    for (const auto showcase : showcases) {
        const auto watched = watch_i4sim(showcase, seed, showcase_seconds, range);
        lessons.insert(lessons.end(), watched.begin(), watched.end());
    }
    return lessons;
}

} // namespace evo::school
