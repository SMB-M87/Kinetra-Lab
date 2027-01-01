#include "i4sim/simulation/detail/make_way.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/parking.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <iterator>
#include <utility>

namespace i4sim::detail {
namespace {
using namespace kinetra;

constexpr int refuge_cell_radius = 2;
constexpr unsigned most_widening = 2;
constexpr unsigned widest_round = 2;
constexpr int routes_per_search = 32;
constexpr unsigned remedies_before_rest = 6;
constexpr unsigned longest_rest_doublings = 4;
constexpr float touching_slack = 1.25f;
MakeWaySettings settings(const PerTickSettings &motion) {
    return {
        .timeout_steps = motion.make_way_timeout,
        .retry_steps = motion.make_way_retry,
        .max_searches = 2,
        .home_tolerance = motion.scaled(same_point_mm),
    };
}

bool on_graph(const Goals &goals) {
    return goals.motion.settings.planning.wait_for_graph;
}

bool coordinated(const Mover &m) {
    const auto &c = m.coordination;
    return c.corridor_retreating || c.corridor_waiting || c.passing || c.junction_waiting || c.exit_waiting;
}

bool at_parking(const Mover &m, float same_point) {
    return m.goal_source == GoalKind::automatic && m.lifecycle == MoverLifecycle::idle &&
           m.away_from(m.parking) < same_point;
}

bool crosses_route(const Mover &m, std::span<const Vec2> route, const Body &body, Vec2 clearance) {
    return swept_path_overlaps(m.body.position, route, m.body.half_extents + clearance, body);
}

bool can_leave_region(const Mover &m, std::span<const Vec2> route, const Body &region, Vec2 clearance) {
    const Vec2 extent = m.body.half_extents + clearance;
    const Vec2 from = m.body.position;
    if (!swept_box_overlaps(from, from, extent, region))
        return !swept_path_overlaps(from, route, extent, region);

    const Vec2 half = region.half_extents + extent;
    constexpr std::array faces{Vec2{-1, 0}, Vec2{1, 0}, Vec2{0, -1}, Vec2{0, 1}};
    return std::any_of(faces.begin(), faces.end(), [&](Vec2 outward) {
        float previous = dot(from - region.position, outward);
        if (previous < 0)
            return false;
        const float face = outward.x != 0 ? half.x : half.y;
        for (std::size_t i = 0; i < route.size(); ++i) {
            const float next = dot(route[i] - region.position, outward);
            if (next < previous)
                return false;
            if (next >= face)
                return !swept_path_overlaps(route[i], route.subspan(i + 1), extent, region);
            previous = next;
        }
        return false;
    });
}

bool staged(const Goals &goals, const Mover &m) {
    return on_graph(goals) && m.goal_source == GoalKind::parking_staging &&
           m.lifecycle == MoverLifecycle::idle;
}

bool at_hand_goal(const Goals &goals, const Mover &m) {
    return plans_drive(goals.motion.settings) && m.goal_source == GoalKind::automatic &&
           m.lifecycle == MoverLifecycle::idle && !m.product &&
           m.away_from(m.parking) >= goals.motion.scaled(same_point_mm);
}

bool being_processed(std::span<const Product> products, const Mover &m) {
    return m.product && std::ranges::none_of(products, [&](const Product &product) {
               return product.id == *m.product && product.state != ProductState::processing;
           });
}

bool waits_with_product(const Goals &goals, const Mover &m) {
    return on_graph(goals) && m.goal_source == GoalKind::automatic && m.lifecycle == MoverLifecycle::idle &&
           m.product && m.away_from(m.parking) >= goals.motion.scaled(same_point_mm);
}

bool comes_back(const Goals &goals, const Mover &m) {
    return at_hand_goal(goals, m) || waits_with_product(goals, m);
}

bool can_make_way(const Goals &goals, std::span<const Product> products, const Mover &m) {
    return !m.operator_held && (at_parking(m, goals.motion.scaled(same_point_mm)) || staged(goals, m) ||
                                (comes_back(goals, m) && !being_processed(products, m)));
}

bool ends_a_wait(std::span<const Product> products, const Mover &m) {
    return m.operator_held || m.lifecycle == MoverLifecycle::unreachable ||
           (!m.moving() && !being_processed(products, m));
}

bool must_park_on(const Goals &goals, const Mover &m, const Mover &standing) {
    return !goals.motion.settings.planning.demand_parking && m.goal_source == GoalKind::automatic &&
           heads_for_parking(m, goals.motion) &&
           swept_box_overlaps(m.destination, m.destination, m.body.half_extents + goals.motion.clearance(),
                              standing.body);
}

bool can_make_way_for(const Goals &goals, std::span<const Product> products, const Shuttle &shuttle,
                      const Mover &standing, std::size_t index) {
    return can_make_way(goals, products, standing) &&
           (shuttle.contains(index) || !at_hand_goal(goals, standing) ||
            !must_park_on(goals, goals.fleet.movers[index], standing));
}

Vec2 place_to_return_to(const Fleet &fleet, std::size_t index) {
    return fleet.left_goal(index).value_or(fleet.movers[index].parking);
}

std::optional<std::size_t> parked_blocker(const Goals &goals, std::span<const Product> products,
                                          const Shuttle &shuttle, std::size_t index) {
    const auto &fleet = goals.fleet;
    const auto &m = fleet.movers[index];
    const float reach =
        length(m.body.half_extents + fleet.max_half) + goals.motion.speed * goals.motion.horizon;
    std::optional<std::size_t> blocker;
    float nearest = reach;
    for (std::size_t other = 0; other < fleet.movers.size(); ++other) {
        const auto &candidate = fleet.movers[other];
        if (other == index || !can_make_way_for(goals, products, shuttle, candidate, index))
            continue;
        const float separation = distance(m.body.position, candidate.body.position);
        if (separation < nearest &&
            crosses_route(m, m.route.route(), candidate.body, goals.motion.clearance())) {
            nearest = separation;
            blocker = other;
        }
    }
    return blocker;
}

std::vector<Vec2> checked_route(const Goals &goals, std::size_t index, Vec2 target, MakeWayRoute purpose,
                                std::optional<MakeWayRelocation> relocated) {
    const auto &movers = goals.fleet.movers;
    std::vector<const Body *> obstacles;
    obstacles.reserve(movers.size());
    Body hypothetical;
    for (std::size_t other = 0; other < movers.size(); ++other) {
        if (other == index)
            continue;
        if (relocated && other == relocated->mover) {
            hypothetical = movers[other].body;
            hypothetical.position = relocated->position;
            obstacles.push_back(&hypothetical);
        } else {
            obstacles.push_back(&movers[other].body);
        }
    }
    auto route = clearance_route(goals.floor, movers[index], target, obstacles,
                                 goes_round_corners(goals.floor, movers[index], goals.motion, target),
                                 route_ties(goals.motion.settings));
    if (purpose == MakeWayRoute::yielding &&
        !i4sim::detail::MakeWay::traffic_clear(goals, movers[index], route))
        return {};
    return route;
}

std::vector<Vec2> passing_route(const Goals &goals, std::size_t index, Vec2 target, MakeWayRoute purpose,
                                std::optional<MakeWayRelocation> relocated, bool squared,
                                i4sim::detail::MakeWay::Regions regions) {
    const auto &movers = goals.fleet.movers;
    const auto &m = movers[index];
    if (purpose == MakeWayRoute::yielding && target == m.body.position)
        return {target};
    const Vec2 clearance = goals.motion.clearance();
    const auto ties = route_ties(goals.motion.settings);
    std::vector<Body> bodies;
    bodies.reserve(movers.size());
    for (std::size_t other = 0; other < movers.size(); ++other) {
        if (other == index || (purpose == MakeWayRoute::beneficiary &&
                               length(movers[other].body.velocity) >= goals.motion.stop_speed))
            continue;
        auto body = movers[other].body;
        if (relocated && other == relocated->mover)
            body.position = relocated->position;
        else if (swept_box_overlaps(m.body.position, m.body.position, m.body.half_extents + clearance, body))
            body.half_extents = body.half_extents - clearance * touching_slack;
        bodies.push_back(body);
    }
    std::vector<const Body *> obstacles;
    obstacles.reserve(bodies.size());
    for (const auto &body : bodies)
        obstacles.push_back(&body);
    if (squared) {
        const Vec2 position = m.body.position;
        std::array corners{Vec2{target.x, position.y}, Vec2{position.x, target.y}};
        const auto order = goals.place_order(target - position);
        if (order.by_travel && order.prefers(corners[1], 0, corners[0], 0))
            std::swap(corners[0], corners[1]);
        for (const Vec2 corner : corners) {
            const std::vector<Vec2> route{corner, target};
            if (distance(corner, position) > order.same && distance(corner, target) > order.same &&
                goals.floor.grid().clear(position, corner, m.body.half_extents, ties) &&
                goals.floor.grid().clear(corner, target, m.body.half_extents, ties) &&
                !goals.floor.crosses_closed(position, route, goals.floor.closed_aisles_at(position)) &&
                std::ranges::none_of(bodies, [&](const Body &body) {
                    return swept_path_overlaps(position, route, m.body.half_extents + clearance, body);
                }))
                return route;
        }
        return {};
    }
    auto route = clearance_route(goals.floor, m, target, obstacles, true, ties);
    if (purpose == MakeWayRoute::yielding && !i4sim::detail::MakeWay::traffic_clear(goals, m, route, regions))
        return {};
    return route;
}

bool refuge_free(const Goals &goals, std::size_t index, Vec2 center) {
    const auto &m = goals.fleet.movers[index];
    const auto &grid = goals.floor.grid();
    const int cell = grid.cell(center);
    if (grid.blocked(cell) || goals.floor.closed_cell(cell) || goals.floor.processing_cell(cell) ||
        (cell == grid.cell(m.parking) &&
         (!comes_back(goals, m) || (m.product && goals.fleet.parks_enclosed(index)))))
        return false;
    const auto extent = m.body.half_extents + goals.motion.clearance();
    if (!goals.floor.processing_clear({center - extent, center + extent}))
        return false;
    for (const auto &other : goals.fleet.movers) {
        if (&other == &m)
            continue;
        const std::size_t id = goals.fleet.index(other);
        auto reserved = other.body;
        reserved.position = other.parking;
        if (swept_box_overlaps(center, center, extent, reserved))
            return false;
        reserved.position = other.destination;
        if (swept_box_overlaps(center, center, extent, reserved))
            return false;
        if (const auto left = goals.fleet.left_goal(id)) {
            reserved.position = *left;
            if (swept_box_overlaps(center, center, extent, reserved))
                return false;
        }
        if (goals.fleet.yields_to_cycle(id)) {
            reserved.position = goals.fleet.yields[id]->route.route().back();
            if (swept_box_overlaps(center, center, extent, reserved))
                return false;
        }
    }
    return true;
}

std::vector<Vec2> refuge_candidates(const Goals &goals, std::size_t index, Vec2 around, int radius) {
    const auto &grid = goals.floor.grid();
    const auto order = goals.place_order({});
    const int origin = grid.cell(around);
    if (origin < 0)
        return {};
    const int column = origin % grid.width(), row = origin / grid.width();
    const int searched = order.by_travel ? radius + 1 : radius;
    const Vec2 reach = grid.cell_size() * (float(radius) + 0.5f) + Vec2{order.same, order.same};
    const auto within_reach = [&](Vec2 center) {
        return !order.by_travel ||
               (std::abs(center.x - around.x) <= reach.x && std::abs(center.y - around.y) <= reach.y);
    };
    std::vector<Vec2> candidates;
    for (int y = std::max(0, row - searched); y <= std::min(grid.height() - 1, row + searched); ++y)
        for (int x = std::max(0, column - searched); x <= std::min(grid.width() - 1, column + searched);
             ++x) {
            const auto center = grid.center(y * grid.width() + x);
            if (within_reach(center) && refuge_free(goals, index, center))
                candidates.push_back(center);
        }
    return candidates;
}

void leave_out_own_place(const Goals &goals, const Mover &m, std::vector<Vec2> &places) {
    const Vec2 step = goals.floor.cell_size() / 2;
    std::erase_if(
        places, [&](Vec2 place) { return distance(place, m.body.position) < std::min(step.x, step.y) / 2; });
}

Vec2 travel_past(const MakeWayWorld &world, const Goals &goals, std::size_t blocker) {
    const auto &movers = goals.fleet.movers;
    const auto approach = [&](std::size_t index) {
        return goals.approach(movers[index], movers[index].destination);
    };
    if (const auto own = approach(blocker); length(own) > goals.floor.same_point())
        return own;
    for (std::size_t waiting = 0; waiting < movers.size(); ++waiting)
        if (waiting != blocker && world.stall(waiting))
            if (const auto held_by = world.blocker(waiting); held_by && held_by->mover == blocker)
                return approach(waiting);
    return {};
}

void sort_by_travel(const PlaceOrder &order, Vec2 position, std::vector<Vec2> &places) {
    float previous = 0;
    for (auto next = places.begin(); next != places.end(); ++next) {
        auto chosen = next;
        float nearest = distance(position, *next);
        for (auto place = std::next(next); place != places.end(); ++place)
            if (const float score = distance(position, *place);
                order.prefers(*place, score, *chosen, nearest)) {
                nearest = std::min(nearest, score);
                chosen = place;
            }
        std::iter_swap(next, chosen);
        if (distance(position, *next) < previous)
            *next = position + normalized(*next - position) * (previous + order.same);
        previous = distance(position, *next);
    }
}

void install_route(Goals &goals, std::size_t index, std::vector<Vec2> route, GoalKind kind) {
    auto &m = goals.fleet.movers[index];
    goals.set(m, route.back());
    m.goal_source = kind;
    m.stepped_aside = m.stepped_aside || on_graph(goals);
    m.route.follow(std::move(route));
    m.lifecycle = MoverLifecycle::moving;
    auto &progress = goals.fleet.progress[index];
    progress.best_remaining = polyline_length(m.body.position, m.route.route());
}
MakeWayMotion motion(const Mover &mover) {
    if (mover.operator_held)
        return MakeWayMotion::held;
    if (mover.moving())
        return MakeWayMotion::moving;
    if (mover.lifecycle == MoverLifecycle::idle)
        return MakeWayMotion::idle;
    return MakeWayMotion::unreachable;
}

MakeWayEnd local_outcome(kinetra::MakeWayEnd outcome) {
    switch (outcome) {
    case kinetra::MakeWayEnd::cleared:
        return MakeWayEnd::cleared;
    case kinetra::MakeWayEnd::cancelled:
        return MakeWayEnd::cancelled;
    case kinetra::MakeWayEnd::timed_out:
        return MakeWayEnd::timed_out;
    case kinetra::MakeWayEnd::obstructed:
        return MakeWayEnd::obstructed;
    }
    std::terminate();
}

Wait wait_at(const Mover &m, std::uint64_t since, std::uint64_t moved) {
    Wait wait{since, m.body.position, m.destination};
    wait.closest = polyline_length(m.body.position, m.route.route());
    wait.moved = moved;
    return wait;
}

void count_remedy(std::optional<Wait> &wait, const Goals &goals) {
    if (!wait)
        return;
    ++wait->remedies;
    if (wait->remedies < remedies_before_rest)
        return;
    wait->rests_until = goals.tick + (goals.motion.right_of_way << std::min(
                                          wait->remedies - remedies_before_rest, longest_rest_doublings));
}

bool rests(const std::optional<Wait> &wait, const Goals &goals) {
    return wait && goals.tick < wait->rests_until;
}

bool in_odd_round(std::span<const std::optional<Wait>> waits, std::size_t index) {
    return index < waits.size() && waits[index] && waits[index]->open && waits[index]->round % 2 == 1;
}

void return_to_left_goal(Goals &goals, std::size_t index, Vec2 place, std::uint64_t &ended) {
    const auto &m = goals.fleet.movers[index];
    const bool moving = m.moving();
    const std::uint64_t waited = moving ? goals.fleet.progress[index].no_progress : goals.tick - ended;
    if (moving)
        ended = goals.tick;
    if (waited >= goals.motion.make_way_timeout) {
        ++goals.fleet.timers.stranded;
        install_route(goals, index, {m.body.position}, GoalKind::automatic);
        return;
    }
    if (moving || waited < goals.motion.stranded ||
        place_taken(goals.floor, goals.fleet, goals.motion, place, m.body.half_extents, index))
        return;
    if (auto route = plan_route(goals.floor, goals.fleet, goals.motion, index, place); !route.empty())
        install_route(goals, index, std::move(route), GoalKind::making_way);
}

class FactoryMakeWayWorld : public MakeWayWorld {
  public:
    FactoryMakeWayWorld(Goals &goals, std::span<const Product> products, const Shuttle &shuttle,
                        const StallDetector &stalls, std::span<std::optional<Wait>> waits,
                        std::vector<std::optional<std::uint64_t>> &ended)
        : goals_(goals), products_(products), shuttle_(shuttle), stalls_(stalls), waits_(waits),
          ended_(ended) {}

