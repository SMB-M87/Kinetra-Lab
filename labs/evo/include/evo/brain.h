#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <string_view>
#include <vector>

namespace evo {

namespace senses {
inline constexpr std::size_t attractor_forward = 0, attractor_left = 1, attractor_near = 2, speed = 3,
                             hunger = 4, neighbors = 5, sectors = 8, obstacles = neighbors + sectors,
                             hunters = obstacles + sectors, heard_forward = hunters + sectors,
                             heard_left = heard_forward + 1, heard_loud = heard_left + 1,
                             count = heard_loud + 1;
}

using Senses = std::array<float, senses::count>;

struct Action {
    float forward{}, left{}, call{};
};

inline constexpr std::size_t output_count = 3;

inline constexpr std::size_t hidden_count = 12;
inline constexpr std::size_t gene_count =
    (senses::count + 1) * hidden_count + (hidden_count + 1) * output_count;

using Genome = std::array<float, gene_count>;

namespace objects {
inline constexpr std::size_t forward = 0, left = 1, near = 2, closing = 3, food = 4, kin = 5, stranger = 6,
                             hunter = 7, fire = 8, count = 9, slots = 4;
}

using Object = std::array<float, objects::count>;
using Objects = std::array<Object, objects::slots>;

bool filled(const Object &object);

enum class BrainKind : std::uint8_t { reflex, mind };

std::string_view brain_kind_name(BrainKind kind);
std::optional<BrainKind> brain_kind_named(std::string_view name);

namespace mind {
inline constexpr std::size_t temperament_inputs = 4, attention_slots = objects::slots, query_size = 4;
inline constexpr std::size_t temperament = gene_count,
                             recurrent = temperament + temperament_inputs * hidden_count,
                             times = recurrent + hidden_count * hidden_count,
                             first_count = times + hidden_count, attended = first_count,
                             query = attended + hidden_count * objects::count,
                             keys = query + query_size * (senses::count + 1),
                             count = keys + query_size * (objects::count + 1);
inline constexpr float least_time = 1, most_time = 64;
}

std::optional<std::size_t> mind_genes(std::size_t slots);

std::size_t gene_count_of(BrainKind kind);

using Mood = std::array<float, mind::temperament_inputs>;

namespace reward {
inline constexpr float discount = 0.9f, trace_decay = 0.8f;
inline constexpr float surprise_limit = 1, weight_limit = 8;
inline constexpr std::size_t critic_count = hidden_count + 1, trace_count = output_count * (hidden_count + 1);
}

struct MindState {
    std::array<float, hidden_count> units{};
    std::array<float, reward::critic_count> critic{};
    std::array<float, reward::trace_count> traces{};
    float reward{}, surprise{};

    bool operator==(const MindState &) const = default;
};

std::array<float, hidden_count> hidden_values(const MindState &state);

class Brain {
  public:
    Brain() = default;
    explicit Brain(const Genome &genome) : genome_(genome.begin(), genome.end()) {}
    Brain(BrainKind kind, std::vector<float> genes);
    static Brain random(std::mt19937 &random, float scale);
    static Brain random(std::mt19937 &random, float scale, BrainKind kind);

    BrainKind kind() const { return kind_; }
    const std::vector<float> &genome() const { return genome_; }
    Brain as(BrainKind kind) const;

    Action decide(const Senses &senses) const;
    Action decide(const Senses &senses, MindState &state, const Mood &mood,
                  const Objects &objects = {}) const;
    struct Thought {
        std::array<float, hidden_count> hidden{}, drive{};
        MindState state;
        std::array<float, objects::slots> attention{};
        Object attended{};
        Action action;
    };
    Thought think(const Senses &senses, const MindState &earlier = {}, const Mood &mood = {},
                  const Objects &objects = {}) const;
    float time_constant(std::size_t unit) const;
    enum class Teaching : std::uint8_t { life, school };
    struct AttentionTarget {
        std::size_t slot{};
        float weight{};
    };
    float learn(const Senses &senses, Action wanted, float rate, const MindState &earlier = {},
                const Mood &mood = {}, const Objects &objects = {}, Teaching teaching = Teaching::life,
                const AttentionTarget *attend = nullptr);
    Brain mutated(std::mt19937 &random, float chance, float strength) const;
    Brain crossed(const Brain &other, std::mt19937 &random) const;
    void reinforce(const MindState &earlier, MindState &state, const Action &done, float rate);

  private:
    BrainKind kind_{BrainKind::reflex};
    std::vector<float> genome_ = std::vector<float>(gene_count);
};

}
