#include "demo/testing/bench_adapter.h"
#include "demo/input/commands.h"
#include "demo/simulation.h"
#include "demo/zoom.h"
#include "kinetra_lab/testing/guarantee_mutation_names.h"
#include "kinetra_lab/testing/path_measure.h"
#include "kinetra_lab/testing/path_smoothing_names.h"
#include "kinetra_lab/testing/test_support.h"

#include <kinetra/experiment/statistics.h>
#include <kinetra/simulation/broad_phase.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/progress_windows.h>
#include <kinetra/simulation/random.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace demo::testing {
namespace {
static_assert(default_ticks_per_second == real_time_ups, "A variant runs at Demo's own tick rate by default");
/// Most ticks a run may take, as in Dotio's adapter: about 9.6 simulated days.
constexpr double most_ticks = 100'000'000;
/// Most initial agents of Terrain, as Simulation takes them.
constexpr int most_terrain_agents = 300;

/// The showcases by their command-line names. Gravity is no scenario of the benchmark: its
/// falling shapes are no agents, and it stays out of Demo's objective.
constexpr std::array showcases{Scenario::maze,   Scenario::doorway,    Scenario::corridor, Scenario::crossing,
                               Scenario::circle, Scenario::bottleneck, Scenario::chaos,    Scenario::fleet,
                               Scenario::swarm,  Scenario::rally};

/// The scenarios a file may name, for an error message.
constexpr std::string_view known_scenarios = "maze, doorway, corridor, crossing, circle, bottleneck, chaos, "
                                             "fleet, swarm, rally and terrain-N with N from 0 "
                                             "to 300";

/// The scenario a file names.
BenchScenario scenario_of(const std::string &name) {
    constexpr std::string_view terrain = "terrain-";
    if (name.starts_with(terrain) || name == "terrain") {
        const std::string_view count = std::string_view(name).substr(std::min(name.size(), terrain.size()));
        int agents = -1;
        const auto [end, error] = std::from_chars(count.data(), count.data() + count.size(), agents);
        if (count.empty() || error != std::errc{} || end != count.data() + count.size() || agents < 0 ||
            agents > most_terrain_agents || (count.size() > 1 && count.front() == '0'))
            throw std::runtime_error("Terrain needs 0 to 300 agents: " + name);
        return {name, Scenario::terrain, agents};
    }
    Scenario scenario{};
    try {
        scenario = parse_scenario(name);
    } catch (const std::invalid_argument &) {
        throw std::runtime_error("Unknown scenario " + name + "; Demo's experiments know " +
                                 std::string(known_scenarios));
    }
    if (std::find(showcases.begin(), showcases.end(), scenario) == showcases.end())
        throw std::runtime_error("Scenario " + name + " has no agents to measure; Demo's experiments know " +
                                 std::string(known_scenarios));
    return {name, scenario, 0};
}

/// The fields of a variant's `motion` object, for an error message.
constexpr std::string_view known_motion_fields =
    "responseTime, lookahead, clearance, separationRadius, separationWeight, horizon and passingBias";

/// The MotionTuning value a variant's `motion` object names, or null for an unknown name. The
/// top speed and acceleration are no tuning parameters: they set how fast the scenarios run.
float *motion_field(MotionTuning &motion, const std::string &name) {
    if (name == "responseTime")
        return &motion.response_time;
    if (name == "lookahead")
        return &motion.lookahead;
    if (name == "clearance")
        return &motion.clearance;
    if (name == "separationRadius")
        return &motion.separation_radius;
    if (name == "separationWeight")
        return &motion.separation_weight;
    if (name == "horizon")
        return &motion.horizon;
    if (name == "passingBias")
        return &motion.passing_bias;
    return nullptr;
}

/// A variant's settings from its JSON object.
BenchVariant parse_variant(const std::string &name, const std::string &text) {
    const std::string where = "variants." + name;
    const auto json = nlohmann::json::parse(text, nullptr, false);
    if (json.is_discarded() || !json.is_object())
        throw std::runtime_error(where + " must be a JSON object");
    BenchVariant variant;
    variant.name = name;
    for (const auto &[key, value] : json.items()) {
        if (key == "avoidance") {
            if (!value.is_string() || (value != "reciprocal" && value != "legacy"))
                throw std::runtime_error(where + R"(.avoidance must be "reciprocal" or "legacy")");
            variant.reciprocal = value == "reciprocal";
        } else if (key == "passing") {
            if (!value.is_boolean())
                throw std::runtime_error(where + ".passing must be true or false");
            variant.passing = value.get<bool>();
        } else if (key == "wander") {
            if (!value.is_string() || (value != "steering" && value != "route"))
                throw std::runtime_error(where + R"(.wander must be "steering" or "route")");
            variant.wander = value == "route" ? WanderMode::route : WanderMode::steering;
        } else if (key == "ticksPerSecond") {
            if (!value.is_number_integer() || value.get<long long>() < min_ticks_per_second ||
                value.get<long long>() > max_ticks_per_second)
                throw std::runtime_error(where + ".ticksPerSecond must be a whole number from " +
                                         std::to_string(min_ticks_per_second) + " to " +
                                         std::to_string(max_ticks_per_second));
            variant.ticks_per_second = value.get<unsigned>();
        } else if (key == "geometry") {
            // Each step of #245's plan adds its switch here, a boolean that defaults to off; step 9's
            // mutation check its fault, by name, only with the guarantee.
            if (!value.is_object())
                throw std::runtime_error(where + ".geometry must be a JSON object");
            for (const auto &[switch_name, flag] : value.items()) {
                if (switch_name == "guaranteeMutation") {
                    const auto mutation =
                        flag.is_string()
                            ? kinetra_lab::testing::guarantee_mutation_of(flag.get<std::string>())
                            : std::nullopt;
                    if (!mutation)
                        throw std::runtime_error(
                            where + ".geometry.guaranteeMutation must be one of " +
                            std::string(kinetra_lab::testing::known_guarantee_mutations));
                    variant.geometry.guarantee_mutation = *mutation;
                    continue;
                }
                bool *setting = nullptr;
                if (switch_name == "exactPredicates")
                    setting = &variant.geometry.exact_predicates;
                else if (switch_name == "rotationalSweep")
                    setting = &variant.geometry.rotational_sweep;
                else if (switch_name == "guaranteedAvoidance")
                    setting = &variant.geometry.guaranteed_avoidance;
                else
                    throw std::runtime_error("Unknown property in " + where + ".geometry: " + switch_name);
                if (!flag.is_boolean())
                    throw std::runtime_error(where + ".geometry." + switch_name + " must be true or false");
                *setting = flag.get<bool>();
            }
            // A fault in a guarantee that is off would measure nothing it claims to.
            if (variant.geometry.guarantee_mutation != kinetra::GuaranteeMutation::none &&
                !variant.geometry.guaranteed_avoidance)
                throw std::runtime_error(where + ".geometry.guaranteeMutation needs guaranteedAvoidance");
        } else if (key == "paths") {
            // Each step of #247's plan adds its switch here, off by default.
            if (!value.is_object())
                throw std::runtime_error(where + ".paths must be a JSON object");
            for (const auto &[switch_name, setting] : value.items()) {
                if (switch_name == "pathSmoothing") {
                    const auto method =
                        setting.is_string()
                            ? kinetra_lab::testing::path_smoothing_of(setting.get<std::string>())
                            : std::nullopt;
                    if (!method)
                        throw std::runtime_error(where + ".paths.pathSmoothing must be one of " +
                                                 std::string(kinetra_lab::testing::known_path_smoothing));
                    variant.paths.smoothing = *method;
                } else if (switch_name == "flowFields") {
                    if (!setting.is_boolean())
                        throw std::runtime_error(where + ".paths.flowFields must be true or false");
                    variant.paths.flow_fields = setting.get<bool>();
                } else if (switch_name == "flowFieldAgents") {
                    if (!setting.is_number_integer() || setting.get<long long>() < 2 ||
                        setting.get<long long>() > 1000)
                        throw std::runtime_error(
                            where + ".paths.flowFieldAgents must be a whole number from 2 to 1000");
                    variant.paths.flow_field_agents = setting.get<int>();
                } else if (switch_name == "flowFieldRadius") {
                    if (!setting.is_number() || !std::isfinite(setting.get<double>()) ||
                        setting.get<double>() < 0)
                        throw std::runtime_error(where +
                                                 ".paths.flowFieldRadius must be a number of zero or more");
                    variant.paths.flow_field_radius = setting.get<float>();
                } else if (switch_name == "slotAssignment") {
                    if (!setting.is_boolean())
                        throw std::runtime_error(where + ".paths.slotAssignment must be true or false");
                    variant.paths.slot_assignment = setting.get<bool>();
                } else if (switch_name == "pathFollowing") {
                    if (!setting.is_string() || (setting != "visible" && setting != "pursuit"))
                        throw std::runtime_error(where +
                                                 R"(.paths.pathFollowing must be "visible" or "pursuit")");
                    variant.paths.pursuit = setting == "pursuit";
                } else {
                    throw std::runtime_error("Unknown property in " + where + ".paths: " + switch_name);
                }
            }
        } else if (key == "motion") {
            // MotionTuning's avoidance values that #248's tuning searches (step 12); each keeps
            // its default unless the object sets it.
            if (!value.is_object())
                throw std::runtime_error(where + ".motion must be a JSON object");
            for (const auto &[field, setting] : value.items()) {
                float *target = motion_field(variant.motion, field);
                if (!target)
                    throw std::runtime_error("Unknown property in " + where + ".motion: " + field +
                                             "; known are " + std::string(known_motion_fields));
                if (!setting.is_number() || !std::isfinite(setting.get<double>()))
                    throw std::runtime_error(where + ".motion." + field + " must be a finite number");
                *target = setting.get<float>();
            }
            Tuning check;
            check.motion = variant.motion;
            try {
                validate(check);
            } catch (const std::invalid_argument &error) {
                throw std::runtime_error(where + ".motion is invalid: " + error.what());
            }
        } else {
            throw std::runtime_error("Unknown property in " + where + ": " + key);
        }
    }
    return variant;
}

void write_file(const std::filesystem::path &path, const std::string &text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
    if (!out)
        throw std::runtime_error("Cannot write " + path.string());
}

std::string hex(std::uint64_t value) {
    std::ostringstream out;
    out << std::hex << std::setw(16) << std::setfill('0') << value;
    return out.str();
}

/// `value` with 17 significant digits: its text reads back as the same double.
std::string exact(double value) {
    std::ostringstream out;
    out << std::setprecision(17) << value;
    return out.str();
}

/// The index of `name` among the comma-separated `columns`.
std::size_t column(std::string_view columns, std::string_view name) {
    std::size_t index = 0, start = 0;
    while (true) {
        const auto end = columns.find(',', start);
        if (columns.substr(start, end - start) == name)
            return index;
        if (end == std::string_view::npos)
            throw std::logic_error("No column " + std::string(name));
        start = end + 1;
        ++index;
    }
}

/// Columns of runs.csv: the compared ones, then elapsed_ms, ticks_per_second and replay.
const std::size_t compared_columns =
    std::size_t(std::count(BenchAdapter::columns.begin(), BenchAdapter::columns.end(), ',')) + 1;
const std::size_t runs_columns = compared_columns + 3;

/// The number in the field of column `name` of a runs.csv line.
double number_field(std::span<const std::string> fields, std::string_view name) {
    const auto &field =
        fields[name == "ticks_per_second" ? compared_columns + 1 : column(BenchAdapter::columns, name)];
    std::size_t used = 0;
    double value = 0;
    try {
        value = std::stod(field, &used);
    } catch (const std::exception &) {
        used = 0;
    }
    if (used == 0 || used != field.size() || !std::isfinite(value))
        throw std::runtime_error("Column " + std::string(name) + " holds no number: " + field);
    return value;
}

/// One full turn in radians.
constexpr float full_turn = 6.283185307f;
/// Draws of a start offset that would crowd another body before the agent keeps its authored
/// start.
constexpr int offset_attempts = 8;
/// Mixed into the seed of the start offsets, so that they draw apart from the agents' own
/// sequences, which Demo derives from the same seed.
constexpr std::uint32_t offset_salt = 0x5354524Bu;

/// How deep `body` overlaps `other`: zero when they do not touch.
float overlap(const kinetra::Body &body, const kinetra::Body &other) {
    const auto hit = kinetra::collide(body, other);
    return hit ? std::max(hit->penetration, 0.f) : 0.f;
}

/// Whether `moved`, the body of mover `self` at another place, overlaps a body of the world (a
/// mover or loaded terrain) deeper than the body does where it stands, or touches one that it
/// does not touch there. Swarm's authored slots overlap, so an offset may keep an overlap but
/// never deepen one.
bool crowds_another(const Simulation &scene, kinetra::BodyHandle self, const kinetra::Body &moved) {
    const auto &body = scene.bodies().body(self);
    const auto worse = [&](kinetra::BodyHandle other) {
        const auto &obstacle = scene.bodies().body(other);
        const auto now = kinetra::collide(body, obstacle);
        const auto then = kinetra::collide(moved, obstacle);
        return then && (!now || overlap(moved, obstacle) > overlap(body, obstacle));
    };
    for (const auto mover : scene.bodies().movers())
        if (!(mover == self) && worse(mover))
            return true;
    for (const auto terrain : scene.streamer().handles())
        if (worse(terrain))
            return true;
    return false;
}

/// The camera of a new Demo session in a 1280 by 800 window; the simulation places it on the
/// player, or at the center in a showcase.
kinetra::Camera2D session_camera() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = initial_zoom;
    return camera;
}

