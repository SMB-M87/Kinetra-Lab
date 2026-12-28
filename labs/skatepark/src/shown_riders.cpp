#include "skatepark/shown_riders.h"

#include <algorithm>

namespace skatepark {

ShownRiders::ShownRiders(std::size_t riders, std::size_t shown) : riders_(riders) {
    for (std::size_t rider = 0; rider < std::min(riders, shown); ++rider)
        riders_[rider] = {true, 1};
}

void ShownRiders::advance(std::size_t wanted, std::optional<std::size_t> followed,
                          const std::vector<bool> &in_view, double elapsed) {
    const double step = elapsed / fade_seconds;
    for (auto &[shown, share] : riders_)
        share = std::clamp(share + (shown ? step : -step), 0.0, 1.0);
    const std::size_t here = count(), goal = std::min(wanted, riders_.size());
    if (here == goal) {
        waited_ = 0;
        return;
    }
    const bool leaves = here > goal;
    std::vector<std::size_t> able;
    for (std::size_t rider = 0; rider < riders_.size(); ++rider)
        if (riders_[rider].shown == leaves && rider != followed)
            able.push_back(rider);
    if (leaves)
        std::ranges::reverse(able);
    if (able.empty())
        return;
    waited_ += elapsed;
    const auto unseen =
        std::ranges::find_if(able, [&in_view](std::size_t rider) { return !in_view.at(rider); });
    if (unseen != able.end())
        riders_[*unseen] = {!leaves, leaves ? 0.0 : 1.0};
    else if (waited_ >= patience_seconds)
        riders_[able.front()].shown = !leaves;
}

std::size_t ShownRiders::count() const {
    return static_cast<std::size_t>(std::ranges::count(riders_, true, &Presence::shown));
}

bool ShownRiders::settled(std::size_t wanted) const {
    return count() == std::min(wanted, riders_.size()) &&
           std::ranges::all_of(riders_, [](const Presence &rider) { return rider.share == rider.shown; });
}

std::size_t ShownRiders::number(std::size_t rider) const {
    const auto here = all();
    return static_cast<std::size_t>(std::ranges::find(here, rider) - here.begin()) + 1;
}

std::size_t ShownRiders::next(std::size_t rider) const {
    const auto here = all();
    return here[number(rider) % here.size()];
}

std::vector<std::size_t> ShownRiders::all() const {
    std::vector<std::size_t> here;
    for (std::size_t rider = 0; rider < riders_.size(); ++rider)
        if (riders_[rider].shown)
            here.push_back(rider);
    return here;
}

}
