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

/// What a mind can attend to (#651): the objects nearest a creature, each as nine numbers in its
/// own frame, as sense() fills them (evo/senses.h).
///
/// | Index | Meaning |
/// | --- | --- |
/// | `forward`, `left` | Unit direction to the object |
/// | `near` | 1 touching, 0 at the sense range |
/// | `closing` | How fast the gap between the two closes, as a share of the sensor's top speed; below zero
/// while it opens | | `food`, `kin`, `stranger`, `hunter`, `fire` | 1 for the object's kind, 0 for the others
/// |
///
/// `food` is what the sensor is drawn to (its attractor: food for a grazer, its prey for a
/// hunter, where a teacher heads); `kin` a moving body of its own tribe, `stranger` one of
/// another, `hunter` a hunter of any tribe; `fire` a camp's burning fire. Every object has
/// exactly one kind; a slot without one is empty.
namespace objects {
inline constexpr std::size_t forward = 0, left = 1, near = 2, closing = 3, food = 4, kin = 5, stranger = 6,
                             hunter = 7, fire = 8, count = 9, slots = 4;
} // namespace objects

/// One object a mind can attend to (see evo::objects).
using Object = std::array<float, objects::count>;
/// The objects nearest a creature at one decision, nearest first; the slots after the last
/// object are empty (all zero).
using Objects = std::array<Object, objects::slots>;

/// Whether `object` holds an object: whether one of its kind flags is set.
bool filled(const Object &object);

/// Which network a brain is (#651). A world's brains are all of one kind
/// (WorldSettings::brain_kind).
///
/// - `reflex`: a feed-forward network that decides from what it senses now and remembers
///   nothing; its genome is evo::Genome.
/// - `mind`: a continuous-time recurrent network after Beer's minimal cognition. Each hidden
///   unit holds a state `y` that leaks toward its input with a time constant of its own,
///   `y = (1 - a) * y + a * input` with `a = 1 / tau` per decision, so slow units keep what
///   was sensed for a while; the input adds recurrent weights on every unit's squashed state
///   and four weights on the creature's temperament (evo::Mood), and attention: a query from
///   the senses and a key per object weigh the objects near (evo::Objects), and their weighted
///   sum is nine more inputs of every unit.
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
/// Attention follows (step 2 of #651): per hidden unit a weight on each number of the
/// attended value, then per part of the query a weight on each sense and a bias, then per
/// part of the keys a weight on each number of an object and a bias.
///
/// The attention weight of object j is `(1 + squash(q . k_j))^2` over the sum of all filled
/// slots', with `q` the query and `k_j` the object's key; an empty slot weighs zero, and with
/// every slot empty the attended value is zero. A mind of step 1 (`first_count` genes, no
/// slots) reads with every attention gene zero (mind_genes()).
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
} // namespace mind

/// Genes a stored mind with `slots` attention slots holds: mind::first_count for none (a mind
/// of #651's step 1), mind::count for mind::attention_slots, nothing for any other number.
std::optional<std::size_t> mind_genes(std::size_t slots);

/// Genes of a brain of `kind`: gene_count or mind::count.
std::size_t gene_count_of(BrainKind kind);

/// A creature's temperament as a mind's inputs: its boldness, curiosity, sociability and
/// diligence, each as its distance from the default (evo::mood_of), so that a creature of
/// today's temperament, a teacher and a converted brain feel zero.
using Mood = std::array<float, mind::temperament_inputs>;

/// Reward within a life (#651 step 3), a neuromodulator after dopamine: a critic learns what a
/// mind's state is worth, the error of its expectation (temporal difference) gates a traced
/// Hebbian change of the output weights of the brain the creature decides with. The constants
/// of the rule, and what a creature is rewarded for (evo/world.h).
namespace reward {
/// The discount of the next decision's value, and the decay of an eligibility trace per decision.
inline constexpr float discount = 0.9f, trace_decay = 0.8f;
/// Bounds that keep a long life finite at any rate: the error is clamped to
/// [-surprise_limit, surprise_limit] before it moves anything, and each output weight and
/// critic number it moves to [-weight_limit, weight_limit]. A trace is bounded by itself (at
/// most 1 / (1 - trace_decay) = 5 in size). The stored graduates' output weights stay below 1.6.
inline constexpr float surprise_limit = 1, weight_limit = 8;
/// Numbers of the critic (a weight per hidden unit and a bias) and of the traces (one per
/// output weight and bias, output by output as in the genome).
inline constexpr std::size_t critic_count = hidden_count + 1, trace_count = output_count * (hidden_count + 1);
} // namespace reward

/// A mind's state within a life: the state of each hidden unit, zero at rest, and what reward
/// has made of it (#651 step 3): the critic's weights, the output weights' eligibility traces,
/// the reward collected since the last decision and the last temporal-difference error
/// (`surprise`), all zero at birth. A creature carries it beside its learned brain
/// (Creature::mind); a founder and a child start at rest. A reflex brain neither reads nor
/// changes it.
struct MindState {
    std::array<float, hidden_count> units{};
    std::array<float, reward::critic_count> critic{};
    std::array<float, reward::trace_count> traces{};
    float reward{}, surprise{};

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
    /// A brain of `kind` for a school to teach: a reflex brain as random(random, scale); a mind
    /// draws the same genes first, then its attention's weights in genome order, with every
    /// temperament and recurrent weight zero and every time constant 1. The query and keys
    /// must not start at zero, where their gradient is zero too.
    static Brain random(std::mt19937 &random, float scale, BrainKind kind);

