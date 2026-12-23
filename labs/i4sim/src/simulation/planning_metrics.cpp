#include "i4sim/simulation/planning_metrics.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace i4sim {
using namespace kinetra;
namespace {
constexpr ProgressSample always_waiting{.position = {}, .destination = {}, .expects_progress = true};

WaitCause end_of_chain(const Simulation &simulation, std::size_t mover) {
    const auto &m = simulation.fleet().movers[mover];
    if (m.operator_held)
        return WaitCause::seal;
    if (m.moving())
        return WaitCause::congestion;
    if (!m.product || m.lifecycle == MoverLifecycle::unreachable)
        return WaitCause::seal;
    const auto &products = simulation.production().products();
    const bool processing = std::ranges::any_of(products, [&](const Product &product) {
        return product.id == *m.product && product.state == ProductState::processing;
    });
    return processing ? WaitCause::processing : WaitCause::turn;
}
}

std::vector<WaitCause> wait_causes(const Simulation &simulation, const WaitForGraph &graph,
                                   std::span<const std::vector<std::size_t>> cycles) {
    std::vector<WaitCause> causes(graph.agents(), WaitCause::unnamed);
    std::vector<bool> waits(graph.agents());
    for (const auto &wait : graph.waits())
        waits[wait.from] = true;
    for (const auto &wait : graph.waits())
        if (!waits[wait.to])
            causes[wait.from] = std::max(causes[wait.from], end_of_chain(simulation, wait.to));
    for (const auto &cycle : cycles)
        for (const auto mover : cycle)
            causes[mover] = WaitCause::cycle;
    for (bool changed = true; changed;) {
        changed = false;
        for (const auto &wait : graph.waits())
            if (causes[wait.to] > causes[wait.from]) {
                causes[wait.from] = causes[wait.to];
                changed = true;
            }
    }
    return causes;
}

void PlanningMetrics::Episodes::close(const Simulation &simulation, double now,
                                      const PlanningLimits &limits) {
    const auto progressed = [&](const Member &member) {
        const auto &mover = simulation.fleet().movers[member.mover];
        return !mover.moving() || mover.operator_held || mover.destination != member.destination ||
               distance(mover.body.position, member.position) > limits.progress_distance;
    };
    std::erase_if(open, [&](const Episode &episode) {
        if (std::ranges::none_of(episode.members, progressed))
            return false;
        const double seconds = now - episode.since;
        ++closed.found;
        closed.late += seconds > limits.resolved_seconds ? 1 : 0;
        closed.longest_seconds = std::max(closed.longest_seconds, seconds);
        return true;
    });
}

void PlanningMetrics::Episodes::add(const Simulation &simulation, std::size_t end,
                                    std::span<const std::size_t> movers, double now) {
    Episode episode{end, {}, now};
    for (const auto id : movers) {
        const auto &mover = simulation.fleet().movers[id];
        episode.members.push_back({id, mover.body.position, mover.destination});
    }
    open.push_back(std::move(episode));
}

StandstillCount PlanningMetrics::Episodes::count(double now, const PlanningLimits &limits) const {
    auto result = closed;
    for (const auto &episode : open) {
        const double seconds = now - episode.since;
        ++result.found;
        result.late += seconds > limits.resolved_seconds ? 1 : 0;
        result.longest_seconds = std::max(result.longest_seconds, seconds);
    }
    return result;
}

PlanningMetrics::PlanningMetrics(PlanningLimits limits) : limits_(limits) {
    if (!std::isfinite(limits.progress_distance) || !(limits.progress_distance > 0) ||
        !std::isfinite(limits.resolved_seconds) || !(limits.resolved_seconds > 0))
        throw std::invalid_argument("Invalid planning limits");
}

