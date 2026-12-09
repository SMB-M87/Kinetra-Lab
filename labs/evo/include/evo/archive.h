#pragma once

#include "evo/world.h"

#include <cstdint>
#include <istream>
#include <ostream>
#include <vector>

namespace evo {

/// A generation kept to look at again: every creature of a meadow at one moment, with its
/// brain and its place in the line of descent, and when and where it was taken.
struct Snapshot {
    /// Seed of the meadow, and its ticks when the snapshot was taken.
    std::uint32_t seed{};
    std::uint64_t tick{};
    /// The creatures, oldest first. Position, velocity, facing and action are not kept: a
    /// stored generation starts in a fresh meadow.
    std::vector<Creature> creatures;
};

/// The creatures of `world` as they stand, for the meadow of `seed`.
Snapshot snapshot(const World &world, std::uint32_t seed);

/// Writes `snapshot` as text: a header, then a line per creature with its numbers, its
/// genome and, when any body or temperament differs from today's (evo/genes.h) or the brains
/// are minds, its genes beside the brain (evo::genes_of). A generation of minds is version 5
/// and names the kind of its brains in its header. Throws std::invalid_argument for brains of
/// two kinds. Every
/// float is written as the eight hexadecimal digits of its bits, so read() returns the same
/// values bit for bit, on every platform.
void write(std::ostream &out, const Snapshot &snapshot);

/// Reads what write() wrote. Throws std::runtime_error that says what is wrong for anything
/// else: another format or version, a brain of another layout, a missing or malformed line,
/// a number out of range, a value that is not finite.
Snapshot read(std::istream &in);

/// The creatures of `snapshot` as founders, each with its own brain, tribe, role, body and temperament, in
/// order.
std::vector<Founder> founders(const Snapshot &snapshot);

} // namespace evo
