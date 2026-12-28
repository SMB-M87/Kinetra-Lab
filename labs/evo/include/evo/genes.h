#pragma once

#include "evo/brain.h"

#include <array>
#include <cstddef>
#include <optional>
#include <random>
#include <span>
#include <vector>

namespace evo {

struct Body {
    float size{1}, elongation{1};
    float hue{0};
    float pattern{0};

    bool operator==(const Body &) const = default;
};

inline constexpr float size_range[2]{0.5f, 2}, elongation_range[2]{1, 3};

struct BodyScale {
    float mass{1};
    float kleiber{1}, lifetime{1};
    float speed{1}, forward{1}, sideways{1};
    float forward_drag{1}, side_drag{1}, turn_time{1}, turn_rate{1};
    float length{1}, width{1};
    float grown{1};
};
float lifetime_of(const Body &body);
BodyScale scale_of(const Body &body);

struct GrowthSettings {
    bool on{false};
    float youth{0.2f};
    float smallest{0.5f};
    float slowest{0.7f};

    bool operator==(const GrowthSettings &) const = default;
};

void validate(const GrowthSettings &settings);

float grown_size(const GrowthSettings &settings, float grown_up);
BodyScale young(BodyScale scale, const GrowthSettings &settings, float grown_up);

struct Temperament {
    float diligence{};
    float boldness{1};
    float curiosity{.25f};
    float sociability{1};

    bool operator==(const Temperament &) const = default;
};

inline constexpr float boldness_range[2]{.5f, 1.5f}, sociability_range[2]{.5f, 2};

bool usual(const Temperament &temperament);

Mood mood_of(const Temperament &temperament, float usual_diligence);

struct Mutation {
    float chance{1}, strength{1};

    bool operator==(const Mutation &) const = default;
};

inline constexpr float mutation_range[2]{.125f, 8};

inline constexpr float evolved_mutation_adaptation = 0.2f;

bool usual(const Mutation &mutation);

struct Preferences {
    float size{}, color{}, diligence{}, know_how{}, calling{};

    bool operator==(const Preferences &) const = default;
};

inline constexpr float preference_range[2]{-1, 1};

bool neutral(const Preferences &preferences);

inline constexpr std::size_t body_gene_count = 4, line_gene_count = body_gene_count + 3 + 2,
                             preference_count = 5, choosing_gene_count = line_gene_count + preference_count;

struct LineGenes {
    Body body{};
    Temperament temperament{};
    Mutation mutation{};
    Preferences preferences{};

    bool operator==(const LineGenes &) const = default;
};

std::vector<float> genes_of(const Body &body, const Temperament &temperament = {},
                            const Mutation &mutation = {}, const Preferences &preferences = {});
std::optional<LineGenes> genes_from(std::span<const float> genes);

Body drifted(const Body &body, std::mt19937 &random, float drift);

Temperament drifted(const Temperament &temperament, std::mt19937 &random, float drift);

Mutation adapted(const Mutation &mutation, std::mt19937 &random, float adaptation);

Preferences drifted(const Preferences &preferences, std::mt19937 &random, float drift);

LineGenes crossed(const LineGenes &one, const LineGenes &other, std::mt19937 &random);

}
