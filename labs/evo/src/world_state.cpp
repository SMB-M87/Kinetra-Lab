// A world stored whole and restored: World::store() and World::restored(). The file is text,
// a key word and its values per line, in the order store() writes them.
#include "evo/world.h"
#include "random_state.h"
#include "record_lines.h"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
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
constexpr int original_version = 2, hand_fire_version = 3, hand_food_version = 4, genes_version = 5,
              mind_version = 6, body_version = 7;
/// More of anything than a world holds; a file that claims more is refused before memory is.
constexpr std::uint64_t most_items = 1'000'000;
constexpr std::uint64_t most32 = 0xffffffffu, most64 = ~std::uint64_t{0};
/// A cell of the open terrain lies within its coordinate limit.
constexpr std::int64_t most_cell = 1'000'000;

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
template <class Counts, class Visit> void each_count(Counts &tally, bool with_hand_fires, Visit visit) {
    auto &[births, starved, aged, eaten, caught, rescued, stones_collected, wedges_crafted, wedges_used,
           useful_wedges, gathered, delivered, tries, found, fires_lit, huts, fields, carts, sown, ripened,
           kilns, smelted, engines, engine_sown, smothered, mines, mined, scattered, hand_fires] = tally;
    for (auto *count :
         {&births,         &starved,     &aged,          &eaten,     &caught,    &rescued, &stones_collected,
          &wedges_crafted, &wedges_used, &useful_wedges, &gathered,  &delivered, &tries,   &found,
          &fires_lit,      &huts,        &fields,        &carts,     &sown,      &ripened, &kilns,
          &smelted,        &engines,     &engine_sown,   &smothered, &mines,     &mined,   &scattered})
        visit(*count);
    if (with_hand_fires)
        visit(hand_fires);
}

void put_brain(Row &row, const Brain &brain) {
    row.reals(brain.genome());
}

/// The kind of a stored world's brains and the genes each holds: fewer than today's mind has,
/// for a mind of #651's step 1, leave its attention genes zero.
struct Held {
    BrainKind kind{BrainKind::reflex};
    std::size_t genes{gene_count};
    /// Whether each creature holds an angular velocity (version 7).
    bool bodies{};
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

void put(std::ostream &out, const Creature &creature, bool with_genes, bool bodies) {
    // The listener's last caller is inspection state. It is filled again at the next decision.
    // A body's grains are always zero in a world of pieces, the only kind that is stored (#653).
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
} // namespace

void World::store(std::ostream &out) const {
    if (plants_)
        throw std::logic_error("A world of --ecology flow cannot be stored yet");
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
    const bool with_genes = minds || bodies || !std::ranges::all_of(founders_, plain) ||
                            !std::ranges::all_of(creatures_, plain) ||
                            genome_ != std::mt19937(seed_ + genome_stream);
    Row(out, magic)
        .whole(bodies            ? body_version
               : minds           ? mind_version
               : with_genes      ? genes_version
               : with_hand_food  ? hand_food_version
               : with_hand_fires ? hand_fire_version
                                 : original_version);
    if (minds || bodies)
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
        put(out, creature, with_genes, bodies);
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
    // A stream is written as the standard prescribes for its engine, whichever library holds
    // it: the same on every platform.
    for (const auto *stream : {&placement_, &mutation_, &exploration_, &tool_choice_, &discovery_, &trait_})
        out << "stream " << random_state::text_of(*stream) << '\n';
    if (with_genes)
        out << "stream " << random_state::text_of(genome_) << '\n';
    out << "end\n";
}

World World::restored(std::istream &in, const WorldSettings &rules) {
    const auto version = Line(in, magic).whole();
    if (version < original_version || version > body_version)
        record::refuse(kind, "this program reads versions " + std::to_string(original_version) + " to " +
                                 std::to_string(body_version));
    const bool with_genes = version >= genes_version;
    Held held;
    held.bodies = version >= body_version;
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
            const auto genes = mind_genes(layout.whole());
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
    // Plants are not stored yet (#653 step 3): every stored world is of pieces.
    settings.ecology = Ecology::pieces;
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
        event.kind = line.as<EventKind>(static_cast<std::uint64_t>(EventKind::camp_left));
        event.tribe = line.as<std::uint8_t>(255);
        event.craft = line.as<Craft>(255);
        if (std::ranges::find(ladder, event.craft) == ladder.end())
            line.refuse("is no craft");
    }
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
    return world;
}

} // namespace evo
