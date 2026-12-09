#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <string_view>
#include <vector>

namespace evo {

/// What a creature perceives at one decision, as numbers without a unit, in its own frame:
/// forward is the way it faces, left a quarter turn counterclockwise from that. sense()
/// (evo/senses.h) fills it, for a creature of this lab and for a teacher alike.
///
/// | Index | Meaning |
/// | --- | --- |
/// | `attractor_forward`, `attractor_left` | Unit direction to the attractor, zero without one |
/// | `attractor_near` | 1 at the attractor, 0 at the sense range and beyond |
/// | `speed` | Own speed as a share of the top speed |
/// | `hunger` | 0 with a full store of energy, 1 with an empty one |
/// | `neighbors` + s | Nearness of the nearest moving body in sector s, 1 touching, 0 none |
/// | `obstacles` + s | Nearness of the nearest fixed surface in sector s |
/// | `hunters` + s | Nearness of the nearest hunter in sector s (evo::Role); a teacher has none |
/// | `heard_forward`, `heard_left` | Unit direction to the loudest call heard, zero without one |
/// | `heard_loud` | Its loudness: the caller's Action::call times its nearness within hearing range |
///
/// The eight sectors are the octants around the creature, counted counterclockwise from
/// straight ahead: sector 0 is ahead to the left, sector 7 ahead to the right.
namespace senses {
inline constexpr std::size_t attractor_forward = 0, attractor_left = 1, attractor_near = 2, speed = 3,
                             hunger = 4, neighbors = 5, sectors = 8, obstacles = neighbors + sectors,
                             hunters = obstacles + sectors, heard_forward = hunters + sectors,
                             heard_left = heard_forward + 1, heard_loud = heard_left + 1,
                             count = heard_loud + 1;
} // namespace senses

/// The senses of one decision (see evo::senses for the layout).
using Senses = std::array<float, senses::count>;

/// What a creature does until its next decision: the acceleration it wants in its own frame,
/// forward and to the left, each as a share of its largest acceleration in [-1, 1], and how
/// loud it calls, in [-1, 1]: above zero it calls, and others hear it; at zero or below it is
/// silent. A teacher is never heard calling, so a lesson's call is not taught.
struct Action {
    float forward{}, left{}, call{};
};

/// Outputs of every brain: forward, left and call.
inline constexpr std::size_t output_count = 3;

/// Hidden units of every brain.
inline constexpr std::size_t hidden_count = 12;
/// Numbers in a reflex brain's genome: per hidden unit a weight for each sense and a bias, per
/// output a weight for each hidden unit and a bias.
inline constexpr std::size_t gene_count =
    (senses::count + 1) * hidden_count + (hidden_count + 1) * output_count;

/// The weights of a reflex brain, hidden layer first.
using Genome = std::array<float, gene_count>;

/// Which network a brain is (#651). A world's brains are all of one kind
/// (WorldSettings::brain_kind).
///
/// - `reflex`: a feed-forward network that decides from what it senses now and remembers
///   nothing; its genome is evo::Genome.
/// - `mind`: a continuous-time recurrent network after Beer's minimal cognition. Each hidden
///   unit holds a state `y` that leaks toward its input with a time constant of its own,
///   `y = (1 - a) * y + a * input` with `a = 1 / tau` per decision, so slow units keep what
///   was sensed for a while; the input adds recurrent weights on every unit's squashed state
///   and four weights on the creature's temperament (evo::Mood).
enum class BrainKind : std::uint8_t { reflex, mind };

/// The name of `kind` as the program's arguments and the lab's files spell it: `reflex` or
/// `mind`.
std::string_view brain_kind_name(BrainKind kind);
/// The kind that `name` spells, or nothing for any other word.
std::optional<BrainKind> brain_kind_named(std::string_view name);

/// The layout of a mind's genome, which starts with the reflex genome as it is, gene for gene,
/// so that a reflex brain converts to a mind by appending (Brain::as()). After it, per hidden
/// unit its four temperament weights, then per hidden unit a recurrent weight on each unit's
/// squashed state, then per hidden unit the gene of its time constant. A gene `g` gives the
/// time constant `least_time + (most_time - least_time) * min(g * g, 1)` decisions: 1 at
/// `g = 0`, which a converted brain has, so that the unit takes its input at once, and 64 from
/// `|g| = 1` on. The square is even, so a mutation away from zero either way makes a unit
/// slower, and fine near 1: a step of the brain's mutation strength (0.12) gives about 1.9.
namespace mind {
inline constexpr std::size_t temperament_inputs = 4, attention_slots = 0;
inline constexpr std::size_t temperament = gene_count,
                             recurrent = temperament + temperament_inputs * hidden_count,
                             times = recurrent + hidden_count * hidden_count, count = times + hidden_count;
inline constexpr float least_time = 1, most_time = 64;
} // namespace mind

/// Genes of a brain of `kind`: gene_count or mind::count.
std::size_t gene_count_of(BrainKind kind);

/// A creature's temperament as a mind's inputs: its boldness, curiosity, sociability and
/// diligence, each as its distance from the default (evo::mood_of), so that a creature of
/// today's temperament, a teacher and a converted brain feel zero.
using Mood = std::array<float, mind::temperament_inputs>;

/// A mind's state within a life: the state of each hidden unit, zero at rest. A creature
/// carries it beside its learned brain (Creature::mind); a founder and a child start at rest.
/// A reflex brain neither reads nor changes it.
struct MindState {
    std::array<float, hidden_count> units{};

