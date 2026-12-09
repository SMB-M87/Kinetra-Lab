#include "evo/brain.h"

#include <kinetra/simulation/random.h>

#include <stdexcept>
#include <string>
#include <utility>

namespace evo {
namespace {
/// Where the genome keeps what: per hidden unit its sense weights then its bias, then per
/// output its hidden weights then its bias; a mind's genes beside these after (evo::mind).
constexpr std::size_t hidden_stride = senses::count + 1, output_stride = hidden_count + 1,
                      output_start = hidden_stride * hidden_count;

/// x / (1 + |x|): between -1 and 1, the slope 1 at zero.
float squash(float x) {
    return x / (1 + (x < 0 ? -x : x));
}

/// The slope of squash() at `x`, from its value `y` there: (1 - |y|) squared.
float squash_slope(float y) {
    const float rest = 1 - (y < 0 ? -y : y);
    return rest * rest;
}

using Hidden = std::array<float, hidden_count>;

/// The time constant of a gene, within [mind::least_time, mind::most_time]: exactly the least
/// at a gene of zero.
float time_of(float gene) {
    const float square = gene * gene;
    return mind::least_time + (mind::most_time - mind::least_time) * (square < 1 ? square : 1);
}

/// The sum of every hidden unit over the senses, as a reflex brain takes it.
Hidden sense_sums(const float *genome, const Senses &senses) {
    // The units are summed side by side, sense by sense, and each sum still starts at its bias
    // and adds its senses in their order, so every value is what one unit at a time gives;
    // twelve sums apart keep the processor busy where one waits on each addition (#649).
    Hidden sum;
    for (std::size_t h = 0; h < hidden_count; ++h)
        sum[h] = genome[h * hidden_stride + senses::count];
    for (std::size_t s = 0; s < senses::count; ++s)
        for (std::size_t h = 0; h < hidden_count; ++h)
            sum[h] += genome[h * hidden_stride + s] * senses[s];
    return sum;
}

/// A mind's step: each unit's input, its sense terms first and in a reflex brain's order, then
/// its temperament and recurrent terms, so that zero weights leave a reflex brain's sum; and
/// its state leaking toward it.
struct Step {
    Hidden input, state, rate;
};

Step mind_step(const float *genome, const Senses &senses, const MindState &earlier, const Mood &mood) {
    Step step;
    step.input = sense_sums(genome, senses);
    for (std::size_t t = 0; t < mind::temperament_inputs; ++t)
        for (std::size_t h = 0; h < hidden_count; ++h)
            step.input[h] += genome[mind::temperament + h * mind::temperament_inputs + t] * mood[t];
    Hidden felt;
    for (std::size_t j = 0; j < hidden_count; ++j)
        felt[j] = squash(earlier.units[j]);
    for (std::size_t j = 0; j < hidden_count; ++j)
        for (std::size_t h = 0; h < hidden_count; ++h)
            step.input[h] += genome[mind::recurrent + h * hidden_count + j] * felt[j];
    for (std::size_t h = 0; h < hidden_count; ++h) {
        const float a = 1 / time_of(genome[mind::times + h]);
        step.rate[h] = a;
        // (1 - a) * y + a * input, not y + a * (input - y): at a = 1 it is the input exactly.
        step.state[h] = (1 - a) * earlier.units[h] + a * step.input[h];
    }
    return step;
}

Hidden squashed(const Hidden &values) {
    Hidden out;
    for (std::size_t h = 0; h < hidden_count; ++h)
        out[h] = squash(values[h]);
    return out;
}

/// The outputs that school teaches: forward and left.
constexpr std::size_t taught = 2;

std::array<float, output_count> outputs(const float *genome, const Hidden &hidden) {
    std::array<float, output_count> out;
    for (std::size_t o = 0; o < output_count; ++o) {
        const float *weights = &genome[output_start + o * output_stride];
        float sum = weights[hidden_count];
        for (std::size_t h = 0; h < hidden_count; ++h)
            sum += weights[h] * hidden[h];
        out[o] = squash(sum);
    }
    return out;
}
} // namespace

std::string_view brain_kind_name(BrainKind kind) {
    return kind == BrainKind::mind ? "mind" : "reflex";
}

std::optional<BrainKind> brain_kind_named(std::string_view name) {
    if (name == "reflex")
        return BrainKind::reflex;
    if (name == "mind")
        return BrainKind::mind;
    return std::nullopt;
}

std::array<float, hidden_count> hidden_values(const MindState &state) {
    return squashed(state.units);
}

std::size_t gene_count_of(BrainKind kind) {
    return kind == BrainKind::mind ? mind::count : gene_count;
}

Brain::Brain(BrainKind kind, std::vector<float> genes) : kind_(kind), genome_(std::move(genes)) {
    if (genome_.size() != gene_count_of(kind))
        throw std::invalid_argument("A " + std::string(brain_kind_name(kind)) + " brain has " +
                                    std::to_string(gene_count_of(kind)) + " genes, not " +
                                    std::to_string(genome_.size()));
}

Brain Brain::random(std::mt19937 &random, float scale) {
    Brain brain;
    for (auto &gene : brain.genome_)
        gene = kinetra::uniform_signed_unit(random) * scale;
    return brain;
}

Brain Brain::as(BrainKind kind) const {
    if (kind == kind_)
        return *this;
    if (kind == BrainKind::reflex)
        throw std::invalid_argument("A mind does not convert to a reflex brain");
    auto genes = genome_;
    // Temperament and recurrent weights zero, and time constant genes zero: a time constant of 1.
    genes.resize(mind::count, 0.f);
    return {BrainKind::mind, std::move(genes)};
}

float Brain::time_constant(std::size_t unit) const {
    if (kind_ == BrainKind::reflex)
        return 1;
    return time_of(genome_[mind::times + unit]);
}

Action Brain::decide(const Senses &senses) const {
    return think(senses).action;
}

Action Brain::decide(const Senses &senses, MindState &state, const Mood &mood) const {
    auto thought = think(senses, state, mood);
    if (kind_ == BrainKind::mind)
        state = thought.state;
    return thought.action;
}

Brain::Thought Brain::think(const Senses &senses, const MindState &earlier, const Mood &mood) const {
    Thought thought;
    if (kind_ == BrainKind::reflex) {
        thought.hidden = squashed(sense_sums(genome_.data(), senses));
        thought.drive = thought.hidden;
    } else {
        const auto step = mind_step(genome_.data(), senses, earlier, mood);
        thought.state.units = step.state;
        thought.hidden = squashed(step.state);
        thought.drive = squashed(step.input);
    }
    const auto out = outputs(genome_.data(), thought.hidden);
    thought.action = {out[0], out[1], out[2]};
    return thought;
}

float Brain::learn(const Senses &senses, Action wanted, float rate, const MindState &earlier,
                   const Mood &mood) {
    const bool is_mind = kind_ == BrainKind::mind;
    Hidden hidden, unit_rate;
    if (is_mind) {
        const auto step = mind_step(genome_.data(), senses, earlier, mood);
        hidden = squashed(step.state);
        unit_rate = step.rate;
    } else {
        hidden = squashed(sense_sums(genome_.data(), senses));
    }
    const auto out = outputs(genome_.data(), hidden);
    const std::array<float, 2> error{out[0] - wanted.forward, out[1] - wanted.left};
    // Backpropagation; the factor 2 of the squared error's gradient is left to `rate`.
    std::array<float, taught> output_delta;
    Hidden hidden_delta{};
    for (std::size_t o = 0; o < taught; ++o) {
        output_delta[o] = error[o] * squash_slope(out[o]);
        const float *weights = &genome_[output_start + o * output_stride];
        for (std::size_t h = 0; h < hidden_count; ++h)
            hidden_delta[h] += output_delta[o] * weights[h];
    }
    for (std::size_t o = 0; o < taught; ++o) {
        float *weights = &genome_[output_start + o * output_stride];
        for (std::size_t h = 0; h < hidden_count; ++h)
            weights[h] -= rate * output_delta[o] * hidden[h];
        weights[hidden_count] -= rate * output_delta[o];
    }
    for (std::size_t h = 0; h < hidden_count; ++h) {
        // A mind's unit passes its input on by its rate a; at a = 1 the step is a reflex brain's.
        float delta = hidden_delta[h] * squash_slope(hidden[h]);
        if (is_mind)
            delta *= unit_rate[h];
        float *weights = &genome_[h * hidden_stride];
        for (std::size_t s = 0; s < senses::count; ++s)
            weights[s] -= rate * delta * senses[s];
        weights[senses::count] -= rate * delta;
        if (is_mind) {
            float *moods = &genome_[mind::temperament + h * mind::temperament_inputs];
            for (std::size_t t = 0; t < mind::temperament_inputs; ++t)
                moods[t] -= rate * delta * mood[t];
        }
    }
    return error[0] * error[0] + error[1] * error[1];
}

Brain Brain::mutated(std::mt19937 &random, float chance, float strength) const {
    Brain child = *this;
    for (auto &gene : child.genome_)
        if (kinetra::uniform_unit(random) < chance)
            gene += static_cast<float>(kinetra::standard_normal(random)) * strength;
    return child;
}

} // namespace evo