/// What the observer remembers of one agent from before a tick.
struct Before {
    kinetra::BodyHandle body;
    kinetra::Vec2 position, velocity, goal;
    bool travelling{};
    /// Whether the agent followed a route: its trip had waypoints left (#247).
    bool on_route{};
};

/// Counts what the moving bodies of one run do, tick by tick, from what the simulation shows
/// before and after each tick; with an event stream, writes a line per counted event.
class Observer {
  public:
    Observer(const Simulation &scene, double ticks_per_second, std::ostream *events)
        : scene_(scene), events_(events), ticks_per_second_(ticks_per_second),
          waiting_({.window = waiting_window_seconds, .distance = waiting_distance}),
          follows_(scene.scenario() == Scenario::fleet || scene.scenario() == Scenario::swarm) {
        if (events_)
            *events_ << "tick,agent,event,detail\n";
    }

    /// Remembers each agent's body, position, velocity, goal and whether it travels, to tell
    /// how a leg ends and how its path turns, and the simulation's origin, which streaming may
    /// move.
    void before() {
        before_.clear();
        origin_ = scene_.origin();
        for (const auto &agent : scene_.population().agents()) {
            const auto &body = scene_.bodies().body(agent.body());
            before_.push_back({agent.body(), body.position, body.velocity, agent.goal(), !agent.wandering(),
                               !agent.route().empty()});
        }
    }

