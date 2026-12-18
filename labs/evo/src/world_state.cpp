// A world stored whole and restored: World::store() and World::restored(). The file is text,
// a key word and its values per line, in the order store() writes them.
#include "evo/world.h"
#include "random_state.h"
#include "record_lines.h"

#include <kinetra/simulation/fingerprint.h>

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace evo {
namespace {
constexpr std::string_view magic = "evo-world", kind = "world";
/// Version 3 adds the tally's fires lit by hand, version 4 marks the food the hand scattered,
/// version 5 adds the genes of each body (evo/genes.h) and the random stream they drift from,
/// and of each temperament when they are not the defaults; version 6 a world of minds (#651):
/// a line `brain` with the kind and layout of its brains in place of `senses`, and after each
/// creature's learned brain its mind's state. A world is written in the lowest version that
/// holds it, so a world of reflex brains as it was before minds. A world of minds written
/// before attention (#651 step 2) has no attention slots in its layout, fewer genes per
/// mind and only the units in a mind's state; it reads with every attention gene zero. A mind
/// that reward has touched (#651 step 3) appends its critic, traces, reward and surprise to its
/// state; one that it has not is written as before, and a shorter state reads with them zero.
/// Version 7 is a world of bodies (Movement::body, #652): as 6, with each creature's angular
/// velocity after its facing. A world that glides is written as before; a world read from an
/// earlier version moves as its rules say, its angular velocities zero.
/// Version 8 is a world of Ecology::flow (#653): as 7, with a line `kinds` of its movement and
/// ecology after `shape` (a creature's angular velocity only under bodies), each creature's
/// grains at the end of its line, the plant layer after the chronicle (plant_lines()) and the
/// plants' random stream last. A world of pieces is written as before.
/// Version 9 is a world a hand touched with a tool beyond FOOD and FIRE (#694): as 8, with the
/// line `kinds` for every ecology, pieces too, and after the tally a keyed line `hand` of the
/// hand's counts above zero, such as `hand stones 4` or `hand hunters 3` (each_hand_count()). A later tool
/// adds a key, not a version; a count whose key is missing reads as zero. A world without those counts is
/// written as before. The line also holds the one piece of the world's state a tool leaves: `drought_ticks
/// n`, the ticks a running drought has left, only while one runs; and by night, `night_first n
/// night_pack m`, tonight's pack (m zero when no room was left for it), so the pack is told from the hunters
/// the hand released.
constexpr int original_version = 2, hand_fire_version = 3, hand_food_version = 4, genes_version = 5,
              mind_version = 6, body_version = 7, flow_version = 8, hand_version = 9;
/// More of anything than a world holds; a file that claims more is refused before memory is.
constexpr std::uint64_t most_items = 1'000'000;
constexpr std::uint64_t most32 = 0xffffffffu, most64 = ~std::uint64_t{0};
/// A cell of the open terrain lies within its coordinate limit.
constexpr std::int64_t most_cell = 1'000'000;
/// More grains than a body or a cell holds, and more quanta than a compartment of the books.
constexpr std::uint64_t most_grains = 0x7fffffffu;
constexpr std::int64_t most_quanta = std::int64_t{1} << 62;

/// Writes one line: a key word, then its values with a space before each.
class Row {
  public:
    Row(std::ostream &out, std::string_view key) : out_(out) { out_ << key; }
    Row(const Row &) = delete;
    Row &operator=(const Row &) = delete;
    ~Row() { out_.put('\n'); }

    Row &whole(std::uint64_t value) {
        out_ << ' ' << value;
        return *this;
    }
    Row &signed_whole(std::int64_t value) {
        out_ << ' ' << value;
        return *this;
    }
    Row &real(float value) {
        out_.put(' ');
        record::put_float(out_, value);
        return *this;
    }
    /// A double as the sixteen hexadecimal digits of its bits.
    Row &time(double value) {
        constexpr std::string_view digits = "0123456789abcdef";
        const auto bits = std::bit_cast<std::uint64_t>(value);
        out_.put(' ');
        for (int shift = 60; shift >= 0; shift -= 4)
            out_.put(digits[(bits >> shift) & 0xf]);
        return *this;
    }
    Row &point(kinetra::Vec2 value) { return real(value.x).real(value.y); }
    Row &box(kinetra::Aabb value) { return point(value.min).point(value.max); }
    /// Floats run together as one word, eight digits each.
    template <class Floats> Row &reals(const Floats &values) {
        out_.put(' ');
        for (const float value : values)
            record::put_float(out_, value);
        return *this;
    }
    Row &word(std::string_view text) {
        out_ << ' ' << text;
        return *this;
    }

  private:
    std::ostream &out_;
};

/// Reads one line that starts with a key word, value by value; refuses what does not fit and
/// says which value of which line it was.
class Line {
  public:
    Line(std::istream &in, std::string_view key) : line_(record::keyed_line(in, kind, key)), key_(key) {}

    std::uint64_t whole(std::uint64_t most = most32) { return record::number(line_, kind, next(), most); }
    template <class Number> Number as(std::uint64_t most) { return static_cast<Number>(whole(most)); }
    bool flag() { return whole(1) == 1; }
    std::int64_t signed_whole(std::int64_t most) {
        const auto text = word();
        std::int64_t value = 0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (text.empty() || error != std::errc{} || end != text.data() + text.size() || value < -most ||
            value > most)
            record::refuse(kind, what_ + " is missing or out of range");
        return value;
    }
    float real() {
        const auto text = word();
        return record::float_of(text, kind, what_);
    }
    double time() {
        const auto text = word();
        std::uint64_t bits = 0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), bits, 16);
        if (text.size() != 16 || error != std::errc{} || end != text.data() + text.size())
            record::refuse(kind, what_ + " is not sixteen hexadecimal digits");
        const double value = std::bit_cast<double>(bits);
        if (!std::isfinite(value))
            record::refuse(kind, what_ + " is not finite");
        return value;
    }
    kinetra::Vec2 point() {
        const float x = real();
        return {x, real()};
    }
    kinetra::Aabb box() {
        const auto low = point();
        return {low, point()};
    }
    /// Floats that Row::reals() wrote as one word into `values`.
    template <class Floats> void reals(Floats &values) {
        const auto text = word();
        if (text.size() != values.size() * 8)
            record::refuse(kind, what_ + " does not hold " + std::to_string(values.size()) + " numbers");
        for (std::size_t index = 0; index < values.size(); ++index)
            values[index] = record::float_of(std::string_view(text).substr(index * 8, 8), kind, what_);
    }
    /// The next word as it stands; names it for a refusal by the caller.
    std::string word() {
        next();
        std::string text;
        line_ >> text;
        return text;
    }
    [[noreturn]] void refuse(const std::string &why) { record::refuse(kind, what_ + " " + why); }

  private:
    const std::string &next() {
        what_ = "value " + std::to_string(++count_) + " of a line '" + key_ + "'";
        return what_;
    }

    std::istringstream line_;
    std::string key_, what_;
    int count_{};
};

