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

bool neutral(const Preferences &preferences) {
    return preferences == Preferences{};
}

std::vector<float> genes_of(const Body &body, const Temperament &temperament, const Mutation &mutation,
                            const Preferences &preferences) {
    const bool chooses = !neutral(preferences), mutates = chooses || !usual(mutation);
    std::vector<float> genes{body.size, body.elongation, body.hue, body.pattern};
    if (mutates || !usual(temperament))
        genes.insert(genes.end(), {temperament.boldness, temperament.curiosity, temperament.sociability});
    if (mutates)
        genes.insert(genes.end(), {mutation.chance, mutation.strength});
    if (chooses)
        genes.insert(genes.end(), {preferences.size, preferences.color, preferences.diligence,
                                   preferences.know_how, preferences.calling});
    return genes;
}

std::optional<LineGenes> genes_from(std::span<const float> genes) {
    if (genes.size() > line_gene_count && genes.size() != choosing_gene_count)
        return std::nullopt;
    const LineGenes defaults;
    std::array<float, choosing_gene_count> values{defaults.body.size,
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
    read.preferences = {values[9], values[10], values[11], values[12], values[13]};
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
        !within(read.mutation.chance, mutation_range) || !within(read.mutation.strength, mutation_range) ||
        !std::ranges::all_of(std::span(values).last<preference_count>(),
                             [&](float value) { return within(value, preference_range); }))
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

Preferences drifted(const Preferences &preferences, std::mt19937 &random, float drift) {
    if (drift <= 0)
        return preferences;
    Preferences child = preferences;
    for (float *gene : {&child.size, &child.color, &child.diligence, &child.know_how, &child.calling})
        *gene = std::clamp(*gene + static_cast<float>(kinetra::standard_normal(random)) * drift,
                           preference_range[0], preference_range[1]);
    return child;
}

LineGenes crossed(const LineGenes &one, const LineGenes &other, std::mt19937 &random) {
    const auto pick = [&](float first, float second) {
        return kinetra::uniform_unit(random) < 0.5f ? first : second;
    };
    LineGenes child;
    child.body.size = kinetra::lerp(one.body.size, other.body.size, 0.5f);
    child.body.elongation = pick(one.body.elongation, other.body.elongation);
    child.body.hue = pick(one.body.hue, other.body.hue);
    child.body.pattern = pick(one.body.pattern, other.body.pattern);
    child.temperament.diligence = pick(one.temperament.diligence, other.temperament.diligence);
    child.temperament.boldness = pick(one.temperament.boldness, other.temperament.boldness);
    child.temperament.curiosity = pick(one.temperament.curiosity, other.temperament.curiosity);
    child.temperament.sociability = pick(one.temperament.sociability, other.temperament.sociability);
    child.mutation.chance = pick(one.mutation.chance, other.mutation.chance);
    child.mutation.strength = pick(one.mutation.strength, other.mutation.strength);
    child.preferences.size = pick(one.preferences.size, other.preferences.size);
    child.preferences.color = pick(one.preferences.color, other.preferences.color);
    child.preferences.diligence = pick(one.preferences.diligence, other.preferences.diligence);
    child.preferences.know_how = pick(one.preferences.know_how, other.preferences.know_how);
    child.preferences.calling = pick(one.preferences.calling, other.preferences.calling);
    return child;
}

}
