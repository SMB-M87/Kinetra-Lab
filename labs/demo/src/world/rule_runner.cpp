#include "demo/world/rule_runner.h"

#include "demo/simulation.h"
#include "demo/world/agent.h"

#include <kinetra/simulation/clock.h>
#include <kinetra/simulation/schedule.h>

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
constexpr float same_stop = 0.5f;
constexpr float home_step = 1.f / 64;
constexpr float resting_slops = 2;

std::uint64_t tick_at(double seconds, double ticks_per_second) {
    return seconds > 0 ? ticks_in(seconds, ticks_per_second) : 0;
}

Schedule schedule_of(const RulePlan &rule) {
    return {.first = double(rule.at),
            .every = double(rule.every),
            .times = rule.times,
            .lasting = rule.open ? double(rule.open->seconds) : 0};
}

void require_runnable(const EnterPlan &enter) {
    const auto &[agents, area, stops, leave] = enter;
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

void require_runnable(const RulePlan &rule, std::span<const Door> doors) {
    validate(schedule_of(rule));
    if (!rule.open) {
        require_runnable(rule.enter);
        return;
    }
    if (rule.enter.agents > 0 || !rule.enter.stops.empty())
        throw std::invalid_argument("A rule lets agents in or opens a wall, not both");
    if (!(rule.open->seconds > 0))
        throw std::invalid_argument("A rule opens its wall for a positive time");
    if (std::ranges::find(doors, rule.open->wall, &Door::name) == doors.end())
        throw std::invalid_argument("A rule opens a wall that has a name");
}

void require_doors(std::span<const Door> doors) {
    for (std::size_t i = 0; i < doors.size(); ++i) {
        if (doors[i].name.empty() || std::ranges::count(doors, doors[i].name, &Door::name) != 1)
            throw std::invalid_argument("Doors need a name of their own");
        if (i > 0 && doors[i].wall <= doors[i - 1].wall)
            throw std::invalid_argument("Doors come in the order of their walls");
    }
}

std::vector<float> along(float from, float to, float radius) {
    std::vector<float> line;
    for (float at = from + radius; at <= to - radius; at += 2 * radius + entrance_gap)
        line.push_back(at);
    if (line.empty())
        line.push_back((from + to) / 2);
    return line;
}

template <typename Free>
std::optional<Aabb> first_places(Aabb area, float radius, std::size_t most, Free free) {
    std::optional<Aabb> taken;
    const auto rows = along(area.min.y, area.max.y, radius);
    for (const float x : along(area.min.x, area.max.x, radius))
        for (const float y : rows) {
            const Vec2 place{x, y};
            if (!free(place))
                continue;
            taken = taken.value_or(Aabb{place, place}).merged({place, place});
            if (--most == 0)
                return taken;
        }
    return taken;
}

template <typename Free> std::optional<Vec2> first_place(Aabb area, float radius, Free free) {
    const auto first = first_places(area, radius, 1, free);
    return first ? std::optional{first->min} : std::nullopt;
}

bool clear_of_walls(const Body &body, const TerrainStreamer &terrain, float touching) {
    return std::ranges::all_of(terrain.loaded_near(bounds(body)), [&](std::size_t wall) {
        return clear_of(terrain.loaded()[wall], body, touching);
    });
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

bool clear_of(const Body &wall, const Body &body, float touching) {
    const auto contact = collide(body, wall);
    return !contact || contact->penetration <= touching;
}

bool entrance_open(const EnterPlan &enter, float radius, std::span<const Body> walls) {
    constexpr float touching = ContactSettings{}.penetration_slop;
    const auto free = [&](Vec2 place) {
        const Body body = agent_body(place, radius);
        return std::ranges::all_of(walls, [&](const Body &wall) { return clear_of(wall, body, touching); });
    };
    return first_place(enter.area, radius, free).has_value();
}

RuleRunner::RuleRunner(std::vector<RulePlan> rules, std::vector<Door> doors, std::size_t walls, float radius,
                       std::uint32_t seed)
    : rules_(std::move(rules)), entered_(rules_.size()), doors_(std::move(doors)), walls_(walls),
      radius_(radius), seed_(seed) {
    if (!rules_.empty() && !(std::isfinite(radius) && radius > 0))
        throw std::invalid_argument("Agents that enter need a finite, positive radius");
    require_doors(doors_);
    for (const auto &rule : rules_)
        require_runnable(rule, doors_);
}

bool RuleRunner::run(float dt, const RuleWorld &world) {
    if (rules_.empty())
        return false;
    if (!std::isfinite(dt) || dt <= 0)
        throw std::invalid_argument("Rules advance by a finite, positive time");
    const bool moved = move_doors(1.0 / double(dt), world);
    const bool left = send_on(dt, world);
    const bool entered = let_in(dt, world);
    elapsed_ += double(dt);
    return moved || left || entered;
}

std::optional<NextGroup> RuleRunner::next_group(std::size_t rule, double ticks_per_second) const {
    const auto &plan = rules_.at(rule);
    if (plan.open)
        return std::nullopt;
    const auto schedule = schedule_of(plan);
    const auto tick = tick_at(elapsed_, ticks_per_second);
    const auto start = start_of(schedule, tick > 0 ? starts_up_to(schedule, tick - 1, ticks_per_second) : 0);
    if (!start)
        return std::nullopt;
    return NextGroup{std::max(*start - elapsed_, 0.0), plan.enter.agents};
}

Vec2 RuleRunner::entrance_center(std::size_t rule, const TerrainStreamer &terrain) const {
    constexpr float touching = ContactSettings{}.penetration_slop;
    const auto &plan = rules_.at(rule).enter;
    const auto free = [&](Vec2 place) {
        return clear_of_walls(agent_body(place, radius_), terrain, touching);
    };
    return first_places(plan.area, radius_, plan.agents, free).value_or(plan.area).center();
}

std::size_t RuleRunner::place_of(const Door &door) const {
    const auto open_before = std::ranges::count_if(
        doors_, [&](const Door &other) { return other.open && other.wall < door.wall; });
    return door.wall - std::size_t(open_before);
}

bool RuleRunner::fits(const TerrainStreamer &terrain) const {
    if (doors_.empty())
        return true;
    const auto walls = terrain.loaded();
    const auto open = std::size_t(std::ranges::count(doors_, true, &Door::open));
    return walls.size() + open == walls_ && std::ranges::all_of(doors_, [&](const Door &door) {
               const auto place = place_of(door);
               return door.open ? place <= walls.size()
                                : place < walls.size() && walls[place].position == door.body.position;
           });
}

bool RuleRunner::move_doors(double ticks_per_second, const RuleWorld &world) {
    const auto tick = tick_at(elapsed_, ticks_per_second);
    const auto opened = [&](const Door &door) {
        return std::ranges::any_of(rules_, [&](const RulePlan &rule) {
            return rule.open && rule.open->wall == door.name &&
                   running_at(schedule_of(rule), tick, ticks_per_second);
        });
    };
    const float resting = resting_slops * world.bodies.world().contact_settings.penetration_slop;
    const auto occupied = [&](const Door &door) {
        return std::ranges::any_of(world.bodies.movers(), [&](BodyHandle mover) {
            return !clear_of(door.body, world.bodies.body(mover), resting);
        });
    };
    std::vector<Door *> moving;
    for (auto &door : doors_)
        if (const bool open = opened(door); open != door.open && (open || !occupied(door)))
            moving.push_back(&door);
    if (moving.empty())
        return false;
    const auto held = std::ranges::any_of(moving, &Door::open) ? holds(world) : std::vector<Hold>{};
    for (auto *door : moving) {
        if (door->open)
            world.terrain.insert(place_of(*door), door->body, world.bodies);
        else
            world.terrain.remove(place_of(*door), world.bodies);
        door->open = !door->open;
    }
    world.terrain.rebuild_navigation();
    world.passing.end(world.population.agents());
    world.population.invalidate_routes();
    world.walker.invalidate();
    unsettle_cut_off(held, world);
    return true;
}

std::vector<bool> RuleRunner::joined(const RuleWorld &world) const {
    std::vector<bool> reached(travellers_.size());
    std::vector<std::size_t> found, apart;
    for (std::size_t i = 0; i < travellers_.size(); ++i)
        if (const auto &traveller = travellers_[i]; traveller.arrived) {
            reached[i] = sees(position_of(traveller, world), last_stop(traveller), world);
            (reached[i] ? found : apart).push_back(i);
        }
    for (std::size_t next = 0; next < found.size() && !apart.empty(); ++next) {
        const auto beside_it = std::ranges::stable_partition(apart, [&](std::size_t i) {
            const auto &traveller = travellers_[i];
            return !beside(position_of(traveller, world), last_stop(traveller), travellers_[found[next]],
                           world);
        });
        for (const auto i : beside_it)
            reached[i] = true;
        found.insert(found.end(), beside_it.begin(), beside_it.end());
        apart.erase(beside_it.begin(), beside_it.end());
    }
    return reached;
}

bool RuleRunner::has_way(const Traveller &traveller, const RuleWorld &world) const {
    const Vec2 stop = last_stop(traveller);
    const auto way = world.terrain.navigation().path(position_of(traveller, world), stop);
    return !way.empty() && sees(way.back(), stop, world);
}

std::vector<RuleRunner::Hold> RuleRunner::holds(const RuleWorld &world) const {
    const auto beside_stop = joined(world);
    std::vector<Hold> held(travellers_.size(), Hold::none);
    for (std::size_t i = 0; i < held.size(); ++i)
        if (beside_stop[i])
            held[i] = Hold::joined;
        else if (travellers_[i].arrived && has_way(travellers_[i], world))
            held[i] = Hold::way;
    return held;
}

void RuleRunner::unsettle_cut_off(const std::vector<Hold> &held, const RuleWorld &world) {
    if (std::ranges::all_of(held, [](Hold hold) { return hold == Hold::none; }))
        return;
    const auto still_joined = joined(world);
    for (std::size_t i = 0; i < held.size(); ++i) {
        auto &traveller = travellers_[i];
        if (still_joined[i] || held[i] == Hold::none || (held[i] == Hold::way && has_way(traveller, world)))
            continue;
        traveller.arrived = false;
        traveller.waited = retry_seconds;
    }
}

bool RuleRunner::sees(Vec2 from, Vec2 to, const RuleWorld &world) const {
    if (doors_.empty())
        return true;
    const auto &contact = world.bodies.world().contact_settings;
    const float thin = contact.penetration_slop;
    const Body eye = circle_body(from, thin, Motion::controlled), end = circle_body(to, thin, Motion::fixed);
    return std::ranges::none_of(
        world.terrain.loaded_near(swept_box_bounds(from, to, {thin, thin})), [&](std::size_t index) {
            const Body &wall = world.terrain.loaded()[index];
            return !collide(end, wall, contact) && sweep_circle(eye, to, wall, contact);
        });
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
        const Vec2 position = world.bodies.body(traveller.body).position;
        const Vec2 stop = plan.stops[traveller.next];
        const bool reached = (distance(position, stop) < stop_reach && sees(position, stop, world)) ||
                             beside_settled(position, stop, world);
        if (reached && traveller.next + 1 == plan.stops.size()) {
            if (plan.leave)
                leaving.push_back(traveller.body);
            else
                traveller.arrived = true;
            continue;
        }
        traveller.waited += dt;
        if (reached)
            ++traveller.next;
        else if (traveller.waited < retry_seconds)
            continue;
        traveller.waited = 0;
        send(agents[i], plan.stops[traveller.next], world);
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

Vec2 RuleRunner::position_of(const Traveller &traveller, const RuleWorld &world) const {
    return world.bodies.body(traveller.body).position;
}

Vec2 RuleRunner::last_stop(const Traveller &traveller) const {
    return rules_[traveller.rule].enter.stops.back();
}

bool RuleRunner::beside(Vec2 position, Vec2 stop, const Traveller &settled, const RuleWorld &world) const {
    if (distance(last_stop(settled), stop) >= same_stop)
        return false;
    const Vec2 settles = position_of(settled, world);
    return distance(settles, position) < beside_radii * radius_ && sees(position, settles, world);
}

bool RuleRunner::beside_settled(Vec2 position, Vec2 stop, const RuleWorld &world) const {
    return std::ranges::any_of(travellers_, [&](const Traveller &other) {
        return other.arrived && beside(position, stop, other, world);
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
    const auto tick = tick_at(elapsed_, ticks_per_second);
    std::optional<std::size_t> longest;
    double earliest{};
    for (std::size_t i = 0; i < rules_.size(); ++i) {
        if (full[i] || rules_[i].open)
            continue;
        const auto schedule = schedule_of(rules_[i]);
        const auto group = entered_[i] / rules_[i].enter.agents;
        if (group >= starts_up_to(schedule, tick, ticks_per_second))
            continue;
        const auto start = start_of(schedule, group);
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
               clear_of_walls(body, world.terrain, touching);
    };
    return first_place(rules_[rule].enter.area, radius_, free);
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
