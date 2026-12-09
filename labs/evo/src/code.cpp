#include "evo/code.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace evo {
namespace {
/// A code of a creature whose body is today's keeps version 1, as before bodies had genes;
/// version 2 adds the genes of its body.
constexpr std::string_view prefix = "EVO1-", genes_prefix = "EVO2-", mind_prefix = "EVO3-";
constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
/// Largest size of a gene as a byte: a gene of the scale is this many steps.
constexpr int steps = 127;
/// Bytes before the genes: the layout, the role and the scale.
constexpr std::size_t head = 3 + 1 + 4;
constexpr std::size_t brain_payload = head + gene_count;
/// A mind's code (#651): its kind, its layout (senses, hidden units, outputs, attention slots)
/// and the role, then a scale per group of genes, so that a time constant does not cost the
/// weights their precision: the sense, temperament and output weights; the recurrent weights;
/// the time constants; the attention's weights (#651 step 2). A code of a mind written before
/// attention has no attention slots and its first three groups; it decodes with its attention
/// zero.
constexpr std::size_t mind_head = 6;
constexpr std::array<std::size_t, 5> mind_group_starts{0, mind::recurrent, mind::times, mind::first_count,
                                                       mind::count};
/// The bounds of the groups of a mind's genes with `slots` attention slots.
std::span<const std::size_t> mind_groups(std::size_t slots) {
    return std::span<const std::size_t>(mind_group_starts).first(slots == 0 ? 4 : 5);
}
std::size_t mind_payload(std::size_t slots) {
    const auto starts = mind_groups(slots);
    return mind_head + 4 * (starts.size() - 1) + starts.back();
}

[[noreturn]] void refuse(const std::string &what) {
    throw std::invalid_argument("Invalid creature code: " + what);
}

std::uint32_t checksum(const std::vector<std::uint8_t> &bytes, std::size_t count) {
    std::uint32_t hash = 2166136261u;
    for (std::size_t index = 0; index < count; ++index) {
        hash ^= bytes[index];
        hash *= 16777619u;
    }
    return hash;
}

void put32(std::vector<std::uint8_t> &bytes, std::uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8)
        bytes.push_back(static_cast<std::uint8_t>(value >> shift));
}

std::uint32_t get32(const std::vector<std::uint8_t> &bytes, std::size_t at) {
    std::uint32_t value = 0;
    for (std::size_t index = 0; index < 4; ++index)
        value = value << 8 | bytes[at + index];
    return value;
}

/// The size of the largest gene.
float largest(std::span<const float> genome) {
    float most = 0;
    for (const float gene : genome) {
        const float size = gene < 0 ? -gene : gene;
        most = size > most ? size : most;
    }
    return most;
}

/// `value`, within [-steps, steps], rounded half away from zero.
int nearest_step(float value) {
    const int rounded = static_cast<int>(value < 0 ? value - 0.5f : value + 0.5f);
    return rounded < -steps ? -steps : (rounded > steps ? steps : rounded);
}
} // namespace

std::string encode(const Brain &brain, Role role, const Body &body, const Temperament &temperament,
                   const Mutation &mutation) {
    const auto &genome = brain.genome();
    const bool mind = brain.kind() == BrainKind::mind;
    std::vector<std::uint8_t> bytes;
    if (mind)
        bytes.push_back(static_cast<std::uint8_t>(BrainKind::mind));
    bytes.insert(bytes.end(),
                 {static_cast<std::uint8_t>(senses::count), static_cast<std::uint8_t>(hidden_count),
                  static_cast<std::uint8_t>(output_count)});
    if (mind)
        bytes.push_back(static_cast<std::uint8_t>(mind::attention_slots));
    bytes.push_back(static_cast<std::uint8_t>(role));
    // A reflex brain is one group of genes; a mind's groups each take a scale of their own.
    const std::array<std::size_t, 2> reflex_group{0, gene_count};
    const auto starts =
        mind ? mind_groups(mind::attention_slots) : std::span<const std::size_t>(reflex_group);
    std::vector<float> scales;
    for (std::size_t group = 0; group + 1 < starts.size(); ++group) {
        scales.push_back(
            largest(std::span(genome).subspan(starts[group], starts[group + 1] - starts[group])) / steps);
        put32(bytes, std::bit_cast<std::uint32_t>(scales.back()));
    }
    for (std::size_t group = 0; group < scales.size(); ++group)
        for (std::size_t gene = starts[group]; gene < starts[group + 1]; ++gene)
            bytes.push_back(static_cast<std::uint8_t>(static_cast<std::int8_t>(
                scales[group] > 0 ? nearest_step(genome[gene] / scales[group]) : 0)));
    const bool with_genes = body != Body{} || !usual(temperament) || !usual(mutation);
    // A mind's code always says how many genes beside its brain follow.
    if (mind && !with_genes)
        bytes.push_back(0);
    if (with_genes) {
        const auto genes = genes_of(body, temperament, mutation);
        bytes.push_back(static_cast<std::uint8_t>(genes.size()));
        for (const float gene : genes)
            put32(bytes, std::bit_cast<std::uint32_t>(gene));
    }
    put32(bytes, checksum(bytes, bytes.size()));
    std::string code(mind ? mind_prefix : with_genes ? genes_prefix : prefix);
    // Three bytes are four characters; a last group of one or two bytes is two or three.
    for (std::size_t at = 0; at < bytes.size(); at += 3) {
        const std::size_t count = std::min<std::size_t>(3, bytes.size() - at);
        std::uint32_t group = 0;
        for (std::size_t index = 0; index < 3; ++index)
            group = group << 8 | (index < count ? bytes[at + index] : 0u);
        for (std::size_t index = 0; index <= count; ++index)
            code += alphabet[(group >> (18 - 6 * index)) & 63];
    }
    return code;
}

