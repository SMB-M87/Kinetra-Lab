#pragma once

#include "skatepark/pieces.h"
#include "skatepark/rider.h"

#include <algorithm>
#include <cmath>

namespace skatepark::testing {

inline Part ground(float length = 60, float width = 60) {
    return {.kind = PartKind::ground,
            .surface = Surface::asphalt,
            .sizes = {{Size::length, length}, {Size::width, width}}};
}

struct Ride {
    explicit Ride(const Park &park, const Spot &start = {}, float help = feel::help)
        : place(park_scene(park)), rider(place.scene, start, help) {}

    void roll(float along) {
        auto state = rider.state();
        state.board.velocity = state.board.forward() * along;
        rider.state(state);
    }
    void go(float seconds, const RideControls &controls = {}) {
        const long steps = std::lround(seconds * static_cast<float>(feel::ticks_per_second));
        highest = fastest = 0;
        for (long i = 0; i < steps; ++i) {
            rider.step(place.scene, controls);
            highest = std::max(highest, rider.height());
            fastest = std::max(fastest, rider.speed());
        }
    }
    void push_once(float roll_on = 0) {
        go(feel::push_seconds, {.direction = {0, 1}});
        go(roll_on);
    }
    kinetra::Vec2 at() const {
        const auto position = rider.state().board.pose().position;
        return {position.x, position.y};
    }

    ParkScene place;
    Rider rider;
    float highest{}, fastest{};
};

}
