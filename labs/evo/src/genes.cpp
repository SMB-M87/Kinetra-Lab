#include "evo/genes.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <cmath>

namespace evo {

bool usual(const Temperament &temperament) {
    const Temperament defaults;
    return temperament.boldness == defaults.boldness && temperament.curiosity == defaults.curiosity &&
           temperament.sociability == defaults.sociability;
}

std::vector<float> genes_of(const Body &body, const Temperament &temperament) {
    std::vector<float> genes{body.size, body.elongation, body.hue, body.pattern};
    if (!usual(temperament))
        genes.insert(genes.end(), {temperament.boldness, temperament.curiosity, temperament.sociability});
    return genes;
}

std::optional<LineGenes> genes_from(std::span<const float> genes) {
    if (genes.size() > line_gene_count)
        return std::nullopt;
    const LineGenes defaults;
    std::array<float, line_gene_count> values{defaults.body.size,
                                              defaults.body.elongation,
                                              defaults.body.hue,
                                              defaults.body.pattern,
                                              defaults.temperament.boldness,
                                              defaults.temperament.curiosity,
                                              defaults.temperament.sociability};
    std::ranges::copy(genes, values.begin());
    LineGenes read;
    read.body = {values[0], values[1], values[2], values[3]};
    read.temperament.boldness = values[4];
    read.temperament.curiosity = values[5];
    read.temperament.sociability = values[6];
    const auto within = [](float value, const float (&range)[2]) {
        return value >= range[0] && value <= range[1];
    };
    const auto &body = read.body;
    const auto &temperament = read.temperament;
    if (!within(body.size, size_range) || !within(body.elongation, elongation_range) ||
        !(body.hue >= 0 && body.hue < 1) || !(body.pattern >= 0 && body.pattern <= 1) ||
        !within(temperament.boldness, boldness_range) ||
        !(temperament.curiosity >= 0 && temperament.curiosity <= 1) ||
        !within(temperament.sociability, sociability_range))
        return std::nullopt;
    return read;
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

Temperament drifted(const Temperament &temperament, std::mt19937 &random, float drift) {
    if (drift <= 0)
        return temperament;
    const auto step = [&](float gene, float low, float high) {
        return std::clamp(gene + static_cast<float>(kinetra::standard_normal(random)) * drift, low, high);
    };
    Temperament child = temperament;
    child.boldness = step(temperament.boldness, boldness_range[0], boldness_range[1]);
    child.curiosity = step(temperament.curiosity, 0, 1);
    child.sociability = step(temperament.sociability, sociability_range[0], sociability_range[1]);
    return child;
}

} // namespace evo