    MakeWayMover mover(std::size_t index) const override {
        const auto &m = goals_.fleet.movers[index];
        const bool making_way = m.goal_source == GoalKind::making_way;
        const auto left = goals_.fleet.left_goal(index);
        const bool stays =
            making_way && !left && on_graph(goals_) && goals_.motion.settings.parking_traffic &&
            !goals_.fleet.progress[index].make_way_braking && goals_.parking_conflict(m, m.parking);
        const Vec2 home = stays ? m.destination : left.value_or(m.parking);
        return {m.away_from(home) == 0 ? home : m.body.position, m.destination, home, motion(m), making_way};
    }

    std::optional<std::uint64_t> stall(std::size_t beneficiary) const override {
        if (goals_.fleet.left_goal(beneficiary))
            return std::nullopt;
        if (beneficiary < waits_.size() && waits_[beneficiary] && waits_[beneficiary]->open &&
            waits_[beneficiary]->sealed && !rests(waits_[beneficiary], goals_))
            return waits_[beneficiary]->since;
        if (!goals_.motion.settings.make_way)
            return std::nullopt;
        if (const auto episode = stalls_.details(beneficiary))
            return episode->detected_at;
        return std::nullopt;
    }

    std::optional<MakeWayBlocker> blocker(std::size_t beneficiary) const override {
        const auto index =
            in_odd_round(waits_, beneficiary) && waits_[beneficiary]->sealed &&
                    can_make_way_for(goals_, products_, shuttle_,
                                     goals_.fleet.movers[waits_[beneficiary]->holder], beneficiary)
                ? std::optional{waits_[beneficiary]->holder}
                : parked_blocker(goals_, products_, shuttle_, beneficiary);
        if (!index)
            return standing_for_good(beneficiary);
        const auto &m = goals_.fleet.movers[*index];
        return MakeWayBlocker{*index, !coordinated(m) && !being_processed(products_, m)};
    }

