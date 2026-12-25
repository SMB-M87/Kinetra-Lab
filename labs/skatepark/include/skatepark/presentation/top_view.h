#pragma once

#include "skatepark/park.h"
#include "skatepark/rider.h"
#include "skatepark/surroundings.h"

#include <kinetra/runtime/renderer.h>

namespace skatepark {

inline constexpr kinetra::Color park_surroundings{0.20f, 0.27f, 0.18f, 1};

void draw_from_above(kinetra::Renderer &renderer, const Park &park, float pixel);
void draw_around(kinetra::Renderer &renderer, const Surroundings &around, float pixel);
inline constexpr kinetra::Color player_color{0.98f, 0.45f, 0.12f}, others_color{0.25f, 0.75f, 0.98f};

void draw_rider(kinetra::Renderer &renderer, const Rider &rider, kinetra::Vec2 at, float above, float pixel,
                kinetra::Color color = player_color);

}
