#include "skatepark/offers.h"

#include <vector>

namespace skatepark {

std::span<const Part> parts_on_offer() {
    static const std::vector<Part> offers{
        {.kind = PartKind::kicker,
         .sizes = {{Size::length, 2}, {Size::width, 2}, {Size::height, 0.5f}, {Size::crest, 1.5f}}},
        {.kind = PartKind::bank, .sizes = {{Size::length, 2}, {Size::width, 4}, {Size::height, 1}}},
        {.kind = PartKind::quarter,
         .sizes = {{Size::radius, 2}, {Size::height, 2}, {Size::width, 4}, {Size::deck, 1}}},
        {.kind = PartKind::platform, .sizes = {{Size::length, 4}, {Size::width, 4}, {Size::height, 1}}},
        {.kind = PartKind::stairs,
         .sizes = {{Size::length, 2}, {Size::width, 3}, {Size::height, 1}, {Size::steps, 6}}},
        {.kind = PartKind::ledge, .sizes = {{Size::length, 3}, {Size::width, 1}, {Size::height, 0.5f}}},
        {.kind = PartKind::pad, .sizes = {{Size::length, 2}, {Size::width, 2}, {Size::height, 0.25f}}},
        {.kind = PartKind::square_rail,
         .surface = Surface::metal,
         .sizes = {{Size::length, 3}, {Size::width, 0.06f}, {Size::height, 0.4f}}},
        {.kind = PartKind::round_rail,
         .surface = Surface::metal,
         .sizes = {{Size::length, 3}, {Size::width, 0.08f}, {Size::height, 0.4f}}},
        {.kind = PartKind::down_rail,
         .surface = Surface::metal,
         .sizes = {{Size::run, 2}, {Size::width, 0.06f}, {Size::height, 0.5f}, {Size::drop, 1}}},
        {.kind = PartKind::down_ledge,
         .sizes =
             {{Size::length, 2}, {Size::run, 2}, {Size::width, 0.5f}, {Size::height, 0.5f}, {Size::drop, 1}}},
        {.kind = PartKind::funbox,
         .sizes = {{Size::length, 3},
                   {Size::width, 6},
                   {Size::height, 1},
                   {Size::deck, 1},
                   {Size::deck_width, 2},
                   {Size::ledge_length, 6},
                   {Size::ledge_width, 0.5f},
                   {Size::ledge_height, 1.5f},
                   {Size::bench_length, 2},
                   {Size::bench_width, 1},
                   {Size::bench_height, 0.5f}}},
        {.kind = PartKind::speed_bump,
         .sizes = {{Size::length, 2.635f},
                   {Size::width, 0.9f},
                   {Size::height, 1.116f},
                   {Size::radius, 0.9f},
                   {Size::crest_radius, 0.45f}}},
        {.kind = PartKind::bowl,
         .sizes = {{Size::length, 12},
                   {Size::width, 8},
                   {Size::height, 2},
                   {Size::radius, 1.5f},
                   {Size::basin_length, 7},
                   {Size::basin_width, 3}}},
        {.kind = PartKind::ground,
         .surface = Surface::asphalt,
         .sizes = {{Size::length, 10}, {Size::width, 10}}}};
    return offers;
}

}
