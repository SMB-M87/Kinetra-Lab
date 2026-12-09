#include "evo/school/i4sim_teacher.h"

#include "encounter.h"

#include "i4sim/blueprint/scenario.h"

#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/physics.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace evo::school {
namespace {

constexpr unsigned lessons_per_second = 10;
/// Factory movers have no hunger. The same midpoint is used for Demo and Dotio.
constexpr float school_hunger = 0.5f;

std::string_view blueprint_name(I4simShowcase showcase) {
    switch (showcase) {
    case I4simShowcase::junction_crossing:
        return "showcase/junction-crossing.json";
    case I4simShowcase::corridor_passing:
        return "showcase/corridor-passing.json";
    case I4simShowcase::predictive_passing:
        return "showcase/predictive-passing.json";
    case I4simShowcase::h_crossing:
        return "showcase/h-crossing.json";
    }
    throw std::invalid_argument("Unknown i4sim showcase");
}

/// A simulation of the blueprint at `path` as a session of it starts: its scenario applied
/// when it has one, running.
std::unique_ptr<i4sim::Simulation> start(const std::filesystem::path &path,
                                         const std::optional<i4sim::Scenario> &scenario, std::uint32_t seed,
                                         double speed) {
    // Large: a factory floor, its movers and their planner.
    auto simulation = std::make_unique<i4sim::Simulation>(i4sim::load_blueprint(path), seed);
    if (scenario)
        i4sim::apply_scenario(*scenario, *simulation);
    if (speed != 1) {
        auto motion = simulation->motion_settings();
        motion.speed *= speed;
        simulation->configure_motion(motion);
    }
    simulation->run();
    return simulation;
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
    std::optional<std::size_t> encounter;
};

/// Observes every mover under way into `observations`; with `encounters` the slot of the
/// mover its steering answered in the last tick, as i4sim's debug layer AIDS shows it.
void observe(const i4sim::Simulation &simulation, float tick_rate, SenseRange range, bool encounters,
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
        std::optional<std::size_t> encounter;
        if (const auto *aids = encounters ? simulation.motion().aids(index) : nullptr;
            aids && aids->encounter && aids->encounter->neighbor < movers.size()) {
            const auto &other = movers[aids->encounter->neighbor].body;
            encounter = encounter_slot(objects, sensor, range, kinetra::flip_y(other.position),
                                       kinetra::bounding_radius(other));
        }
        observations.push_back({index, senses, objects, velocity, sensor.facing, encounter});
    }
}

} // namespace

Lessons watch_i4sim(const I4simCourse &course, SenseRange range) {
    if (!(course.seconds > 0) || !std::isfinite(course.seconds))
        throw std::invalid_argument("An i4sim course needs a positive number of seconds");
    if (!(course.speed > 0) || !std::isfinite(course.speed))
        throw std::invalid_argument("An i4sim course's speed factor must be finite and positive");
    const auto path = i4sim::default_blueprint_directory() / course.blueprint;
    const auto scenario = i4sim::load_scenario(path);
    auto simulation = start(path, scenario, course.seed, course.speed);
    // Recording only observes: a run is the same tick for tick (i4sim::MoverAids).
    if (course.encounters)
        simulation->record_aids(kinetra::AidedBodies::all);
    const bool restarts = scenario && scenario->repeat == i4sim::ScenarioRepeat::restart;
    i4sim::RestartTimer restart;

    const auto &motion = simulation->motion_settings();
    const auto tick_rate = static_cast<float>(motion.steps_per_second);
    // A decision covers a tenth of a second, rounded to the nearest whole factory tick.
    const auto window = std::max(1u, (motion.steps_per_second + lessons_per_second / 2) / lessons_per_second);
    const auto velocity_limit =
        static_cast<float>(motion.acceleration_limit) * (static_cast<float>(window) / tick_rate);
    const auto ticks =
        static_cast<std::uint64_t>(course.seconds * static_cast<double>(motion.steps_per_second));
    std::uint64_t watched = 0;
    std::vector<kinetra::Vec2> facings(simulation->fleet().movers.size(), {1, 0});
    std::vector<Observation> observations;
    Lessons lessons;
    while (simulation->running() && watched + window <= ticks) {
        observe(*simulation, tick_rate, range, course.encounters, facings, observations);
        const auto end = simulation->ticks() + window;
        while (simulation->running() && simulation->ticks() < end)
            simulation->tick();
        if (simulation->ticks() != end)
            break;
        watched += window;
        // Movers with a route can be stopped by traffic. Their zero actions carry information.
        const auto &movers = simulation->fleet().movers;
        for (const auto &begun : observations) {
            const auto delta = velocity_of(movers[begun.index], tick_rate) - begun.velocity;
            const auto made = to_body(delta, begun.facing) / velocity_limit;
            lessons.push_back({begun.senses,
                               {std::clamp(made.x, -1.f, 1.f), std::clamp(made.y, -1.f, 1.f)},
                               begun.objects,
                               begun.encounter});
        }
        // A scene that cannot drive back starts again once its movers stand, as its session does.
        if (restarts && restart.due(*simulation)) {
            simulation = start(path, scenario, course.seed, course.speed);
            if (course.encounters)
                simulation->record_aids(kinetra::AidedBodies::all);
            restart = {};
            std::ranges::fill(facings, kinetra::Vec2{1, 0});
        }
    }
    return lessons;
}

Lessons watch_i4sim(I4simShowcase showcase, std::uint32_t seed, unsigned seconds, SenseRange range) {
    if (seconds == 0)
        throw std::invalid_argument("An i4sim course needs a positive number of seconds");
    const std::string blueprint(blueprint_name(showcase));
    const auto scenario = i4sim::load_scenario(i4sim::default_blueprint_directory() / blueprint);
    if (!scenario || scenario->repeat != i4sim::ScenarioRepeat::shuttle)
        throw std::runtime_error("Expected a shuttle scenario in " + blueprint);
    return watch_i4sim({blueprint, seed, static_cast<double>(seconds)}, range);
}

std::span<const std::string_view> i4sim_showcases() {
    static constexpr std::array<std::string_view, 6> showcases{
        "showcase/corridor-passing.json", "showcase/corridor-recovery.json",
        "showcase/h-crossing.json",       "showcase/junction-crossing.json",
        "showcase/make-way.json",         "showcase/predictive-passing.json"};
    return showcases;
}

std::span<const std::string_view> i4sim_floors() {
    static constexpr std::array<std::string_view, 5> floors{
        "1680x960+.json", "1680x960-.json", "3840x2400.json", "4320x2400.json", "8640x4800.json"};
    return floors;
}

} // namespace evo::school
