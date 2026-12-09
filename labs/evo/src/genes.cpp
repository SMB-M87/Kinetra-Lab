#include "evo/genes.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <cmath>

namespace evo {

std::array<float, body_gene_count> genes_of(const Body &body) {
    return {body.size, body.elongation, body.hue, body.pattern};
}

std::optional<Body> body_of(std::span<const float> genes) {
    if (genes.size() > body_gene_count)
        return std::nullopt;
    auto values = genes_of(Body{});
    std::ranges::copy(genes, values.begin());
    const Body body{values[0], values[1], values[2], values[3]};
    const auto within = [](float value, const float (&range)[2]) {
        return value >= range[0] && value <= range[1];
    };
    if (!within(body.size, size_range) || !within(body.elongation, elongation_range) ||
        !(body.hue >= 0 && body.hue < 1) || !(body.pattern >= 0 && body.pattern <= 1))
        return std::nullopt;
    return body;
}

BodyScale scale_of(const Body &body) {
    // At size and elongation 1 every root is exactly 1, and so is every factor.
    const float root = std::sqrt(body.size), stretch = std::sqrt(body.elongation);
    const float slower = 1 / root, length = std::sqrt(stretch);
    return {.mass = body.size * body.size,
            .kleiber = body.size * root,
            .lifetime = root,
            .speed = slower * length,
            .forward = slower * length,
            .sideways = slower / length,
            .length = stretch,
            .width = 1 / stretch};
}

Body drifted(const Body &body, std::mt19937 &random, float drift) {
    if (drift <= 0)
        return body;
    Body child = body;
    child.hue += static_cast<float>(kinetra::standard_normal(random)) * drift;
    while (child.hue < 0)
        child.hue += 1;
    while (child.hue >= 1)
        child.hue -= 1;
    const auto step = [&](float gene, float low, float high) {
        return std::clamp(gene + static_cast<float>(kinetra::standard_normal(random)) * drift, low, high);
    };
    child.pattern = step(body.pattern, 0, 1);
    child.size = step(body.size, size_range[0], size_range[1]);
    child.elongation = step(body.elongation, elongation_range[0], elongation_range[1]);
    return child;
}

} // namespace evo