    /// Writes the path columns of the whole run (#247) into `run`, after its last tick.
    void finish(CrowdRun &run) const {
        run.turning_per_unit = paths_.turning_per_length();
        run.peak_curvature = paths_.peak_curvature();
        run.path_length_ratio = paths_.path_length_ratio();
        run.measured_legs = paths_.legs();
        run.smoothing_fallbacks = scene_.smoothing_fallbacks();
        run.route_plans = scene_.route_plans();
        run.field_builds = scene_.field_builds();
    }

    /// Counts tick `tick` (from zero) after it ran.
    void after(std::uint64_t tick, CrowdRun &run) {
        ++run.ticks;
        const auto agents = scene_.population().agents();
        run.agents = agents.size();
        run.avoidance_limited += scene_.avoidance_limited();
        if (scene_.bodies().world().sweep_budget_exhausted()) {
            ++run.sweep_exhausted;
            event(tick, -1, "sweep_exhausted", "");
        }
        observe_movers(tick, run);
        samples_.clear();
        const auto shift = scene_.origin() - origin_;
        const float slowest = 0.1f * scene_.tuning().motion.max_speed;
        for (std::size_t i = 0; i < agents.size(); ++i) {
            const auto &agent = agents[i];
            const auto position = scene_.bodies().body(agent.body()).position;
            run.awake_ticks += agent.active();
            if (i < before_.size() && before_[i].body == agent.body()) {
                const auto &before = before_[i];
                const auto moved = position - before.position + shift;
                // How a path looks is measured where an agent follows a route (settled with the
                // user on 2026-12-04, #247): not while it wanders by steering, holds or steers
                // without one.
                if (before.on_route)
                    paths_.tick(before.velocity, scene_.bodies().body(agent.body()).velocity, moved, slowest);
                observe_path_leg(agent, before, moved, shift);
                observe_leg(tick, i, agent, before, run);
            }
            if (follows_ && agent.active()) {
                const Showcase &showcase = *scene_.showcase().showcase();
                run.formation_distance += kinetra::length(position - showcase.slot_target(i));
                run.slot_distance += kinetra::length(position - showcase.slot_position(i));
                ++run.formation_ticks;
            }
            // A travelling agent heads for its goal; a wanderer, which aims at a point that
            // moves every tick, is expected to leave the place it stands at, so its home is
            // the destination that must not change. A holding agent expects no progress.
            const bool travelling = !agent.wandering();
            samples_.push_back({.position = position,
                                .destination = travelling ? agent.goal() : agent.home(),
                                .expects_progress = agent.active() && !agent.holding()});
        }
        // The time of the tick's end, computed from the count, not summed, as ProgressWindows
        // asks.
        waiting_.observe(samples_, double(tick + 1) / ticks_per_second_);
        run.waiting_windows = waiting_.total_waiting_windows();
    }

