#include "i4sim/simulation/detail/production.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <kinetra/simulation/assignment.h>
#include <kinetra/simulation/math.h>

#include <algorithm>
#include <functional>
#include <limits>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace i4sim::detail {
using namespace kinetra;

Production::Production(const Blueprint &blueprint, std::uint32_t seed)
    : max_queue_(blueprint.producer_max_queue), random_(seed) {
    for (const auto &definition : blueprint.producers) {
        Producer p{};
        p.definition = definition;
        producers_.push_back(p);
    }
    for (std::size_t i = 0; i < producers_.size(); ++i)
        for (std::size_t k = 0; k < interaction_count; ++k)
            if (supports(producers_[i].definition.model, Interaction(k)))
                supporting_[k].push_back(i);
    for (std::size_t k = 0; k < product_kind_count; ++k)
        unavailable_at_[k].assign(recipe(ProductKind(k)).size(), 0);
}

std::uint64_t Production::add_product(ProductKind kind, std::size_t movers, std::uint64_t tick) {
    if (products_.size() >= std::max<std::size_t>(1, movers))
        throw std::runtime_error("Local workload capacity reached");
    const auto id = next_product_++;
    Product p;
    p.id = id;
    p.kind = kind;
    p.created = tick;
    products_.push_back(p);
    return id;
}

void Production::generate(std::size_t movers, std::uint64_t tick) {
    if (products_.size() < movers)
        add_product((random_() % 2) ? ProductKind::trimmer : ProductKind::personalized, movers, tick);
}

void Production::toggle_producer(std::size_t index) {
    stop_producer(index, !producers_.at(index).blocked);
}

void Production::stop_producer(std::size_t index, bool stopped) {
    auto &p = producers_.at(index);
    if (p.blocked == stopped)
        return;
    p.blocked = stopped;
    ++availability_;
}

Product *Production::find(std::uint64_t product) {
    const auto at = std::ranges::find(products_, product, &Product::id);
    return at == products_.end() ? nullptr : &*at;
}

const Product *Production::find(std::uint64_t product) const {
    const auto at = std::ranges::find(products_, product, &Product::id);
    return at == products_.end() ? nullptr : &*at;
}

bool Production::rushed(std::uint64_t product) const {
    const auto *p = find(product);
    return p && p->rush;
}

std::size_t Production::rush_position(const Producer &producer) const {
    std::size_t at = 0;
    while (at < producer.queue.size() &&
           (producer.queue[at] == producer.product || rushed(producer.queue[at])))
        ++at;
    return at;
}

std::optional<std::size_t> Production::rush(std::uint64_t product) {
    auto *p = find(product);
    if (!p || p->rush || p->state == ProductState::completed)
        return std::nullopt;
    std::size_t overtaken = 0;
    if (p->producer && producers_[*p->producer].product != product) {
        auto &queue = producers_[*p->producer].queue;
        if (const auto at = std::ranges::find(queue, product); at != queue.end()) {
            const auto behind = std::size_t(at - queue.begin());
            queue.erase(at);
            const auto position = rush_position(producers_[*p->producer]);
            overtaken = behind > position ? behind - position : 0;
            queue.insert(queue.begin() + std::ptrdiff_t(position), product);
            ++availability_;
        }
    }
    p->rush = true;
    forget_matching();
    return overtaken;
}

void Production::restore_rush(std::uint64_t product) {
    if (auto *p = find(product))
        p->rush = true;
}

void Production::enqueue(Producer &producer, std::uint64_t product) {
    if (rushed(product))
        producer.queue.insert(producer.queue.begin() + std::ptrdiff_t(rush_position(producer)), product);
    else
        producer.queue.push_back(product);
    ++availability_;
}

void Production::dequeue(Producer &producer, std::uint64_t product) {
    std::erase(producer.queue, product);
    ++availability_;
}

void Production::add_distance(std::uint64_t product, float moved) {
    for (auto &p : products_)
        if (p.id == product) {
            p.distance += moved;
            break;
        }
}