/// Every count of a tally in a fixed order; a count added to Tally without a place here does
/// not compile.
/// The counts of the hand's later tools are on the line `hand` instead (each_hand_count()).
template <class Counts, class Visit> void each_count(Counts &tally, bool with_hand_fires, Visit visit) {
    auto &[births, starved, aged, eaten, caught, rescued, stones_collected, wedges_crafted, wedges_used,
           useful_wedges, gathered, delivered, tries, found, fires_lit, huts, fields, carts, sown, ripened,
           kilns, smelted, engines, engine_sown, smothered, mines, mined, scattered, hand_fires, hand_stones,
           droughts, hand_hunters, nights, night_hunters] = tally;
    // The night's counts are not stored (#1048): the night follows from the tick, and its
    // counts start again with a world that is loaded.
    static_cast<void>(nights);
    static_cast<void>(night_hunters);
    static_cast<void>(hand_stones);
    static_cast<void>(droughts);
    static_cast<void>(hand_hunters);
    for (auto *count :
         {&births,         &starved,     &aged,          &eaten,     &caught,    &rescued, &stones_collected,
          &wedges_crafted, &wedges_used, &useful_wedges, &gathered,  &delivered, &tries,   &found,
          &fires_lit,      &huts,        &fields,        &carts,     &sown,      &ripened, &kilns,
          &smelted,        &engines,     &engine_sown,   &smothered, &mines,     &mined,   &scattered})
        visit(*count);
    if (with_hand_fires)
        visit(hand_fires);
}

/// The counts of the line `hand` with their keys, in the order they are written. A tool of
/// the hand adds its count here, under a key of its own.
template <class Counts, class Visit> void each_hand_count(Counts &tally, Visit visit) {
    visit(std::string_view("stones"), tally.hand_stones);
    visit(std::string_view("droughts"), tally.droughts);
    visit(std::string_view("hunters"), tally.hand_hunters);
}

/// The key of the running drought's ticks on the line `hand`, which is the world's state and
/// no count of the tally.
constexpr std::string_view drought_key = "drought_ticks";

/// The keys of tonight's pack on the line `hand`: the id of its first hunter and how many it
/// has. Written by night in a world the hand touched, an empty pack too, where a hunter the hand
/// released may be out with it; without them every hunter out by night is the pack's.
constexpr std::string_view night_first_key = "night_first", night_pack_key = "night_pack";

/// Whether any count of the line `hand` is above zero, so the world needs version 9.
bool with_hand_counts(const Tally &tally) {
    bool any = false;
    each_hand_count(tally, [&](std::string_view, std::uint64_t count) { any = any || count > 0; });
    return any;
}

void put_brain(Row &row, const Brain &brain) {
    row.reals(brain.genome());
}

/// The kind of a stored world's brains and the genes each holds: fewer than today's mind has,
/// for a mind of #651's step 1, leave its attention genes zero.
struct Held {
    BrainKind kind{BrainKind::reflex};
    std::size_t genes{gene_count};
    /// Whether each creature holds an angular velocity (version 7, or 8 under bodies).
    bool bodies{};
    /// Whether each creature holds its grains (version 8).
    bool grains{};
};

/// `genes` as a brain of `held`'s kind, its missing genes zero.
Brain brain_from(const Held &held, std::vector<float> genes) {
    genes.resize(gene_count_of(held.kind), 0.f);
    return {held.kind, std::move(genes)};
}

Brain brain_of(Line &line, const Held &held) {
    std::vector<float> genes(held.genes);
    line.reals(genes);
    return brain_from(held, std::move(genes));
}

/// The numbers of a mind's state in a life, in their stored order: the units, then the
/// objects it saw at its last decision, which learning in its life reads (#651 step 2), then
/// what reward made of it: the critic, the traces, the reward collected and the last surprise
/// (#651 step 3).
constexpr std::size_t seen_end = hidden_count + objects::slots * objects::count,
                      critic_end = seen_end + reward::critic_count,
                      traces_end = critic_end + reward::trace_count, mind_numbers = traces_end + 2;

/// Whether reward has touched `mind`: whether any number of its reward part is not zero.
bool rewarded(const MindState &mind) {
    const auto zero = [](float number) { return number == 0; };
    return !std::ranges::all_of(mind.critic, zero) || !std::ranges::all_of(mind.traces, zero) ||
           mind.reward != 0 || mind.surprise != 0;
}

/// A mind's state as a list of numbers in a fixed order, the units first, then the objects it
/// saw, then the reward part only when reward has touched it, so that a world without reward
/// writes as #651's step 2 did; a later part of the mind appends to it (#651).
void put_mind(Row &row, const MindState &mind, const Objects &seen) {
    std::vector<float> numbers(mind.units.begin(), mind.units.end());
    for (const auto &object : seen)
        numbers.insert(numbers.end(), object.begin(), object.end());
    if (rewarded(mind)) {
        numbers.insert(numbers.end(), mind.critic.begin(), mind.critic.end());
        numbers.insert(numbers.end(), mind.traces.begin(), mind.traces.end());
        numbers.push_back(mind.reward);
        numbers.push_back(mind.surprise);
    }
    row.reals(numbers);
}

