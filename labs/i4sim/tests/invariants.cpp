#include "i4sim/testing/invariants.h"

#include <kinetra/simulation/math.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace i4sim::test {
namespace {
std::string text(kinetra::Vec2 v) {
    std::ostringstream out;
    out << '(' << v.x << ", " << v.y << ')';
    return out.str();
}

bool connected(const detail::FloorPlan &floor, kinetra::Vec2 from, kinetra::Vec2 to) {
    const auto &grid = floor.grid();
    const auto inside = floor.closed_aisles_at(from);
    const int start = grid.cell(from), end = grid.cell(to), width = grid.width();
    std::vector<bool> seen(std::size_t(width) * std::size_t(grid.height()), false);
    std::vector<int> open{start};
    while (!open.empty()) {
        const int cell = open.back();
        open.pop_back();
        if (cell == end)
            return true;
        const int column = cell % width, row = cell / width;
        for (int y = std::max(row - 1, 0); y <= std::min(row + 1, grid.height() - 1); ++y)
            for (int x = std::max(column - 1, 0); x <= std::min(column + 1, width - 1); ++x) {
                const int next = y * width + x;
                if (seen[std::size_t(next)] || grid.blocked(next) || floor.closed_for(next, inside) ||
                    grid.blocked(row * width + x) || grid.blocked(y * width + column))
                    continue;
                seen[std::size_t(next)] = true;
                open.push_back(next);
            }
    }
    return false;
}

std::string cannot_be_brought(const Simulation &run, const Producer &station, const Product &order) {
    const auto &movers = run.fleet().movers;
    const auto &floor = run.floor_plan();
    const auto stop = floor.processing_goal(station.definition.processing_position);
    if (!order.mover)
        return "has no mover";
    if (station.product == order.id || std::ranges::all_of(movers, &Mover::operator_held))
        return {};
    if (movers[*order.mover].operator_held)
        return "has a mover that failed";
    if (!connected(floor, movers[*order.mover].body.position, stop))
        return "has a mover that is cut off from it";
    if (std::ranges::any_of(movers, [&](const Mover &mover) {
            const auto apart = mover.body.position - stop;
            const auto needed =
                movers[*order.mover].body.half_extents + mover.body.half_extents + floor.clearance();
            const float rounding = floor.same_point();
            return mover.operator_held && std::abs(apart.x) + rounding < needed.x &&
                   std::abs(apart.y) + rounding < needed.y;
        }))
        return "waits for a stop where a failed mover stands";
    return {};
}
}

std::string_view invariant_name(Invariant invariant) {
    switch (invariant) {
    case Invariant::overlap:
        return "overlap";
    case Invariant::motion:
        return "motion";
    case Invariant::conservation:
        return "conservation";
    }
    return "unknown";
}

InvariantChecker::InvariantChecker(const MotionSettings &expected, kinetra::Vec2 floor)
    : safety_stop_(safety_stop_on(expected)), speed_(speed_per_step(expected)),
      acceleration_(acceleration_limit_per_step(expected)), floor_(floor) {
    if (!(floor.x > 0) || !(floor.y > 0) || !kinetra::finite(floor))
        throw std::invalid_argument("InvariantChecker needs a floor of positive size");
    const float far = std::max(floor.x, floor.y);
    const double carry = double(std::nextafter(far, std::numeric_limits<float>::infinity()) - far);
    top_speed_ = double(speed_) * (1 + limit_tolerance) + carry;
    top_acceleration_ = double(acceleration_) * (1 + limit_tolerance);
}

std::uint64_t InvariantChecker::violations() const {
    std::uint64_t total = 0;
    for (const auto count : counts_)
        total += count;
    return total;
}

void InvariantChecker::observe(const Simulation &simulation) {
    check_overlap(simulation);
    check_motion(simulation);
    check_conservation(simulation);
}

void InvariantChecker::violate(Invariant invariant, std::uint64_t tick, std::uint64_t count,
                               const std::string &what) {
    counts_[std::size_t(invariant)] += count;
    if (first_tick_)
        return;
    first_tick_ = tick;
    first_ = std::string(invariant_name(invariant)) + " at tick " + std::to_string(tick) + ": " + what;
}

void InvariantChecker::check_overlap(const Simulation &simulation) {
    const auto contact_ticks = simulation.motion().contact_ticks();
    const auto touching = contact_ticks - contact_ticks_;
    contact_ticks_ = contact_ticks;
    if (touching > 0)
        violate(Invariant::overlap, simulation.ticks(), touching,
                std::to_string(touching) + (touching == 1 ? " pair" : " pairs") +
                    (safety_stop_ ? " touching with SAFETY STOP on" : " touching under the guarantee"));
}

