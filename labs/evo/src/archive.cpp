#include "evo/archive.h"

#include <bit>
#include <charconv>
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace evo {
namespace {
constexpr std::string_view magic = "evo-snapshot", layout = "senses";
/// Version 2 added the role after the tribe, version 3 the number of outputs to the layout.
constexpr int version = 3;
/// More creatures than any meadow holds; a file that claims more is refused before memory is.
constexpr std::uint64_t most_creatures = 1'000'000;

[[noreturn]] void refuse(const std::string &what) {
    throw std::runtime_error("Invalid snapshot: " + what);
}

void put_float(std::ostream &out, float value) {
    constexpr std::string_view digits = "0123456789abcdef";
    const auto bits = std::bit_cast<std::uint32_t>(value);
    for (int shift = 28; shift >= 0; shift -= 4)
        out.put(digits[(bits >> shift) & 0xf]);
}

float float_of(std::string_view text, const std::string &what) {
    std::uint32_t bits = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), bits, 16);
    if (text.size() != 8 || error != std::errc{} || end != text.data() + text.size())
        refuse(what + " is not eight hexadecimal digits");
    const float value = std::bit_cast<float>(bits);
    if (!std::isfinite(value))
        refuse(what + " is not finite");
    return value;
}

/// The next word of `line` as a whole number of at most `most`.
std::uint64_t number(std::istringstream &line, const std::string &what, std::uint64_t most) {
    std::string word;
    line >> word;
    std::uint64_t value = 0;
    const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), value);
    if (word.empty() || error != std::errc{} || end != word.data() + word.size() || value > most)
        refuse(what + " is missing or out of range");
    return value;
}

/// The next line of `in`, which must start with the word `key`, without that word.
std::istringstream keyed_line(std::istream &in, std::string_view key) {
    std::string text, word;
    if (!std::getline(in, text))
        refuse("the line '" + std::string(key) + "' is missing");
    std::istringstream line(text);
    line >> word;
    if (word != key)
        refuse("expected '" + std::string(key) + "' and found '" + word + "'");
    return line;
}
} // namespace

Snapshot snapshot(const World &world, std::uint32_t seed) {
    return {seed, world.ticks(), {world.creatures().begin(), world.creatures().end()}};
}

void write(std::ostream &out, const Snapshot &snapshot) {
    out << magic << ' ' << version << '\n'
        << layout << ' ' << senses::count << ' ' << hidden_count << ' ' << output_count << '\n'
        << "seed " << snapshot.seed << '\n'
        << "tick " << snapshot.tick << '\n'
        << "creatures " << snapshot.creatures.size() << '\n';
    for (const auto &creature : snapshot.creatures) {
        out << "c " << creature.id << ' ' << creature.parent << ' ' << creature.generation << ' '
            << static_cast<unsigned>(creature.tribe) << ' ' << static_cast<unsigned>(creature.role) << ' '
            << creature.eaten << ' ' << creature.children << ' ';
        put_float(out, creature.energy);
        out.put(' ');
        put_float(out, creature.age);
        out.put(' ');
        for (const float gene : creature.brain.genome())
            put_float(out, gene);
        out.put('\n');
    }
}

Snapshot read(std::istream &in) {
    constexpr std::uint64_t most32 = 0xffffffffu;
    auto header = keyed_line(in, magic);
    if (number(header, "the version", most32) != version)
        refuse("this program reads version " + std::to_string(version));
    auto brain = keyed_line(in, layout);
    if (number(brain, "the number of senses", most32) != senses::count ||
        number(brain, "the number of hidden units", most32) != hidden_count ||
        number(brain, "the number of outputs", most32) != output_count)
        refuse("its brains have another layout than this program's " + std::to_string(senses::count) +
               " senses, " + std::to_string(hidden_count) + " hidden units and " +
               std::to_string(output_count) + " outputs");
    Snapshot snapshot;
    auto seed = keyed_line(in, "seed");
    snapshot.seed = static_cast<std::uint32_t>(number(seed, "the seed", most32));
    auto tick = keyed_line(in, "tick");
    snapshot.tick = number(tick, "the tick", ~std::uint64_t{0});
    auto creatures = keyed_line(in, "creatures");
    const auto count = number(creatures, "the number of creatures", most_creatures);
    for (std::uint64_t index = 0; index < count; ++index) {
        const std::string where = "creature " + std::to_string(index + 1);
        auto line = keyed_line(in, "c");
        Creature creature;
        creature.id = static_cast<std::uint32_t>(number(line, where + "'s number", most32));
        creature.parent = static_cast<std::uint32_t>(number(line, where + "'s parent", most32));
        creature.generation = static_cast<std::uint32_t>(number(line, where + "'s generation", most32));
        creature.tribe = static_cast<std::uint8_t>(number(line, where + "'s tribe", 255));
        creature.role = static_cast<Role>(number(line, where + "'s role", 1));
        creature.eaten = static_cast<std::uint32_t>(number(line, where + "'s food", most32));
        creature.children = static_cast<std::uint32_t>(number(line, where + "'s children", most32));
        std::string energy, age, genes;
        line >> energy >> age >> genes;
        creature.energy = float_of(energy, where + "'s energy");
        creature.age = float_of(age, where + "'s age");
        if (genes.size() != gene_count * 8)
            refuse(where + "'s genome does not hold " + std::to_string(gene_count) + " genes");
        Genome genome;
        for (std::size_t gene = 0; gene < gene_count; ++gene)
            genome[gene] = float_of(std::string_view(genes).substr(gene * 8, 8), where + "'s gene");
        creature.brain = creature.learned = Brain(genome);
        snapshot.creatures.push_back(creature);
    }
    return snapshot;
}

std::vector<Founder> founders(const Snapshot &snapshot) {
    std::vector<Founder> out;
    for (const auto &creature : snapshot.creatures)
        out.push_back({creature.brain, creature.tribe, creature.role});
    return out;
}

} // namespace evo
