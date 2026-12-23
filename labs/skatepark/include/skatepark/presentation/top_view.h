#pragma once

#include "skatepark/park.h"
#include "skatepark/rider.h"
#include "skatepark/surroundings.h"

#include <kinetra/runtime/renderer.h>

namespace skatepark {

inline constexpr kinetra::Color park_surroundings{0.20f, 0.27f, 0.18f, 1};

void draw_from_above(kinetra::Renderer &renderer, const Park &park, float pixel);
void draw_around(kinetra::Renderer &renderer, const Surroundings &around, float pixel);
void draw_rider(kinetra::Renderer &renderer, const Rider &rider, kinetra::Vec2 at, float above, float pixel);

}
