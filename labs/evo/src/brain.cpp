#include "evo/brain.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>

namespace evo {
namespace {
constexpr std::size_t hidden_stride = senses::count + 1, output_stride = hidden_count + 1,
                      output_start = hidden_stride * hidden_count;

float squash(float x) {
    return x / (1 + (x < 0 ? -x : x));
}

float squash_slope(float y) {
    const float rest = 1 - (y < 0 ? -y : y);
    return rest * rest;
}

using Hidden = std::array<float, hidden_count>;

float time_of(float gene) {
    const float square = gene * gene;
    return mind::least_time + (mind::most_time - mind::least_time) * (square < 1 ? square : 1);
}

Hidden sense_sums(const float *genome, const Senses &senses) {
    Hidden sum;
    for (std::size_t h = 0; h < hidden_count; ++h)
        sum[h] = genome[h * hidden_stride + senses::count];
    for (std::size_t s = 0; s < senses::count; ++s)
        for (std::size_t h = 0; h < hidden_count; ++h)
            sum[h] += genome[h * hidden_stride + s] * senses[s];
    return sum;
}

using Query = std::array<float, mind::query_size>;
constexpr std::size_t query_stride = senses::count + 1, key_stride = objects::count + 1;

struct Attention {
    bool any{};
    Query query{};
    std::array<Query, objects::slots> keys{};
    std::array<float, objects::slots> matched{}, leaning{}, weight{};
    float total{};
    Object value{};
};

Attention attend(const float *genome, const Senses &senses, const Objects &objects) {
    Attention attention;
    for (const auto &object : objects)
        attention.any = attention.any || filled(object);
    if (!attention.any)
        return attention;
    for (std::size_t c = 0; c < mind::query_size; ++c) {
        const float *weights = &genome[mind::query + c * query_stride];
        float sum = weights[senses::count];
        for (std::size_t s = 0; s < senses::count; ++s)
            sum += weights[s] * senses[s];
        attention.query[c] = sum;
    }
    std::array<float, objects::slots> score{};
    for (std::size_t j = 0; j < objects::slots; ++j) {
        if (!filled(objects[j]))
            continue;
        float match = 0;
        for (std::size_t c = 0; c < mind::query_size; ++c) {
            const float *weights = &genome[mind::keys + c * key_stride];
            float key = weights[objects::count];
            for (std::size_t i = 0; i < objects::count; ++i)
                key += weights[i] * objects[j][i];
            attention.keys[j][c] = key;
            match += attention.query[c] * key;
        }
        attention.matched[j] = squash(match);
        attention.leaning[j] = 1 + attention.matched[j];
        score[j] = attention.leaning[j] * attention.leaning[j];
        attention.total += score[j];
    }
    if (attention.total > 0)
        for (std::size_t j = 0; j < objects::slots; ++j)
            attention.weight[j] = score[j] / attention.total;
    for (std::size_t j = 0; j < objects::slots; ++j)
        if (filled(objects[j]))
            for (std::size_t i = 0; i < objects::count; ++i)
                attention.value[i] += attention.weight[j] * objects[j][i];
    return attention;
}

struct Step {
    Hidden input, state, rate;
    Attention attention;
};

Step mind_step(const float *genome, const Senses &senses, const MindState &earlier, const Mood &mood,
               const Objects &objects) {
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
    step.attention = attend(genome, senses, objects);
    if (step.attention.any)
        for (std::size_t i = 0; i < objects::count; ++i)
            for (std::size_t h = 0; h < hidden_count; ++h)
                step.input[h] += genome[mind::attended + h * objects::count + i] * step.attention.value[i];
    for (std::size_t h = 0; h < hidden_count; ++h) {
        const float a = 1 / time_of(genome[mind::times + h]);
        step.rate[h] = a;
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
void learn_attention(float *genome, const Senses &senses, const Objects &objects, const Attention &attention,
                     const Hidden &unit_delta, float rate, const Brain::AttentionTarget *attend) {
    Object toward{};
    for (std::size_t i = 0; i < objects::count; ++i)
        for (std::size_t h = 0; h < hidden_count; ++h)
            toward[i] += unit_delta[h] * genome[mind::attended + h * objects::count + i];
    if (attend)
        for (std::size_t i = 0; i < objects::count; ++i)
            toward[i] += attend->weight * (attention.value[i] - objects[attend->slot][i]);
    float on_value = 0;
    for (std::size_t i = 0; i < objects::count; ++i)
        on_value += toward[i] * attention.value[i];
    std::array<float, objects::slots> on_match{};
    for (std::size_t j = 0; j < objects::slots; ++j) {
        if (!filled(objects[j]) || !(attention.leaning[j] > 0))
            continue;
        float on_object = 0;
        for (std::size_t i = 0; i < objects::count; ++i)
            on_object += toward[i] * objects[j][i];
        const float leaning = attention.leaning[j];
        on_match[j] =
            (on_object - on_value) / attention.total * 2 * leaning * squash_slope(attention.matched[j]);
    }
    for (std::size_t h = 0; h < hidden_count; ++h)
        for (std::size_t i = 0; i < objects::count; ++i)
            genome[mind::attended + h * objects::count + i] -= rate * unit_delta[h] * attention.value[i];
    for (std::size_t c = 0; c < mind::query_size; ++c) {
        float on_query = 0;
        for (std::size_t j = 0; j < objects::slots; ++j)
            on_query += on_match[j] * attention.keys[j][c];
        float *query = &genome[mind::query + c * query_stride];
        for (std::size_t s = 0; s < senses::count; ++s)
            query[s] -= rate * on_query * senses[s];
        query[senses::count] -= rate * on_query;
        float *key = &genome[mind::keys + c * key_stride];
        for (std::size_t j = 0; j < objects::slots; ++j) {
            if (!filled(objects[j]))
                continue;
            const float on_key = on_match[j] * attention.query[c];
            for (std::size_t i = 0; i < objects::count; ++i)
                key[i] -= rate * on_key * objects[j][i];
            key[objects::count] -= rate * on_key;
        }
    }
}
}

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

bool filled(const Object &object) {
    for (std::size_t kind = objects::food; kind < objects::count; ++kind)
        if (object[kind] != 0)
            return true;
    return false;
}

std::optional<std::size_t> mind_genes(std::size_t slots) {
    if (slots == 0)
        return mind::first_count;
    if (slots == mind::attention_slots)
        return mind::count;
    return std::nullopt;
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

Brain Brain::random(std::mt19937 &random, float scale, BrainKind kind) {
    auto brain = Brain::random(random, scale);
    if (kind == BrainKind::reflex)
        return brain;
    brain = brain.as(BrainKind::mind);
    for (std::size_t gene = mind::attended; gene < mind::count; ++gene)
        brain.genome_[gene] = kinetra::uniform_signed_unit(random) * scale;
    return brain;
}

Brain Brain::as(BrainKind kind) const {
    if (kind == kind_)
        return *this;
    if (kind == BrainKind::reflex)
        throw std::invalid_argument("A mind does not convert to a reflex brain");
    auto genes = genome_;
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

Action Brain::decide(const Senses &senses, MindState &state, const Mood &mood, const Objects &objects) const {
    auto thought = think(senses, state, mood, objects);
    if (kind_ == BrainKind::mind)
        state = thought.state;
    return thought.action;
}

Brain::Thought Brain::think(const Senses &senses, const MindState &earlier, const Mood &mood,
                            const Objects &objects) const {
    Thought thought;
    if (kind_ == BrainKind::reflex) {
        thought.hidden = squashed(sense_sums(genome_.data(), senses));
        thought.drive = thought.hidden;
    } else {
        const auto step = mind_step(genome_.data(), senses, earlier, mood, objects);
        thought.state = earlier;
        thought.state.units = step.state;
        thought.attention = step.attention.weight;
        thought.attended = step.attention.value;
        thought.hidden = squashed(step.state);
        thought.drive = squashed(step.input);
    }
    const auto out = outputs(genome_.data(), thought.hidden);
    thought.action = {out[0], out[1], out[2]};
    return thought;
}

float Brain::learn(const Senses &senses, Action wanted, float rate, const MindState &earlier,
                   const Mood &mood, const Objects &objects, Teaching teaching,
                   const AttentionTarget *attend) {
    const bool is_mind = kind_ == BrainKind::mind;
    Hidden hidden, unit_rate;
    Attention attention;
    if (is_mind) {
        const auto step = mind_step(genome_.data(), senses, earlier, mood, objects);
        hidden = squashed(step.state);
        unit_rate = step.rate;
        attention = step.attention;
    } else {
        hidden = squashed(sense_sums(genome_.data(), senses));
    }
    const auto out = outputs(genome_.data(), hidden);
    const std::array<float, 2> error{out[0] - wanted.forward, out[1] - wanted.left};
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
    Hidden unit_delta;
    for (std::size_t h = 0; h < hidden_count; ++h) {
        float delta = hidden_delta[h] * squash_slope(hidden[h]);
        if (is_mind)
            delta *= unit_rate[h];
        unit_delta[h] = delta;
    }
    if (is_mind && teaching == Teaching::school && attention.any)
        learn_attention(genome_.data(), senses, objects, attention, unit_delta, rate,
                        attend && attend->slot < objects::slots && filled(objects[attend->slot]) ? attend
                                                                                                 : nullptr);
    for (std::size_t h = 0; h < hidden_count; ++h) {
        const float delta = unit_delta[h];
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

void Brain::reinforce(const MindState &earlier, MindState &state, const Action &done, float rate) {
    if (kind_ != BrainKind::mind)
        return;
    const auto before = squashed(earlier.units);
    const auto now = squashed(state.units);
    auto &critic = state.critic;
    float value_before = critic[hidden_count], value_now = critic[hidden_count];
    for (std::size_t h = 0; h < hidden_count; ++h) {
        value_before += critic[h] * before[h];
        value_now += critic[h] * now[h];
    }
    const float delta = std::clamp(state.reward + reward::discount * value_now - value_before,
                                   -reward::surprise_limit, reward::surprise_limit);
    const float step = rate * delta;
    const auto bounded = [](float value) {
        return std::clamp(value, -reward::weight_limit, reward::weight_limit);
    };
    for (std::size_t w = 0; w < reward::trace_count; ++w)
        genome_[output_start + w] = bounded(genome_[output_start + w] + step * state.traces[w]);
    for (std::size_t h = 0; h < hidden_count; ++h)
        critic[h] = bounded(critic[h] + step * before[h]);
    critic[hidden_count] = bounded(critic[hidden_count] + step);
    const std::array<float, output_count> post{done.forward, done.left, done.call};
    for (std::size_t o = 0; o < output_count; ++o) {
        float *traces = &state.traces[o * output_stride];
        for (std::size_t h = 0; h < hidden_count; ++h)
            traces[h] = reward::trace_decay * traces[h] + post[o] * now[h];
        traces[hidden_count] = reward::trace_decay * traces[hidden_count] + post[o];
    }
    state.reward = 0;
    state.surprise = delta;
}

Brain Brain::mutated(std::mt19937 &random, float chance, float strength) const {
    Brain child = *this;
    for (auto &gene : child.genome_)
        if (kinetra::uniform_unit(random) < chance)
            gene += static_cast<float>(kinetra::standard_normal(random)) * strength;
    return child;
}

Brain Brain::crossed(const Brain &other, std::mt19937 &random) const {
    if (kind_ != other.kind_)
        throw std::invalid_argument("Two brains of different kinds have no child together");
    Brain child = *this;
    for (std::size_t gene = 0; gene < child.genome_.size(); ++gene)
        if (kinetra::uniform_unit(random) >= 0.5f)
            child.genome_[gene] = other.genome_[gene];
    return child;
}

}