/// The state that put_mind() wrote into `mind` and `seen`: a list shorter than today's leaves
/// the rest at rest and zero, a mind of step 1 without the objects it saw, of step 2 without a
/// critic and traces.
void mind_of(Line &line, MindState &mind, Objects &seen) {
    const auto text = line.word();
    if (text.size() % 8 != 0 || text.size() > mind_numbers * 8)
        line.refuse("is not the state of a mind");
    for (std::size_t at = 0; at < text.size() / 8; ++at) {
        const float number =
            record::float_of(std::string_view(text).substr(at * 8, 8), kind, "a state of a mind");
        if (at < hidden_count)
            mind.units[at] = number;
        else if (at < seen_end)
            seen[(at - hidden_count) / objects::count][(at - hidden_count) % objects::count] = number;
        else if (at < critic_end)
            mind.critic[at - seen_end] = number;
        else if (at < traces_end)
            mind.traces[at - critic_end] = number;
        else if (at == traces_end)
            mind.reward = number;
        else
            mind.surprise = number;
    }
}

void put_genes(Row &row, const Body &body, const Temperament &temperament, const Mutation &mutation) {
    row.reals(genes_of(body, temperament, mutation));
}

/// The genes beside a brain that put_genes() wrote: fewer than the list has leave the rest at
/// their defaults, so a later gene needs no new version.
LineGenes genes_of(Line &line) {
    const auto text = line.word();
    if (text.size() % 8 != 0 || text.size() > line_gene_count * 8)
        line.refuse("is not the genes of a line");
    std::vector<float> genes(text.size() / 8);
    for (std::size_t gene = 0; gene < genes.size(); ++gene)
        genes[gene] =
            record::float_of(std::string_view(text).substr(gene * 8, 8), kind, "a gene beside a brain");
    const auto read = genes_from(genes);
    if (!read)
        line.refuse("holds a gene of a body, a temperament or a mutation out of its range");
    return *read;
}

// The bindings below name every member of a structure: one added later without a place in
// the file does not compile.

void put(std::ostream &out, const Founder &founder, bool with_genes) {
    const auto &[brain, tribe, role, handicap, know_how, body, temperament, mutation] = founder;
    Row row(out, "f");
    row.whole(tribe)
        .whole(static_cast<unsigned>(role))
        .whole(static_cast<unsigned>(handicap))
        .whole(know_how);
    if (with_genes)
        put_genes(row, body, temperament, mutation);
    put_brain(row, brain);
}

Founder founder_of(std::istream &in, bool with_genes, const Held &held) {
    Line line(in, "f");
    Founder founder;
    founder.tribe = line.as<std::uint8_t>(255);
    founder.role = line.as<Role>(1);
    founder.handicap = line.as<Handicap>(2);
    founder.know_how = line.as<std::uint8_t>(255);
    if (with_genes) {
        const auto genes = genes_of(line);
        founder.body = genes.body;
        founder.temperament = genes.temperament;
        founder.mutation = genes.mutation;
    }
    founder.brain = brain_of(line, held);
    return founder;
}

void put(std::ostream &out, const Creature &creature, bool with_genes, bool bodies, bool with_grains) {
    // The listener's last caller is inspection state. It is filled again at the next decision.
    // A body's grains are always zero in a world of pieces, which does not write them (#653).
    const auto &[position, velocity, facing, angular_velocity, felt, action, energy, age, brain, learned,
                 mind, seen, exploring, at_rift_gate, crafting, carried, cart, body, temperament, mutation,
                 know_how, id, parent, generation, tribe, role, handicap, eaten, children, grains,
                 heard_from] = creature;
    const auto &[materials, destination, memory, ready_at] = crafting;
    Row row(out, "c");
    row.whole(id).whole(parent).whole(generation).whole(tribe).whole(static_cast<unsigned>(role));
    row.whole(static_cast<unsigned>(handicap)).whole(know_how).whole(eaten).whole(children);
    for (const auto pieces : carried)
        row.whole(pieces);
    row.whole(cart).whole(exploring).whole(at_rift_gate);
    row.point(position).point(velocity).point(facing);
    if (bodies)
        row.real(angular_velocity);
    row.real(energy).real(age);
    row.real(temperament.diligence);
    if (with_genes)
        put_genes(row, body, temperament, mutation);
    row.real(action.forward).real(action.left).real(action.call);
    row.whole(static_cast<unsigned>(materials)).whole(static_cast<unsigned>(destination));
    row.real(memory.values()[0]).real(memory.values()[1]).time(ready_at);
    row.reals(felt);
    put_brain(row, brain);
    // A creature that learned nothing in its life has the brain it was born with.
    if (learned.genome() == brain.genome())
        row.word("=");
    else
        put_brain(row, learned);
    if (brain.kind() == BrainKind::mind)
        put_mind(row, mind, seen);
    if (with_grains)
        row.whole(static_cast<std::uint64_t>(grains));
}

Creature creature_of(std::istream &in, bool with_genes, const Held &held) {
    Line line(in, "c");
    Creature creature;
    creature.id = line.as<std::uint32_t>(most32);
    creature.parent = line.as<std::uint32_t>(most32);
    creature.generation = line.as<std::uint32_t>(most32);
    creature.tribe = line.as<std::uint8_t>(255);
    creature.role = line.as<Role>(1);
    creature.handicap = line.as<Handicap>(2);
    creature.know_how = line.as<std::uint8_t>(255);
    creature.eaten = line.as<std::uint32_t>(most32);
    creature.children = line.as<std::uint32_t>(most32);
    for (auto &pieces : creature.carried)
        pieces = line.as<std::uint8_t>(255);
    creature.cart = line.flag();
    creature.exploring = line.flag();
    creature.at_rift_gate = line.flag();
    creature.position = line.point();
    creature.velocity = line.point();
    creature.facing = line.point();
    // A world never writes a facing of zero (a founder faces inward or along x, a child away
    // from its parent, and a turn keeps it one); a body could not turn it.
    if (creature.facing == kinetra::Vec2{})
        line.refuse("is a facing of zero");
    if (held.bodies)
        creature.angular_velocity = line.real();
    creature.energy = line.real();
    creature.age = line.real();
    creature.temperament.diligence = line.real();
    if (with_genes) {
        const auto genes = genes_of(line);
        creature.body = genes.body;
        const float diligence = creature.temperament.diligence;
        creature.temperament = genes.temperament;
        creature.temperament.diligence = diligence;
        creature.mutation = genes.mutation;
    }
    creature.action.forward = line.real();
    creature.action.left = line.real();
    creature.action.call = line.real();
    creature.crafting.materials = line.as<Materials>(3);
    creature.crafting.destination = line.as<WedgeSite>(1);
    const float gate = line.real();
    creature.crafting.memory = WedgeMemory::of({gate, line.real()});
    creature.crafting.ready_at = line.time();
    line.reals(creature.felt);
    creature.brain = brain_of(line, held);
    const auto learned = line.word();
    if (learned == "=") {
        creature.learned = creature.brain;
    } else {
        const auto count = held.genes;
        if (learned.size() != count * 8)
            line.refuse("is neither '=' nor a genome");
        std::vector<float> genes(count);
        for (std::size_t gene = 0; gene < count; ++gene)
            genes[gene] =
                record::float_of(std::string_view(learned).substr(gene * 8, 8), kind, "a learned gene");
        creature.learned = brain_from(held, std::move(genes));
    }
    if (held.kind == BrainKind::mind)
        mind_of(line, creature.mind, creature.seen);
    if (held.grains)
        creature.grains = line.as<std::int32_t>(most_grains);
    return creature;
}