    bool operator==(const MindState &) const = default;
};

/// What the units of a mind in `state` pass on: each unit's state squashed, within one of
/// zero.
std::array<float, hidden_count> hidden_values(const MindState &state);

/// A creature's brain: a fixed network of senses::count inputs, hidden_count hidden units and
/// the three outputs of an Action, whose weights are its genome, of one BrainKind.
///
/// Every unit squashes its sum with x / (1 + |x|), which needs no function of the C library;
/// a mind's leak needs a division and products only: a brain decides the same on every
/// platform, bit for bit. A value type.
class Brain {
  public:
    /// A reflex brain whose every weight is zero: it always decides to do nothing.
    Brain() = default;
    /// A reflex brain with the weights of `genome`.
    explicit Brain(const Genome &genome) : genome_(genome.begin(), genome.end()) {}
    /// A brain of `kind` with the genes `genes`. Throws std::invalid_argument unless there
    /// are gene_count_of(kind) of them.
    Brain(BrainKind kind, std::vector<float> genes);
    /// A reflex brain with every weight drawn uniformly from [-scale, scale), one draw of
    /// `random` per gene in genome order.
    static Brain random(std::mt19937 &random, float scale);

    BrainKind kind() const { return kind_; }
    /// The genes, gene_count_of(kind()) of them: for a mind in the order of evo::mind.
    const std::vector<float> &genome() const { return genome_; }
    /// This brain as a brain of `kind` that decides exactly as it does, bit for bit: a reflex
    /// brain as a mind with every time constant 1 and every temperament and recurrent weight
    /// zero. A mind's sums add a reflex brain's terms in its order first and the new terms
    /// after, so these zeros leave every sum as it was. A brain of `kind` is returned as it
    /// is; a mind does not convert to a reflex brain (std::invalid_argument).
    Brain as(BrainKind kind) const;

    /// The action for `senses`; a mind decides from rest, with the mood of today's
    /// temperament. Nonfinite senses give a nonfinite action.
    Action decide(const Senses &senses) const;
    /// The action for `senses`, `state` the mind's state before it, which becomes the state
    /// after it. A reflex brain leaves `state` and `mood` alone.
    Action decide(const Senses &senses, MindState &state, const Mood &mood) const;
    /// What decide() computes on its way, for a view that draws a brain at work: the value of
    /// every hidden unit (its squashed state), each within one of zero; for a mind also what
    /// each unit leaks toward (its squashed input) and the state after the step; and the
    /// action.
    struct Thought {
        std::array<float, hidden_count> hidden{}, drive{};
        MindState state;
        Action action;
    };
    Thought think(const Senses &senses, const MindState &earlier = {}, const Mood &mood = {}) const;
    /// A unit's time constant in decisions as a mind reads its gene (evo::mind), within
    /// [mind::least_time, mind::most_time]; 1 for a reflex brain.
    float time_constant(std::size_t unit) const;
    /// One step of gradient descent toward answering `senses` with the acceleration of
    /// `wanted`: every weight moves by `rate` against the gradient of the squared error, summed
    /// over forward and left. The call is not taught: its weights stay as they are, and
    /// `wanted.call` is ignored. A mind takes the step from `earlier`, its state held as a
    /// constant (truncation at one decision), and changes its sense, temperament and output
    /// weights and biases: its time constants and recurrent weights are left to evolution.
    /// Returns that squared error as it was before the step.
    float learn(const Senses &senses, Action wanted, float rate, const MindState &earlier = {},
                const Mood &mood = {});
    /// A copy in which each gene changed with probability `chance` by a normal value of
    /// standard deviation `strength` (kinetra::standard_normal). Each gene takes one uniform
    /// draw of `random`, in the order of genome(), and a changed gene the draws of its normal
    /// value.
    Brain mutated(std::mt19937 &random, float chance, float strength) const;

  private:
    BrainKind kind_{BrainKind::reflex};
    std::vector<float> genome_ = std::vector<float>(gene_count);
};

} // namespace evo
