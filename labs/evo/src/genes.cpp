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
    const auto positive = [](float value) { return std::isfinite(value) && value > 0; };
    if (!positive(body.size) || !positive(body.elongation) || !(body.hue >= 0 && body.hue < 1) ||
        !(body.pattern >= 0 && body.pattern <= 1))
        return std::nullopt;
    return body;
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
    child.pattern =
        std::clamp(body.pattern + static_cast<float>(kinetra::standard_normal(random)) * drift, 0.f, 1.f);
    return child;
}

} // namespace evo