void PlanningMetrics::start(const Simulation &simulation, const ProgressWindows &waiting) {
    const auto &movers = simulation.fleet().movers;
    *this = PlanningMetrics(limits_);
    now_ = simulation.time();
    clock_.emplace(waiting.settings());
    clock_->observe(std::array{always_waiting}, 0);
    clock_->observe(std::array{always_waiting}, now_);
    tracks_.resize(movers.size());
    for (std::size_t i = 0; i < movers.size(); ++i) {
        tracks_[i].waiting_windows = i < waiting.agents() ? waiting.waiting_windows(i) : 0;
        tracks_[i].distance = movers[i].distance;
    }
}

void PlanningMetrics::observe(const Simulation &simulation, const ProgressWindows &waiting) {
    if (tracks_.size() != simulation.fleet().movers.size() || waiting.agents() != tracks_.size())
        throw std::invalid_argument("PlanningMetrics observes the simulation it started with");
    now_ = simulation.time();
    cycles_.close(simulation, now_, limits_);
    seals_.close(simulation, now_, limits_);
    const auto graph = simulation.wait_graph();
    std::vector<WaitCause> causes;
    if (!graph.waits().empty()) {
        const auto cycles = graph.cycles();
        causes = wait_causes(simulation, graph, cycles);
        for (const auto &cycle : cycles) {
            const bool known = std::ranges::any_of(cycles_.open, [&](const Episode &episode) {
                return std::ranges::any_of(episode.members, [&](const Member &member) {
                    return std::ranges::binary_search(cycle, member.mover);
                });
            });
            if (!known)
                cycles_.add(simulation, cycle.front(), cycle, now_);
        }
        std::vector<bool> waits(graph.agents());
        for (const auto &wait : graph.waits())
            waits[wait.from] = true;
        for (std::size_t end = 0; end < waits.size(); ++end) {
            const bool known =
                std::ranges::any_of(seals_.open, [&](const Episode &episode) { return episode.end == end; });
            if (waits[end] || known)
                continue;
            std::vector<std::size_t> waiters;
            for (const auto &wait : graph.waits())
                if (wait.to == end)
                    waiters.push_back(wait.from);
            if (!waiters.empty() && end_of_chain(simulation, end) == WaitCause::seal)
                seals_.add(simulation, end, waiters, now_);
        }
    }
    observe_waiting(waiting, causes);
    observe_travel(simulation);
}

void PlanningMetrics::observe_waiting(const ProgressWindows &waiting, std::span<const WaitCause> causes) {
    const double window = waiting.settings().window;
    const auto windows = clock_->total_waiting_windows();
    clock_->observe(std::array{always_waiting}, now_);
    const bool closed = clock_->total_waiting_windows() != windows;
    if (!closed && causes.empty())
        return;
    for (std::size_t i = 0; i < tracks_.size(); ++i) {
        auto &track = tracks_[i];
        if (!causes.empty())
            ++track.ticks[std::size_t(causes[i])];
        if (!closed)
            continue;
        if (waiting.waiting_windows(i) != track.waiting_windows) {
            const auto most = std::max_element(track.ticks.begin() + 1, track.ticks.end());
            waiting_[*most > 0 ? std::size_t(most - track.ticks.begin()) : 0] += window;
            ++track.standing_windows;
        } else {
            track.standing_windows = 0;
        }
        track.waiting_windows = waiting.waiting_windows(i);
        longest_standstill_ = std::max(longest_standstill_, double(track.standing_windows) * window);
        track.ticks = {};
    }
}

void PlanningMetrics::observe_travel(const Simulation &simulation) {
    const auto &movers = simulation.fleet().movers;
    loaded_.assign(movers.size(), false);
    for (const auto &product : simulation.production().products())
        if (product.mover && product.step > 0)
            loaded_[*product.mover] = true;
    for (std::size_t i = 0; i < movers.size(); ++i) {
        if (!loaded_[i])
            empty_travel_ += movers[i].distance - tracks_[i].distance;
        tracks_[i].distance = movers[i].distance;
    }
}
}
