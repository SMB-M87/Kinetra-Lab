#include "evo/code.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace evo {
namespace {
/// A code of a creature whose body is today's keeps version 1, as before bodies had genes;
/// version 2 adds the genes of its body.
constexpr std::string_view prefix = "EVO1-", genes_prefix = "EVO2-";
constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
/// Largest size of a gene as a byte: a gene of the scale is this many steps.
constexpr int steps = 127;
/// Bytes before the genes: the layout, the role and the scale.
constexpr std::size_t head = 3 + 1 + 4;
constexpr std::size_t brain_payload = head + gene_count;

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
float largest(const Genome &genome) {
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
    const float scale = largest(genome) / steps;
    std::vector<std::uint8_t> bytes{static_cast<std::uint8_t>(senses::count),
                                    static_cast<std::uint8_t>(hidden_count),
                                    static_cast<std::uint8_t>(output_count), static_cast<std::uint8_t>(role)};
    put32(bytes, std::bit_cast<std::uint32_t>(scale));
    for (const float gene : genome)
        bytes.push_back(
            static_cast<std::uint8_t>(static_cast<std::int8_t>(scale > 0 ? nearest_step(gene / scale) : 0)));
    const bool with_genes = body != Body{} || !usual(temperament) || !usual(mutation);
    if (with_genes) {
        const auto genes = genes_of(body, temperament, mutation);
        bytes.push_back(static_cast<std::uint8_t>(genes.size()));
        for (const float gene : genes)
            put32(bytes, std::bit_cast<std::uint32_t>(gene));
    }
    put32(bytes, checksum(bytes, bytes.size()));
    std::string code(with_genes ? genes_prefix : prefix);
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
    const bool with_genes = clean.starts_with(genes_prefix);
    if (!with_genes && !clean.starts_with(prefix))
        refuse("it does not start with " + std::string(prefix) + " or " + std::string(genes_prefix));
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
    if (bytes.size() >= 3 &&
        (bytes[0] != senses::count || bytes[1] != hidden_count || bytes[2] != output_count))
        refuse("its brain has " + std::to_string(bytes[0]) + " senses, " + std::to_string(bytes[1]) +
               " hidden units and " + std::to_string(bytes[2]) + " outputs, and this program's " +
               std::to_string(senses::count) + ", " + std::to_string(hidden_count) + " and " +
               std::to_string(output_count));
    // A code of version 2 says after the brain how many genes beside it follow, four bytes each.
    const std::size_t body_genes =
        with_genes && bytes.size() > brain_payload ? std::size_t{bytes[brain_payload]} : 0;
    const std::size_t payload = with_genes ? brain_payload + 1 + 4 * body_genes : brain_payload;
    if (bytes.size() != payload + 4)
        refuse("it holds " + std::to_string(bytes.size()) + " bytes, and a creature " +
               std::to_string(payload + 4) + ": a part is missing or added");
    if (checksum(bytes, payload) != get32(bytes, payload))
        refuse("its checksum does not match: a character was changed");
    if (body_genes > line_gene_count)
        refuse("it has " + std::to_string(body_genes) + " genes beside its brain, and this program knows " +
               std::to_string(line_gene_count));
    if (bytes[3] > static_cast<std::uint8_t>(Role::hunter))
        refuse("its role " + std::to_string(bytes[3]) + " is unknown");
    const float scale = std::bit_cast<float>(get32(bytes, 4));
    if (!(scale >= 0) || scale > 1e30f)
        refuse("its scale is not a size");
    Genome genome;
    for (std::size_t gene = 0; gene < gene_count; ++gene)
        genome[gene] = static_cast<float>(static_cast<std::int8_t>(bytes[head + gene])) * scale;
    std::vector<float> genes(body_genes);
    for (std::size_t gene = 0; gene < body_genes; ++gene)
        genes[gene] = std::bit_cast<float>(get32(bytes, brain_payload + 1 + 4 * gene));
    const auto line = genes_from(genes);
    if (!line)
        refuse("a gene of its body, temperament or mutation is out of its range");
    return {Brain(genome), static_cast<Role>(bytes[3]), line->body, line->temperament, line->mutation};
}

} // namespace evo
