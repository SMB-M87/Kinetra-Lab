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
/// A creature whose body differs from today's (evo::Body) is written as `EVO2-`, which after
/// the genes of the brain holds the number of the body's genes, a byte, and each of them as
/// the four bytes of a float, exactly, before the checksum; a body of today's genes is still
/// written as `EVO1-`, so a code shared before bodies had genes shares as it was.
///
/// A code keeps a brain to within half a scale step per gene, so a decoded brain decides
/// almost, not exactly, as the original did; encoding a decoded brain gives the same code.
/// A tribe is not kept: who the creature duels with gives it one.
std::string encode(const Brain &brain, Role role, const Body &body = {});

/// What a code holds.
struct Decoded {
    Brain brain;
    Role role{Role::grazer};
    /// Today's body for an `EVO1-` code.
    Body body{};
};

/// Reads a code that encode() wrote; spaces and line breaks around it and within it are
/// ignored, so a code that a mail program wrapped still reads. Throws std::invalid_argument
/// that says what is wrong for anything else: neither `EVO1-` nor `EVO2-`, a character
/// outside the alphabet, a length that is not this layout's, a brain of another layout, a
/// checksum that does not match (a character changed), an unknown role, more genes of a body
/// than this program knows, or a gene of a body out of its range (evo::body_of). Genes of a
/// body that a code lacks keep their defaults.
Decoded decode(std::string_view code);

} // namespace evo