void put(std::ostream &out, const Camp &camp) {
    const auto &[center, tribe, stock, hearth, fire, burn_left, shows, huts, hut_count, field, carts, kiln,
                 metal, engine, engine_due, engine_sowings, mine] = camp;
    Row row(out, "k");
    row.point(center).whole(tribe);
    for (const int pieces : stock)
        row.whole(static_cast<std::uint64_t>(pieces));
    row.whole(hearth).whole(fire).real(burn_left).whole(shows).whole(hut_count);
    for (const auto hut : huts)
        row.point(hut);
    row.whole(static_cast<std::uint64_t>(carts)).whole(static_cast<std::uint64_t>(metal)).whole(engine);
    row.real(engine_due).whole(static_cast<std::uint64_t>(engine_sowings));
    row.whole(field.has_value());
    if (field) {
        const auto &[at, seeds, ripe_due] = *field;
        row.point(at).whole(static_cast<std::uint64_t>(seeds)).real(ripe_due);
    }
    row.whole(kiln.has_value());
    if (kiln) {
        const auto &[at, smelt_due, working] = *kiln;
        row.point(at).real(smelt_due).whole(working);
    }
    row.whole(mine.has_value());
    if (mine) {
        const auto &[at, remaining, ready_at] = *mine;
        row.point(at).whole(static_cast<std::uint64_t>(remaining)).time(ready_at);
    }
}

Camp camp_of(std::istream &in) {
    Line line(in, "k");
    Camp camp;
    camp.center = line.point();
    camp.tribe = line.as<std::uint8_t>(255);
    for (int &pieces : camp.stock)
        pieces = line.as<int>(most_items);
    camp.hearth = line.flag();
    camp.fire = line.flag();
    camp.burn_left = line.real();
    camp.shows = line.as<std::uint8_t>(255);
    camp.hut_count = line.as<std::size_t>(hut_limit);
    for (auto &hut : camp.huts)
        hut = line.point();
    camp.carts = line.as<int>(most_items);
    camp.metal = line.as<int>(most_items);
    camp.engine = line.flag();
    camp.engine_due = line.real();
    camp.engine_sowings = line.as<int>(most_items);
    if (line.flag()) {
        Field field;
        field.center = line.point();
        field.seeds = line.as<int>(most_items);
        field.ripe_due = line.real();
        camp.field = field;
    }
    if (line.flag()) {
        Kiln kiln;
        kiln.center = line.point();
        kiln.smelt_due = line.real();
        kiln.working = line.flag();
        camp.kiln = kiln;
    }
    if (line.flag()) {
        Mine mine;
        mine.center = line.point();
        mine.remaining = line.as<int>(most_items);
        mine.ready_at = line.time();
        camp.mine = mine;
    }
    return camp;
}

/// The number of items that the line `key` announces.
std::size_t count_of(std::istream &in, std::string_view key) {
    return Line(in, key).as<std::size_t>(most_items);
}

void put_box(Row &row, const std::optional<kinetra::Aabb> &box) {
    row.whole(box.has_value());
    if (box)
        row.box(*box);
}

std::optional<kinetra::Aabb> box_of(Line &line) {
    if (!line.flag())
        return std::nullopt;
    return line.box();
}

/// Every number of a ledger in a fixed order: `whole` for each count, `real` for each double;
/// a number added to Ledger without a place here does not compile.
template <class Books, class Whole, class Real> void each_number(Books &ledger, Whole whole, Real real) {
    auto &[at_start, light, imported, explored, plants, fruit, litter, heat, eaten, returned, sown, bodies,
           body_heat, body_imported, body_flowed, soil, plant_grains, fruit_grains, litter_grains,
           body_grains, lost_grains, grains_at_start, grains_arrived, grains_explored, weathered, respired,
           died, intake, level_heat, level_returned] = ledger;
    for (auto *count : {&at_start,
                        &light,
                        &imported,
                        &explored,
                        &plants,
                        &fruit,
                        &litter,
                        &heat,
                        &eaten,
                        &returned,
                        &sown,
                        &soil,
                        &plant_grains,
                        &fruit_grains,
                        &litter_grains,
                        &body_grains,
                        &lost_grains,
                        &grains_at_start,
                        &grains_arrived,
                        &grains_explored,
                        &weathered,
                        &respired,
                        &died})
        whole(*count);
    for (auto &count : level_returned)
        whole(count);
    for (auto *number : {&bodies, &body_heat, &body_imported, &body_flowed})
        real(*number);
    for (auto &number : intake)
        real(number);
    for (auto &number : level_heat)
        real(number);
}

/// The grids of a block in their stored order, each with the key of its line.
template <class Block, class Visit> void each_grid(Block &block, Visit visit) {
    visit("pl", block.plants);
    visit("li", block.litter);
    visit("pg", block.plant_grains);
    visit("so", block.soil);
    visit("lg", block.litter_grains);
    visit("fr", block.fruit);
    visit("gr", block.ground);
}

/// Writes a grid's cells in row-major order on one line, a run of equal cells as `value*count`.
template <class Grid> void put_grid(std::ostream &out, std::string_view key, const Grid &grid) {
    Row row(out, key);
    const auto values = grid.values();
    for (std::size_t at = 0; at < values.size();) {
        std::size_t run = 1;
        while (at + run < values.size() && values[at + run] == values[at])
            ++run;
        if (run == 1)
            row.signed_whole(static_cast<std::int64_t>(values[at]));
        else
            row.word(std::to_string(static_cast<std::int64_t>(values[at])) + "*" + std::to_string(run));
        at += run;
    }
}

