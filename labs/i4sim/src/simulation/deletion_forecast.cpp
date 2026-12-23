#include "i4sim/simulation/deletion_forecast.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/simulation.h"

#include <algorithm>
#include <cstddef>
#include <utility>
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
    if (order.has_mover)
        return order.station ? OrderNext::goes_to_station : OrderNext::waits_for_station;
    return movers_work ? OrderNext::next_free_mover : OrderNext::no_mover;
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
    const auto after = changed_floor(run, std::move(edit->floor));
    const bool movers_work = !std::ranges::all_of(after.fleet().movers, &Mover::operator_held);
    for (const auto &order : after.production().prospects(after.floor_plan(), after.fleet())) {
        if (std::ranges::find(orders, order.product) == orders.end())
            continue;
        const auto next = next_of(order, movers_work);
        forecast.push_back({order.product, next,
                            next == OrderNext::goes_to_station
                                ? after.production().producers()[*order.station].definition.id
                                : std::string()});
    }
    return forecast;
}
}