    std::vector<Vec2> refuges(std::size_t index) const override {
        const auto &m = goals_.fleet.movers[index];
        auto found = refuge_candidates(
            goals_, index, at_parking(m, goals_.motion.scaled(same_point_mm)) ? m.parking : m.body.position,
            refuge_cell_radius + widened(index));
        if (comes_back(goals_, m))
            leave_out_own_place(goals_, m, found);
        if (route_ties(goals_.motion.settings) == RouteTies::travel)
            sort_by_travel(goals_.place_order(travel_past(*this, goals_, index)), m.body.position, found);
        return found;
    }

    std::vector<Vec2> route(std::size_t index, Vec2 target, MakeWayRoute purpose,
                            std::optional<MakeWayRelocation> relocated) const override {
        if (!on_graph(goals_))
            return checked_route(goals_, index, target, purpose, relocated);
        if (relocated && index < waits_.size() && waits_[index] && waits_[index]->round >= 2) {
            const auto &m = goals_.fleet.movers[index];
            auto body = goals_.fleet.movers[relocated->mover].body;
            body.position = relocated->position;
            if (!crosses_route(m, m.route.route(), body, goals_.motion.clearance()))
                return {target};
        }
        return passing_route(goals_, index, target, purpose, relocated,
                             purpose == MakeWayRoute::beneficiary && !relocated &&
                                 in_odd_round(waits_, index),
                             i4sim::detail::MakeWay::Regions::avoided);
    }