  private:
    /// A commanded leg in progress, for its path length: where it began, relative to the
    /// origin of the tick it began in, that origin, the distance travelled since and its goal.
    struct Leg {
        kinetra::Vec2 start, origin, goal;
        double travelled{};
    };

    /// Follows agent's commanded leg for the path length per leg (#247): adds the tick's
    /// displacement `moved` to the leg in progress, measures the leg the tick ended by arrival
    /// against the straight line from its start, drops one that timed out or stopped, and
    /// begins one where the agent travels to a goal it did not travel to before. Changes
    /// nothing observe_leg() counts.
    void observe_path_leg(const Agent &agent, const Before &before, kinetra::Vec2 moved,
                          kinetra::Vec2 shift) {
        const auto key = handle_key(agent.body());
        auto leg = legs_.find(key);
        if (leg != legs_.end())
            leg->second.travelled += double(kinetra::length(moved));
        if (before.travelling && agent.holding()) {
            const bool timed_out = agent.goal() != before.goal && agent.goal() == before.position;
            if (leg != legs_.end() && !timed_out) {
                const auto position = scene_.bodies().body(agent.body()).position;
                const auto straight = position - leg->second.start + (scene_.origin() - leg->second.origin);
                paths_.leg(leg->second.travelled, double(kinetra::length(straight)));
            }
            if (leg != legs_.end())
                legs_.erase(leg);
            return;
        }
        const bool travelling = !agent.wandering() && !agent.holding();
        if (!travelling) {
            if (leg != legs_.end())
                legs_.erase(leg);
            return;
        }
        if (leg == legs_.end() || leg->second.goal != agent.goal())
            legs_[key] = {.start = before.position,
                          .origin = scene_.origin() - shift,
                          .goal = agent.goal(),
                          .travelled = double(kinetra::length(moved))};
    }

