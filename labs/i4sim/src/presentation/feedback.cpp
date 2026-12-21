#include "i4sim/presentation/detail/feedback.h"

#include <algorithm>

namespace i4sim {
Feedback::MoverState Feedback::state_of(const Simulation &simulation, std::size_t mover) {
    return {.stalled = simulation.stalls().details(mover).has_value(),
            .failed = simulation.fleet().movers[mover].operator_held};
}

void Feedback::clear() {
    *this = {};
}

void Feedback::start(const Simulation &simulation, std::uint64_t generation) {
    clear();
    generation_ = generation;
    seen_ticks_ = simulation.ticks();
    seen_orders_ = simulation.production().completed_products().size();
    seen_movers_.reserve(simulation.fleet().movers.size());
    for (std::size_t mover = 0; mover < simulation.fleet().movers.size(); ++mover)
        seen_movers_.push_back(state_of(simulation, mover));
}

void Feedback::ring(std::size_t mover, FeedbackMoment moment) {
    std::shift_left(rings_.begin(), rings_.end(), 1);
    auto &newest = rings_.back();
    newest.mover = mover;
    newest.moment = moment;
    newest.pulse.trigger();
}

void Feedback::observe(const Simulation &simulation) {
    seen_ticks_ = simulation.ticks();
    const auto &orders = simulation.production().completed_products();
    for (; seen_orders_ < orders.size(); ++seen_orders_)
        if (const auto mover = orders[seen_orders_].mover)
            ring(*mover, FeedbackMoment::order_done);
    for (std::size_t mover = 0; mover < seen_movers_.size(); ++mover) {
        const auto before = seen_movers_[mover], now = state_of(simulation, mover);
        seen_movers_[mover] = now;
        if ((now.stalled && !before.stalled) || (now.failed && !before.failed))
            ring(mover, FeedbackMoment::blocked);
        else if (before.blocked() && !now.blocked())
            ring(mover, FeedbackMoment::freed);
    }
}

void Feedback::advance(double elapsed, const Simulation &simulation, std::uint64_t generation) {
    if (generation_ != generation || simulation.ticks() < seen_ticks_ ||
        simulation.fleet().movers.size() != seen_movers_.size()) {
        start(simulation, generation);
        return;
    }
    for (auto &shown : rings_)
        shown.pulse.advance(elapsed);
    observe(simulation);
}
}
