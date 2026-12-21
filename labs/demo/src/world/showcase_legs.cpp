#include "demo/world/showcase_legs.h"

namespace demo {

void ShowcaseLegs::begin(float dt, std::span<const Agent> agents) {
    commanded_.clear();
    for (std::size_t i = 0; i < agents.size(); ++i) {
        Leg &leg = legs_[i];
        if (agents[i].holding()) {
            leg.released = false;
            leg.held += dt;
        } else {
            leg.held = 0;
        }
    }
}
}