Decoded decode(std::string_view code) {
    std::string clean;
    for (const char c : code)
        if (c != ' ' && c != '\n' && c != '\r' && c != '\t')
            clean += c;
    const bool mind = clean.starts_with(mind_prefix);
    const bool with_genes = mind || clean.starts_with(genes_prefix);
    if (!with_genes && !clean.starts_with(prefix))
        refuse("it does not start with " + std::string(prefix) + ", " + std::string(genes_prefix) + " or " +
               std::string(mind_prefix));
    const std::string_view text = std::string_view(clean).substr(prefix.size());
    std::vector<std::uint8_t> bytes;
    std::uint32_t group = 0;
    int bits = 0;
    for (const char c : text) {
        const auto value = alphabet.find(c);
        if (value == std::string_view::npos)
            refuse(std::string("the character '") + c + "' is not part of a code");
        group = group << 6 | static_cast<std::uint32_t>(value);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            bytes.push_back(static_cast<std::uint8_t>(group >> bits));
            group &= (1u << bits) - 1;
        }
    }
    // A mind's code starts with its kind; its layout then follows as a reflex brain's does.
    const std::size_t at = mind ? 1 : 0;
    if (mind && !bytes.empty() && bytes[0] != static_cast<std::uint8_t>(BrainKind::mind))
        refuse("its kind of brain " + std::to_string(bytes[0]) + " is not a mind");
    if (bytes.size() >= at + 3 &&
        (bytes[at] != senses::count || bytes[at + 1] != hidden_count || bytes[at + 2] != output_count))
        refuse("its brain has " + std::to_string(bytes[at]) + " senses, " + std::to_string(bytes[at + 1]) +
               " hidden units and " + std::to_string(bytes[at + 2]) + " outputs, and this program's " +
               std::to_string(senses::count) + ", " + std::to_string(hidden_count) + " and " +
               std::to_string(output_count));
    if (mind && bytes.size() >= 5 && bytes[4] != 0 && bytes[4] != mind::attention_slots)
        refuse("its mind attends to " + std::to_string(bytes[4]) + " objects, and this program's to " +
               std::to_string(mind::attention_slots));
    const std::size_t slots = mind && bytes.size() >= 5 ? bytes[4] : 0;
    // A code of version 2 or 3 says after the brain how many genes beside it follow, four bytes each.
    const std::size_t brain_bytes = mind ? mind_payload(slots) : brain_payload;
    const std::size_t body_genes =
        with_genes && bytes.size() > brain_bytes ? std::size_t{bytes[brain_bytes]} : 0;
    const std::size_t payload = with_genes ? brain_bytes + 1 + 4 * body_genes : brain_bytes;
    if (bytes.size() != payload + 4)
        refuse("it holds " + std::to_string(bytes.size()) + " bytes, and a creature " +
               std::to_string(payload + 4) + ": a part is missing or added");
    if (checksum(bytes, payload) != get32(bytes, payload))
        refuse("its checksum does not match: a character was changed");
    if (body_genes > line_gene_count)
        refuse("it has " + std::to_string(body_genes) + " genes beside its brain, and this program knows " +
               std::to_string(line_gene_count));
    const std::size_t role_at = mind ? 5 : 3;
    if (bytes[role_at] > static_cast<std::uint8_t>(Role::hunter))
        refuse("its role " + std::to_string(bytes[role_at]) + " is unknown");
    const std::array<std::size_t, 2> reflex_group{0, gene_count};
    const auto starts = mind ? mind_groups(slots) : std::span<const std::size_t>(reflex_group);
    const std::size_t groups = starts.size() - 1, first_gene = role_at + 1 + 4 * groups;
    std::vector<float> genome(gene_count_of(mind ? BrainKind::mind : BrainKind::reflex));
    for (std::size_t part = 0; part < groups; ++part) {
        const float scale = std::bit_cast<float>(get32(bytes, role_at + 1 + 4 * part));
        if (!(scale >= 0) || scale > 1e30f)
            refuse("its scale is not a size");
        for (std::size_t gene = starts[part]; gene < starts[part + 1]; ++gene)
            genome[gene] = static_cast<float>(static_cast<std::int8_t>(bytes[first_gene + gene])) * scale;
    }
    std::vector<float> genes(body_genes);
    for (std::size_t gene = 0; gene < body_genes; ++gene)
        genes[gene] = std::bit_cast<float>(get32(bytes, brain_bytes + 1 + 4 * gene));
    const auto line = genes_from(genes);
    if (!line)
        refuse("a gene of its body, temperament or mutation is out of its range");
    return {Brain(mind ? BrainKind::mind : BrainKind::reflex, std::move(genome)),
            static_cast<Role>(bytes[role_at]), line->body, line->temperament, line->mutation};
}

} // namespace evo
