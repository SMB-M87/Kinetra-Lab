#include "demo/world/terrain.h"

#include <kinetra/simulation/random.h>

#include <random>

namespace demo {
bool Terrain::blocked(const kinetra::Body &body) const {
    const auto area = kinetra::bounds(body);
    if (!cache_.within(area))
        return true;
    const auto chunks = cache_.range(area);
    for (int x = chunks.first.x; x <= chunks.last.x; ++x)
        for (int y = chunks.first.y; y <= chunks.last.y; ++y)
            for (const auto &obstacle : generate({x, y}))
                if (kinetra::collide(body, obstacle))
                    return true;
    return false;
}

bool Terrain::update(kinetra::Aabb view, int margin) {
    const bool changed =
        cache_.update(view, margin, [this](Coordinate coordinate) { return generate(coordinate); });
    view_.emplace(view, margin);
    return changed;
}

std::vector<kinetra::Body> Terrain::generate(Coordinate coordinate) const {
    using namespace kinetra;
    std::seed_seq sequence{seed_, std::uint32_t(coordinate.x), std::uint32_t(coordinate.y)};
    std::mt19937 random(sequence);
    const auto unit = [&]() { return uniform_unit(random); };
    const int count = 5 + int(random() % 5);
    const Vec2 corner = area(coordinate).min;
    std::vector<Body> result;
    for (int i = 0; i < count; ++i) {
        Body body;
        body.motion = Motion::fixed;
        body.shape = random() % 2 ? Shape::box : Shape::circle;
        body.position = {corner.x + 4 + unit() * 24, corner.y + 4 + unit() * 24};
        body.half_extents = {0.6f + unit() * 1.8f, 0.6f + unit() * 1.8f};
        body.radius = 0.7f + unit() * 1.7f;
        body.angle = unit() * 6.28318530718f;
        body.friction = 0;
        body.restitution = 0.8f;
        const Aabb area = bounds(body);
        if (area.min.x <= 32 && area.max.x >= -32 && area.min.y <= 19 && area.max.y >= -19)
            continue;
        bool overlaps = false;
        for (const auto &other : result)
            if (collide(body, other)) {
                overlaps = true;
                break;
            }
        if (!overlaps)
            result.push_back(body);
    }
    return result;
}
} // namespace demo
