#include "i4sim/simulation/detail/production.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <algorithm>
#include <limits>
#include <ranges>
#include <stdexcept>

namespace i4sim::detail {
using namespace kinetra;
namespace {
bool takes_an_order(const Mover &m) {
    return !m.operator_held && !m.product && m.goal_source == GoalKind::automatic;
}
}

Production::Production(const Blueprint &blueprint, std::uint32_t seed)
    : max_queue_(blueprint.producer_max_queue), random_(seed), failed_near_(blueprint.producers.size()),
      out_of_reach_since_(blueprint.producers.size()) {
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
    none_in_reach_at_ = unavailable_at_;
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
    movers_by_area_.clear();
    for (auto &p : producers_)
        if (p.queue.empty())
            ++p.idle_ticks;
    failed_searches_ = stations_looked_at_ = 0;
    for (auto &steps : none_in_reach_at_)
        std::ranges::fill(steps, 0);
    if (joins_with_a_mover_)
        give_up_places(goals);
    turns_.clear();
    for (auto &p : products_)
        turns_.push_back(&p);
    const auto waiting =
        std::ranges::count_if(products_, [](const Product &p) { return p.mover && !p.producer; });
    more_orders_than_looks_ = producers_.size() + std::size_t(waiting) > goals.motion.replan;
    if (joins_with_a_mover_)
        std::ranges::stable_sort(turns_, {}, [](const Product *p) { return p->mover ? 0 : p->rush ? 1 : 2; });
    for (auto *p : turns_)
        update_product(*p, goals);
    std::erase_if(products_, [](const Product &p) { return p.state == ProductState::completed; });
}

bool Production::takes_orders(std::size_t station, const FloorPlan &floor) const {
    const auto &p = producers_[station];
    const auto &grid = floor.grid();
    return !p.blocked && p.queue.size() < max_queue_ &&
           !grid.blocked(grid.cell(floor.processing_goal(p.definition.processing_position)));
}

Production::StationChoice Production::station_for(const Product &product, const FloorPlan &floor,
                                                  const Fleet &fleet,
                                                  const std::vector<bool> &skipped) const {
    const auto steps = recipe(product.kind);
    if (product.step >= steps.size())
        throw std::out_of_range("Product recipe step out of range");
    StationChoice choice;
    double best = std::numeric_limits<double>::infinity();
    for (const std::size_t i : supporting_[std::size_t(steps[product.step])]) {
        const auto &p = producers_[i];
        ++choice.looked_at;
        if (!takes_orders(i, floor))
            continue;
        choice.any_available = true;
        if (!skipped.empty() && skipped[i])
            continue;
        const auto goal = floor.processing_goal(p.definition.processing_position);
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

void Production::give_up_places(const Goals &goals) {
    const auto &movers = goals.fleet.movers;
    const Vec2 most_room = goals.fleet.max_half + goals.floor.clearance();
    std::vector<std::size_t> failed;
    for (std::size_t j = 0; j < movers.size(); ++j)
        if (movers[j].operator_held)
            failed.push_back(j);
    for (std::size_t i = 0; i < producers_.size(); ++i) {
        const Vec2 stop = goals.floor.processing_goal(producers_[i].definition.processing_position);
        failed_near_[i].clear();
        for (const auto j : failed)
            if (swept_box_overlaps(stop, stop, most_room, movers[j].body))
                failed_near_[i].push_back(j);
    }
    if (std::ranges::all_of(movers, &Mover::operator_held))
        return;
    for (auto &p : products_)
        if (p.producer && p.state != ProductState::processing && !can_be_brought(p, goals))
            leave_station(p);
    reach_changed_ = false;
}

bool Production::has_room(const Mover &m, std::size_t station, const Goals &goals) const {
    const Vec2 stop = goals.floor.processing_goal(producers_[station].definition.processing_position);
    const Vec2 room = m.body.half_extents + goals.floor.clearance();
    return std::ranges::none_of(failed_near_[station], [&](std::size_t failed) {
        return swept_box_overlaps(stop, stop, room, goals.fleet.movers[failed].body);
    });
}

bool Production::can_be_brought(const Product &product, const Goals &goals) const {
    const auto &m = goals.fleet.movers[*product.mover];
    if (m.operator_held || !has_room(m, *product.producer, goals))
        return false;
    const Vec2 stop =
        goals.floor.processing_goal(producers_[*product.producer].definition.processing_position);
    const bool left_aisle = goals.floor.any_closed() && goals.floor.closed_aisles_at(m.previous_position) !=
                                                            goals.floor.closed_aisles_at(m.body.position);
    if (reach_changed_ || left_aisle)
        return goals.reaches(m, stop);
    return m.lifecycle != MoverLifecycle::unreachable ||
           distance(m.destination, stop) > goals.motion.same_point(m.destination, stop);
}

bool Production::join_in_reach(Product &product, Goals &goals, std::vector<Vec2> &departure) {
    const auto lately = [&](std::uint64_t since) { return goals.tick - since < goals.motion.replan; };
    const auto most_failures = 1 + (producers_.size() + products_.size()) / goals.motion.replan;
    const bool carried = product.mover.has_value();
    if (failed_searches_ >= most_failures)
        return false;
    if (const auto wait = departure_waits_.find(product.id); wait != departure_waits_.end()) {
        if (lately(wait->second))
            return false;
        departure_waits_.erase(wait);
    }
    auto *none_in_reach = carried ? nullptr : at_step(none_in_reach_at_, product);
    if (none_in_reach && *none_in_reach == availability_)
        return false;
    const auto none_for_the_next = [&] {
        if (none_in_reach)
            *none_in_reach = availability_;
    };
    const auto &movers = goals.fleet.movers;
    const auto join = [&](std::size_t station) {
        product.producer = station;
        enqueue(producers_[station], product.id);
        return true;
    };
    skipped_.assign(producers_.size(), false);
    stations_looked_at_ += producers_.size();
    for (std::size_t i = 0; i < producers_.size(); ++i) {
        const auto fits = [&](const Mover &m) { return has_room(m, i, goals); };
        if (carried)
            skipped_[i] = !fits(movers[*product.mover]);
        else if (out_of_reach_since_[i] && lately(*out_of_reach_since_[i]))
            skipped_[i] = true;
        else if (!failed_near_[i].empty())
            skipped_[i] = std::ranges::none_of(movers | std::views::filter(takes_an_order), fits);
    }
    for (bool searched = false;; searched = true) {
        const auto choice = station_for(product, goals.floor, goals.fleet, skipped_);
        stations_looked_at_ += choice.looked_at;
        if (!choice.any_available)
            if (auto *unavailable = unavailable_at(product))
                *unavailable = availability_;
        if (!choice.station) {
            if (carried && choice.any_available)
                departure_waits_[product.id] = goals.tick;
            none_for_the_next();
            return false;
        }
        const auto station = *choice.station;
        if (in_reach(product, station, goals, departure))
            return join(station);
        if (!carried && std::ranges::none_of(movers, takes_an_order)) {
            none_for_the_next();
            return false;
        }
        skipped_[station] = true;
        if (carried && searched) {
            failed_searches_ += !more_orders_than_looks_;
            const auto &m = movers[*product.mover];
            const bool gets_on =
                m.moving() && goals.fleet.progress[*product.mover].no_progress < goals.motion.obstruction;
            if (!gets_on)
                if (const auto reached = reached_in_turn(product, goals, departure))
                    return join(*reached);
            departure_waits_[product.id] = goals.tick;
            return false;
        }
        ++failed_searches_;
        if (carried) {
            skip_out_of_reach(movers[*product.mover], goals);
            continue;
        }
        out_of_reach_since_[station] = goals.tick;
        if (failed_searches_ >= most_failures)
            return false;
    }
}

std::optional<std::size_t> Production::reached_in_turn(Product &product, Goals &goals,
                                                       std::vector<Vec2> &departure) {
    constexpr int tries_in_a_look = 2;
    const auto &able = supporting_[std::size_t(recipe(product.kind)[product.step])];
    const auto first = goals.tick / goals.motion.replan;
    int tries = 0;
    for (std::size_t i = 0; i < able.size() && tries < tries_in_a_look; ++i) {
        const auto station = able[(first + i) % able.size()];
        ++stations_looked_at_;
        if (skipped_[station] || !takes_orders(station, goals.floor))
            continue;
        if (in_reach(product, station, goals, departure))
            return station;
        ++tries;
    }
    return std::nullopt;
}

void Production::skip_out_of_reach(const Mover &m, const Goals &goals) {
    std::vector<Vec2> stops;
    for (const auto &station : producers_)
        stops.push_back(goals.floor.processing_goal(station.definition.processing_position));
    const auto reached = stops_in_reach(goals.floor, m, goals.motion, stops);
    for (std::size_t i = 0; i < producers_.size(); ++i)
        if (!reached[i])
            skipped_[i] = true;
}

bool Production::in_reach(Product &product, std::size_t station, Goals &goals, std::vector<Vec2> &departure) {
    const auto stop = goals.floor.processing_goal(producers_[station].definition.processing_position);
    if (product.mover)
        return !plan_route(goals.floor, goals.fleet, goals.motion, *product.mover, stop).empty();
    departure = allocate_mover(product, stop, goals);
    return product.mover.has_value();
}

void Production::schedule(Product &product, Goals &goals) {
    const auto &floor = goals.floor;
    auto &fleet = goals.fleet;
    if (product.mover && fleet.movers[*product.mover].goal_source == GoalKind::making_way)
        return;
    std::vector<Vec2> departure;
    const bool joins = !product.producer;
    if (joins && joins_with_a_mover_) {
        const bool failed = product.mover && fleet.movers[*product.mover].operator_held;
        if (failed || !join_in_reach(product, goals, departure))
            return;
    } else if (joins) {
        const auto choice = station_for(product, floor, fleet);
        stations_looked_at_ += choice.looked_at;
        product.producer = choice.station;
        if (!product.producer) {
            if (auto *unavailable = unavailable_at(product); unavailable && !choice.any_available)
                *unavailable = availability_;
            return;
        }
        enqueue(producers_[*product.producer], product.id);
    }
    const auto goal = floor.processing_goal(producers_[*product.producer].definition.processing_position);
    if (!product.mover)
        departure = allocate_mover(product, goal, goals);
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
    const auto &fleet = goals.fleet;
    const float enclosed_cost = goals.floor.mover_max_extent();
    auto &candidates = candidates_;
    candidates.clear();
    group_movers(goals);
    for (const auto &[area, i] : std::ranges::equal_range(movers_by_area_, goals.floor.area(goal), {},
                                                          &std::pair<int, std::size_t>::first)) {
        const auto &m = fleet.movers[i];
        if (!takes_an_order(m))
            continue;
        if (const float cost = distance(m.body.position, goal); cost < std::numeric_limits<float>::infinity())
            candidates.emplace_back(fleet.parks_enclosed(i) ? cost + enclosed_cost : cost, i);
    }
    std::sort(candidates.begin(), candidates.end());
    for (const auto &[cost, i] : candidates)
        if (auto departure = plan_route(goals.floor, fleet, goals.motion, i, goal, true);
            !departure.empty()) {
            product.mover = i;
            goals.fleet.movers[i].product = product.id;
            return departure;
        }
    return {};
}

void Production::update_product(Product &p, Goals &goals) {
    if (p.state == ProductState::waiting) {
        const auto *unavailable = p.producer ? nullptr : unavailable_at(p);
        if (!unavailable || *unavailable != availability_)
            schedule(p, goals);
        if (joins_with_a_mover_ && p.mover && !p.producer)
            clear_the_stop(p, goals);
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
        out_of_reach_since_.assign(producers_.size(), std::nullopt);
        goals.set(m, m.parking);
    } else {
        p.state = ProductState::waiting;
        look_further(p, m, goals);
    }
}

void Production::look_further(Product &p, Mover &m, Goals &goals) {
    schedule(p, goals);
    if (!p.producer)
        goals.set(m, goals.holding_position(m, m.destination));
}

void Production::clear_the_stop(const Product &p, Goals &goals) {
    auto &m = goals.fleet.movers[*p.mover];
    const int cell = goals.floor.grid().cell(m.destination);
    if (m.operator_held || m.goal_source == GoalKind::making_way || cell < 0 ||
        !goals.floor.processing_cell(cell) ||
        distance(m.destination, m.parking) <= goals.motion.same_point(m.destination, m.parking))
        return;
    goals.set(m, goals.holding_position(m, m.destination));
}
}