void Production::update(Goals &goals) {
    movers_by_area_.clear();
    for (auto &p : producers_)
        if (p.queue.empty())
            ++p.idle_ticks;
    for (auto &p : products_)
        update_product(p, goals);
    std::erase_if(products_, [](const Product &p) { return p.state == ProductState::completed; });
    if (goals.motion.settings.planning.assignment == WorkAssignment::nearest)
        return;
    std::vector<Handed> handed;
    if (auto work = open_work(goals); work_changed(work, goals))
        handed = assign_together(std::move(work), goals);
    hand_out(handed, goals);
    depart(handed, goals);
}

void Production::schedule(Product &product, Goals &goals) {
    const auto &floor = goals.floor;
    auto &fleet = goals.fleet;
    if (product.mover && fleet.movers[*product.mover].goal_source == GoalKind::making_way)
        return;
    const auto steps = recipe(product.kind);
    if (product.step >= steps.size())
        throw std::out_of_range("Product recipe step out of range");
    const auto interaction = steps[product.step];
    if (goals.motion.settings.planning.assignment != WorkAssignment::nearest && product.producer &&
        !product.mover && producers_[*product.producer].blocked) {
        dequeue(producers_[*product.producer], product.id);
        product.producer.reset();
    }
    if (!product.producer) {
        bool available = false;
        double best = std::numeric_limits<double>::infinity();
        for (const std::size_t i : supporting_[std::size_t(interaction)]) {
            const auto &p = producers_[i];
            if (p.blocked || p.queue.size() >= max_queue_)
                continue;
            const auto goal = floor.processing_goal(p.definition.processing_position);
            if (floor.grid().blocked(floor.grid().cell(goal)))
                continue;
            available = true;
            const double transport =
                product.mover ? 1 + distance(fleet.movers[*product.mover].body.position, goal) : 1;
            const std::size_t ahead =
                product.rush ? std::size_t(std::ranges::count_if(
                                   p.queue, [&](std::uint64_t id) { return id == p.product || rushed(id); }))
                             : p.queue.size();
            const double cost = double(3 + 5 * ahead) * transport;
            if (cost < best) {
                best = cost;
                product.producer = i;
            }
        }
        if (!product.producer) {
            if (auto *unavailable = unavailable_at(product); unavailable && !available)
                *unavailable = availability_;
            return;
        }
        enqueue(producers_[*product.producer], product.id);
    }
    const auto goal = floor.processing_goal(producers_[*product.producer].definition.processing_position);
    std::vector<Vec2> departure;
    if (!product.mover) {
        departure = allocate_mover(product, goal, goals);
        if (!product.mover)
            return;
        fleet.movers[*product.mover].product = product.id;
    }
    auto &m = fleet.movers[*product.mover];
    if (m.operator_held)
        return;
    const int cell = floor.grid().cell(m.body.position);
    if (departure.empty() && goals.motion.settings.departure_check &&
        (cell < 0 || !floor.processing_cell(cell))) {
        product.state = ProductState::transporting;
        const auto &queue = producers_[*product.producer].queue;
        if (!queue.empty() && queue.front() != product.id) {
            const auto hold = goals.holding_position(m, goal);
            if (distance(hold, m.destination) > goals.motion.same_point(hold, m.destination))
                goals.set(m, hold);
        }
        return;
    }
    goals.set(m, goal, std::move(departure));
    product.state = ProductState::transporting;
}

void Production::group_movers(const Goals &goals) {
    const auto &movers = goals.fleet.movers;
    if (movers_by_area_.size() == movers.size())
        return;
    movers_by_area_.clear();
    for (std::size_t i = 0; i < movers.size(); ++i)
        movers_by_area_.emplace_back(goals.floor.area(movers[i].body.position), i);
    std::ranges::sort(movers_by_area_);
}