    /// Counts a commanded leg that the tick ended. One that ran out of time holds where the
    /// agent stood before the tick, instead of at the goal it missed; one that arrived holds at
    /// the goal of its trip, which may lie where the agent stood (a slot it never left) or be
    /// a new goal that a script gave it in this tick.
    void observe_leg(std::uint64_t tick, std::size_t index, const Agent &agent, const Before &before,
                     CrowdRun &run) {
        if (!before.travelling || !agent.holding())
            return;
        if (agent.goal() != before.goal && agent.goal() == before.position) {
            ++run.legs_timed_out;
            event(tick, int(index), "timeout", "");
        } else {
            ++run.legs;
            event(tick, int(index), "arrive", "");
        }
    }

    /// Counts the pairs of moving bodies that touch or overlap deeply, through the broad phase,
    /// and adds every moving body's motion to the fingerprint.
    void observe_movers(std::uint64_t tick, CrowdRun &run) {
        const auto movers = scene_.bodies().movers();
        boxes_.clear();
        for (std::size_t i = 0; i < movers.size(); ++i) {
            const auto &body = scene_.bodies().body(movers[i]);
            if (!kinetra::finite(body.position) || !kinetra::finite(body.velocity))
                throw std::runtime_error("Nonfinite motion of mover " + std::to_string(i) + " after tick " +
                                         std::to_string(tick));
            boxes_.push_back(bounds_.of(i, body));
            fingerprint_.add(body.position);
            fingerprint_.add(body.velocity);
        }
        fingerprint_.add(std::uint64_t{scene_.population().agents().size()});
        run.fingerprint = fingerprint_.value();
        touching_now_.clear();
        for (const auto pair : sweep_.pairs(boxes_)) {
            const auto hit = kinetra::collide(scene_.bodies().body(movers[pair.first]),
                                              scene_.bodies().body(movers[pair.second]));
            if (!hit)
                continue;
            ++run.contact_ticks;
            touching_now_.emplace_back(
                std::minmax(handle_key(movers[pair.first]), handle_key(movers[pair.second])));
            run.deepest_overlap = std::max(run.deepest_overlap, hit->penetration);
            if (hit->penetration <= deep_overlap)
                continue;
            ++run.deep_overlaps;
            event(tick, -1, "deep_overlap",
                  std::to_string(pair.first) + '-' + std::to_string(pair.second) + ' ' +
                      exact(double(hit->penetration)));
        }
        // An episode begins where a pair touches that did not after the last tick; handles,
        // unlike mover indices, survive streaming.
        std::sort(touching_now_.begin(), touching_now_.end());
        agent_keys_.clear();
        for (const auto &pair : touching_now_) {
            if (std::binary_search(touching_.begin(), touching_.end(), pair))
                continue;
            ++run.contact_episodes;
            count_episode(pair, run);
        }
        std::swap(touching_, touching_now_);
    }

    /// Counts a contact episode of `pair` by the bodies it is between: two agents, the player
    /// with any body, or a prop with an agent or another prop.
    void count_episode(std::pair<std::uint64_t, std::uint64_t> pair, CrowdRun &run) {
        const auto player = handle_key(scene_.bodies().player());
        if (pair.first == player || pair.second == player) {
            ++run.player_contact_episodes;
            return;
        }
        // The agents' handles, sorted, once per tick that begins an episode.
        if (agent_keys_.empty()) {
            for (const auto &agent : scene_.population().agents())
                agent_keys_.push_back(handle_key(agent.body()));
            std::sort(agent_keys_.begin(), agent_keys_.end());
        }
        const auto agent = [&](std::uint64_t key) {
            return std::binary_search(agent_keys_.begin(), agent_keys_.end(), key);
        };
        if (agent(pair.first) && agent(pair.second))
            ++run.agent_contact_episodes;
        else
            ++run.prop_contact_episodes;
    }

    /// A body handle as one number, for the sorted pairs.
    static std::uint64_t handle_key(kinetra::BodyHandle handle) {
        return std::uint64_t{handle.slot} << 32 | handle.generation;
    }

