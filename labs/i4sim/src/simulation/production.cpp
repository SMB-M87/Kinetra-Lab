#include "i4sim/simulation/detail/production.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/parking.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <kinetra/simulation/assignment.h>
#include <kinetra/simulation/math.h>

#include <algorithm>
#include <functional>
#include <limits>
#include <ranges>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace i4sim::detail {
using namespace kinetra;
namespace {
bool available(const Mover &m) {
    return !m.operator_held && m.goal_source == GoalKind::automatic;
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

std::vector<Vec2> Production::first_stops(const FloorPlan &floor) const {
    std::vector<Vec2> stops;
    for (const auto &station : producers_) {
        const auto starts_a_recipe = [&](std::size_t kind) {
            return supports(station.definition.model, recipe(ProductKind(kind)).front());
        };
        if (std::ranges::any_of(std::views::iota(std::size_t{0}, product_kind_count), starts_a_recipe))
            stops.push_back(floor.processing_goal(station.definition.processing_position));
    }
    return stops;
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
    reserved_.clear();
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
    if (goals.motion.settings.planning.assignment == WorkAssignment::nearest)
        return;
    std::vector<Handed> handed;
    if (auto work = open_work(goals); work_changed(work, goals))
        handed = assign_together(std::move(work), goals);
    hand_out(handed, goals);
    if (joins_with_a_mover_)
        leave_without_a_mover(goals.tick);
    depart(handed, goals);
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

bool Production::free_for_an_order(std::size_t mover, const Fleet &fleet) const {
    const auto &m = fleet.movers[mover];
    return available(m) && !m.product && std::ranges::find(reserved_, mover) == reserved_.end();
}

void Production::leave_without_a_mover(std::uint64_t tick) {
    for (auto &p : products_)
        if (p.producer && !p.mover) {
            leave_station(p);
            departure_waits_[p.id] = tick;
        }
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
    const auto free = [&](const Mover &m) {
        const auto i = goals.fleet.index(m);
        return free_for_an_order(i, goals.fleet) || would_give_up(i, product, goals);
    };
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
            skipped_[i] = std::ranges::none_of(movers | std::views::filter(free), fits);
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
        if (!carried && std::ranges::none_of(movers, free)) {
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
    return !departure.empty() || takes_over(product, station, goals);
}

void Production::schedule(Product &product, Goals &goals) {
    const auto &floor = goals.floor;
    auto &fleet = goals.fleet;
    if (product.mover && fleet.movers[*product.mover].goal_source == GoalKind::making_way)
        return;
    const bool together = goals.motion.settings.planning.assignment != WorkAssignment::nearest;
    if (together && product.producer && !product.mover && producers_[*product.producer].blocked) {
        dequeue(producers_[*product.producer], product.id);
        product.producer.reset();
    }
    std::vector<Vec2> departure;
    const bool joins = !product.producer;
    if (joins && joins_with_a_mover_) {
        if (product.mover && fleet.movers[*product.mover].operator_held)
            return;
        const auto searched_before = failed_searches_;
        if (!join_in_reach(product, goals, departure)) {
            if (!together || !leave_mover_in_vain(product, goals))
                return;
            failed_searches_ = searched_before;
            if (!join_in_reach(product, goals, departure))
                return;
        }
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
    if (!product.mover && !together)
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
            const auto hold = waiting_place(goals, goals.fleet.index(m), goal);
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
    const bool together = goals.motion.settings.planning.assignment != WorkAssignment::nearest;
    const auto &fleet = goals.fleet;
    const float enclosed_cost = goals.floor.mover_max_extent();
    auto &candidates = candidates_;
    candidates.clear();
    group_movers(goals);
    for (const auto &[area, i] : std::ranges::equal_range(movers_by_area_, goals.floor.area(goal), {},
                                                          &std::pair<int, std::size_t>::first)) {
        const auto &m = fleet.movers[i];
        if (!free_for_an_order(i, fleet))
            continue;
        if (const float cost = distance(m.body.position, goal); cost < std::numeric_limits<float>::infinity())
            candidates.emplace_back(fleet.parks_enclosed(i) ? cost + enclosed_cost : cost, i);
    }
    std::sort(candidates.begin(), candidates.end());
    for (const auto &[cost, i] : candidates)
        if (auto departure = plan_route(goals.floor, fleet, goals.motion, i, goal, true);
            !departure.empty()) {
            if (together) {
                reserved_.push_back(i);
                return departure;
            }
            product.mover = i;
            goals.fleet.movers[i].product = product.id;
            return departure;
        }
    return {};
}

const Product *Production::would_give_up(std::size_t mover, const Product &to, const Goals &goals) const {
    const auto &m = goals.fleet.movers[mover];
    if (goals.motion.settings.planning.assignment == WorkAssignment::nearest || !m.product ||
        !waits_on_its_place(m, goals) || std::ranges::find(reserved_, mover) != reserved_.end())
        return nullptr;
    const auto *order = find(*m.product);
    return order && can_be_matched(*order, goals) && rank(to) < rank(*order) ? order : nullptr;
}

bool Production::takes_over(const Product &product, std::size_t station, const Goals &goals) {
    const auto &queue = producers_[station].queue;
    const auto place = product.rush ? rush_position(producers_[station]) : queue.size();
    if (std::ranges::any_of(queue | std::views::take(place), [&](std::uint64_t id) {
            const auto *ahead = find(id);
            return ahead && can_be_matched(*ahead, goals) && rank(product) < rank(*ahead);
        }))
        return false;
    const Vec2 goal = processing_goal(station, goals);
    const auto reaches = [&](std::size_t mover, bool departs) {
        return !plan_route(goals.floor, goals.fleet, goals.motion, mover, goal, departs).empty();
    };
    for (std::size_t i = 0; i < goals.fleet.movers.size(); ++i) {
        const auto &m = goals.fleet.movers[i];
        const auto *order = would_give_up(i, product, goals);
        if (!order || goals.floor.area(m.body.position) != goals.floor.area(goal) ||
            !has_room(m, station, goals))
            continue;
        if (reaches(i, true) || (order->producer == station && reaches(i, false))) {
            reserved_.push_back(i);
            return true;
        }
    }
    return false;
}

Vec2 Production::processing_goal(std::size_t producer, const Goals &goals) const {
    return goals.floor.processing_goal(producers_[producer].definition.processing_position);
}

bool Production::waits_on_its_place(const Mover &m, const Goals &goals) {
    return available(m) &&
           distance(m.destination, m.parking) <= goals.motion.same_point(m.destination, m.parking);
}

bool Production::waits_at_home(const Product &product, const Mover &m, const PerTickSettings &motion) {
    return motion.settings.planning.assignment != WorkAssignment::nearest && product.step == 0 &&
           (m.goal_source == GoalKind::parking_staging ||
            (m.goal_source == GoalKind::automatic &&
             distance(m.destination, m.parking) <= motion.same_point(m.destination, m.parking)));
}

bool Production::leave_mover_in_vain(Product &product, Goals &goals) {
    const auto searched = departure_waits_.find(product.id);
    if (!product.mover || product.step != 0 || searched == departure_waits_.end() ||
        searched->second != goals.tick || !waits_on_its_place(goals.fleet.movers[*product.mover], goals))
        return false;
    departure_waits_.erase(searched);
    goals.fleet.movers[*product.mover].product.reset();
    product.mover.reset();
    return true;
}

bool Production::can_be_matched(const Product &p, const Goals &goals) const {
    if (!p.producer || p.state == ProductState::processing || producers_[*p.producer].blocked)
        return false;
    return !p.mover || (p.step == 0 && waits_on_its_place(goals.fleet.movers[*p.mover], goals));
}

Production::OpenWork Production::open_work(const Goals &goals) {
    const auto &movers = goals.fleet.movers;
    OpenWork work;
    work.bound.resize(movers.size());
    work.products.reserve(products_.size());
    work.movers.reserve(movers.size());
    for (auto &p : products_) {
        if (!can_be_matched(p, goals))
            continue;
        if (p.mover)
            work.bound[*p.mover] = p.producer;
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
    std::ranges::sort(open, {}, [](const Product *p) { return rank(*p); });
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
        stations.push_back({goal, area,
                            plans_drive(goals.motion.settings) &&
                                place_taken(goals.floor, fleet, goals.motion, goal, fleet.max_half)});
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
        const Vec2 place = waiting_place(goals, goals.fleet.index(m), processing_goal(*p->producer, goals));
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
            goals.set(m, waiting_place(goals, goals.fleet.index(m), goal));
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
    if (producer.remaining == 0)
        finish_step(p, m, producer, goals);
}

void Production::finish_step(Product &p, Mover &m, Producer &producer, Goals &goals) {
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
        if (goals.motion.settings.planning.demand_parking)
            take_parking(goals, goals.fleet.index(m), first_stops(goals.floor));
        goals.set(m, m.parking);
    } else {
        p.state = ProductState::waiting;
        look_further(p, m, goals);
    }
}

void Production::look_further(Product &p, Mover &m, Goals &goals) {
    schedule(p, goals);
    if (!p.producer)
        goals.set(m, waiting_place(goals, goals.fleet.index(m), m.destination));
}

void Production::clear_the_stop(const Product &p, Goals &goals) {
    auto &m = goals.fleet.movers[*p.mover];
    const int cell = goals.floor.grid().cell(m.destination);
    if (m.operator_held || m.goal_source == GoalKind::making_way || cell < 0 ||
        !goals.floor.processing_cell(cell) ||
        distance(m.destination, m.parking) <= goals.motion.same_point(m.destination, m.parking))
        return;
    goals.set(m, waiting_place(goals, goals.fleet.index(m), m.destination));
}
}