    bool needs_home(std::size_t beneficiary, std::size_t blocker) const override {
        auto parking = goals_.fleet.movers[blocker].body;
        parking.position = place_to_return_to(goals_.fleet, blocker);
        const auto &m = goals_.fleet.movers[beneficiary];
        return crosses_route(m, m.route.route(), parking, goals_.motion.clearance());
    }

    bool route_forbidden(std::size_t blocker) const override {
        const auto &m = goals_.fleet.movers[blocker];
        return !i4sim::detail::MakeWay::traffic_clear(goals_, m, m.route.route());
    }

    bool route_obstructed(std::size_t blocker) const override {
        const auto &m = goals_.fleet.movers[blocker];
        return std::any_of(goals_.fleet.movers.begin(), goals_.fleet.movers.end(), [&](const Mover &other) {
            return &other != &m && (!other.moving() || other.operator_held) &&
                   crosses_route(m, m.route.route(), other.body, goals_.motion.clearance());
        });
    }

    void assign(std::size_t index, std::vector<Vec2> route, MakeWayRoute purpose) override {
        if (purpose == MakeWayRoute::beneficiary && on_graph(goals_)) {
            count_remedy(waits_[index], goals_);
            goals_.redirect(index, std::move(route));
            goals_.fleet.movers[index].stepped_aside = true;
            return;
        }
        if (purpose == MakeWayRoute::yielding)
            remember_place(index);
        const auto kind =
            purpose == MakeWayRoute::yielding ? GoalKind::making_way : goals_.fleet.movers[index].goal_source;
        install_route(goals_, index, std::move(route), kind);
    }

    void brake(std::size_t blocker) override {
        if (drives_on_home(blocker))
            return;
        install_route(goals_, blocker, {goals_.fleet.movers[blocker].body.position}, GoalKind::making_way);
        goals_.fleet.progress[blocker].make_way_braking = true;
    }

    void returned(std::size_t blocker) override {
        auto &m = goals_.fleet.movers[blocker];
        const bool home =
            m.away_from(place_to_return_to(goals_.fleet, blocker)) < goals_.motion.scaled(same_point_mm);
        m.goal_source = home || !on_graph(goals_) ? GoalKind::automatic : GoalKind::parking_staging;
        m.stepped_aside = m.stepped_aside && !home;
    }

    void event(MakeWayEvent event) override {
        if (event.kind == MakeWayEvent::Kind::ended && event.blocker < ended_.size())
            ended_[event.blocker] = goals_.tick;
        if (event.kind == MakeWayEvent::Kind::started && event.beneficiary < waits_.size())
            count_remedy(waits_[event.beneficiary], goals_);
        if (event.kind == MakeWayEvent::Kind::started)
            give_up_a_taken_place(event.blocker, event.beneficiary);
        if (!goals_.log.recording())
            return;
        constexpr std::array kinds{EventKind::make_way_started, EventKind::make_way_unavailable,
                                   EventKind::make_way_ended};
        goals_.log.add(
            {.tick = goals_.tick,
             .kind = kinds[static_cast<std::size_t>(event.kind)],
             .movers = {event.beneficiary, event.blocker},
             .make_way_end = event.outcome ? std::optional{local_outcome(*event.outcome)} : std::nullopt});
    }

  private:
    std::optional<MakeWayBlocker> standing_for_good(std::size_t beneficiary) const {
        if (goals_.motion.settings.path_planning || beneficiary >= waits_.size() || !waits_[beneficiary])
            return std::nullopt;
        const auto &wait = *waits_[beneficiary];
        const auto &movers = goals_.fleet.movers;
        if (!wait.sealed || wait.cycle || goals_.fleet.yields_to_cycle(beneficiary) ||
            coordinated(movers[beneficiary]) || can_make_way(goals_, products_, movers[wait.holder]))
            return std::nullopt;
        return MakeWayBlocker{wait.holder, false};
    }

