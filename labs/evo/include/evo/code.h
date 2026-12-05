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
/// A code keeps a brain to within half a scale step per gene, so a decoded brain decides
/// almost, not exactly, as the original did; encoding a decoded brain gives the same code.
/// A tribe is not kept: who the creature duels with gives it one.
std::string encode(const Brain &brain, Role role);

/// What a code holds.
struct Decoded {
    Brain brain;
    Role role{Role::grazer};
};

/// Reads a code that encode() wrote; spaces and line breaks around it and within it are
/// ignored, so a code that a mail program wrapped still reads. Throws std::invalid_argument
/// that says what is wrong for anything else: no `EVO1-`, a character outside the alphabet,
/// a length that is not this layout's, a brain of another layout, an unknown role, or a
/// checksum that does not match (a character changed).
Decoded decode(std::string_view code);

} // namespace evo
