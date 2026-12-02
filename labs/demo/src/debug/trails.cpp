#include "demo/debug/trails.h"

#include "demo/simulation.h"

#include <algorithm>
#include <utility>

namespace demo {

void AidTrails::update(kinetra::AidedBodies aids, const Simulation &simulation, double time,
                       const std::function<kinetra::Vec2(kinetra::BodyHandle)> &drawn) {
    if (aids == kinetra::AidedBodies::none) {
        trails_.clear();
        return;
    }
    // The bodies aided in this frame, by the key that survives a new arrangement.
    std::vector<Kept> aided;
    const auto selected = simulation.selected_body();
    for (const auto &agent : simulation.population().agents())
        if (aids == kinetra::AidedBodies::all ? agent.active() : selected && agent.body() == *selected)
            aided.push_back({agent.home(), agent.body(), kinetra::Trail{seconds_}});
    if (aids == kinetra::AidedBodies::all)
        aided.push_back({std::nullopt, simulation.bodies().player(), kinetra::Trail{seconds_}});
    for (auto &kept : aided) {
        const auto same = std::find_if(trails_.begin(), trails_.end(), [&](const Kept &old) {
            return old.home.has_value() == kept.home.has_value() &&
                   (!kept.home || length(*old.home - *kept.home) < 0.001f);
        });
        if (same != trails_.end())
            kept.trail = std::move(same->trail);
        // A frame whose share of the next tick is smaller than the last one's, after a
        // backlog was dropped, keeps the trail's time from going back.
        const auto times = kept.trail.times();
        kept.trail.add(times.empty() ? time : std::max(time, times.back()), drawn(kept.body));
    }
    trails_ = std::move(aided);
}

const kinetra::Trail *AidTrails::find(kinetra::BodyHandle body) const {
    for (const auto &kept : trails_)
        if (kept.body == body)
            return &kept.trail;
    return nullptr;
}

} // namespace demo