std::vector<Vec2> Production::allocate_mover(Product &product, Vec2 goal, Goals &goals) {
    if (goals.motion.settings.planning.assignment != WorkAssignment::nearest)
        return {};
    const auto &fleet = goals.fleet;
    const float enclosed_cost = goals.floor.mover_max_extent();
    auto &candidates = candidates_;
    candidates.clear();
    group_movers(goals);
    for (const auto &[area, i] : std::ranges::equal_range(movers_by_area_, goals.floor.area(goal), {},
                                                          &std::pair<int, std::size_t>::first)) {
        const auto &m = fleet.movers[i];
        if (m.operator_held || m.product || m.goal_source != GoalKind::automatic)
            continue;
        if (const float cost = distance(m.body.position, goal); cost < std::numeric_limits<float>::infinity())
            candidates.emplace_back(fleet.parks_enclosed(i) ? cost + enclosed_cost : cost, i);
    }
    std::sort(candidates.begin(), candidates.end());
    for (const auto &[cost, i] : candidates)
        if (auto departure = plan_route(goals.floor, fleet, goals.motion, i, goal, true);
            !departure.empty()) {
            product.mover = i;
            return departure;
        }
    return {};
}

Vec2 Production::processing_goal(std::size_t producer, const Goals &goals) const {
    return goals.floor.processing_goal(producers_[producer].definition.processing_position);
}

Production::OpenWork Production::open_work(const Goals &goals) {
    const auto &movers = goals.fleet.movers;
    const auto available = [](const Mover &m) {
        return !m.operator_held && m.goal_source == GoalKind::automatic;
    };
    OpenWork work;
    work.bound.resize(movers.size());
    work.products.reserve(products_.size());
    work.movers.reserve(movers.size());
    for (auto &p : products_) {
        if (!p.producer || p.step != 0 || p.state == ProductState::processing ||
            producers_[*p.producer].blocked)
            continue;
        if (p.mover) {
            const auto &m = movers[*p.mover];
            if (!available(m) ||
                distance(m.destination, m.parking) > goals.motion.same_point(m.destination, m.parking))
                continue;
            work.bound[*p.mover] = p.producer;
        }
        work.products.push_back(&p);
    }
    for (std::size_t i = 0; i < movers.size(); ++i)
        if (work.bound[i] || (!movers[i].product && available(movers[i])))
            work.movers.push_back(i);
    return work;
}

bool Production::work_changed(const OpenWork &work, const Goals &goals) {
    const auto added = [](const auto &current, const auto &before) {
        return !std::ranges::includes(before, current);
    };
    Matching now{matching_.solved, {}, work.movers};
    now.products.reserve(work.products.size());
    for (const auto *p : work.products)
        now.products.push_back(p->id);
    const bool left_over = std::ranges::any_of(work.products, [](const Product *p) { return !p->mover; }) &&
                           std::ranges::any_of(work.movers, [&](std::size_t i) { return !work.bound[i]; });
    const bool due = added(now.products, matching_.products) || added(now.movers, matching_.movers) ||
                     (left_over && goals.tick - matching_.solved >= goals.motion.wait_retry);
    matching_ = std::move(now);
    if (!due || work.products.empty() || work.movers.empty())
        return false;
    matching_.solved = goals.tick;
    return true;
}

