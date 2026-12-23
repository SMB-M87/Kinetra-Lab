#pragma once

#include <kinetra/runtime/surface.h>

#include <memory>

namespace kinetra {
class RgbaImage;
}

namespace skatepark {

enum class Art { ribbon, sunburst, bowl, chevrons, board, disc, wax, worn_paint, blocks, count };

struct Canvas {
    int left, top, width, height;
};

inline constexpr int mural_pixels = 1024;

Canvas canvas(Art art);
kinetra::Color painted(Art art, kinetra::Vec2 at);
std::shared_ptr<const kinetra::RgbaImage> mural_image();
kinetra::Mural mural(Art art, kinetra::Vec3 center, kinetra::Vec3 across, kinetra::Vec3 up, float depth);

}