    void event(std::uint64_t tick, int agent, const char *what, const std::string &detail) {
        if (!events_)
            return;
        *events_ << tick << ',';
        if (agent >= 0)
            *events_ << agent;
        *events_ << ',' << what << ',' << detail << '\n';
    }

    const Simulation &scene_;
    std::ostream *events_;
    /// The simulation's origin before the tick.
    kinetra::Vec2 origin_{};
    /// The path shape of every agent (#247), and each agent's commanded leg by handle_key().
    kinetra_lab::testing::PathMeasure paths_;
    std::unordered_map<std::uint64_t, Leg> legs_;
    double ticks_per_second_;
    kinetra::ProgressWindows waiting_;
    bool follows_;
    std::vector<Before> before_;
    std::vector<kinetra::ProgressSample> samples_;
    std::vector<kinetra::Aabb> boxes_;
    kinetra::BoundsCache bounds_;
    kinetra::OverlapSweep sweep_;
    kinetra_lab::testing::Fingerprint fingerprint_;
    /// The pairs of moving bodies that touched after the last tick and after this one, by
    /// handle_key(), sorted.
    std::vector<std::pair<std::uint64_t, std::uint64_t>> touching_, touching_now_;
    /// The agents' bodies by handle_key(), sorted; filled by count_episode() in a tick that
    /// begins an episode.
    std::vector<std::uint64_t> agent_keys_;
};

/// The statistics in the order of Demo's objective, then the descriptive ones.
constexpr std::array<CrowdStatistic, 18> statistic_list{{
    {"Deep overlaps (pair-ticks)", "deep_overlaps",
     [](const CrowdRun &r) { return double(r.deep_overlaps); }},
    {"Exhausted sweep budgets (ticks)", "sweep_exhausted",
     [](const CrowdRun &r) { return double(r.sweep_exhausted); }},
    {"Contact (pair-s)", "contact_pair_s", [](const CrowdRun &r) { return r.contact_seconds(); }},
    {"Contact episodes", "contact_episodes", [](const CrowdRun &r) { return double(r.contact_episodes); }},
    {"Contact episodes, agent pairs", "agent_contact_episodes",
     [](const CrowdRun &r) { return double(r.agent_contact_episodes); }},
    {"Contact episodes, the player", "player_contact_episodes",
     [](const CrowdRun &r) { return double(r.player_contact_episodes); }},
    {"Contact episodes, props", "prop_contact_episodes",
     [](const CrowdRun &r) { return double(r.prop_contact_episodes); }},
    {"Legs / min", "legs_per_min", [](const CrowdRun &r) { return r.legs_per_minute(); }},
    {"Formation error (units)", "formation_error", [](const CrowdRun &r) { return r.formation_error(); }},
    {"Slot error (units)", "slot_error", [](const CrowdRun &r) { return r.slot_error(); }},
    {"Waiting (agent-s)", "waiting_agent_s", [](const CrowdRun &r) { return r.waiting_seconds(); }},
    {"Legs timed out", "legs_timed_out", [](const CrowdRun &r) { return double(r.legs_timed_out); }},
    {"Deepest overlap (units)", "deepest_overlap",
     [](const CrowdRun &r) { return double(r.deepest_overlap); }},
    {"Avoidance at its limit (agent-s)", "avoidance_limited_agent_s",
     [](const CrowdRun &r) { return r.simulated(r.avoidance_limited); }},
    {"Turning (rad per unit)", "turning_per_unit", [](const CrowdRun &r) { return r.turning_per_unit; }},
    {"Peak curvature (rad per unit)", "peak_curvature", [](const CrowdRun &r) { return r.peak_curvature; }},
    {"Path length per leg (over straight)", "path_length_ratio",
     [](const CrowdRun &r) { return r.path_length_ratio; }},
    {"Time per tick (µs)", "tick_us",
     [](const CrowdRun &r) { return r.ticks > 0 ? 1e6 * r.seconds / double(r.ticks) : 0; }},
}};
} // namespace

// The offset of each agent is a seeded distance and direction drawn with Kinetra's random
// functions in agent order; a draw that would make the agent touch another body, or overlap one
// deeper, is drawn again, and after offset_attempts draws the agent keeps its start.
void offset_starts(Simulation &scene, std::uint32_t seed) {
    if (seed == 0 || scene.scenario() == Scenario::terrain)
        return;
    std::mt19937 random(seed ^ offset_salt);
    for (const auto &agent : scene.population().agents()) {
        auto &body = scene.moving_body(agent.body());
        for (int attempt = 0; attempt < offset_attempts; ++attempt) {
            const float angle = kinetra::uniform_between(random, 0, full_turn);
            const float distance = kinetra::uniform_between(random, 0, start_offset);
            auto moved = body;
            moved.position += kinetra::Vec2{kinetra::cos(angle), kinetra::sin(angle)} * distance;
            if (!crowds_another(scene, agent.body(), moved)) {
                body.position = moved.position;
                break;
            }
        }
    }
}