std::vector<Production::Handed> Production::assign_together(OpenWork work, const Goals &goals) const {
    const auto &fleet = goals.fleet;
    auto &open = work.products;
    std::ranges::sort(open, {}, [](const Product *p) { return std::pair{!p->rush, p->id}; });
    std::vector<std::size_t> producers;
    for (const auto *p : open)
        if (std::ranges::find(producers, *p->producer) == producers.end())
            producers.push_back(*p->producer);
    const auto slot = [&](const Product &p) {
        return std::size_t(std::ranges::find(producers, *p.producer) - producers.begin());
    };
    struct Station {
        Vec2 goal;
        int area;
        bool taken;
    };
    std::vector<Station> stations;
    std::vector<int> areas_with_work;
    stations.reserve(producers.size());
    areas_with_work.reserve(producers.size());
    for (const std::size_t producer : producers) {
        const Vec2 goal = processing_goal(producer, goals);
        const int area = goals.floor.area(goal);
        stations.push_back({goal, area, place_taken(goals.floor, fleet, goals.motion, goal, fleet.max_half)});
        areas_with_work.push_back(area);
    }
    std::ranges::sort(areas_with_work);

    struct Candidate {
        std::size_t mover;
        std::vector<double> costs;
        std::vector<std::optional<std::vector<Vec2>>> routes;
    };
    std::vector<Candidate> candidates;
    const float enclosed_cost = goals.floor.mover_max_extent();
    for (const std::size_t i : work.movers) {
        const Vec2 from = fleet.movers[i].body.position;
        const int area = goals.floor.area(from);
        if (!std::ranges::binary_search(areas_with_work, area))
            continue;
        std::vector<double> costs;
        costs.reserve(stations.size());
        for (const Station &station : stations)
            costs.push_back(station.area == area
                                ? distance(from, station.goal) + (fleet.parks_enclosed(i) ? enclosed_cost : 0)
                                : excluded_pair);
        candidates.emplace_back(Candidate{i, std::move(costs), {}}).routes.resize(stations.size());
    }
    std::ranges::sort(candidates, {}, [&](const Candidate &c) {
        return std::tie(c.costs, fleet.movers[c.mover].definition.id);
    });
    for (std::size_t at = 0; at < stations.size(); ++at)
        for (Candidate &c : candidates)
            if (stations[at].taken && work.bound[c.mover] != producers[at] &&
                place_taken(goals.floor, fleet, goals.motion, stations[at].goal,
                            fleet.movers[c.mover].body.half_extents, c.mover)) {
                c.costs[at] = excluded_pair;
                c.routes[at].emplace();
            }
    const auto plan = [&](Candidate &c, std::size_t at) {
        const Vec2 from = fleet.movers[c.mover].body.position;
        const Vec2 goal = stations[at].goal;
        auto &route = c.routes[at].emplace(plan_route(goals.floor, fleet, goals.motion, c.mover, goal, true));
        double cost = excluded_pair;
        if (!route.empty())
            cost = polyline_length(from, route) + (fleet.parks_enclosed(c.mover) ? enclosed_cost : 0);
        else if (work.bound[c.mover] == producers[at])
            if (const auto blocked = plan_route(goals.floor, fleet, goals.motion, c.mover, goal);
                !blocked.empty())
                cost = polyline_length(from, blocked) + enclosed_cost;
        return std::exchange(c.costs[at], cost) != cost;
    };

    std::vector<std::size_t> reachable, rows;
    const auto match = [&](const auto &cost) {
        std::vector<double> costs;
        costs.reserve(rows.size() * candidates.size());
        for (std::size_t row = 0; row < rows.size(); ++row)
            for (const auto &c : candidates)
                costs.push_back(c.costs[rows[row]] == excluded_pair ? excluded_pair : cost(c, row));
        return min_cost_assignment(rows.size(), candidates.size(), costs);
    };
    const auto travel = [&](const Candidate &c, std::size_t row) { return c.costs[rows[row]]; };
    const auto place_in_order = [](const Candidate &, std::size_t row) { return double(row); };
    Assignment solved;
    for (bool planned = true; planned;) {
        reachable.clear();
        for (const auto *p : open)
            if (const auto at = slot(*p); std::ranges::any_of(
                    candidates, [&](const Candidate &c) { return c.costs[at] != excluded_pair; }))
                reachable.push_back(at);
        rows.assign(reachable.begin(),
                    reachable.begin() + std::ptrdiff_t(std::min(reachable.size(), candidates.size())));
        solved = match(travel);
        if (solved.pairs < rows.size()) {
            rows = reachable;
            const auto served = match(place_in_order);
            rows.clear();
            for (std::size_t row = 0; row < reachable.size(); ++row)
                if (served.column_of_row[row] != Assignment::none)
                    rows.push_back(reachable[row]);
            solved = match(travel);
        }
        planned = false;
        for (std::size_t row = 0; row < rows.size(); ++row)
            if (const auto column = solved.column_of_row[row];
                column != Assignment::none && !candidates[column].routes[rows[row]])
                planned = plan(candidates[column], rows[row]) || planned;
    }

    std::vector<std::vector<std::size_t>> given(producers.size());
    for (std::size_t row = 0; row < rows.size(); ++row)
        if (solved.column_of_row[row] != Assignment::none)
            given[rows[row]].push_back(solved.column_of_row[row]);
    for (std::size_t at = 0; at < given.size(); ++at)
        std::ranges::sort(given[at], std::ranges::greater{},
                          [&](std::size_t c) { return std::pair{candidates[c].costs[at], c}; });
    std::ranges::stable_sort(open, {}, [&](const Product *p) {
        const auto &queue = producers_[*p->producer].queue;
        return std::ranges::find(queue, p->id) - queue.begin();
    });
    std::vector<Handed> handed;
    for (auto *p : open) {
        auto &nearest_last = given[slot(*p)];
        auto &pair = handed.emplace_back(Handed{p, std::nullopt, {}});
        if (nearest_last.empty())
            continue;
        auto &chosen = candidates[nearest_last.back()];
        nearest_last.pop_back();
        pair.mover = chosen.mover;
        pair.route = std::move(*chosen.routes[slot(*p)]);
    }
    return handed;
}

