#include "i4sim/simulation/deletion_forecast.h"
#include "i4sim/simulation/detail/carried_pieces.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/simulation.h"

#include <algorithm>
#include <cstddef>
#include <variant>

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
OrderNext next_of(const detail::Production::Prospect &order, bool movers_work) {
    if (!order.supported)
        return OrderNext::no_station;
    if (order.has_mover && order.cut_off)
        return OrderNext::no_station_in_reach;
    if (order.has_mover)
        return order.station ? OrderNext::goes_to_station : OrderNext::waits_for_station;
    return movers_work ? OrderNext::next_free_mover : OrderNext::no_mover;
}
detail::Fleet fleet_after(const Simulation &run, const Blueprint &wanted,
                          const detail::CarriedUnits &movers) {
    detail::Fleet fleet;
    const auto standing = standing_floor(run, wanted);
    for (std::size_t i = 0; i < wanted.movers.size(); ++i) {
        auto &mover = fleet.movers.emplace_back();
        mover.body.half_extents = mover_spec(wanted.movers[i].model).dimension * wanted.length_scale / 2;
        mover.body.position = standing.movers[i].position + mover.body.half_extents;
        mover.parking = wanted.movers[i].position + mover.body.half_extents;
    }
    fleet.progress.resize(fleet.movers.size());
    for (std::size_t i = 0; i < movers.numbers.size(); ++i)
        if (const auto now = movers.numbers[i])
            fleet.movers[*now].operator_held = run.fleet().movers[i].operator_held;
    return fleet;
}
}

std::optional<std::vector<OrderForecast>> deletion_forecast(const Simulation &run, const Blueprint &floor,
                                                            Piece piece) {
    auto deleted = delete_piece(floor, piece);
    auto *edit = std::get_if<Edit>(&deleted);
    if (!edit || step_refusal(run, floor, edit->floor))
        return std::nullopt;
    std::vector<OrderForecast> forecast;
    const auto orders = orders_of(run, floor, piece);
    if (orders.empty())
        return forecast;
    auto &wanted = edit->floor;
    const auto pieces = detail::carried_pieces(run.blueprint(), wanted);
    const auto fleet = fleet_after(run, wanted, pieces.movers);
    detail::Production after(wanted, run.seed());
    after.carry_over(run.production(), pieces);
    detail::FloorPlan plan(wanted);
    plan.carry_over(run.floor_plan());
    const auto motion = detail::per_tick_settings(run.motion_settings(), wanted.length_scale);
    const bool movers_work = !std::ranges::all_of(fleet.movers, &Mover::operator_held);
    for (const auto &order : after.prospects(plan, fleet, motion)) {
        if (std::ranges::find(orders, order.product) == orders.end())
            continue;
        const auto next = next_of(order, movers_work);
        forecast.push_back({order.product, next,
                            next == OrderNext::goes_to_station
                                ? after.producers()[*order.station].definition.id
                                : std::string()});
    }
    return forecast;
}
}