    BrainKind kind() const { return kind_; }
    /// The genes, gene_count_of(kind()) of them: for a mind in the order of evo::mind.
    const std::vector<float> &genome() const { return genome_; }
    /// This brain as a brain of `kind` that decides exactly as it does, bit for bit: a reflex
    /// brain as a mind with every time constant 1 and every temperament, recurrent and attention
    /// weight zero. A mind's sums add a reflex brain's terms in its order first and the new terms
    /// after, so these zeros leave every sum as it was. A brain of `kind` is returned as it
    /// is; a mind does not convert to a reflex brain (std::invalid_argument).
    Brain as(BrainKind kind) const;

    /// The action for `senses`; a mind decides from rest, with the mood of today's
    /// temperament. Nonfinite senses give a nonfinite action.
    Action decide(const Senses &senses) const;
    /// The action for `senses` and the objects near, `state` the mind's state before it, which
    /// becomes the state after it. A reflex brain leaves `state` alone and ignores `mood` and
    /// `objects`.
    Action decide(const Senses &senses, MindState &state, const Mood &mood,
                  const Objects &objects = {}) const;
    /// What decide() computes on its way, for a view that draws a brain at work: the value of
    /// every hidden unit (its squashed state), each within one of zero; for a mind also what
    /// each unit leaks toward (its squashed input) and the state after the step, the attention
    /// weight of each object slot (zero for an empty one, together one while a slot is filled)
    /// and the attended value; and the action.
    struct Thought {
        std::array<float, hidden_count> hidden{}, drive{};
        MindState state;
        std::array<float, objects::slots> attention{};
        Object attended{};
        Action action;
    };
    Thought think(const Senses &senses, const MindState &earlier = {}, const Mood &mood = {},
                  const Objects &objects = {}) const;
    /// A unit's time constant in decisions as a mind reads its gene (evo::mind), within
    /// [mind::least_time, mind::most_time]; 1 for a reflex brain.
    float time_constant(std::size_t unit) const;
    /// One step of gradient descent toward answering `senses` with the acceleration of
    /// `wanted`: every weight moves by `rate` against the gradient of the squared error, summed
    /// over forward and left. The call is not taught: its weights stay as they are, and
    /// `wanted.call` is ignored. A mind takes the step from `earlier`, its state held as a
    /// constant (truncation at one decision), and changes its sense, temperament and output
    /// weights and biases: its time constants and recurrent weights are left to evolution. A
    /// school (`Teaching::school`) also changes its attention: the weights on the attended
    /// value, the query's and the keys'; learning in a life leaves them alone. Returns that
    /// squared error as it was before the step.
    ///
    /// A school may give a second target (#633), `attend`: the object a teacher's steering
    /// answered, which a mind's attention should weigh. Its squared error, the attended value
    /// less that object's numbers summed over all nine, times AttentionTarget::weight, is added
    /// to the error the step descends; it depends on the attention weights alone, so it moves
    /// only the query and the keys. Only a mind under `Teaching::school` takes it, and only
    /// for a filled slot; a reflex brain, a life and no target (the default) take the step
    /// as without one, bit for bit. The error returned is the action's alone.
    enum class Teaching : std::uint8_t { life, school };
    struct AttentionTarget {
        /// The slot of `objects` to attend to.
        std::size_t slot{};
        /// The weight of its squared error beside the action's, finite and not negative.
        float weight{};
    };
    float learn(const Senses &senses, Action wanted, float rate, const MindState &earlier = {},
                const Mood &mood = {}, const Objects &objects = {}, Teaching teaching = Teaching::life,
                const AttentionTarget *attend = nullptr);
    /// A copy in which each gene changed with probability `chance` by a normal value of
    /// standard deviation `strength` (kinetra::standard_normal). Each gene takes one uniform
    /// draw of `random`, in the order of genome(), and a changed gene the draws of its normal
    /// value.
    Brain mutated(std::mt19937 &random, float chance, float strength) const;
    /// One step of reward learning of a mind (evo::reward), after it decided from `earlier`
    /// to `state` and did `done`: with `h` the hidden values of `state` and `h_prev` those of
    /// `earlier`, the critic's value `V = c . h + c0` and `V_prev = c . h_prev + c0`, the error
    /// `delta = state.reward + discount * V - V_prev`, clamped to reward::surprise_limit. Each
    /// output weight and bias moves by
    /// `rate * delta` times its trace, the critic by `rate * delta * h_prev` (its bias by
    /// `rate * delta`); then each trace decays by trace_decay and adds the output it belongs to
    /// (as `done` has it) times its hidden value (1 for a bias). A moved weight or critic number
    /// is clamped to reward::weight_limit. The reward is spent (zero)
    /// and `delta` kept as `state.surprise`. Only + - * and the squash; a reflex brain is left
    /// as it is.
    void reinforce(const MindState &earlier, MindState &state, const Action &done, float rate);

  private:
    BrainKind kind_{BrainKind::reflex};
    std::vector<float> genome_ = std::vector<float>(gene_count);
};

} // namespace evo