    bool drives_on_home(std::size_t index) {
        const auto &m = goals_.fleet.movers[index];
        const Vec2 home = place_to_return_to(goals_.fleet, index);
        if (!on_graph(goals_) || m.destination != home)
            return false;
        auto way = route(index, home, MakeWayRoute::yielding, std::nullopt);
        if (way.empty())
            return false;
        const bool by_hand = goals_.fleet.left_goal(index) && !m.product;
        install_route(goals_, index, std::move(way), by_hand ? GoalKind::manual : GoalKind::automatic);
        return true;
    }

    void remember_place(std::size_t index) {
        const auto &m = goals_.fleet.movers[index];
        if (m.goal_source == GoalKind::making_way)
            return;
        goals_.fleet.left_goals.resize(goals_.fleet.movers.size());
        goals_.fleet.left_goals[index] = comes_back(goals_, m) ? std::optional(m.destination) : std::nullopt;
    }

    void give_up_a_taken_place(std::size_t index, std::size_t beneficiary) {
        auto &m = goals_.fleet.movers[index];
        const auto left = goals_.fleet.left_goal(index);
        if (!left || !m.product)
            return;
        const auto &passing = goals_.fleet.movers[beneficiary];
        auto returned = m.body;
        returned.position = *left;
        if (!swept_box_overlaps(passing.destination, passing.destination,
                                passing.body.half_extents + goals_.motion.clearance(), returned))
            return;
        goals_.fleet.left_goals[index].reset();
        m.goal_source = GoalKind::automatic;
    }

    int widened(std::size_t blocker) const {
        unsigned rounds = 0;
        for (const auto &wait : waits_)
            if (wait && wait->open && wait->sealed && wait->holder == blocker)
                rounds = std::max(rounds, std::min(wait->round, most_widening));
        return int(rounds);
    }

    Goals &goals_;
    std::span<const Product> products_;
    const Shuttle &shuttle_;
    const StallDetector &stalls_;
    std::span<std::optional<Wait>> waits_;
    std::vector<std::optional<std::uint64_t>> &ended_;
};

class CycleWorld : public MakeWayWorld {
  public:
    CycleWorld(Goals &goals, std::span<std::optional<Wait>> waits)
        : goals_(goals), waits_(waits), resolved_(goals.fleet.movers.size()) {
        for (std::size_t i = 0; i < waits_.size(); ++i)
            if (waits_[i] && waits_[i]->cycle &&
                (still_makes_way(i) ||
                 (waits_[i]->acted && goals_.tick - *waits_[i]->acted < goals_.motion.wait_retry)))
                resolved_[*waits_[i]->cycle] = true;
    }

    MakeWayMover mover(std::size_t index) const override {
        const auto &m = goals_.fleet.movers[index];
        const auto &yield = goals_.fleet.yields[index];
        auto state = motion(m);
        if (yield && yield->arrived && state == MakeWayMotion::moving)
            state = MakeWayMotion::idle;
        return {m.body.position, m.destination, m.body.position, state, yield && yield->second == second_};
    }

    std::optional<std::uint64_t> stall(std::size_t beneficiary) const override {
        const auto &wait = waits_[beneficiary];
        if (!wait || !wait->open || !wait->cycle || resolved_[*wait->cycle] ||
            goals_.fleet.yields[beneficiary] || rests(wait, goals_) || (second_ && !is_let_pass(beneficiary)))
            return std::nullopt;
        return wait->since;
    }

    std::optional<MakeWayBlocker> blocker(std::size_t beneficiary) const override {
        const auto index = waits_[beneficiary]->holder;
        asking_ = beneficiary;
        const auto &m = goals_.fleet.movers[index];
        const auto &c = m.coordination;
        return MakeWayBlocker{
            index, m.moving() && !m.operator_held && !goals_.fleet.yields[index] &&
                       !(waits_[index] && waits_[index]->failed_round == waits_[index]->round) &&
                       !rests(waits_[index], goals_) && !has_right_of_way(index) &&
                       m.goal_source != GoalKind::making_way && !c.passing && !c.corridor_retreating};
    }

    std::vector<Vec2> refuges(std::size_t index) const override {
        const auto beneficiary = asking_;
        const auto &m = goals_.fleet.movers[index];
        const int radius = refuge_radius(goals_, waits_[beneficiary]);
        auto found = refuge_candidates(goals_, index, m.body.position, radius);
        const Vec2 step = goals_.floor.cell_size() / 2;
        for (const Vec2 way : {Vec2{-step.x, 0}, Vec2{step.x, 0}, Vec2{0, -step.y}, Vec2{0, step.y}})
            for (int steps = 1; steps <= 2 * radius; ++steps)
                if (const Vec2 spot = m.body.position + way * float(steps); refuge_free(goals_, index, spot))
                    found.push_back(spot);
        leave_out_own_place(goals_, m, found);
        if (route_ties(goals_.motion.settings) == RouteTies::travel)
            sort_by_travel(goals_.place_order(travel_past(*this, goals_, index)), m.body.position, found);
        else
            std::stable_sort(found.begin(), found.end(), [&](Vec2 a, Vec2 b) {
                return distance(a, m.body.position) < distance(b, m.body.position);
            });
        if (waits_[beneficiary]->round < widest_round) {
            leave_out_where_it_can_be_shut_in(m, found);
            return found;
        }
        return on_the_whole_floor(beneficiary, index, found);
    }

    std::vector<Vec2> route(std::size_t index, Vec2 target, MakeWayRoute purpose,
                            std::optional<MakeWayRelocation> relocated) const override {
        if (purpose == MakeWayRoute::beneficiary && !relocated && plans_drive(goals_.motion.settings))
            return {};
        const auto phase = waits_[index] && purpose == MakeWayRoute::beneficiary && !relocated
                               ? waits_[index]->round % 3
                               : 0;
        if (phase == 1)
            return {};
        if (relocated && waits_[index]->round >= widest_round)
            return {target};
        const bool wide = purpose == MakeWayRoute::yielding && !goals_.fleet.yields[index] &&
                          waits_[asking_]->round >= widest_round;
        return passing_route(goals_, index, target, purpose, relocated, phase == 2,
                             wide ? i4sim::detail::MakeWay::Regions::crossed
                                  : i4sim::detail::MakeWay::Regions::avoided);
    }

