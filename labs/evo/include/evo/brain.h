#pragma once

#include <array>
#include <cstddef>
#include <random>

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
/// Numbers in a genome: per hidden unit a weight for each sense and a bias, per output a
/// weight for each hidden unit and a bias.
inline constexpr std::size_t gene_count =
    (senses::count + 1) * hidden_count + (hidden_count + 1) * output_count;

/// The weights of a brain, hidden layer first; what a creature inherits and what mutates.
using Genome = std::array<float, gene_count>;

/// A creature's brain: a fixed network of senses::count inputs, hidden_count hidden units and
/// the three outputs of an Action, whose weights are its genome.
///
/// Every unit squashes its sum with x / (1 + |x|), which needs no function of the C library:
/// a brain decides the same on every platform, bit for bit. A value type.
class Brain {
  public:
    /// A brain whose every weight is zero: it always decides to do nothing.
    Brain() = default;
    /// A brain with the weights of `genome`.
    explicit Brain(const Genome &genome) : genome_(genome) {}
    /// A brain with every weight drawn uniformly from [-scale, scale), one draw of `random`
    /// per gene in genome order.
    static Brain random(std::mt19937 &random, float scale);

    /// The weights.
    const Genome &genome() const { return genome_; }
    /// The action for `senses`. Nonfinite senses give a nonfinite action.
    Action decide(const Senses &senses) const;
    /// What decide() computes on its way: the value of every hidden unit, each within one
    /// of zero, and the action. For a view that draws a brain at work.
    struct Thought {
        std::array<float, hidden_count> hidden{};
        Action action;
    };
    Thought think(const Senses &senses) const;
    /// One step of gradient descent toward answering `senses` with the acceleration of
    /// `wanted`: every weight moves by `rate` against the gradient of the squared error, summed
    /// over forward and left. The call is not taught: its weights stay as they are, and
    /// `wanted.call` is ignored. Returns that squared error as it was before the step.
    float learn(const Senses &senses, Action wanted, float rate);
    /// A copy in which each gene changed with probability `chance` by a normal value of
    /// standard deviation `strength` (kinetra::standard_normal). Each gene takes one uniform
    /// draw of `random`, and a changed gene the draws of its normal value.
    Brain mutated(std::mt19937 &random, float chance, float strength) const;

  private:
    Genome genome_{};
};

} // namespace evo
