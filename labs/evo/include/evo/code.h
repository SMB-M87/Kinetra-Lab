#pragma once

#include "evo/world.h"

#include <string>
#include <string_view>

namespace evo {

/// A creature written as a code to share: text that a friend pastes or saves in a file to
/// load the same brain and role, for instance to let it duel with theirs.
///
/// The code is `EVO1-` and then URL-safe Base64 (A–Z, a–z, 0–9, `-`, `_`, no padding) of:
/// the brain's layout (senses, hidden units and outputs, a byte each), the role, the scale of
/// the genes as the four bytes of a float, each gene as one signed byte (the gene divided by
/// the scale, rounded), and a 32-bit FNV-1a checksum of all that. A brain of 435 genes is
/// about 600 characters.
///
/// A creature whose body or temperament differs from today's (evo/genes.h) is written as
/// `EVO2-`, which after the genes of the brain holds the number of its genes beside the brain,
/// a byte, and each of them as the four bytes of a float, exactly, before the checksum, in the
/// order of evo::genes_of(): the body's four, and the temperament's three only when they are
/// not the defaults. A creature of today's genes is still written as `EVO1-`, so a code shared
/// before bodies had genes shares as it was, and one of step 2's bodies as it was.
///
/// A mind (#651) is written as `EVO3-`: its kind (a byte, 1), its layout (senses, hidden
/// units, outputs and attention slots, a byte each), the role, a scale per group of genes as
/// four bytes each (the sense, temperament and output weights; the recurrent weights; the time
/// constants), each gene as one signed byte of its group's scale, the number of its genes
/// beside the brain, a byte that may be 0, and those genes as in `EVO2-`, then the checksum.
/// A mind of 639 genes is about 880 characters. A reflex brain is written as before.
///
/// A code keeps a brain to within half a scale step per gene, so a decoded brain decides
/// almost, not exactly, as the original did; encoding a decoded brain gives the same code.
/// A tribe is not kept: who the creature duels with gives it one.
std::string encode(const Brain &brain, Role role, const Body &body = {}, const Temperament &temperament = {},
                   const Mutation &mutation = {});

/// What a code holds.
struct Decoded {
    Brain brain;
    Role role{Role::grazer};
    /// Today's body and temperament for an `EVO1-` code; today's temperament for an `EVO2-`
    /// code of four genes. Its diligence is 0: a code does not carry it.
    Body body{};
    Temperament temperament{};
    /// Factors of 1 unless the code holds them.
    Mutation mutation{};
};

/// Reads a code that encode() wrote; spaces and line breaks around it and within it are
/// ignored, so a code that a mail program wrapped still reads. Throws std::invalid_argument
/// that says what is wrong for anything else: none of `EVO1-`, `EVO2-` and `EVO3-`, a character
/// outside the alphabet, a length that is not this layout's, a brain of another kind or layout, a
/// checksum that does not match (a character changed), an unknown role, more genes beside the
/// brain than this program knows, or a gene out of its range (evo::genes_from). Genes that a
/// code lacks keep their defaults.
Decoded decode(std::string_view code);

} // namespace evo