/// Reads the line `key` that put_grid() wrote into `grid`, refusing a cell outside 0 to `most`
/// or a count of cells other than the grid's.
template <class Grid> void grid_of(std::istream &in, std::string_view key, Grid &grid, std::int64_t most) {
    Line line(in, key);
    auto values = grid.values();
    std::size_t at = 0;
    for (auto word = line.word(); !word.empty(); word = line.word()) {
        const auto star = word.find('*');
        const auto number = [&](std::string_view text, std::int64_t low, std::int64_t high) {
            std::int64_t value = 0;
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
            if (text.empty() || error != std::errc{} || end != text.data() + text.size() || value < low ||
                value > high)
                line.refuse("is not a cell's amount or a run of cells");
            return value;
        };
        const auto value = number(std::string_view(word).substr(0, star), 0, most);
        const auto run = star == std::string::npos
                             ? std::size_t{1}
                             : static_cast<std::size_t>(number(std::string_view(word).substr(star + 1), 2,
                                                               static_cast<std::int64_t>(values.size())));
        if (at + run > values.size())
            line.refuse("holds more cells than its block");
        std::fill_n(values.begin() + static_cast<std::ptrdiff_t>(at), run,
                    static_cast<std::remove_cvref_t<decltype(values[0])>>(value));
        at += run;
    }
    if (at != values.size())
        record::refuse(kind, "a line '" + std::string(key) + "' holds fewer cells than its block");
}

/// The plant layer of a world of flow: its blocks, the ledger, the fruit budget's state and the
/// counts of sleeps and wakes. The star and the weathering of a second follow from the ticks,
/// and the marks are set again before the next update.
void put_plants(std::ostream &out, const PlantsState &state) {
    Row(out, "plants").whole(state.blocks.size());
    {
        Row ledger(out, "ledger");
        each_number(
            state.ledger, [&](const std::int64_t &count) { ledger.signed_whole(count); },
            [&](const double &number) { ledger.time(number); });
    }
    Row(out, "budget").time(state.fruit_share).time(state.chances);
    Row(out, "rests").whole(state.sleeps).whole(state.wakes);
    for (std::size_t number = 0; number < state.blocks.size(); ++number) {
        const auto &block = state.blocks[number];
        {
            Row row(out, "b");
            row.whole(block.awake);
            if (state.squares.empty())
                row.box(block.plants.bounds());
            else
                row.signed_whole(state.squares[number].first).signed_whole(state.squares[number].second);
        }
        each_grid(block, [&](std::string_view key, const auto &grid) { put_grid(out, key, grid); });
    }
}

/// The plant layer that put_plants() wrote, of an open world with squares of `square_size`
/// (else enclosed) and cells of `cell_size`.
PlantsState plants_of(std::istream &in, float square_size, float cell_size) {
    PlantsState state;
    const auto blocks = count_of(in, "plants");
    {
        Line ledger(in, "ledger");
        each_number(
            state.ledger, [&](std::int64_t &count) { count = ledger.signed_whole(most_quanta); },
            [&](double &number) { number = ledger.time(); });
    }
    {
        Line budget(in, "budget");
        state.fruit_share = budget.time();
        state.chances = budget.time();
        if (state.fruit_share < 0 || state.fruit_share > 1 || state.chances < 0)
            budget.refuse("is not a share of fruit and its chances");
    }
    {
        Line rests(in, "rests");
        state.sleeps = rests.whole(most64);
        state.wakes = rests.whole(most64);
    }
    for (std::size_t number = 0; number < blocks; ++number) {
        Line line(in, "b");
        const bool awake = line.flag();
        kinetra::Aabb box;
        if (square_size > 0) {
            const std::pair square{static_cast<int>(line.signed_whole(most_cell)),
                                   static_cast<int>(line.signed_whole(most_cell))};
            state.squares.push_back(square);
            const auto center =
                kinetra::grid_cell_center({.row = square.second, .column = square.first}, square_size);
            const kinetra::Vec2 half{square_size / 2, square_size / 2};
            box = {center - half, center + half};
        } else {
            box = line.box();
            const auto size = box.max - box.min;
            if (!(size.x > 0 && size.y > 0) || size.x / cell_size > 4096 || size.y / cell_size > 4096)
                line.refuse("is not the box of a world's plants");
        }
        auto &block = state.blocks.emplace_back(box, cell_size);
        block.awake = awake;
        constexpr std::int64_t most32_signed = 0x7fffffff;
        const auto most = [](const auto &grid) {
            using Value = std::remove_cvref_t<decltype(grid.values()[0])>;
            return std::is_same_v<Value, std::int64_t>   ? most_quanta
                   : std::is_same_v<Value, std::uint8_t> ? std::int64_t{255}
                                                         : most32_signed;
        };
        each_grid(block, [&](std::string_view key, auto &grid) { grid_of(in, key, grid, most(grid)); });
        for (const auto cell : block.ground.values())
            if (cell > 1)
                record::refuse(kind, "a cell of plants is neither ground nor rock");
    }
    return state;
}
} // namespace