    bool needs_home(std::size_t beneficiary, std::size_t blocker) const override {
        const auto &m = goals_.fleet.movers[beneficiary];
        const auto &yielding = goals_.fleet.movers[blocker];
        const auto &yield = *goals_.fleet.yields[blocker];
        if (yield.arrived && goals_.tick >= last_tick(yield, yielding.body.position))
            return false;
        auto body = yielding.body;
        body.position = yield.origin;
        if (crosses_route(m, m.route.route(), body, goals_.motion.clearance()))
            return true;
        body.position = yielding.destination;
        return swept_box_overlaps(m.body.position, m.body.position,
                                  m.body.half_extents + goals_.motion.clearance(), body);
    }

    bool route_forbidden(std::size_t blocker) const override {
        return !i4sim::detail::MakeWay::traffic_clear(goals_, goals_.fleet.movers[blocker],
                                                      goals_.fleet.yields[blocker]->route.route(),
                                                      i4sim::detail::MakeWay::Regions::crossed);
    }

    bool route_obstructed(std::size_t blocker) const override {
        const auto &m = goals_.fleet.movers[blocker];
        const auto route = goals_.fleet.yields[blocker]->route.route();
        return std::any_of(goals_.fleet.movers.begin(), goals_.fleet.movers.end(), [&](const Mover &other) {
            return &other != &m && (!other.moving() || other.operator_held) &&
                   crosses_route(m, route, other.body, goals_.motion.clearance());
        });
    }

    void assign(std::size_t index, std::vector<Vec2> route, MakeWayRoute purpose) override {
        if (waits_[index] && waits_[index]->cycle) {
            resolved_[*waits_[index]->cycle] = true;
            waits_[index]->acted = goals_.tick;
        }
        auto &fleet = goals_.fleet;
        if (purpose == MakeWayRoute::beneficiary) {
            if (!is_let_pass(index))
                count_remedy(waits_[index], goals_);
            goals_.redirect(index, std::move(route));
            goals_.fleet.movers[index].stepped_aside = true;
            return;
        }
        auto &yield = fleet.yields[index];
        const Vec2 position = fleet.movers[index].body.position;
        if (!yield)
            yield.emplace().origin = position;
        fleet.movers[index].stepped_aside = true;
        yield->second = second_;
        yield->since = goals_.tick;
        yield->arrived = route.back() == position;
        yield->route.follow(std::move(route));
    }

    void brake(std::size_t blocker) override {
        auto &yield = *goals_.fleet.yields[blocker];
        yield.route.follow({goals_.fleet.movers[blocker].body.position});
        yield.arrived = true;
    }

    void returned(std::size_t blocker) override { goals_.end_yield(blocker); }

    void event(MakeWayEvent event) override {
        if (event.kind == MakeWayEvent::Kind::started) {
            goals_.fleet.yields[event.blocker]->beneficiary = event.beneficiary;
            for (const std::size_t index : {event.beneficiary, event.blocker})
                count_remedy(waits_[index], goals_);
        }
        if (event.kind == MakeWayEvent::Kind::ended && event.outcome == kinetra::MakeWayEnd::cleared &&
            goals_.fleet.yields_to_cycle(event.blocker)) {
            auto &yield = *goals_.fleet.yields[event.blocker];
            yield.cleared = goals_.tick < last_tick(yield, goals_.fleet.movers[event.blocker].body.position);
        }
    }

    std::uint64_t last_tick(const Yield &yield, Vec2 refuge) const {
        return yield.since + goals_.motion.yield_timeout +
               std::uint64_t(2 * distance(yield.origin, refuge) / goals_.motion.speed);
    }

    void begin_second_yields() { second_ = true; }

    static int refuge_radius(const Goals &goals, const std::optional<Wait> &wait) {
        if (!wait)
            return refuge_cell_radius;
        return wait->round < widest_round ? refuge_cell_radius + int(wait->round)
                                          : std::max(goals.floor.grid().width(), goals.floor.grid().height());
    }

  private:
    bool has_right_of_way(std::size_t index) const {
        return std::ranges::any_of(goals_.fleet.yields, [&](const auto &yield) {
            return yield && !yield->arrived && yield->beneficiary == index;
        });
    }

    bool still_makes_way(std::size_t index) const {
        const auto &yield = goals_.fleet.yields[index];
        if (!yield || !yield->arrived)
            return yield.has_value();
        const auto &passing = waits_[yield->beneficiary];
        return !passing || !passing->cycle || passing->holder == index;
    }

    bool is_let_pass(std::size_t index) const {
        return std::ranges::any_of(goals_.fleet.yields,
                                   [&](const auto &yield) { return yield && yield->beneficiary == index; });
    }

    void leave_out_where_it_can_be_shut_in(const Mover &m, std::vector<Vec2> &places) const {
        const float widest = goals_.floor.mover_max_extent();
        const Vec2 extent = m.body.half_extents + goals_.motion.clearance();
        for (const Vec2 goal : goals_.floor.processing_goals()) {
            if (distance(goal, m.destination) < goals_.motion.same_point(goal, m.destination))
                continue;
            const Body stopped{.position = goal, .half_extents = Vec2{widest, widest} / 2, .vertices = {}};
            std::erase_if(places, [&](Vec2 place) {
                return swept_box_overlaps(place, m.body.position, extent, stopped);
            });
        }
    }

    bool lets_pass(std::size_t beneficiary, std::size_t index, Vec2 place) const {
        const auto &m = goals_.fleet.movers[beneficiary];
        auto body = goals_.fleet.movers[index].body;
        body.position = place;
        return !crosses_route(m, m.route.route(), body, goals_.motion.clearance());
    }

