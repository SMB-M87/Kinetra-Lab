#include "i4sim/simulation/detail/production.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <algorithm>
#include <limits>
#include <stdexcept>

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

void Production::end_step(const Product &product) {
    auto &station = producers_[*product.producer];
    if (station.product == product.id) {
        station.product.reset();
        station.remaining = 0;
    }
    departure_waits_.erase(product.id);
}

void Production::leave_station(Product &product) {
    if (product.producer) {
        end_step(product);
        dequeue(producers_[*product.producer], product.id);
    }
    departure_waits_.erase(product.id);
    product.producer.reset();
    product.state = ProductState::waiting;
}

void Production::add_distance(std::uint64_t product, float moved) {
    for (auto &p : products_)
        if (p.id == product) {
            p.distance += moved;
            break;
        }
}

void Production::update(Goals &goals) {
    for (auto &p : producers_)
        if (p.queue.empty())
            ++p.idle_ticks;
    turns_.clear();
    for (auto &p : products_)
        turns_.push_back(&p);
    out_of_reach_.assign(producers_.size(), false);
    if (joins_with_a_mover_)
        std::ranges::stable_sort(turns_, {}, [](const Product *p) { return p->mover ? 0 : p->rush ? 1 : 2; });
    for (auto *p : turns_)
        update_product(*p, goals);
    std::erase_if(products_, [](const Product &p) { return p.state == ProductState::completed; });
}

Production::StationChoice Production::station_for(const Product &product, const FloorPlan &floor,
                                                  const Fleet &fleet) const {
    const auto steps = recipe(product.kind);
    if (product.step >= steps.size())
        throw std::out_of_range("Product recipe step out of range");
    StationChoice choice;
    double best = std::numeric_limits<double>::infinity();
    for (const std::size_t i : supporting_[std::size_t(steps[product.step])]) {
        const auto &p = producers_[i];
        if (p.blocked || p.queue.size() >= max_queue_)
            continue;
        const auto goal = floor.processing_goal(p.definition.processing_position);
        if (floor.grid().blocked(floor.grid().cell(goal)))
            continue;
        choice.any_available = true;
        const double transport =
            product.mover ? 1 + distance(fleet.movers[*product.mover].body.position, goal) : 1;
        const std::size_t ahead =
            product.rush ? std::size_t(std::ranges::count_if(
                               p.queue, [&](std::uint64_t id) { return id == p.product || rushed(id); }))
                         : p.queue.size();
        const double cost = double(3 + 5 * ahead) * transport;
        if (cost < best) {
            best = cost;
            choice.station = i;
        }
    }
    return choice;
}

std::vector<Production::Prospect> Production::prospects(const FloorPlan &floor, const Fleet &fleet) const {
    auto trial = *this;
    std::vector<Prospect> result;
    for (const bool with_mover : {true, false})
        for (auto &order : trial.products_) {
            if (order.producer || order.mover.has_value() != with_mover)
                continue;
            const auto choice = trial.station_for(order, floor, fleet);
            const auto step = recipe(order.kind)[order.step];
            result.push_back({order.id, choice.station, with_mover, !supporting_[std::size_t(step)].empty()});
            if (!with_mover || !choice.station ||
                fleet.movers[*order.mover].goal_source == GoalKind::making_way)
                continue;
            order.producer = choice.station;
            trial.enqueue(trial.producers_[*choice.station], order.id);
        }
    return result;
}

void Production::schedule(Product &product, Goals &goals) {
    const auto &floor = goals.floor;
    auto &fleet = goals.fleet;
    if (product.mover && fleet.movers[*product.mover].goal_source == GoalKind::making_way)
        return;
    const bool joins = !product.producer;
    if (joins) {
        const auto choice = station_for(product, floor, fleet);
        product.producer = choice.station;
        if (!product.producer) {
            if (auto *unavailable = unavailable_at(product); unavailable && !choice.any_available)
                *unavailable = availability_;
            return;
        }
    }
    const auto goal = floor.processing_goal(producers_[*product.producer].definition.processing_position);
    std::vector<Vec2> departure;
    if (!product.mover && !out_of_reach_[*product.producer]) {
        departure = allocate_mover(product, goal, goals);
        if (product.mover)
            fleet.movers[*product.mover].product = product.id;
        else
            out_of_reach_[*product.producer] = joins_with_a_mover_;
    }
    if (joins && !product.mover && joins_with_a_mover_)
        product.producer.reset();
    else if (joins)
        enqueue(producers_[*product.producer], product.id);
    if (!product.mover)
        return;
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

std::vector<Vec2> Production::allocate_mover(Product &product, Vec2 goal, Goals &goals) {
    const auto &fleet = goals.fleet;
    const float enclosed_cost = goals.floor.mover_max_extent();
    auto &candidates = candidates_;
    candidates.clear();
    for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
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