void Production::hand_out(std::span<const Handed> handed, Goals &goals) {
    auto &fleet = goals.fleet;
    std::vector<const Product *> waiting;
    for (const auto &[product, mover, route] : handed) {
        if (!product->mover || product->mover == mover)
            continue;
        fleet.movers[*product->mover].product.reset();
        product->mover.reset();
        product->state = ProductState::waiting;
        departure_waits_.erase(product->id);
    }
    for (const auto &[product, mover, route] : handed) {
        if (!mover || product->mover == mover)
            continue;
        product->mover = mover;
        product->state = ProductState::transporting;
        fleet.movers[*mover].product = product->id;
        if (producers_[*product->producer].queue.front() != product->id)
            waiting.push_back(product);
    }
    for (const auto *p : waiting) {
        auto &m = fleet.movers[*p->mover];
        const Vec2 place = goals.holding_position(m, processing_goal(*p->producer, goals));
        if (distance(place, m.destination) > goals.motion.same_point(place, m.destination))
            goals.set(m, place);
    }
}

void Production::depart(std::span<Handed> handed, Goals &goals) {
    for (auto &p : products_) {
        if (!p.mover || !p.producer || p.step != 0 || p.state == ProductState::waiting)
            continue;
        auto &m = goals.fleet.movers[*p.mover];
        const auto &producer = producers_[*p.producer];
        const Vec2 goal = processing_goal(*p.producer, goals);
        if (m.operator_held || m.goal_source == GoalKind::making_way || producer.blocked ||
            producer.queue.front() != p.id ||
            distance(m.destination, goal) <= goals.motion.same_point(m.destination, goal))
            continue;
        std::optional<std::vector<Vec2>> route;
        const auto planned = std::ranges::find(handed, &p, &Handed::product);
        if (planned != handed.end() && !planned->route.empty())
            route = std::move(planned->route);
        else
            route = departure_route(p, m, goal, goals);
        if (!route)
            continue;
        departure_waits_.erase(p.id);
        goals.set(m, goal, std::move(*route));
        p.state = ProductState::transporting;
    }
}

