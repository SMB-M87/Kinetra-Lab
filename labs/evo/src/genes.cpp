#include "evo/genes.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace evo {

bool usual(const Temperament &temperament) {
    const Temperament defaults;
    return temperament.boldness == defaults.boldness && temperament.curiosity == defaults.curiosity &&
           temperament.sociability == defaults.sociability;
}

Mood mood_of(const Temperament &temperament, float usual_diligence) {
    const Temperament defaults{};
    return {temperament.boldness - defaults.boldness, temperament.curiosity - defaults.curiosity,
            temperament.sociability - defaults.sociability, temperament.diligence - usual_diligence};
}

bool usual(const Mutation &mutation) {
    return mutation == Mutation{};
}

std::vector<float> genes_of(const Body &body, const Temperament &temperament, const Mutation &mutation) {
    std::vector<float> genes{body.size, body.elongation, body.hue, body.pattern};
    if (!usual(temperament) || !usual(mutation))
        genes.insert(genes.end(), {temperament.boldness, temperament.curiosity, temperament.sociability});
    if (!usual(mutation))
        genes.insert(genes.end(), {mutation.chance, mutation.strength});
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
                                              defaults.temperament.sociability,
                                              defaults.mutation.chance,
                                              defaults.mutation.strength};
    std::ranges::copy(genes, values.begin());
    LineGenes read;
    read.body = {values[0], values[1], values[2], values[3]};
    read.temperament.boldness = values[4];
    read.temperament.curiosity = values[5];
    read.temperament.sociability = values[6];
    read.mutation = {values[7], values[8]};
    const auto within = [](float value, const float (&range)[2]) {
        return value >= range[0] && value <= range[1];
    };
    const auto &body = read.body;
    const auto &temperament = read.temperament;
    if (!within(body.size, size_range) || !within(body.elongation, elongation_range) ||
        !(body.hue >= 0 && body.hue < 1) || !(body.pattern >= 0 && body.pattern <= 1) ||
        !within(temperament.boldness, boldness_range) ||
        !(temperament.curiosity >= 0 && temperament.curiosity <= 1) ||
        !within(temperament.sociability, sociability_range) ||
        !within(read.mutation.chance, mutation_range) || !within(read.mutation.strength, mutation_range))
        return std::nullopt;
    return read;
}

float lifetime_of(const Body &body) {
    return std::sqrt(body.size);
}

BodyScale scale_of(const Body &body) {
    const float stretch = std::sqrt(body.elongation), length = std::sqrt(stretch);
    const float root = lifetime_of(body), slower = 1 / root;
    const float speed = slower * length, forward = slower * length;
    const float forward_drag = forward / speed;
    return {.mass = body.size * body.size,
            .kleiber = body.size * root,
            .lifetime = root,
            .speed = speed,
            .forward = forward,
            .sideways = slower / length,
            .forward_drag = forward_drag,
            .side_drag = forward_drag * body.elongation,
            .turn_time = body.size * body.elongation,
            .turn_rate = 1 / body.elongation,
            .length = stretch,
            .width = 1 / stretch};
}

void validate(const GrowthSettings &settings) {
    const auto share = [](float value) { return value > 0 && value <= 1; };
    if (!share(settings.youth) || !share(settings.smallest) || !share(settings.slowest))
        throw std::invalid_argument("Invalid settings of the growth");
}

float grown_size(const GrowthSettings &settings, float grown_up) {
    return kinetra::lerp(settings.smallest, 1.f, grown_up);
}

BodyScale young(BodyScale scale, const GrowthSettings &settings, float grown_up) {
    const float pace = kinetra::lerp(settings.slowest, 1.f, grown_up);
    scale.grown = grown_size(settings, grown_up);
    scale.speed *= pace;
    scale.forward *= pace;
    scale.sideways *= pace;
    return scale;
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

Mutation adapted(const Mutation &mutation, std::mt19937 &random, float adaptation) {
    if (adaptation <= 0)
        return mutation;
    const auto step = [&](float factor) {
        const float normal = static_cast<float>(kinetra::standard_normal(random));
        return std::clamp(factor * kinetra::exp(adaptation * normal), mutation_range[0], mutation_range[1]);
    };
    Mutation child;
    child.chance = step(mutation.chance);
    child.strength = step(mutation.strength);
    return child;
}

}
