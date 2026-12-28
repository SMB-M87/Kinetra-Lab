#pragma once

#include "ride_helpers.h"

#include "skatepark/riders.h"

#include <kinetra/simulation/random.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <utility>
#include <vector>

namespace skatepark::testing {

inline constexpr float longest_stay = 5, same_place = 1;

inline kinetra::Vec2 place_of(const Rider &rider) {
    const auto at = rider.state().board.pose().position;
    return {at.x, at.y};
}

struct Watch {
    Watch(Park ridden, std::size_t count, std::uint32_t seed)
        : park(std::move(ridden)), riders(park, count, seed) {
        for (std::size_t i = 0; i < riders.count(); ++i)
            stays.push_back({place_of(riders.rider(i)), 0});
    }

    void go(int seconds) {
        for (int tick = 0; tick < seconds * feel::ticks_per_second; ++tick) {
            riders.step();
            for (std::size_t i = 0; i < riders.count(); ++i) {
                const auto here = place_of(riders.rider(i));
                on_the_grass += touches_the_grass(riders.rider(i)) ? 1 : 0;
                auto &stay = stays[i];
                stay.seconds += feel::tick_seconds;
                if (kinetra::distance(here, stay.place) > same_place) {
                    stay = {here, 0};
                    trail.push_back(here);
                }
                longest = std::max(longest, stay.seconds);
                for (std::size_t other = 0; other < i; ++other)
                    nearest = std::min(nearest, kinetra::distance(here, place_of(riders.rider(other))));
            }
        }
    }

    bool touches_the_grass(const Rider &rider) const {
        return std::ranges::any_of(rider.state().board.wheels, [this](const auto &wheel) {
            return wheel && std::ranges::find(built.land, wheel->solid) != built.land.end();
        });
    }

    std::uint64_t falls() const {
        std::uint64_t all = 0;
        for (std::size_t i = 0; i < riders.count(); ++i)
            all += riders.rider(i).state().falls;
        return all;
    }

    std::uint64_t rides(PartKind kind) const {
        std::uint64_t all = 0;
        for (std::size_t i = 0; i < riders.count(); ++i)
            for (std::size_t part = 0; part < park.size(); ++part)
                if (park[part].kind == kind)
                    all += riders.rides(i)[part];
        return all;
    }

    bool crossed(PartKind kind) const {
        return std::ranges::any_of(park, [this, kind](const Part &part) {
            const auto box = park_extent({part});
            return part.kind == kind && std::ranges::any_of(trail, [&box](kinetra::Vec2 place) {
                       return place.x > box.min.x && place.y > box.min.y && place.x < box.max.x &&
                              place.y < box.max.y;
                   });
        });
    }

    void check_ride() const {
        check_ride_whatever_the_stays();
        CHECK(longest <= longest_stay);
    }

    void check_ride_whatever_the_stays() const {
        CHECK(falls() == 0);
        CHECK(nearest >= 2 * Riders::room);
        CHECK(on_the_grass == 0);
    }

    struct Stay {
        kinetra::Vec2 place;
        float seconds;
    };

    Park park;
    ParkScene built{park_scene(park)};
    Riders riders;
    std::vector<Stay> stays{};
    std::vector<kinetra::Vec2> trail{};
    float nearest{std::numeric_limits<float>::max()}, longest{};
    int on_the_grass{};
};

inline std::uint32_t parts_ridden(const Watch &watch, std::size_t rider) {
    std::uint32_t over_parts = 0;
    for (std::size_t part = 0; part < watch.park.size(); ++part)
        if (watch.park[part].kind != PartKind::ground)
            over_parts += watch.riders.rides(rider)[part];
    return over_parts;
}

inline std::size_t riders_without_a_part(const Watch &watch) {
    std::size_t without = 0;
    for (std::size_t rider = 0; rider < watch.riders.count(); ++rider)
        if (parts_ridden(watch, rider) == 0)
            ++without;
    return without;
}

inline Park small_park() {
    return {ground(26, 20),
            {.kind = PartKind::kicker,
             .surface = Surface::wood,
             .place = {-4, 3},
             .sizes = {{Size::length, 3}, {Size::width, 3}, {Size::height, 0.4f}, {Size::crest, 1.5f}}},
            {.kind = PartKind::pad,
             .place = {5, -3},
             .turn = 1,
             .sizes = {{Size::length, 2}, {Size::width, 2}, {Size::height, 0.2f}}}};
}

inline Park bump_aslant(float side) {
    return {ground(side, side),
            {.kind = PartKind::speed_bump,
             .turn = 1,
             .sizes = {{Size::length, 1},
                       {Size::width, 6},
                       {Size::height, 0.1f},
                       {Size::radius, 1},
                       {Size::crest_radius, 0.1f}}}};
}

inline Park one_pad() {
    return {
        ground(16, 16),
        {.kind = PartKind::pad, .sizes = {{Size::length, 2.5f}, {Size::width, 2.5f}, {Size::height, 0.2f}}}};
}

inline Park random_park(std::uint32_t seed, int parts, float side = 34) {
    std::mt19937 random(seed);
    Park park{ground(side, side)};
    for (int tries = 0; tries < 4000 && static_cast<int>(park.size()) <= parts; ++tries) {
        Part part{
            .kind = static_cast<PartKind>(kinetra::uniform_index(random, static_cast<int>(PartKind::count)))};
        if (part.kind == PartKind::ground || part.kind == PartKind::terrain)
            continue;
        part.place.x = side / 2 * kinetra::uniform_signed_unit(random);
        part.place.y = side / 2 * kinetra::uniform_signed_unit(random);
        part.turn = kinetra::uniform_index(random, turns);
        for (const auto &limit : size_limits(part.kind)) {
            const float share = kinetra::uniform_unit(random);
            part.sizes[limit.size] = limit.minimum + (limit.maximum - limit.minimum) * share * share;
        }
        park.push_back(part);
        if (!park_problems(park).empty())
            park.pop_back();
    }
    return park;
}

}