void World::store(std::ostream &out) const {
    const bool flow = plants_.has_value();
    // Keep existing snapshots byte for byte when they have no hand-lit fires to record.
    const bool with_hand_food =
        std::ranges::any_of(food_by_hand_, [](std::uint8_t by_hand) { return by_hand != 0; });
    const bool with_hand_fires = tally_.hand_fires > 0;
    // A world whose bodies are all today's, with a body stream that never drew, is written
    // as it was before bodies had genes.
    const auto plain = [](const auto &holder) {
        return holder.body == Body{} && usual(holder.temperament) && usual(holder.mutation);
    };
    const bool minds = settings_.brain_kind == BrainKind::mind;
    const bool bodies = settings_.movement == Movement::body;
    const bool with_hand = with_hand_counts(tally_) || drought_ticks_ > 0;
    const bool with_pack = with_hand && night();
    const bool with_genes = with_hand || flow || minds || bodies || !std::ranges::all_of(founders_, plain) ||
                            !std::ranges::all_of(creatures_, plain) ||
                            genome_ != std::mt19937(seed_ + genome_stream);
    Row(out, magic)
        .whole(with_hand         ? hand_version
               : flow            ? flow_version
               : bodies          ? body_version
               : minds           ? mind_version
               : with_genes      ? genes_version
               : with_hand_food  ? hand_food_version
               : with_hand_fires ? hand_fire_version
                                 : original_version);
    if (with_hand || flow || minds || bodies)
        Row(out, "brain")
            .word(brain_kind_name(settings_.brain_kind))
            .whole(senses::count)
            .whole(hidden_count)
            .whole(output_count)
            .whole(mind::attention_slots);
    else
        Row(out, "senses").whole(senses::count).whole(hidden_count).whole(output_count);
    Row(out, "habitat").word(habitat_name(settings_.habitat));
    Row(out, "extents").point(settings_.half_extents);
    Row(out, "shape").whole(settings_.settling).whole(settings_.tools);
    if (with_hand || flow)
        Row(out, "kinds").word(movement_name(settings_.movement)).word(ecology_name(settings_.ecology));
    Row(out, "seed").whole(seed_);
    Row(out, "ticks").whole(ticks_);
    Row(out, "next").whole(next_id_).whole(next_founder_[0]).whole(next_founder_[1]).whole(next_patch_);
    Row(out, "due")
        .real(food_due_)
        .real(material_due_)
        .whole(material_turns_)
        .real(rescue_due_[0])
        .real(rescue_due_[1]);
    Row(out, "bounds").box(bounds_);
    {
        Row rift(out, "rift");
        rift.whole(static_cast<std::uint64_t>(rift_hits_));
        put_box(rift, rift_gate_);
        put_box(rift, beyond_rift_);
        rift.whole(work_sites_.has_value());
        if (work_sites_)
            rift.point((*work_sites_)[0]).point((*work_sites_)[1]);
    }
    {
        Row tally(out, "tally");
        each_count(tally_, with_hand_fires || with_hand_food || with_genes,
                   [&](const std::uint64_t &count) { tally.whole(count); });
    }
    if (with_hand) {
        Row hand(out, "hand");
        each_hand_count(tally_, [&](std::string_view key, std::uint64_t count) {
            if (count > 0)
                hand.word(key).whole(count);
        });
        if (drought_ticks_ > 0)
            hand.word(drought_key).whole(drought_ticks_);
        if (with_pack)
            hand.word(night_first_key).whole(night_first_).word(night_pack_key).whole(night_pack_);
    }
    // The open terrain is its seed and the squares revealed; a cell gives its square again.
    const auto cells = open_ ? open_->revealed() : std::vector<kinetra::GridCell>{};
    Row(out, "squares").whole(cells.size());
    for (const auto &cell : cells)
        Row(out, "q").signed_whole(cell.column).signed_whole(cell.row);
    Row(out, "rocks").whole(rocks_.size());
    for (const auto &rock : rocks_)
        Row(out, "r").point(rock.position).real(rock.radius);
    Row(out, "walls").whole(walls_.size());
    for (const auto &wall : walls_)
        Row(out, "w").box(wall);
    Row(out, "founders").whole(founders_.size());
    for (const auto &founder : founders_)
        put(out, founder, with_genes);
    Row(out, "creatures").whole(creatures_.size());
    for (const auto &creature : creatures_)
        put(out, creature, with_genes, bodies, flow);
    Row(out, "food").whole(food_.size());
    for (std::size_t piece = 0; piece < food_.size(); ++piece) {
        Row row(out, "p");
        row.point(food_[piece]);
        if (with_hand_food || with_genes)
            row.whole(food_by_hand_[piece]);
    }
    Row(out, "patches").whole(patches_.size());
    for (const auto &patch : patches_) {
        const auto &[center, grown] = patch;
        Row(out, "a").point(center).whole(static_cast<std::uint64_t>(grown));
    }
    Row(out, "stones").whole(stones_.size());
    for (const auto stone : stones_)
        Row(out, "s").point(stone);
    Row(out, "materials").whole(materials_.size());
    for (const auto &piece : materials_) {
        const auto &[position, material] = piece;
        Row(out, "m").point(position).whole(static_cast<unsigned>(material));
    }
    Row(out, "camps").whole(camps_.size());
    for (const auto &camp : camps_)
        put(out, camp);
    Row(out, "chronicle").whole(chronicle_.size());
    for (const auto &event : chronicle_) {
        const auto &[tick, what, tribe, craft] = event;
        Row(out, "e")
            .whole(tick)
            .whole(static_cast<unsigned>(what))
            .whole(tribe)
            .whole(static_cast<unsigned>(craft));
    }
    if (flow)
        put_plants(out, plants_->state());
    // A stream is written as the standard prescribes for its engine, whichever library holds
    // it: the same on every platform.
    for (const auto *stream : {&placement_, &mutation_, &exploration_, &tool_choice_, &discovery_, &trait_})
        out << "stream " << random_state::text_of(*stream) << '\n';
    if (with_genes)
        out << "stream " << random_state::text_of(genome_) << '\n';
    if (flow)
        out << "stream " << random_state::text_of(plants_->state().random) << '\n';
    out << "end\n";
}

std::uint64_t World::fingerprint() const {
    std::ostringstream out;
    store(out);
    kinetra::Fingerprint hash;
    hash.add(std::string_view(out.view()));
    return hash.value();
}