double CrowdRun::simulated(std::uint64_t count) const {
    return double(count) / ticks_per_second;
}

double CrowdRun::legs_per_minute() const {
    return ticks > 0 ? double(legs) * (60 * ticks_per_second) / double(ticks) : 0;
}

double CrowdRun::formation_error() const {
    return formation_ticks > 0 ? formation_distance / double(formation_ticks) : 0;
}

double CrowdRun::slot_error() const {
    return formation_ticks > 0 ? slot_distance / double(formation_ticks) : 0;
}

double CrowdRun::waiting_seconds() const {
    return double(waiting_windows) * waiting_window_seconds;
}

double CrowdRun::route_plans_per_minute() const {
    const double minutes = simulated(ticks) / 60;
    return minutes > 0 ? double(route_plans) / minutes : 0;
}

std::vector<double> BenchMetrics::values(std::span<const std::string> fields) const {
    if (fields.size() != runs_columns)
        throw std::runtime_error("A line of runs.csv has " + std::to_string(fields.size()) + " fields, not " +
                                 std::to_string(runs_columns));
    const auto field = [&](std::string_view name) { return number_field(fields, name); };
    const std::array<double, metrics.size()> values{
        field("deep_overlaps") + field("sweep_exhausted"),
        field("contact_pair_s"),
        field("legs_per_min"),
        field("waiting_agent_s"),
        field("formation_error"),
        field("deep_overlaps"),
        field("sweep_exhausted"),
        field("legs_timed_out"),
        field("deepest_overlap"),
        field("avoidance_limited_agent_s"),
        field("ticks_per_second"),
        field("contact_episodes"),
        field("agent_contact_episodes"),
        field("player_contact_episodes"),
        field("prop_contact_episodes"),
        field("turning_per_unit"),
        field("peak_curvature"),
        field("path_length_ratio"),
        field("smoothing_fallbacks"),
        field("route_plans_per_min"),
        field("field_builds"),
        field("slot_error"),
    };
    return {values.begin(), values.end()};
}

std::span<const CrowdStatistic> crowd_statistics() {
    return statistic_list;
}

CrowdRun play_crowd(const BenchScenario &scenario, const BenchVariant &variant, std::uint32_t seed,
                    std::uint64_t ticks, std::ostream *events) {
    // Large: a world, a population and their navigation.
    auto scene = std::make_unique<Simulation>(scenario.agents, seed, scenario.scenario);
    scene->tuning().wander.mode = variant.wander;
    scene->set_reciprocal_avoidance(variant.reciprocal);
    scene->set_passing(variant.passing);
    scene->tuning().motion = variant.motion;
    scene->tuning().motion.geometry = variant.geometry;
    scene->tuning().paths = variant.paths;
    offset_starts(*scene, seed);
    auto camera = session_camera();
    Observer observer(*scene, variant.ticks_per_second, events);
    CrowdRun run;
    run.ticks_per_second = variant.ticks_per_second;
    // At 120 ticks per second the float of Demo's tick_seconds, as Application::advance() runs.
    const float dt = float(1.0 / double(variant.ticks_per_second));
    // A frame of Application::advance() without input, without Debug Mode and with one tick: the
    // camera follows the player (or the showcase's center), the simulation streams around it,
    // ticks, and fills its record again, which changes no motion.
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
        observer.before();
        const auto started = std::chrono::steady_clock::now();
        scene->follow(camera);
        scene->stream(camera);
        scene->update(dt, PlayerControl{});
        scene->refill_record();
        const std::chrono::duration<double> took = std::chrono::steady_clock::now() - started;
        run.seconds += took.count();
        observer.after(tick, run);
    }
    observer.finish(run);
    return run;
}

BenchAdapter::BenchAdapter(const kinetra::Experiment &experiment,
                           std::span<const std::string> variant_settings, double seconds) {
    if (variant_settings.size() != experiment.variants.size())
        throw std::invalid_argument("Every variant needs its settings");
    for (const auto &name : experiment.scenarios)
        scenarios_.push_back(scenario_of(name));
    for (std::size_t v = 0; v < experiment.variants.size(); ++v)
        variants_.push_back(parse_variant(experiment.variants[v], variant_settings[v]));
    seconds_ = seconds;
    for (const auto &variant : variants_) {
        const double ticks = seconds * variant.ticks_per_second;
        if (!(ticks > 0) || ticks > most_ticks)
            throw std::runtime_error("seconds must give variant " + variant.name + " 1 to 100000000 ticks");
    }
}

