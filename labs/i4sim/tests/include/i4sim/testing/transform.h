#pragma once
// The metamorphic transformations of an i4sim floor (#243, step 11): a quarter turn, a
// translation and a relabeling of the movers. A transformed blueprint is the same factory seen
// otherwise, so a correct simulation gives the transformed run: within a tolerance on a short
// scenario, in distribution on a long run (design D13,
// https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#metamorphic-tests).
// The metamorphic suite and i4sim's adapter for kinetra_bench share these.
#include "i4sim/blueprint/blueprint.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace i4sim::test {
/// How a floor is transformed, applied in this order: turned, then moved, then its movers
/// relabeled. The default changes nothing.
struct FloorTransform {
    /// Quarter turns clockwise as the floor is drawn (Y down), 0 to 3: a point (x, y) of a W by H
    /// floor goes to (H - y, x) of an H by W floor. An odd count needs square movers, since a
    /// mover model's footprint does not turn, and a floor and cell that swap their sides.
    int quarter_turns{};
    /// Millimeters the floor moves by in the world, at least zero and a whole number of cells on
    /// each axis (of the turned floor), so that its route grid lies on the world's. It moves the
    /// floor's origin (`Blueprint::origin`), not its coordinates: i4sim simulates in floor
    /// coordinates, so a moved floor runs bit for bit as the unmoved one (#381).
    Vec2 offset{};
    /// The movers' new order: `order[i]` is the index in the original blueprint of the mover
    /// at index i of the transformed one; empty for the original order. Indices decide ties
    /// and priorities, so a relabeled floor is the same factory with other tie-breaks.
    std::vector<std::size_t> order;

    /// Whether this transform changes nothing.
    bool identity() const { return quarter_turns == 0 && offset == Vec2{} && order.empty(); }
};

/// `blueprint` transformed by `transform`: floor, cells, movers, producers and their
/// processing places, and zones. Ids and models stay with their unit. Throws
/// std::invalid_argument when the transform does not apply: quarter turns outside 0 to 3, an
/// odd count with a mover model whose footprint is not square or a floor that is not a whole
/// number of cells, an offset that is negative, not finite or no whole number of cells, or an
/// order that is not a permutation of the movers.
Blueprint transformed(const Blueprint &blueprint, const FloorTransform &transform);

/// Where the point `point` of a floor of size `dimension` lies after `transform`, in the
/// transformed floor's coordinates, in millimeters; for a mover's center or a goal. Neither the
/// order nor a move changes the point: a move changes only the floor's origin.
Vec2 transformed_point(Vec2 point, Vec2 dimension, const FloorTransform &transform);

/// The order that reverses `movers` movers.
std::vector<std::size_t> reversed_order(std::size_t movers);

/// An order of `movers` movers drawn from `seed`, the same on every machine.
std::vector<std::size_t> shuffled_order(std::size_t movers, std::uint32_t seed);

/// The transform of a variant's `transform` object, as an experiment file writes it:
/// `rotate` (degrees: 0, 90, 180 or 270), `translate` (`{"x": mm, "y": mm}`) and `relabel`
/// (`"none"`, `"reverse"`, or `"shuffle"`, an order drawn from the run's seed). `relabel` is
/// returned apart, since a shuffle needs the floor and the seed; `context` names the object
/// in an error. Throws std::runtime_error naming an unknown property or an invalid value.
struct VariantTransform {
    enum class Relabel { none, reverse, shuffle };
    int quarter_turns{};
    Vec2 offset{};
    Relabel relabel{Relabel::none};

    /// Whether the transform changes nothing.
    bool identity() const { return quarter_turns == 0 && offset == Vec2{} && relabel == Relabel::none; }
    /// The floor transform of a run of `movers` movers with `seed`.
    FloorTransform floor(std::size_t movers, std::uint32_t seed) const;
};
VariantTransform parse_variant_transform(const std::string &json, const std::string &context);

/// A variant's JSON object split into its motion settings, everything but `transform`,
/// `numerics` and `geometry`, its `transform` object, its `numerics` object and its `geometry`
/// object, `{}` without one, all as JSON text. Text that is no JSON object is returned as the
/// motion settings, for parse_motion_settings() to refuse.
struct VariantParts {
    std::string motion, transform, numerics, geometry;
};
VariantParts split_variant(const std::string &json);
} // namespace i4sim::test
