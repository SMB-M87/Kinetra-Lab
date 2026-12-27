#pragma once

#include "evo/presentation/births_deaths.h"

#include <doctest/doctest.h>

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/simulation/math.h>

#include <algorithm>
#include <array>
#include <string_view>

namespace evo::testing {

struct DeathTold {
    Cause cause;
    std::string_view card, empty_card;
    LifeEnd end;
    kinetra::Color color;
    kinetra::Glyph glyph;
};

inline constexpr std::array<DeathTold, 3> deaths_told{{
    {Cause::starved,
     "evo.object.body_starved",
     "evo.object.empty_body_starved",
     LifeEnd::starved,
     {0.72f, 0.77f, 0.85f},
     {0b00000, 0b01110, 0b10001, 0b10001, 0b10001, 0b01110, 0b00000}},
    {Cause::aged,
     "evo.object.body_aged",
     "evo.object.empty_body_aged",
     LifeEnd::aged,
     {0.55f, 0.72f, 0.95f},
     {0b11111, 0b10001, 0b01010, 0b00100, 0b01010, 0b10001, 0b11111}},
    {Cause::caught,
     "evo.object.body_caught",
     "evo.object.empty_body_caught",
     LifeEnd::caught,
     {1, 0.45f, 0.40f},
     {0b00101, 0b00101, 0b01010, 0b01010, 0b10100, 0b10100, 0b00000}},
}};

inline const DeathTold &told(Cause cause) {
    const auto found = std::ranges::find(deaths_told, cause, &DeathTold::cause);
    REQUIRE(found != deaths_told.end());
    return *found;
}

}
