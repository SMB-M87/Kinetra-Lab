#include "demo/world/rule_runner.h"

#include "demo/simulation.h"
#include "demo/world/agent.h"

#include <kinetra/simulation/clock.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace demo {
using namespace kinetra;
namespace {
constexpr float entrance_gap = 0.25f;
constexpr float stop_reach = 2;
constexpr float retry_seconds = 1;
constexpr float beside_radii = 3;
constexpr float home_step = 1.f / 64;

std::uint64_t ticks_from_start(double seconds, double ticks_per_second) {
    return seconds > 0 ? ticks_in(seconds, ticks_per_second) : 0;
}

std::optional<double> start_of(const RulePlan &rule, std::uint64_t group) {
    if (group > 0 && (rule.every <= 0 || (rule.times > 0 && group >= rule.times)))
        return std::nullopt;
    return double(rule.at) + double(group) * double(rule.every);
}

void require_runnable(const RulePlan &rule) {
    if (!std::isfinite(rule.at) || rule.at < 0 || !std::isfinite(rule.every) || rule.every < 0)
        throw std::invalid_argument("A rule needs finite times that are not negative");
    if (rule.every <= 0 && rule.times > 1)
        throw std::invalid_argument("A rule that repeats needs a positive interval");
    const auto &[agents, area, stops, leave] = rule.enter;
    if (agents == 0)
        throw std::invalid_argument("A rule lets in at least one agent");
    if (!finite(area.min) || !finite(area.max) || area.min.x > area.max.x || area.min.y > area.max.y)
        throw std::invalid_argument("A rule's entrance needs a finite area");
    constexpr Aabb field = Simulation::scenario_area;
    if (area.min.x < field.min.x || area.min.y < field.min.y || area.max.x > field.max.x ||
        area.max.y > field.max.y)
        throw std::invalid_argument("A rule's entrance must lie inside the scene's field");
    if (stops.empty() || !std::ranges::all_of(stops, [](Vec2 stop) { return finite(stop); }))
        throw std::invalid_argument("A rule needs at least one stop, and finite ones");
}

std::vector<float> along(float from, float to, float radius) {
    std::vector<float> line;
    for (float at = from + radius; at <= to - radius; at += 2 * radius + entrance_gap)
        line.push_back(at);
    if (line.empty())
        line.push_back((from + to) / 2);
    return line;
}

Vec2 own_home(Vec2 place, std::span<const Agent> agents) {
    while (std::ranges::any_of(
        agents, [&](const Agent &agent) { return distance(agent.home(), place) < home_step / 2; }))
        place.x += home_step;
    return place;
}

void send(Agent &agent, Vec2 stop, const RuleWorld &world) {
    world.passing.cancel(agent.body(), world.population.agents());
    agent.retarget(stop);
}
}

RuleRunner::RuleRunner(std::vector<RulePlan> rules, float radius, std::uint32_t seed)
    : rules_(std::move(rules)), entered_(rules_.size()), radius_(radius), seed_(seed) {
    if (!rules_.empty() && !(std::isfinite(radius) && radius > 0))
        throw std::invalid_argument("Agents that enter need a finite, positive radius");
    for (const auto &rule : rules_)
        require_runnable(rule);
}

bool RuleRunner::run(float dt, const RuleWorld &world) {
    if (rules_.empty())
        return false;
    if (!std::isfinite(dt) || dt <= 0)
        throw std::invalid_argument("Rules advance by a finite, positive time");
    const bool left = send_on(dt, world);
    const bool entered = let_in(dt, world);
    elapsed_ += double(dt);
    return left || entered;
}

