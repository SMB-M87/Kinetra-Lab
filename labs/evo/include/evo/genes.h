#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <random>
#include <span>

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
/// body_of() refuses one outside it.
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
/// Its radius, as it touches, eats, hunts and senses (in body radii), is its size times
/// WorldSettings::creature_radius; it is round for all of these, and its elongation shapes only
/// how it moves and how it is drawn.
struct BodyScale {
    float mass{1};
    /// mass^(3/4) and mass^(1/4).
    float kleiber{1}, lifetime{1};
    /// Top speed, the push forward and the push sideways, as shares of the settings'.
    float speed{1}, forward{1}, sideways{1};
    /// For drawing: its half length and half width as shares of its radius, sqrt(elongation)
    /// and its inverse, so that it covers the area of its round body.
    float length{1}, width{1};
};
/// The scale of `body`. With a mass of size squared, mass^(3/4) is size * sqrt(size) and
/// mass^(1/4) is sqrt(size): square roots alone, correctly rounded on every compiler.
BodyScale scale_of(const Body &body);

/// Genes of a body in the order the formats store them: size, elongation, hue, pattern. A
/// gene added later goes at the end, and a reader fills the genes a file lacks with their
/// defaults, so a file of fewer genes still reads.
inline constexpr std::size_t body_gene_count = 4;
std::array<float, body_gene_count> genes_of(const Body &body);
/// The body that `genes` describe, the first of them in the order of genes_of(); a gene
/// that `genes` lacks keeps its default. Nothing when there are more genes than a body has,
/// or when a gene is out of its range: a size outside size_range, an elongation outside
/// elongation_range, a hue outside [0, 1) or a pattern outside [0, 1].
std::optional<Body> body_of(std::span<const float> genes);

/// How a creature tends to behave. Diligence is how much a grazer of a settling world works
/// (WorldSettings::diligence); a founder takes it from the world's settings, so it is not
/// part of a founder or a code.
struct Temperament {
    float diligence{};
};

/// `body` of a child: its hue turned, its pattern, size and elongation moved by normal steps of
/// standard deviation `drift`, a draw of `random` each, in that order; the hue wraps around the
/// wheel and every other gene stays within its range. With a drift of zero `body` itself, and
/// nothing is drawn.
Body drifted(const Body &body, std::mt19937 &random, float drift);

} // namespace evo