void InvariantChecker::check_motion(const Simulation &simulation) {
    const auto &movers = simulation.fleet().movers;
    for (std::size_t i = 0; i < movers.size(); ++i) {
        const auto &body = movers[i].body;
        const bool steered = !movers[i].contacting;
        std::string what;
        if (!kinetra::finite(body.position) || !kinetra::finite(body.velocity) ||
            !kinetra::finite(body.acceleration))
            what = "not finite";
        else if (body.position.x < 0 || body.position.y < 0 || body.position.x > floor_.x ||
                 body.position.y > floor_.y)
            what = "off the floor at " + text(body.position);
        else if (steered && double(kinetra::length(body.velocity)) > top_speed_)
            what =
                "speed " + std::to_string(kinetra::length(body.velocity) / speed_) + " times the top speed";
        else if (steered && double(kinetra::length(body.acceleration)) > top_acceleration_)
            what = "acceleration " + std::to_string(kinetra::length(body.acceleration) / acceleration_) +
                   " times the limit";
        if (!what.empty())
            violate(Invariant::motion, simulation.ticks(), 1, "mover " + std::to_string(i) + " " + what);
    }
}

void InvariantChecker::check_conservation(const Simulation &simulation) {
    const auto &production = simulation.production();
    const auto &products = production.products();
    const auto &completed = production.completed_products();
    const auto &movers = simulation.fleet().movers;
    const auto &producers = production.producers();
    const auto tick = simulation.ticks();
    if (opened_ == 0 && !completed.empty())
        opened_ = std::ranges::max(completed, {}, &Product::id).id;
    open_.clear();
    for (std::size_t p = 0; p < products.size(); ++p) {
        open_.emplace_back(products[p].id, p);
        opened_ = std::max(opened_, products[p].id);
    }
    std::sort(open_.begin(), open_.end());
    const auto fault = [&]() -> std::string {
        for (std::size_t p = 1; p < open_.size(); ++p)
            if (open_[p].first == open_[p - 1].first)
                return "product " + std::to_string(open_[p].first) + " is open twice";
        if (production.completed() != completed.size())
            return std::to_string(production.completed()) + " completed, but " +
                   std::to_string(completed.size()) + " completed products";
        if (products.size() + completed.size() != opened_)
            return std::to_string(products.size()) + " open and " + std::to_string(completed.size()) +
                   " completed products of " + std::to_string(opened_) + " opened";
        const auto find = [&](std::uint64_t id) -> const Product * {
            const auto match = std::lower_bound(open_.begin(), open_.end(), std::pair{id, std::size_t{0}});
            return match != open_.end() && match->first == id ? &products[match->second] : nullptr;
        };
        for (std::size_t m = 0; m < movers.size(); ++m) {
            if (!movers[m].product)
                continue;
            const auto *product = find(*movers[m].product);
            if (!product || product->mover != m)
                return "mover " + std::to_string(m) + " carries product " +
                       std::to_string(*movers[m].product) + ", which does not name it";
        }
        for (const auto &product : products)
            if (product.mover &&
                (*product.mover >= movers.size() || movers[*product.mover].product != product.id))
                return "product " + std::to_string(product.id) + " names a mover that does not carry it";
        queued_.assign(products.size(), false);
        for (std::size_t q = 0; q < producers.size(); ++q) {
            const auto assigned = [&](std::uint64_t id) {
                const auto *product = find(id);
                return product && product->producer == q;
            };
            if (producers[q].product && !assigned(*producers[q].product))
                return "producer " + std::to_string(q) + " processes product " +
                       std::to_string(*producers[q].product) + ", which is not open there";
            for (const auto id : producers[q].queue) {
                if (const auto *open = find(id); open && !simulation.floor_changes().empty())
                    if (const auto why = cannot_be_brought(simulation, producers[q], *open); !why.empty())
                        return "on a changed floor producer " + std::to_string(q) + " queues product " +
                               std::to_string(id) + ", which " + why;
                if (!assigned(id))
                    return "producer " + std::to_string(q) + " queues product " + std::to_string(id) +
                           ", which is not open there";
                const auto index = std::size_t(find(id) - products.data());
                if (queued_[index])
                    return "product " + std::to_string(id) + " is queued twice";
                queued_[index] = true;
            }
        }
        return {};
    }();
    if (!fault.empty())
        violate(Invariant::conservation, tick, 1, fault);
}
}