std::uint64_t BenchAdapter::ticks(const BenchVariant &variant) const {
    // Rounded up, so a run lasts at least the seconds asked; the tolerance keeps 60 s at 7,200
    // ticks at 120 ticks per second.
    const double ticks = seconds_ * variant.ticks_per_second;
    return std::max<std::uint64_t>(1, std::uint64_t(std::ceil(ticks - 1e-9 * ticks)));
}

CrowdRun BenchAdapter::run(const kinetra::ExperimentRun &run,
                           const std::optional<std::filesystem::path> &event_log) const {
    const auto &variant = variants_.at(run.variant);
    const auto &scenario = scenarios_.at(run.scenario);
    if (!event_log)
        return play_crowd(scenario, variant, run.seed, ticks(variant));
    std::ostringstream events;
    auto result = play_crowd(scenario, variant, run.seed, ticks(variant), &events);
    write_file(*event_log, events.str());
    return result;
}

void BenchAdapter::write_values(std::ostream &out, const CrowdRun &r) const {
    out << r.ticks << ',' << r.agents << ',' << exact(r.simulated(r.awake_ticks)) << ',' << r.deep_overlaps
        << ',' << exact(double(r.deepest_overlap)) << ',' << r.sweep_exhausted << ','
        << exact(r.contact_seconds()) << ',' << r.contact_episodes << ',' << r.agent_contact_episodes << ','
        << r.player_contact_episodes << ',' << r.prop_contact_episodes << ',' << r.legs << ','
        << r.legs_timed_out << ',' << exact(r.legs_per_minute()) << ',' << exact(r.formation_error()) << ','
        << exact(r.waiting_seconds()) << ',' << exact(r.simulated(r.avoidance_limited)) << ','
        << hex(r.fingerprint) << ',' << exact(r.turning_per_unit) << ',' << exact(r.peak_curvature) << ','
        << exact(r.path_length_ratio) << ',' << r.measured_legs << ',' << r.smoothing_fallbacks << ','
        << exact(r.route_plans_per_minute()) << ',' << r.field_builds << ',' << exact(r.slot_error());
}

std::filesystem::path BenchAdapter::event_file(const kinetra::ExperimentRun &run) const {
    return std::filesystem::path(variants_.at(run.variant).name) /
           (scenarios_.at(run.scenario).name + '-' + std::to_string(run.seed) + ".csv");
}

void BenchAdapter::report(std::ostream &out, const std::optional<std::filesystem::path> &output,
                          std::span<const kinetra::ExperimentRun> runs,
                          std::span<const CrowdRun> results) const {
    // The runs of each variant and scenario, in run order.
    std::vector<std::vector<std::vector<const CrowdRun *>>> grouped(
        variants_.size(), std::vector<std::vector<const CrowdRun *>>(scenarios_.size()));
    for (std::size_t i = 0; i < runs.size(); ++i)
        grouped.at(runs[i].variant).at(runs[i].scenario).push_back(&results[i]);
    // The mean of a statistic over a group's runs, through Kinetra's statistics.
    const auto mean = [](const std::vector<const CrowdRun *> &group, const CrowdStatistic &statistic) {
        std::vector<double> values;
        for (const auto *run : group)
            values.push_back(statistic.value(*run));
        return kinetra::describe(values).mean;
    };
    const auto formatted = [](double value) {
        char text[32];
        std::snprintf(text, sizeof text, "%.3f", value);
        return std::string(text);
    };
    std::ostringstream csv;
    csv << "variant,scenario,runs";
    for (const auto &statistic : statistic_list)
        csv << ',' << statistic.column;
    csv << '\n';
    for (std::size_t v = 0; v < variants_.size(); ++v) {
        std::vector<std::size_t> scenarios;
        for (std::size_t s = 0; s < scenarios_.size(); ++s)
            if (!grouped[v][s].empty())
                scenarios.push_back(s);
        if (scenarios.empty())
            continue;
        out << "\nVariant " << variants_[v].name << ", " << grouped[v][scenarios.front()].size()
            << " seeds per scenario, means\n\n| Statistic |";
        for (const auto s : scenarios)
            out << ' ' << scenarios_[s].name << " |";
        out << "\n| --- |";
        for (std::size_t i = 0; i < scenarios.size(); ++i)
            out << " --- |";
        out << '\n';
        for (const auto &statistic : statistic_list) {
            out << "| " << statistic.label << " |";
            for (const auto s : scenarios)
                out << ' ' << formatted(mean(grouped[v][s], statistic)) << " |";
            out << '\n';
        }
        for (const auto s : scenarios) {
            csv << variants_[v].name << ',' << scenarios_[s].name << ',' << grouped[v][s].size();
            for (const auto &statistic : statistic_list)
                csv << ',' << formatted(mean(grouped[v][s], statistic));
            csv << '\n';
        }
    }
    if (output)
        write_file(*output / "statistics.csv", csv.str());
}
} // namespace demo::testing
