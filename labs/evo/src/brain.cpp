#include "evo/brain.h"

#include <kinetra/simulation/random.h>

namespace evo {
namespace {
/// Where the genome keeps what: per hidden unit its sense weights then its bias, then per
/// output its hidden weights then its bias.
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

Hidden hidden_values(const Genome &genome, const Senses &senses) {
    // The units are summed side by side, sense by sense, and each sum still starts at its bias
    // and adds its senses in their order, so every value is what one unit at a time gives;
    // twelve sums apart keep the processor busy where one waits on each addition (#649).
    Hidden sum;
    for (std::size_t h = 0; h < hidden_count; ++h)
        sum[h] = genome[h * hidden_stride + senses::count];
    for (std::size_t s = 0; s < senses::count; ++s)
        for (std::size_t h = 0; h < hidden_count; ++h)
            sum[h] += genome[h * hidden_stride + s] * senses[s];
    Hidden hidden;
    for (std::size_t h = 0; h < hidden_count; ++h)
        hidden[h] = squash(sum[h]);
    return hidden;
}

/// The outputs that school teaches: forward and left.
constexpr std::size_t taught = 2;

std::array<float, output_count> outputs(const Genome &genome, const Hidden &hidden) {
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

Brain Brain::random(std::mt19937 &random, float scale) {
    Brain brain;
    for (auto &gene : brain.genome_)
        gene = kinetra::uniform_signed_unit(random) * scale;
    return brain;
}

Action Brain::decide(const Senses &senses) const {
    return think(senses).action;
}

Brain::Thought Brain::think(const Senses &senses) const {
    Thought thought;
    thought.hidden = hidden_values(genome_, senses);
    const auto out = outputs(genome_, thought.hidden);
    thought.action = {out[0], out[1], out[2]};
    return thought;
}

float Brain::learn(const Senses &senses, Action wanted, float rate) {
    const auto hidden = hidden_values(genome_, senses);
    const auto out = outputs(genome_, hidden);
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
        const float delta = hidden_delta[h] * squash_slope(hidden[h]);
        float *weights = &genome_[h * hidden_stride];
        for (std::size_t s = 0; s < senses::count; ++s)
            weights[s] -= rate * delta * senses[s];
        weights[senses::count] -= rate * delta;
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
