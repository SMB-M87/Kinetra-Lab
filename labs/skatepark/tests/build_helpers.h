#pragma once

#include "skatepark/builder.h"
#include "skatepark/offers.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <array>
#include <random>
#include <vector>

namespace skatepark::testing {

inline Part wide_ground() {
    return {.kind = PartKind::ground,
            .surface = Surface::asphalt,
            .sizes = {{Size::length, 40}, {Size::width, 40}}};
}

inline Part offered(PartKind kind) {
    return *std::ranges::find(parts_on_offer(), kind, &Part::kind);
}

inline std::vector<Part> choices() {
    return {
        {.kind = PartKind::platform, .sizes = {{Size::length, 6}, {Size::width, 6}, {Size::height, 1}}},
        {.kind = PartKind::platform, .sizes = {{Size::length, 4}, {Size::width, 4}, {Size::height, 1}}},
        {.kind = PartKind::bank,
         .sizes = {{Size::length, 2}, {Size::width, 4}, {Size::height, 1}, {Size::deck, 1}}},
        {.kind = PartKind::stairs,
         .sizes = {{Size::length, 2}, {Size::width, 3}, {Size::height, 1}, {Size::steps, 6}}},
        {.kind = PartKind::down_rail,
         .surface = Surface::metal,
         .sizes = {{Size::run, 2}, {Size::width, 0.06f}, {Size::height, 0.5f}, {Size::drop, 1}}},
        {.kind = PartKind::down_ledge,
         .sizes =
             {{Size::length, 2}, {Size::run, 2}, {Size::width, 0.5f}, {Size::height, 0.5f}, {Size::drop, 1}}},
        {.kind = PartKind::pad, .sizes = {{Size::length, 2}, {Size::width, 2}, {Size::height, 0.25f}}},
        {.kind = PartKind::ledge, .sizes = {{Size::length, 2}, {Size::width, 0.5f}, {Size::height, 0.5f}}},
        {.kind = PartKind::round_rail,
         .surface = Surface::metal,
         .sizes = {{Size::length, 3}, {Size::width, 0.08f}, {Size::height, 0.4f}}},
        {.kind = PartKind::quarter,
         .sizes = {{Size::radius, 2}, {Size::height, 1.5f}, {Size::width, 4}, {Size::deck, 1}}},
        {.kind = PartKind::kicker,
         .sizes = {{Size::length, 2}, {Size::width, 2}, {Size::height, 0.5f}, {Size::crest, 1.5f}}}};
}

inline void random_step(Builder &builder, std::mt19937 &random) {
    constexpr float reach = 10;
    const int what = kinetra::uniform_index(random, 10);
    const float x = kinetra::uniform_between(random, -reach, reach);
    const float y = kinetra::uniform_between(random, -reach, reach);
    const auto kinds = choices();
    auto part =
        kinds[static_cast<std::size_t>(kinetra::uniform_index(random, static_cast<int>(kinds.size())))];
    part.turn = kinetra::uniform_index(random, turns);
    const int others = static_cast<int>(builder.park().size()) - 1;
    const auto chosen = others > 0 ? static_cast<std::size_t>(1 + kinetra::uniform_index(random, others)) : 0;
    if (what < 6 || chosen == 0) {
        part.place = {x, y};
        if (part.sizes[Size::drop] > 0 && chosen != 0) {
            const auto &below = builder.park()[chosen];
            part.turn = below.turn;
            part.place = below.place;
        }
        builder.place(part);
    } else if (what < 8)
        builder.move(chosen, {x, y});
    else if (what < 9)
        builder.turn(chosen, 1 + kinetra::uniform_index(random, turns - 1));
    else
        builder.remove(chosen);
}

inline Builder random_builder(unsigned seed, int steps) {
    std::mt19937 random{seed};
    Builder builder({wide_ground()});
    for (int step = 0; step < steps; ++step)
        random_step(builder, random);
    return builder;
}

}
