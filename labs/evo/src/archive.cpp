#include "evo/archive.h"

#include "record_lines.h"

#include <algorithm>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace evo {
namespace {
constexpr std::string_view magic = "evo-snapshot", layout = "senses";
constexpr int plain_version = 3, genes_version = 4, minds_version = 5, version = 6;
constexpr std::uint64_t most_creatures = 1'000'000;

bool held_by(BrainKind kind, std::uint64_t slots, std::size_t &genes) {
    const auto held = mind_genes(static_cast<std::size_t>(slots));
    if (!held || slots > mind::attention_slots)
        return false;
    genes = kind == BrainKind::mind ? *held : gene_count;
    return true;
}

[[noreturn]] void refuse(const std::string &what) {
    record::refuse("snapshot", what);
}

using record::put_float;

float float_of(std::string_view text, const std::string &what) {
    return record::float_of(text, "snapshot", what);
}

std::uint64_t number(std::istringstream &line, const std::string &what, std::uint64_t most) {
    return record::number(line, "snapshot", what, most);
}

std::istringstream keyed_line(std::istream &in, std::string_view key) {
    return record::keyed_line(in, "snapshot", key);
}
}

Snapshot snapshot(const World &world, std::uint32_t seed) {
    return {seed, world.ticks(), {world.creatures().begin(), world.creatures().end()}};
}

void write(std::ostream &out, const Snapshot &snapshot) {
    const bool minds = std::ranges::any_of(snapshot.creatures, [](const Creature &creature) {
        return creature.brain.kind() == BrainKind::mind;
    });
    if (minds && !std::ranges::all_of(snapshot.creatures, [](const Creature &creature) {
            return creature.brain.kind() == BrainKind::mind;
        }))
        throw std::invalid_argument("The brains of a generation are of one kind");
    const bool pairs = std::ranges::any_of(snapshot.creatures, [](const Creature &creature) {
        return creature.second_parent || !neutral(creature.preferences);
    });
    const bool with_genes =
        minds || pairs || std::ranges::any_of(snapshot.creatures, [](const Creature &creature) {
            return creature.body != Body{} || !usual(creature.temperament) || !usual(creature.mutation);
        });
    out << magic << ' '
        << (pairs        ? version
            : minds      ? minds_version
            : with_genes ? genes_version
                         : plain_version)
        << '\n';
    if (minds || pairs)
        out << "brain " << brain_kind_name(minds ? BrainKind::mind : BrainKind::reflex) << ' '
            << senses::count << ' ' << hidden_count << ' ' << output_count << ' ' << mind::attention_slots
            << '\n';
    else
        out << layout << ' ' << senses::count << ' ' << hidden_count << ' ' << output_count << '\n';
    out << "seed " << snapshot.seed << '\n'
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
        if (with_genes) {
            out.put(' ');
            for (const float gene :
                 genes_of(creature.body, creature.temperament, creature.mutation, creature.preferences))
                put_float(out, gene);
        }
        if (pairs)
            out << ' ' << creature.second_parent.value_or(0);
        out.put('\n');
    }
}

Snapshot read(std::istream &in) {
    constexpr std::uint64_t most32 = 0xffffffffu;
    auto header = keyed_line(in, magic);
    const auto read_version = number(header, "the version", most32);
    if (read_version < plain_version || read_version > version)
        refuse("this program reads versions " + std::to_string(plain_version) + " to " +
               std::to_string(version));
    auto brain_kind = BrainKind::reflex;
    std::size_t genes_held = gene_count;
    auto brain = keyed_line(in, read_version >= minds_version ? "brain" : layout);
    if (read_version >= minds_version) {
        std::string name;
        brain >> name;
        const auto named = brain_kind_named(name);
        if (!named)
            refuse("unknown kind of brain '" + name + "'");
        brain_kind = *named;
    }
    if (number(brain, "the number of senses", most32) != senses::count ||
        number(brain, "the number of hidden units", most32) != hidden_count ||
        number(brain, "the number of outputs", most32) != output_count ||
        (read_version >= minds_version &&
         !held_by(brain_kind, number(brain, "the number of attention slots", most32), genes_held)))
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
        if (genes.size() != genes_held * 8)
            refuse(where + "'s genome does not hold " + std::to_string(genes_held) + " genes");
        std::vector<float> genome(genes_held);
        for (std::size_t gene = 0; gene < genes_held; ++gene)
            genome[gene] = float_of(std::string_view(genes).substr(gene * 8, 8), where + "'s gene");
        genome.resize(gene_count_of(brain_kind), 0.f);
        creature.brain = creature.learned = Brain(brain_kind, std::move(genome));
        if (read_version >= genes_version) {
            std::string body;
            line >> body;
            std::vector<float> values(body.size() / 8);
            for (std::size_t gene = 0; gene < values.size(); ++gene)
                values[gene] =
                    float_of(std::string_view(body).substr(gene * 8, 8), where + "'s gene of a body");
            const auto read = genes_from(values);
            if (body.empty() || body.size() % 8 != 0 || !read ||
                (values.size() > line_gene_count && read_version < version))
                refuse(where + "'s genes beside its brain are not those of a body and a temperament");
            creature.body = read->body;
            creature.temperament = read->temperament;
            creature.mutation = read->mutation;
            creature.preferences = read->preferences;
        }
        if (read_version >= version)
            if (const auto second =
                    static_cast<std::uint32_t>(number(line, where + "'s second parent", most32));
                second != 0) {
                if (creature.parent == creature.id || second == creature.parent || second >= creature.id)
                    refuse(where + "'s second parent is no other creature older than it");
                creature.second_parent = second;
            }
        snapshot.creatures.push_back(creature);
    }
    return snapshot;
}

std::vector<Founder> founders(const Snapshot &snapshot) {
    std::vector<Founder> out;
    for (const auto &creature : snapshot.creatures)
        out.push_back({.brain = creature.brain,
                       .tribe = creature.tribe,
                       .role = creature.role,
                       .body = creature.body,
                       .temperament = creature.temperament,
                       .mutation = creature.mutation,
                       .preferences = creature.preferences});
    return out;
}

}