    std::vector<Vec2> on_the_whole_floor(std::size_t beneficiary, std::size_t index,
                                         std::span<const Vec2> by_distance) const {
        const auto &m = goals_.fleet.movers[index];
        const Vec2 position = m.body.position, clearance = goals_.motion.clearance();
        auto &searched = waits_[beneficiary]->searched;
        const bool any_place = waits_[beneficiary]->round % 2 == 1 || searched.aside > 0 || searched.any > 0;
        int routes = routes_per_search;
        std::vector<Vec2> found;
        const auto way = [&](Vec2 place) {
            --routes;
            return route(index, place, MakeWayRoute::yielding, std::nullopt);
        };
        const auto finished = [&](float &reached, const auto &suits) {
            const float before = reached;
            for (const Vec2 place : by_distance) {
                const float away = distance(position, place);
                if (away <= before)
                    continue;
                if (routes <= 0 && away > reached)
                    return false;
                reached = away;
                if (suits(place)) {
                    found = {place};
                    break;
                }
            }
            return true;
        };

        auto passed = goals_.fleet.movers[beneficiary].body;
        passed.position = goals_.fleet.movers[beneficiary].destination;
        const auto aside = [&](Vec2 place) {
            if (!lets_pass(beneficiary, index, place))
                return false;
            const auto there = way(place);
            return !there.empty() && !crosses_route(m, there, passed, clearance);
        };
        const bool shuts_the_way_back =
            swept_box_overlaps(position, position, m.body.half_extents + clearance, passed);
        if (!shuts_the_way_back && !finished(searched.aside, aside))
            return {};
        if (found.empty() && any_place &&
            !finished(searched.any, [&](Vec2 place) { return !way(place).empty(); }))
            return {};
        searched = {};
        return found;
    }

