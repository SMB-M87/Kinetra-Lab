#pragma once

#include "evo/brain.h"

#include <array>
#include <cstddef>
#include <optional>
#include <random>
#include <span>
#include <vector>

namespace evo {

/// The genome in parts (#650): beside the brain (evo/brain.h), whose weights keep their
/// layout, a creature inherits a body and a temperament. Every gene starts at the value that
/// gives the world as it was before the genes existed, and changes only when an option of
/// the world lets it drift, from a random stream of its own; with every drift off a world
/// runs exactly as it did.

/// What a body is. Size and elongation set what the body costs and how it moves
/// (BodyScale); hue and pattern act on no rule at all: they are what a viewer sees of a line,
/// so their drift is neutral, not selected.
struct Body {
    /// The body's size, as a scale of its radius, within size_range; and its length over its
    /// width, within elongation_range. Both 1 for the round body every creature had before.
    float size{1}, elongation{1};
    /// Its color as a turn of the color wheel away from its tribe's color, within [0, 1):
    /// 0 is the tribe's own color, 0.5 the opposite hue.
    float hue{0};
    /// How strongly its body is marked, within [0, 1]: 0 is plain, 1 a dark mark over most
    /// of its body.
    float pattern{0};

    bool operator==(const Body &) const = default;
};

/// The sizes and elongations a body can have: drift keeps a gene within its range, and
/// genes_from() refuses one outside it.
inline constexpr float size_range[2]{0.5f, 2}, elongation_range[2]{1, 3};

/// What a body's size and elongation do (#650), as factors of WorldSettings' values for the
/// body of size 1 and elongation 1, which are all exactly 1 for it. The body is flat: its mass
/// grows with its area, the square of its size. From biology and physics:
/// - It burns energy at rest and in motion by Kleiber's law, mass^(3/4): a larger body burns
///   more in all, less per unit of mass.
/// - It stores energy, and pays for a child, in proportion to its mass; with burn growing
///   slower than mass, it outlasts hunger for longer, by mass^(1/4).
/// - It lives mass^(1/4) times as long, as lifespans grow across animals.
/// - Its muscles' power grows as its burn does, so its acceleration falls as mass^(-1/4), and
///   its top speed with it. Length eases its way straight ahead and hinders a turn: by the
///   fourth root of its elongation forward, and by its inverse sideways.
/// - Under Movement::body (#652) its drag forward is its push over its top speed, so full
///   thrust ends at that speed; sideways a keel makes it elongation times stronger. It turns
///   toward an asked turn in a time that grows with its size and its length, as a larger and
///   longer body has more to swing round, and at most at a rate that falls with its length.
/// Its radius, as it touches, eats, hunts and senses (in body radii), is its size times
/// WorldSettings::creature_radius; it is round for all of these, and its elongation shapes only
/// how it moves and how it is drawn.
struct BodyScale {
    float mass{1};
    /// mass^(3/4) and mass^(1/4).
    float kleiber{1}, lifetime{1};
    /// Top speed, the push forward and the push sideways, as shares of the settings'.
    float speed{1}, forward{1}, sideways{1};
    /// Under Movement::body, as shares of WorldSettings' values for the round body of size 1:
    /// the drag forward (forward / speed) and sideways (that times elongation), relative to
    /// max_acceleration / max_speed; the turn time (size times elongation), relative to
    /// turn_time; and the turn rate at rest (1 / elongation), relative to turn_rate.
    float forward_drag{1}, side_drag{1}, turn_time{1}, turn_rate{1};
    /// For drawing: its half length and half width as shares of its radius, sqrt(elongation)
    /// and its inverse, so that it covers the area of its round body.
    float length{1}, width{1};
};
/// The scale of `body`. With a mass of size squared, mass^(3/4) is size * sqrt(size) and
/// mass^(1/4) is sqrt(size): square roots alone, correctly rounded on every compiler.
BodyScale scale_of(const Body &body);

/// How a creature tends to behave, after the boldness-shyness axis that animal behaviour
/// research measures (#650). Its genes set the thresholds of the fixed jobs, so that two
/// creatures with one brain still act differently; the brain does not read them. Each starts
/// at the value that gives the world as it was before the genes existed.
struct Temperament {
    /// How much a grazer of a settling world works (WorldSettings::diligence). A founder takes
    /// it from the world's settings and a child from its parent, changed by
    /// WorldSettings::diligence_drift from a stream of its own; it is not one of the genes a
    /// line carries in its founder or its code.
    float diligence{};
    /// How close a grazer of a settling world works to a hunter, within boldness_range: it
    /// sees a hunter as a threat within (2 - boldness) times the reach of
    /// World::hunter_in_sight(), so a bold one goes on working where a shy one walks to its fire.
    float boldness{1};
    /// How often it tries a move beside its brain's in experience mode
    /// (WorldSettings::experience_rate, #552): the chance at each decision, within [0, 1].
    float curiosity{.25f};
    /// How far from its camp a grazer of a settling world still counts as home, as a share of
    /// WorldSettings::camp_spacing within sociability_range: a solitary one stops walking home
    /// to the fire, the carts and the field, and founds a camp of its own, nearer its camp than
    /// a sociable one does.
    float sociability{1};

