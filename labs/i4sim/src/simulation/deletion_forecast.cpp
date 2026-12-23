#include "i4sim/simulation/deletion_forecast.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/simulation.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

namespace i4sim {
namespace {
template <class Units, class Definition>
bool is_piece(const Units &units, std::optional<std::size_t> number, const Definition &piece) {
    if (!number)
        return false;
    const auto &unit = units[*number].definition;
    return unit.id == piece.id && unit.model == piece.model;
}
std::vector<std::uint64_t> orders_of(const Simulation &run, const Blueprint &floor, Piece piece) {
    std::vector<std::uint64_t> orders;
    for (const auto &order : run.production().products())
        if ((piece.kind == PieceKind::mover &&
             is_piece(run.fleet().movers, order.mover, floor.movers[piece.index])) ||
            (piece.kind == PieceKind::station &&
             is_piece(run.production().producers(), order.producer, floor.producers[piece.index])))
            orders.push_back(order.id);
    return orders;
}

class Trial {
  public:
    explicit Trial(Simulation after)
        : run_(std::move(after)),
          step_(detail::per_tick_settings(run_.motion_settings(), run_.blueprint().length_scale)) {
        run_.run();
    }

    std::vector<OrderForecast> forecast(const std::vector<std::uint64_t> &orders) {
        std::vector<OrderForecast> forecast;
        std::vector<bool> decided;
        for (const auto id : orders) {
            const auto next = without_a_tick(order(id));
            forecast.push_back({id, next.value_or(OrderNext::waits_for_station), {}});
            decided.push_back(next.has_value());
        }
        const auto longest = 3 * step_.replan;
        for (std::uint64_t i = 0; i < longest && std::ranges::count(decided, false) > 0; ++i) {
            run_.tick();
            for (std::size_t j = 0; j < orders.size(); ++j)
                if (const auto next = decided[j] ? std::nullopt : after_a_tick(order(orders[j]))) {
                    decided[j] = true;
                    forecast[j].next = *next;
                    if (*next == OrderNext::goes_to_station)
                        forecast[j].station = stations()[*order(orders[j]).producer].definition.id;
                }
        }
        return forecast;
    }

  private:
    const std::vector<Producer> &stations() const { return run_.production().producers(); }
    const Product &order(std::uint64_t id) const {
        return *std::ranges::find(run_.production().products(), id, &Product::id);
    }
    std::vector<std::size_t> able_stations(const Product &order) const {
        std::vector<std::size_t> able;
        for (std::size_t i = 0; i < stations().size(); ++i)
            if (supports(stations()[i].definition.model, recipe(order.kind)[order.step]))
                able.push_back(i);
        return able;
    }
    bool reaches(const detail::Fleet &fleet, std::size_t mover, std::size_t station) const {
        const auto &floor = run_.floor_plan();
        const auto stop = floor.processing_goal(stations()[station].definition.processing_position);
        return !detail::plan_route(floor, fleet, step_, mover, stop).empty();
    }

    bool reaches_on_arrival(std::size_t mover, const std::vector<std::size_t> &able) const {
        auto arrived = run_.fleet();
        arrived.movers[mover].body.position = arrived.movers[mover].destination;
        return std::ranges::any_of(able,
                                   [&](std::size_t station) { return reaches(arrived, mover, station); });
    }

    std::optional<OrderNext> without_a_tick(const Product &order) const {
        const auto able = able_stations(order);
        if (able.empty())
            return OrderNext::no_station;
        if (order.mover)
            return std::nullopt;
        const auto &movers = run_.fleet().movers;
        if (std::ranges::all_of(movers, &Mover::operator_held))
            return OrderNext::no_mover;
        for (std::size_t i = 0; i < movers.size(); ++i)
            if (!movers[i].operator_held && std::ranges::any_of(able, [&](std::size_t station) {
                    return reaches(run_.fleet(), i, station);
                }))
                return OrderNext::next_free_mover;
        return OrderNext::no_station_in_reach;
    }
    std::optional<OrderNext> after_a_tick(const Product &order) const {
        const auto &mover = run_.fleet().movers[*order.mover];
        if (mover.operator_held)
            return OrderNext::waits_for_repair;
        if (order.producer)
            return OrderNext::goes_to_station;
        if (mover.goal_source == GoalKind::making_way)
            return OrderNext::makes_way_first;
        const auto able = able_stations(order);
        std::vector<bool> skipped(stations().size());
        for (const auto station : able)
            skipped[station] = !reaches(run_.fleet(), *order.mover, station);
        if (std::ranges::all_of(able, [&](std::size_t station) { return skipped[station]; }))
            return mover.moving() && reaches_on_arrival(*order.mover, able)
                       ? std::nullopt
                       : std::optional{OrderNext::no_station_in_reach};
        for (const auto station : able)
            if (run_.production().occupied(station))
                skipped[station] = true;
        const auto choice = run_.production().station_for(order, run_.floor_plan(), run_.fleet(), skipped);
        return choice.station ? std::nullopt : std::optional{OrderNext::waits_for_station};
    }

    Simulation run_;
    detail::PerTickSettings step_;
};
}

std::optional<std::vector<OrderForecast>> deletion_forecast(const Simulation &run, const Blueprint &floor,
                                                            Piece piece) {
    auto deleted = delete_piece(floor, piece);
    auto *edit = std::get_if<Edit>(&deleted);
    if (!edit || step_refusal(run, floor, edit->floor))
        return std::nullopt;
    const auto orders = orders_of(run, floor, piece);
    if (orders.empty())
        return std::vector<OrderForecast>{};
    return Trial(trial_of_change(run, std::move(edit->floor))).forecast(orders);
}
}