    Goals &goals_;
    std::span<std::optional<Wait>> waits_;
    std::vector<bool> resolved_;
    mutable std::size_t asking_{};
    bool second_{};
};
}

void MakeWay::observe(Goals &goals, const WaitForGraph &graph, std::span<const Product> products) {
    auto &fleet = goals.fleet;
    const auto &motion = goals.motion;
    fleet.yields.resize(fleet.movers.size());
    waits_.resize(fleet.movers.size());
    const float cell = std::min(goals.floor.cell_size().x, goals.floor.cell_size().y);
    for (std::size_t i = 0; i < waits_.size(); ++i) {
        auto &wait = waits_[i];
        if (!wait)
            continue;
        const auto &m = fleet.movers[i];
        wait->open = wait->sealed = false;
        wait->cycle.reset();
        if (!m.moving() || m.operator_held || m.destination != wait->destination) {
            wait.reset();
            continue;
        }
        if (distance(m.body.position, wait->position) > motion.scaled(final_approach_mm)) {
            wait->position = m.body.position;
            wait->moved = goals.tick;
        }
        if (const float remaining = polyline_length(m.body.position, m.route.route());
            !fleet.yields[i] && remaining + cell <= wait->closest)
            wait = wait_at(m, wait->since, wait->moved);
    }
    const auto close = [&](std::size_t i) -> Wait & {
        auto &wait = waits_[i];
        const auto &m = fleet.movers[i];
        if (!wait)
            wait = wait_at(m, goals.tick, goals.tick);
        else if (const bool stands_anew = wait->moved > wait->since;
                 !wait->open && (stands_anew || goals.tick - wait->since >= motion.wait_retry)) {
            wait->since = goals.tick;
            ++wait->round;
            if (wait->rests_until > 0 && goals.tick >= wait->rests_until) {
                wait->round = widest_round;
                wait->rests_until = 0;
            }
            if (!stands_anew && fleet.yields[i] && goals.tick - fleet.yields[i]->since >= motion.wait_retry) {
                goals.end_yield(i);
                wait->failed_round = wait->round;
            }
        }
        wait->open = true;
        return *wait;
    };
    for (std::size_t i = 0; i < waits_.size(); ++i)
        if (fleet.yields[i] && !fleet.yields[i]->arrived &&
            length(fleet.movers[i].body.velocity) < motion.stop_speed)
            close(i);
    if (!graph.waits().empty())
        for (const auto &cycle : graph.cycles())
            for (const auto i : cycle) {
                auto holders = graph.holders(i);
                std::erase_if(holders,
                              [&](std::size_t holder) { return !std::ranges::binary_search(cycle, holder); });
                if (holders.empty())
                    continue;
                const auto asked =
                    std::ranges::find_if(holders, [&](std::size_t holder) { return !fleet.yields[holder]; });
                const std::size_t holder = asked == holders.end() ? holders.front() : *asked;
                auto &wait = close(i);
                wait.cycle = cycle.front();
                if (wait.holder != holder)
                    wait.searched = {};
                wait.holder = holder;
            }
    for (std::size_t i = 0; i < waits_.size(); ++i) {
        const auto &wait = waits_[i];
        if (!wait || wait->open || !wait->acted || goals.tick - *wait->acted < motion.wait_retry ||
            wait->moved > *wait->acted || !waits_[wait->holder] ||
            waits_[wait->holder]->moved > *wait->acted ||
            length(fleet.movers[i].body.velocity) >= motion.stop_speed ||
            length(fleet.movers[wait->holder].body.velocity) >= motion.stop_speed)
            continue;
        close(i).cycle = i;
    }
    for (const auto &edge : graph.waits())
        if (ends_a_wait(products, fleet.movers[edge.to])) {
            auto &wait = close(edge.from);
            wait.sealed = true;
            if (!wait.cycle)
                wait.holder = edge.to;
        }
}

void MakeWay::resolve_cycles(Goals &goals) {
    const auto movers = goals.fleet.movers.size();
    const bool quiet =
        std::ranges::none_of(goals.fleet.yields, [](const auto &yield) { return yield.has_value(); }) &&
        std::ranges::none_of(waits_, [](const auto &wait) { return wait && wait->open && wait->cycle; });
    if (quiet && settled_ == movers)
        return;
    settled_ = quiet ? std::optional(movers) : std::nullopt;
    CycleWorld world(goals, waits_);
    auto limits = settings(goals.motion);
    int radius = refuge_cell_radius;
    for (const auto &wait : waits_)
        if (wait && wait->open && wait->cycle && wait->since == goals.tick)
            radius = std::max(radius, CycleWorld::refuge_radius(goals, wait));
    const Vec2 cell = goals.floor.cell_size();
    limits.timeout_steps =
        goals.motion.yield_timeout +
        std::uint64_t(2 * float(radius - refuge_cell_radius) * std::max(cell.x, cell.y) / goals.motion.speed);
    limits.max_searches = 1;
    yields_.step(world, movers, goals.tick, true, limits);
    world.begin_second_yields();
    second_yields_.step(world, movers, goals.tick, true, limits);
}

void MakeWay::forget_waits(Goals &goals) {
    for (std::size_t i = 0; i < goals.fleet.yields.size(); ++i)
        if (goals.fleet.yields[i])
            goals.end_yield(i);
    goals.fleet.yields.clear();
    waits_.clear();
    yields_.clear();
    second_yields_.clear();
    settled_.reset();
}

void MakeWay::steer_yields(const FloorPlan &floor, Fleet &fleet, const PerTickSettings &motion) {
    const bool planned = plans_drive(motion.settings);
    for (std::size_t i = 0; i < fleet.yields.size(); ++i) {
        auto &yield = fleet.yields[i];
        if (!yield || (!planned && fleet.controls[i]))
            continue;
        const auto &m = fleet.movers[i];
        if (finite(m.body.position))
            yield->route.advance(
                m.body.position, 1,
                PassWithinReach{floor.grid(), m.body.half_extents, waypoint_reach_mm * floor.length_scale(),
                                route_ties(motion.settings), [&](std::span<const Vec2> remaining) {
                                    return leg_open(floor, m.body.position, remaining);
                                }});
        yield->arrived = yield->arrived || (distance(m.body.position, yield->route.route().back()) <
                                                motion.scaled(final_approach_mm) &&
                                            length(m.body.velocity) < motion.stop_speed);
        if (!fleet.controls[i])
            fleet.controls[i] =
                TrafficControl{yield_control, yield->route.route().front(), yield->route.route().size() == 1};
        if (planned)
            continue;
        const auto &follower = fleet.movers[yield->beneficiary];
        const Vec2 ahead = limited(
            follower.route.route().empty() ? Vec2{} : follower.route.route().front() - follower.body.position,
            std::max(floor.cell_size().x, floor.cell_size().y));
        if (!yield->arrived && follower.moving() && !follower.operator_held &&
            !fleet.controls[yield->beneficiary] && !fleet.yields[yield->beneficiary] &&
            swept_box_overlaps(follower.body.position, follower.body.position + ahead,
                               follower.body.half_extents + motion.clearance(), m.body))
            fleet.controls[yield->beneficiary] = TrafficControl{yield_control, follower.body.position, true};
    }
}

bool MakeWay::traffic_clear(const Goals &goals, const Mover &mover, std::span<const Vec2> route,
                            Regions regions) {
    const Vec2 end = route.empty() ? mover.body.position : route.back();
    const auto clear_of = [&](const Body &region) {
        return regions == Regions::crossed
                   ? !swept_box_overlaps(end, end, mover.body.half_extents + goals.motion.clearance(), region)
                   : can_leave_region(mover, route, region, goals.motion.clearance());
    };
    for (std::size_t i = 0; i < goals.floor.zones().size(); ++i) {
        const auto &zone = goals.floor.zones()[i];
        if (!(zone.corridor ? goals.motion.settings.corridor_traffic
                            : goals.motion.settings.junction_traffic))
            continue;
        if (!clear_of(Body{.position = zone.center, .half_extents = zone.half_extents, .vertices = {}}))
            return false;
        if (const auto exit = goals.traffic.exit_reservation(i);
            exit && !can_leave_region(mover, route,
                                      Body{.position = (exit->max + exit->min) / 2,
                                           .half_extents = (exit->max - exit->min) / 2,
                                           .vertices = {}},
                                      goals.motion.clearance()))
            return false;
    }
    return true;
}

bool MakeWay::shortcut_clear(const Goals &goals, const Mover &mover, std::span<const Vec2> remaining) {
    const auto leg = remaining.first(1);
    return traffic_clear(goals, mover, remaining) &&
           std::none_of(goals.fleet.movers.begin(), goals.fleet.movers.end(), [&](const Mover &other) {
               return &other != &mover && crosses_route(mover, leg, other.body, goals.motion.clearance());
           });
}

void MakeWay::release_stranded(Goals &goals) {
    auto &movers = goals.fleet.movers;
    ended_.resize(movers.size());
    for (std::size_t i = 0; i < movers.size(); ++i) {
        auto &m = movers[i];
        if (m.goal_source != GoalKind::making_way) {
            ended_[i].reset();
            continue;
        }
        if (!ended_[i])
            continue;
        if (m.operator_held) {
            ended_[i] = goals.tick;
            continue;
        }
        if (const auto left = goals.fleet.left_goal(i)) {
            return_to_left_goal(goals, i, *left, *ended_[i]);
            if (m.goal_source == GoalKind::automatic && i < waits_.size())
                waits_[i].reset();
            continue;
        }
        if (m.moving()) {
            ended_[i] = goals.tick;
            if (goals.fleet.progress[i].no_progress < goals.motion.stranded)
                continue;
        } else if (goals.tick - *ended_[i] < goals.motion.stranded) {
            continue;
        }
        ended_[i].reset();
        ++goals.fleet.timers.stranded;
        m.goal_source = GoalKind::automatic;
        if (!m.product)
            goals.set(m, m.parking);
    }
}

void MakeWay::update(Goals &goals, std::span<const Product> products, const Shuttle &shuttle,
                     const StallDetector &stalls) {
    release_stranded(goals);
    FactoryMakeWayWorld world(goals, products, shuttle, stalls, waits_, ended_);
    lifecycle_.step(world, goals.fleet.movers.size(), goals.tick,
                    goals.motion.settings.make_way || on_graph(goals), settings(goals.motion));
    if (goals.motion.settings.planning.wait_for_graph)
        resolve_cycles(goals);
}

void MakeWay::cancel(Goals &goals, std::span<const Product> products, const Shuttle &shuttle,
                     const StallDetector &stalls) {
    FactoryMakeWayWorld world(goals, products, shuttle, stalls, waits_, ended_);
    lifecycle_.step(world, goals.fleet.movers.size(), goals.tick, false, settings(goals.motion));
}
}
