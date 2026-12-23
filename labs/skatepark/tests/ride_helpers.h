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

inline constexpr float rail_top = 0.4f;

inline Part rail(PartKind kind) {
    return {.kind = kind, .sizes = {{Size::length, 4}, {Size::width, 0.06f}, {Size::height, rail_top}}};
}

inline Part low_ledge() {
    return {.kind = PartKind::ledge,
            .sizes = {{Size::length, 4}, {Size::width, 1}, {Size::height, rail_top}}};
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

inline void fly_at(Ride &ride, kinetra::Vec3 place, kinetra::Vec2 heading, float speed) {
    auto state = ride.rider.state();
    const kinetra::Vec3 ahead = kinetra::at_height(heading, 0);
    state.board =
        kinetra::rolling_state_at({place, kinetra::rotation_between({1, 0, 0}, ahead)}, {0, 0, feel::stand});
    state.board.velocity = ahead * speed;
    state.air_seconds = 0.2f;
    state.travel = speed < 0 ? -1.f : 1.f;
    ride.rider.state(state);
}

}