World World::restored(std::istream &in, const WorldSettings &rules) {
    const auto version = Line(in, magic).whole();
    if (version < original_version || version > hand_version)
        record::refuse(kind, "this program reads versions " + std::to_string(original_version) + " to " +
                                 std::to_string(hand_version));
    const bool with_genes = version >= genes_version;
    Held held;
    held.bodies = version == body_version;
    held.grains = version >= flow_version;
    {
        Line layout(in, version >= mind_version ? "brain" : "senses");
        if (version >= mind_version) {
            const auto name = layout.word();
            const auto named = brain_kind_named(name);
            if (!named)
                record::refuse(kind, "unknown kind of brain '" + name + "'");
            held.kind = *named;
        }
        bool fits = layout.whole() == senses::count && layout.whole() == hidden_count &&
                    layout.whole() == output_count;
        if (fits && version >= mind_version) {
            // A mind of step 1 has no attention slots and reads with its attention zero.
            // A count beyond std::size_t (32 bits on WebAssembly) fits no mind.
            const auto slots = layout.whole();
            const auto genes = std::in_range<std::size_t>(slots) ? mind_genes(static_cast<std::size_t>(slots))
                                                                 : std::nullopt;
            fits = genes.has_value();
            held.genes = held.kind == BrainKind::mind && genes ? *genes : gene_count;
        }
        if (!fits)
            record::refuse(kind, "its brains have another layout than this program's " +
                                     std::to_string(senses::count) + " senses, " +
                                     std::to_string(hidden_count) + " hidden units and " +
                                     std::to_string(output_count) + " outputs");
    }
    // The world's own shape replaces that of the rules it lives on under.
    auto settings = rules;
    {
        Line habitat(in, "habitat");
        const auto name = habitat.word();
        const auto named = habitat_named(name);
        if (!named)
            record::refuse(kind, "unknown habitat '" + name + "'");
        settings.habitat = *named;
    }
    settings.half_extents = Line(in, "extents").point();
    {
        Line shape(in, "shape");
        settings.settling = shape.flag();
        settings.tools = shape.flag();
    }
    // A world before version 8 is of pieces; version 8 names its movement and the ecology
    // flow, version 9 its movement and either ecology.
    settings.ecology = Ecology::pieces;
    if (version >= flow_version) {
        Line kinds(in, "kinds");
        const auto movement = movement_named(kinds.word());
        const auto ecology = ecology_named(kinds.word());
        if (!movement || !ecology || (version == flow_version && ecology != Ecology::flow))
            kinds.refuse(version == flow_version ? "is not a movement and the ecology flow"
                                                 : "is not a movement and an ecology");
        held.bodies = *movement == Movement::body;
        held.grains = *ecology == Ecology::flow;
        settings.ecology = *ecology;
    }
    const auto seed = Line(in, "seed").as<std::uint32_t>(most32);
    const auto ticks = Line(in, "ticks").whole(most64);
    Line next(in, "next");
    const auto next_id = next.as<std::uint32_t>(most32);
    const std::array<std::size_t, 2> next_founder{next.as<std::size_t>(most64), next.as<std::size_t>(most64)};
    const auto next_patch = next.as<std::size_t>(most_items);
    Line due(in, "due");
    const float food_due = due.real(), material_due = due.real();
    const auto material_turns = due.whole(most64);
    const std::array<float, 2> rescue_due{due.real(), due.real()};
    const auto bounds = Line(in, "bounds").box();
    Line rift(in, "rift");
    const auto rift_hits = rift.as<int>(most_items);
    const auto rift_gate = box_of(rift), beyond_rift = box_of(rift);
    std::optional<std::array<kinetra::Vec2, 2>> work_sites;
    if (rift.flag()) {
        const auto first = rift.point();
        work_sites = {first, rift.point()};
    }
    Tally tally;
    {
        Line counts(in, "tally");
        each_count(tally, version >= hand_fire_version,
                   [&](std::uint64_t &count) { count = counts.whole(most64); });
        if (tally.hand_fires > tally.fires_lit)
            counts.refuse("exceeds all fires lit");
    }
    std::uint64_t drought_ticks = 0;
    std::optional<std::uint32_t> night_first, night_pack;
    if (version >= hand_version) {
        Line hand(in, "hand");
        std::vector<std::string> seen;
        for (auto key = hand.word(); !key.empty(); key = hand.word()) {
            if (std::ranges::find(seen, key) != seen.end())
                hand.refuse("names '" + key + "' twice");
            bool known = key == drought_key;
            if (known)
                drought_ticks = hand.whole(most64);
            if (key == night_first_key || key == night_pack_key) {
                known = true;
                (key == night_first_key ? night_first : night_pack) =
                    static_cast<std::uint32_t>(hand.whole());
            }
            each_hand_count(tally, [&](std::string_view name, std::uint64_t &count) {
                if (name != key)
                    return;
                known = true;
                count = hand.whole(most64);
            });
            if (!known)
                hand.refuse("names no count of the hand: '" + key + "'");
            seen.push_back(std::move(key));
        }
        if (drought_ticks > 0 && tally.droughts == 0)
            hand.refuse("holds a drought that no hand started");
        if (night_first.has_value() != night_pack.has_value())
            hand.refuse("names a pack of the night without its first hunter or its size");
    }
    std::vector<kinetra::GridCell> cells(count_of(in, "squares"));
    for (auto &cell : cells) {
        Line line(in, "q");
        cell.column = static_cast<int>(line.signed_whole(most_cell));
        cell.row = static_cast<int>(line.signed_whole(most_cell));
    }
    std::vector<Neighbor> rocks(count_of(in, "rocks"));
    for (auto &rock : rocks) {
        Line line(in, "r");
        rock.position = line.point();
        rock.radius = line.real();
    }
    std::vector<kinetra::Aabb> walls(count_of(in, "walls"));
    for (auto &wall : walls)
        wall = Line(in, "w").box();
    std::vector<Founder> founders(count_of(in, "founders"));
    for (auto &founder : founders)
        founder = founder_of(in, with_genes, held);
    std::vector<Creature> creatures(count_of(in, "creatures"));
    for (auto &creature : creatures)
        creature = creature_of(in, with_genes, held);
    std::vector<kinetra::Vec2> food(count_of(in, "food"));
    std::vector<std::uint8_t> food_by_hand(food.size());
    for (std::size_t piece = 0; piece < food.size(); ++piece) {
        Line line(in, "p");
        food[piece] = line.point();
        if (version >= hand_food_version)
            food_by_hand[piece] = line.flag() ? 1 : 0;
    }
    std::vector<Patch> patches(count_of(in, "patches"));
    for (auto &patch : patches) {
        Line line(in, "a");
        patch.center = line.point();
        patch.grown = line.as<int>(most_items);
    }
    std::vector<kinetra::Vec2> stones(count_of(in, "stones"));
    for (auto &stone : stones)
        stone = Line(in, "s").point();
    std::vector<Loose> materials(count_of(in, "materials"));
    for (auto &piece : materials) {
        Line line(in, "m");
        piece.position = line.point();
        piece.kind = line.as<Material>(material_kinds - 1);
    }
    std::vector<Camp> camps(count_of(in, "camps"));
    for (auto &camp : camps)
        camp = camp_of(in);
    std::vector<Event> chronicle(count_of(in, "chronicle"));
    for (auto &event : chronicle) {
        Line line(in, "e");
        event.tick = line.whole(most64);
        event.kind = line.as<EventKind>(static_cast<std::uint64_t>(EventKind::died_in_night));
        event.tribe = line.as<std::uint8_t>(255);
        event.craft = line.as<Craft>(255);
        if (std::ranges::find(ladder, event.craft) == ladder.end())
            line.refuse("is no craft");
    }
    const bool open = settings.habitat == Habitat::open;
    std::optional<PlantsState> plants;
    if (settings.ecology == Ecology::flow)
        plants = plants_of(in, open ? OpenTerrain::tile_size : 0.f, rules.flow.cell_size);
    if (next_patch >= std::max<std::size_t>(patches.size(), 1))
        record::refuse(kind, "the patch that grows next is not one of its patches");
    settings.food_patches = static_cast<int>(patches.size());
    // A world of reflex brains lives on as minds when the rules ask for them: each brain
    // becomes the mind that decides as it does, at rest.
    if (settings.brain_kind == BrainKind::mind && held.kind == BrainKind::reflex) {
        for (auto &founder : founders)
            founder.brain = founder.brain.as(BrainKind::mind);
        for (auto &creature : creatures) {
            creature.brain = creature.brain.as(BrainKind::mind);
            creature.learned = creature.learned.as(BrainKind::mind);
        }
    }
    settings.brain_kind = held.kind == BrainKind::mind ? BrainKind::mind : settings.brain_kind;
    // A world of bodies goes on as bodies, whatever the rules say (the program refuses an
    // explicit `--movement glide` for it).
    if (held.bodies)
        settings.movement = Movement::body;

    World world(settings, Restored{});
    // A world stored before bodies had genes never drew from their stream.
    world.genome_.seed(seed + genome_stream);
    std::vector<std::mt19937 *> streams{&world.placement_,   &world.mutation_,  &world.exploration_,
                                        &world.tool_choice_, &world.discovery_, &world.trait_};
    if (with_genes)
        streams.push_back(&world.genome_);
    if (plants)
        streams.push_back(&plants->random);
    for (auto *stream : streams) {
        std::string line;
        std::getline(in, line);
        constexpr std::string_view key = "stream ";
        const auto engine = line.starts_with(key)
                                ? random_state::engine_of(std::string_view(line).substr(key.size()))
                                : std::nullopt;
        if (!engine)
            record::refuse(kind, "a random stream is missing or malformed");
        *stream = *engine;
    }
    record::keyed_line(in, kind, "end");

    world.seed_ = seed;
    world.ticks_ = ticks;
    world.next_id_ = next_id;
    world.next_founder_ = next_founder;
    world.next_patch_ = next_patch;
    world.food_due_ = food_due;
    world.drought_ticks_ = drought_ticks;
    world.material_due_ = material_due;
    world.material_turns_ = material_turns;
    world.rescue_due_ = rescue_due;
    world.bounds_ = bounds;
    world.rift_hits_ = rift_hits;
    world.rift_gate_ = rift_gate;
    world.beyond_rift_ = beyond_rift;
    world.work_sites_ = work_sites;
    world.tally_ = tally;
    if (settings.habitat == Habitat::open) {
        // As the constructor makes the terrain, from the rules the world lives on under.
        world.open_.emplace(seed, 2 * settings.creature_radius,
                            settings.rocks > 0 ? settings.rock_radius_min : 0.f,
                            settings.rocks > 0 ? settings.rock_radius_max : 0.f);
        for (const auto &cell : cells)
            world.open_->reveal(cell);
    }
    world.rocks_ = std::move(rocks);
    world.walls_ = std::move(walls);
    world.rebuild_obstacles();
    world.founders_ = std::move(founders);
    world.creatures_ = std::move(creatures);
    world.food_ = std::move(food);
    world.food_by_hand_ = std::move(food_by_hand);
    world.patches_ = std::move(patches);
    world.stones_ = std::move(stones);
    world.materials_ = std::move(materials);
    world.camps_ = std::move(camps);
    world.chronicle_ = std::move(chronicle);
    // Tonight's pack: as the line `hand` names it, or else every hunter out by night.
    if (night_pack) {
        if (!world.night() && *night_pack > 0)
            record::refuse(kind, "has a pack of the night out by day");
        world.night_first_ = night_first.value_or(0);
        world.night_pack_ = *night_pack;
    } else if (world.night()) {
        std::vector<std::uint32_t> ids;
        for (const auto &creature : world.creatures_)
            if (creature.role == Role::hunter)
                ids.push_back(creature.id);
        if (!ids.empty()) {
            const auto [first, last] = std::ranges::minmax(ids);
            world.night_first_ = first;
            world.night_pack_ = last - first + 1;
        }
    }
    if (plants) {
        if (open) {
            // Every square revealed has its block, and no block lies on a square not revealed.
            if (world.open_->size() != plants->squares.size())
                record::refuse(kind, "its plants are not one block for every square revealed");
            for (const auto &[column, row] : plants->squares)
                if (std::ranges::none_of(cells, [&](const kinetra::GridCell &cell) {
                        return cell.row == row && cell.column == column;
                    }))
                    record::refuse(kind, "a block of plants lies on a square not revealed");
        }
        try {
            world.plants_.emplace(settings.flow, open ? OpenTerrain::tile_size : 0.f,
                                  ticks_per_second(settings), settings.food_energy, settings.food_radius,
                                  ticks, std::move(*plants));
        } catch (const std::invalid_argument &error) {
            record::refuse(kind, error.what());
        }
        // The books must hold what the cells, the food and the bodies hold, and balance.
        std::vector<float> energies;
        std::vector<std::int32_t> grains;
        for (const auto &creature : world.creatures_) {
            energies.push_back(creature.energy);
            grains.push_back(creature.grains);
        }
        const auto &books = world.plants_->ledger();
        const auto sums = world.plants_->audited(world.food_.size(), energies, grains);
        if (sums.plants != books.plants || sums.fruit != books.fruit || sums.litter != books.litter ||
            sums.soil != books.soil || sums.plant_grains != books.plant_grains ||
            sums.fruit_grains != books.fruit_grains || sums.litter_grains != books.litter_grains ||
            sums.body_grains != books.body_grains)
            record::refuse(kind, "its plants, food and bodies do not hold what its ledger says");
        if (books.energy_error() != 0 || books.grain_error() != 0)
            record::refuse(kind, "its ledger does not balance");
    }
    return world;
}

} // namespace evo