void Production::update_product(Product &p, Goals &goals) {
    if (p.state == ProductState::waiting) {
        const auto *unavailable = p.producer ? nullptr : unavailable_at(p);
        if (!unavailable || *unavailable != availability_)
            schedule(p, goals);
        return;
    }
    auto &m = goals.fleet.movers.at(*p.mover);
    auto &producer = producers_.at(*p.producer);
    if (m.operator_held || m.goal_source == GoalKind::making_way) {
        departure_waits_.erase(p.id);
        return;
    }
    if (producer.blocked && p.state != ProductState::processing) {
        departure_waits_.erase(p.id);
        dequeue(producer, p.id);
        p.producer.reset();
        p.state = ProductState::waiting;
        goals.set(m, m.parking);
        return;
    }
    if ((p.state == ProductState::transporting || p.state == ProductState::queued) &&
        !approach(p, m, producer, goals))
        return;
    if (p.state == ProductState::transporting) {
        ++p.transport_ticks;
        if (m.lifecycle == MoverLifecycle::idle)
            p.state = ProductState::queued;
    }
    if (p.state == ProductState::queued && !producer.blocked && !producer.product &&
        !producer.queue.empty() && producer.queue.front() == p.id) {
        producer.product = p.id;
        producer.remaining = unsigned(goals.motion.processing);
        p.state = ProductState::processing;
    }
    if (p.state == ProductState::processing && !producer.blocked)
        process(p, m, producer, goals);
}

bool Production::approach(Product &p, Mover &m, Producer &producer, Goals &goals) {
    const Vec2 goal = goals.floor.processing_goal(producer.definition.processing_position);
    const bool first = !producer.queue.empty() && producer.queue.front() == p.id;
    if (!first) {
        if (distance(m.destination, goal) < goals.motion.same_point(m.destination, goal))
            goals.set(m, goals.holding_position(m, goal));
        return false;
    }
    if (distance(m.destination, goal) > goals.motion.same_point(m.destination, goal)) {
        if (goals.motion.settings.planning.assignment != WorkAssignment::nearest && p.step == 0)
            return false;
        auto route = departure_route(p, m, goal, goals);
        if (!route)
            return false;
        goals.set(m, goal, std::move(*route));
        p.state = ProductState::transporting;
    }
    return true;
}

std::optional<std::vector<Vec2>> Production::departure_route(const Product &p, const Mover &m, Vec2 goal,
                                                             const Goals &goals) {
    if (m.lifecycle != MoverLifecycle::idle) {
        departure_waits_.erase(p.id);
        return std::vector<Vec2>{};
    }
    auto route = plan_route(goals.floor, goals.fleet, goals.motion, goals.fleet.index(m), goal, true);
    if (!goals.motion.settings.departure_check) {
        departure_waits_.erase(p.id);
        return route;
    }
    const auto since = departure_waits_.try_emplace(p.id, goals.tick).first->second;
    if (route.empty() && goals.tick - since < goals.motion.departure_wait)
        return std::nullopt;
    if (route.empty())
        ++goals.fleet.timers.departures;
    departure_waits_.erase(p.id);
    return route;
}

void Production::process(Product &p, Mover &m, Producer &producer, Goals &goals) {
    --producer.remaining;
    ++producer.processing_ticks;
    ++p.processing_ticks;
    if (producer.remaining != 0)
        return;
    ++producer.interactions;
    ++m.interactions;
    ++p.step;
    const auto steps = recipe(p.kind);
    if (p.step < steps.size() && supports(producer.definition.model, steps[p.step])) {
        producer.remaining = unsigned(goals.motion.processing);
        return;
    }
    producer.product.reset();
    dequeue(producer, p.id);
    p.producer.reset();
    if (p.step == steps.size()) {
        ++completed_;
        p.state = ProductState::completed;
        p.finished = goals.tick;
        completed_products_.push_back(p);
        m.product.reset();
        goals.set(m, m.parking);
    } else {
        p.state = ProductState::waiting;
        schedule(p, goals);
        if (!p.producer)
            goals.set(m, goals.holding_position(m, m.destination));
    }
}
}
