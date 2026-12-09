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

/// What a body is. Size and elongation are carried at 1 and act on nothing yet: their costs
/// and their drift come with step 2 of #650. Hue and pattern act on no rule at all: they are
/// what a viewer sees of a line, so their drift is neutral, not selected.
struct Body {
    /// The body's size and its length over its width, both 1 for today's round body.
    float size{1}, elongation{1};
    /// Its color as a turn of the color wheel away from its tribe's color, within [0, 1):
    /// 0 is the tribe's own color, 0.5 the opposite hue.
    float hue{0};
    /// How strongly its body is marked, within [0, 1]: 0 is plain, 1 a dark mark over most
    /// of its body.
    float pattern{0};

    bool operator==(const Body &) const = default;
};

/// Genes of a body in the order the formats store them: size, elongation, hue, pattern. A
/// gene added later goes at the end, and a reader fills the genes a file lacks with their
/// defaults, so a file of fewer genes still reads.
inline constexpr std::size_t body_gene_count = 4;
std::array<float, body_gene_count> genes_of(const Body &body);
/// The body that `genes` describe, the first of them in the order of genes_of(); a gene
/// that `genes` lacks keeps its default. Nothing when there are more genes than a body has,
/// or when a gene is out of its range: a size or elongation that is not finite and positive,
/// a hue outside [0, 1) or a pattern outside [0, 1].
std::optional<Body> body_of(std::span<const float> genes);

/// How a creature tends to behave. Diligence is how much a grazer of a settling world works
/// (WorldSettings::diligence); a founder takes it from the world's settings, so it is not
/// part of a founder or a code.
struct Temperament {
    float diligence{};
};

/// `body` of a child: its hue turned and its pattern moved by normal steps of standard
/// deviation `drift`, a draw of `random` each, hue first; the hue wraps around the wheel and
/// the pattern stays within [0, 1]. Size and elongation stay. With a drift of zero `body`
/// itself, and nothing is drawn.
Body drifted(const Body &body, std::mt19937 &random, float drift);

} // namespace evo
