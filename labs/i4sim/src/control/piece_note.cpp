#include "i4sim/control/piece_note.h"
#include "i4sim/simulation/simulation.h"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <vector>

namespace i4sim {
namespace {
constexpr std::size_t longest_name = 18, name_start = 10, name_end = 5;
constexpr std::size_t most_parts = 3;

template <class Units, class Definition> auto unit_of(const Units &units, const Definition &piece) {
    return std::ranges::find_if(units, [&piece](const auto &unit) {
        return unit.definition.id == piece.id && unit.definition.model == piece.model;
    });
}

std::string outcome(const OrderForecast &order, bool one) {
    const std::string them = one ? "it" : "them", wait = one ? "waits until " : "wait until ";
    switch (order.next) {
    case OrderNext::goes_to_station:
        return (one ? "goes to " : "go to ") + short_name(order.station);
    case OrderNext::waits_for_station:
        return wait + "a station can take " + them;
    case OrderNext::no_station:
        return wait + "you add a station for " + them;
    case OrderNext::no_station_in_reach:
        return wait + "there is a way to a station";
    case OrderNext::waits_for_repair:
        return wait + (one ? "its mover is repaired" : "their movers are repaired");
    case OrderNext::makes_way_first:
        return one ? "goes on once its mover has made way" : "go on once their movers have made way";
    case OrderNext::next_free_mover:
        return one ? "goes to the next free mover" : "go to the next free movers";
    case OrderNext::no_mover:
        return wait + "there is a mover that works";
    }
    throw std::invalid_argument("Unknown forecast of an order");
}

struct Part {
    std::size_t count{};
    std::string one, more;
};

std::string deletion(const std::vector<Part> &parts) {
    if (parts.size() == 1) {
        const auto &[count, one, more] = parts.front();
        if (count == 1)
            return "Delete it and the order " + one + ".";
        return "Delete it and " + (count == 2 ? std::string("both ") : "all " + std::to_string(count) + " ") +
               more + ".";
    }
    std::string text = "Delete it: ";
    for (std::size_t i = 0; i < parts.size(); ++i)
        text += (i > 0 ? ", " : "") + std::to_string(parts[i].count) + " " +
                (parts[i].count == 1 ? parts[i].one : parts[i].more);
    return text + ".";
}

std::vector<Part> each_outcome(const std::vector<OrderForecast> &orders) {
    std::vector<Part> parts;
    for (const auto &order : orders) {
        const auto one = outcome(order, true);
        const auto known = std::ranges::find(parts, one, &Part::one);
        if (known == parts.end())
            parts.push_back({1, one, outcome(order, false)});
        else
            ++known->count;
    }
    return parts;
}

std::vector<Part> go_or_wait(const std::vector<OrderForecast> &orders) {
    const auto go = std::size_t(std::ranges::count(orders, OrderNext::goes_to_station, &OrderForecast::next));
    std::vector<Part> parts;
    if (go > 0)
        parts.push_back({go, "goes to another station", "go to other stations"});
    if (go < orders.size())
        parts.push_back({orders.size() - go, "waits", "wait"});
    return parts;
}

bool lost_a_busy_piece(const Simulation &run, const Blueprint &floor) {
    const auto gone = [](const auto &pieces, const auto &unit) {
        return std::ranges::none_of(pieces, [&unit](const auto &piece) {
            return piece.id == unit.definition.id && piece.model == unit.definition.model;
        });
    };
    return std::ranges::any_of(run.production().products(), [&](const Product &order) {
        return (order.mover && gone(floor.movers, run.fleet().movers[*order.mover])) ||
               (order.producer && gone(floor.producers, run.production().producers()[*order.producer]));
    });
}

bool is_broken(const Simulation &run, const Blueprint &floor, Piece piece) {
    if (piece.kind == PieceKind::mover)
        return unit_of(run.fleet().movers, floor.movers[piece.index])->operator_held;
    return unit_of(run.production().producers(), floor.producers[piece.index])->blocked;
}

std::string what_comes_along(const NoteFacts &facts) {
    const auto orders = facts.orders.size();
    std::string text = "Same name, so it gets the ";
    if (orders > 0)
        text += orders == 1 ? "order and the " : "orders and the ";
    text += "counts.";
    if (facts.broken)
        text += facts.kind == PieceKind::mover ? " It has failed too." : " It is stopped too.";
    return text;
}
}

std::string short_name(std::string_view name) {
    std::vector<std::size_t> starts;
    for (std::size_t i = 0; i < name.size(); ++i)
        if ((static_cast<unsigned char>(name[i]) & 0xC0u) != 0x80u)
            starts.push_back(i);
    if (starts.size() <= longest_name)
        return std::string(name);
    return std::string(name.substr(0, starts[name_start])) + "..." +
           std::string(name.substr(starts[starts.size() - name_end]));
}

PieceNote note_about(const NoteFacts &facts) {
    const auto &orders = facts.orders;
    const bool mover = facts.kind == PieceKind::mover;
    std::string full, brief;
    if (mover && orders.size() == 1 && orders.front().next == OrderNext::next_free_mover)
        full = brief = "Delete it and another mover takes it over.";
    else if (!orders.empty()) {
        const auto parts = each_outcome(orders);
        brief = deletion(parts.size() == 1 && !facts.takes_over ? parts : go_or_wait(orders));
        full = deletion(parts.size() > most_parts ? go_or_wait(orders) : parts);
    }
    if (facts.takes_over) {
        const auto along = what_comes_along(facts) + (orders.empty() ? "" : " ");
        return {mover ? "Takes over from the deleted mover." : "Takes over from the deleted station.",
                along + full, along + brief};
    }
    if (orders.empty()) {
        const std::string detail = "It may still get an order of a piece you deleted.";
        return {"No order now.", detail, detail, false};
    }
    if (mover)
        return {"Carries an order.", full, brief};
    const auto count = orders.size();
    return {count == 1 ? "Busy with an order." : "Busy with " + std::to_string(count) + " orders.", full,
            brief};
}

std::optional<PieceNote> piece_note(const FloorDraft &draft) {
    auto orders = draft.forecast();
    if (!orders || draft.selected()->kind == PieceKind::wall)
        return std::nullopt;
    const Piece piece = *draft.selected();
    const auto &run = *draft.run();
    const auto &floor = draft.recorded();
    const bool takes_over = draft.took_name_in_run(piece);
    if (orders->empty() && !takes_over && !lost_a_busy_piece(run, floor))
        return std::nullopt;
    return note_about(
        {piece.kind, *std::move(orders), takes_over, takes_over && is_broken(run, floor, piece)});
}
}