bool RuleRunner::send_on(float dt, const RuleWorld &world) {
    const auto agents = world.population.agents().last(travellers_.size());
    std::vector<BodyHandle> leaving;
    for (std::size_t i = 0; i < travellers_.size(); ++i) {
        auto &traveller = travellers_[i];
        if (!agents[i].holding()) {
            traveller.waited = 0;
            traveller.arrived = false;
            continue;
        }
        if (traveller.arrived)
            continue;
        const auto &plan = rules_[traveller.rule].enter;
        const bool last = traveller.next + 1 == plan.stops.size();
        const Vec2 position = world.bodies.body(traveller.body).position;
        if (distance(position, plan.stops[traveller.next]) < stop_reach) {
            if (!last)
                send(agents[i], plan.stops[++traveller.next], world);
            else if (plan.leave)
                leaving.push_back(traveller.body);
            else
                traveller.arrived = true;
        } else if (last && !plan.leave && beside_arrived(traveller, world.bodies)) {
            traveller.arrived = true;
        } else {
            traveller.waited += dt;
            if (traveller.waited >= retry_seconds) {
                traveller.waited = 0;
                send(agents[i], plan.stops[traveller.next], world);
            }
        }
    }
    if (leaving.empty())
        return false;
    world.passing.end(world.population.agents());
    world.bodies.evict(leaving);
    world.population.evict(world.bodies, world.selection);
    std::erase_if(travellers_,
                  [&](const Traveller &traveller) { return !world.bodies.moves(traveller.body); });
    return true;
}

bool RuleRunner::beside_arrived(const Traveller &traveller, const BodyStore &bodies) const {
    const Vec2 position = bodies.body(traveller.body).position;
    return std::ranges::any_of(travellers_, [&](const Traveller &other) {
        return other.arrived && other.rule == traveller.rule &&
               distance(bodies.body(other.body).position, position) < beside_radii * radius_;
    });
}

bool RuleRunner::let_in(float dt, const RuleWorld &world) {
    bool entered = false;
    std::vector<bool> full(rules_.size());
    while (world.population.agents().size() < most_agents) {
        const auto rule = longest_waiting(1.0 / double(dt), full);
        if (!rule)
            break;
        if (const auto place = free_place(*rule, world)) {
            enter(*rule, *place, world);
            entered = true;
        } else {
            full[*rule] = true;
        }
    }
    return entered;
}

std::optional<std::size_t> RuleRunner::longest_waiting(double ticks_per_second,
                                                       const std::vector<bool> &full) const {
    const auto tick = ticks_from_start(elapsed_, ticks_per_second);
    std::optional<std::size_t> longest;
    double earliest{};
    for (std::size_t i = 0; i < rules_.size(); ++i) {
        const auto start = start_of(rules_[i], entered_[i] / rules_[i].enter.agents);
        if (full[i] || !start || ticks_from_start(*start, ticks_per_second) > tick)
            continue;
        if (!longest || *start < earliest) {
            longest = i;
            earliest = *start;
        }
    }
    return longest;
}

std::optional<Vec2> RuleRunner::free_place(std::size_t rule, const RuleWorld &world) const {
    const float touching = world.bodies.world().contact_settings.penetration_slop;
    const auto free = [&](Vec2 place) {
        const Body body = agent_body(place, radius_);
        const Body spaced = agent_body(place, radius_ + entrance_gap / 2);
        return std::ranges::none_of(
                   world.bodies.movers(),
                   [&](BodyHandle mover) { return collide(spaced, world.bodies.body(mover)).has_value(); }) &&
               std::ranges::none_of(world.terrain.loaded_near(bounds(body)), [&](std::size_t wall) {
                   const auto contact = collide(body, world.terrain.loaded()[wall]);
                   return contact && contact->penetration > touching;
               });
    };
    const Aabb area = rules_[rule].enter.area;
    const auto rows = along(area.min.y, area.max.y, radius_);
    for (const float x : along(area.min.x, area.max.x, radius_))
        for (const float y : rows)
            if (const Vec2 place{x, y}; free(place))
                return place;
    return std::nullopt;
}

void RuleRunner::enter(std::size_t rule, Vec2 place, const RuleWorld &world) {
    const std::size_t mover = world.bodies.moving_count();
    const auto body = world.bodies.add_mover(agent_body(place, radius_));
    world.population.add(mover, own_home(place, world.population.agents()), seed_, world.bodies);
    auto &agent = world.population.agents().back();
    const auto &entered = world.bodies.body(body);
    agent.update_visibility(bounds(entered), entered);
    agent.hold_on_arrival();
    agent.retarget(rules_[rule].enter.stops.front());
    travellers_.push_back({.body = body, .rule = rule});
    ++entered_[rule];
}
}