    bool operator==(const Temperament &) const = default;
};

/// The boldness and sociability a temperament can have: drift keeps a gene within its range,
/// and genes_from() refuses one outside it.
inline constexpr float boldness_range[2]{.5f, 1.5f}, sociability_range[2]{.5f, 2};

/// Whether the genes a line carries of `temperament` (all but its diligence) are the defaults.
bool usual(const Temperament &temperament);

/// `temperament` as a mind feels it (#651): its boldness, curiosity, sociability and diligence,
/// each minus its default, the diligence's being `usual_diligence`, the world's
/// (WorldSettings::diligence). Zero for a creature of today's temperament.
Mood mood_of(const Temperament &temperament, float usual_diligence);

/// How fast a line changes (#650): its mutation chance and strength as factors of
/// WorldSettings::mutation_chance and mutation_strength, within mutation_range. A child's brain
/// mutates with the settings times its own factors, and its body and temperament drift by
/// steps scaled by its strength factor. Both are 1 for every line until
/// WorldSettings::mutation_adaptation lets them change at birth (adapted()), so that how fast
/// a line changes is itself inherited and selected: its evolvability.
struct Mutation {
    float chance{1}, strength{1};

    bool operator==(const Mutation &) const = default;
};

/// The factors a mutation gene can have: a factor of 1/8 to 8 of the world's chance and
/// strength. adapted() keeps a gene within it, and genes_from() refuses one outside it.
inline constexpr float mutation_range[2]{.125f, 8};

/// WorldSettings::mutation_adaptation with `--evolve-mutation`: a step of standard deviation
/// 0.2 in the logarithm, so that a factor moves by about a fifth per generation and crosses
/// its range in a few dozen generations of selection, not in one.
inline constexpr float evolved_mutation_adaptation = 0.2f;

/// Whether `mutation` is the default, factors of 1.
bool usual(const Mutation &mutation);

/// Genes beside the brain that a line carries, in the order the formats store them as one list: the
/// body's size, elongation, hue and pattern, then the temperament's boldness, curiosity and
/// sociability, then the mutation's chance and strength. A gene added later goes at the end, and a
/// reader fills the genes a file lacks with their defaults, so a file of fewer genes still reads
/// and a new gene needs no new version.
inline constexpr std::size_t body_gene_count = 4, line_gene_count = body_gene_count + 3 + 2;

/// The genes beside the brain of a line.
struct LineGenes {
    Body body{};
    /// Its diligence is not among them and stays 0.
    Temperament temperament{};
    Mutation mutation{};

    bool operator==(const LineGenes &) const = default;
};

/// The genes of `body`, `temperament` and `mutation` in the order of the list: the body's
/// four; the temperament's three when it or the mutation is not usual(); and the mutation's two
/// when it is not usual(). A file whose temperaments and mutations are all the defaults is so
/// written as it was before they were genes, and a gene keeps its position in the list.
std::vector<float> genes_of(const Body &body, const Temperament &temperament = {},
                            const Mutation &mutation = {});
/// What `genes` describe, the first of them in the list's order; a gene that `genes` lacks
/// keeps its default. Nothing when there are more genes than the list has, or when a gene is
/// out of its range: a size outside size_range, an elongation outside elongation_range, a hue
/// outside [0, 1), a pattern outside [0, 1], a boldness outside boldness_range, a curiosity
/// outside [0, 1], a sociability outside sociability_range, or a mutation factor outside
/// mutation_range.
std::optional<LineGenes> genes_from(std::span<const float> genes);

/// `body` of a child: its hue turned, its pattern, size and elongation moved by normal steps of
/// standard deviation `drift`, a draw of `random` each, in that order; the hue wraps around the
/// wheel and every other gene stays within its range. With a drift of zero `body` itself, and
/// nothing is drawn.
Body drifted(const Body &body, std::mt19937 &random, float drift);

/// `temperament` of a child: its boldness, curiosity and sociability moved by normal steps of
/// standard deviation `drift`, a draw of `random` each, in that order, each kept within its
/// range; its diligence is left as it is. With a drift of zero `temperament` itself, and
/// nothing is drawn.
Temperament drifted(const Temperament &temperament, std::mt19937 &random, float drift);

/// `mutation` of a child, by the self-adaptation of evolution strategies (Schwefel): its chance
/// and then its strength each multiplied by a log-normal step, `exp(adaptation * N(0, 1))`, a
/// draw of `random` each, and kept within mutation_range. The exponential is kinetra::exp, the
/// same on every platform. With an adaptation of zero `mutation` itself, and nothing is drawn.
Mutation adapted(const Mutation &mutation, std::mt19937 &random, float adaptation);

} // namespace evo
