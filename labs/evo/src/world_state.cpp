#include "evo/newcomer.h"
#include "evo/relations.h"
#include "evo/tick_systems.h"
#include "evo/world.h"
#include "random_state.h"
#include "record_lines.h"

#include <kinetra/simulation/fingerprint.h>

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace evo {
namespace {
constexpr std::string_view magic = "evo-world", kind = "world";
constexpr int original_version = 2, hand_fire_version = 3, hand_food_version = 4, genes_version = 5,
              mind_version = 6, body_version = 7, flow_version = 8, hand_version = 9, rules_version = 10,
              regions_version = 11, layers_version = 12, bonds_version = 13;
constexpr std::uint64_t most_items = 1'000'000;
constexpr std::uint64_t most32 = 0xffffffffu, most64 = ~std::uint64_t{0};
constexpr std::int64_t most_cell = 1'000'000;
constexpr std::uint64_t most_grains = 0x7fffffffu;
constexpr std::int64_t most_quanta = std::int64_t{1} << 62;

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
    template <class Floats> void reals(Floats &values) {
        const auto text = word();
        if (text.size() != values.size() * 8)
            record::refuse(kind, what_ + " does not hold " + std::to_string(values.size()) + " numbers");
        for (std::size_t index = 0; index < values.size(); ++index)
            values[index] = record::float_of(std::string_view(text).substr(index * 8, 8), kind, what_);
    }
    bool more() { return !(line_ >> std::ws).eof(); }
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

template <class Counts, class Visit> void each_count(Counts &tally, bool with_hand_fires, Visit visit) {
    auto &[births, starved, aged, eaten, caught, rescued, stones_collected, wedges_crafted, wedges_used,
           useful_wedges, gathered, delivered, tries, found, fires_lit, huts, fields, carts, sown, ripened,
           kilns, smelted, engines, engine_sown, smothered, mines, mined, scattered, hand_fires, hand_stones,
           hand_wood, droughts, floods, hand_hunters, moved, nights, night_hunters, crossings, newcomers,
           stores, hauls, hauled, to_kin, to_friends] = tally;
    static_cast<void>(newcomers);
    static_cast<void>(stores);
    static_cast<void>(hauls);
    static_cast<void>(hauled);
    static_cast<void>(to_kin);
    static_cast<void>(to_friends);
    static_cast<void>(crossings);
    static_cast<void>(nights);
    static_cast<void>(night_hunters);
    static_cast<void>(hand_stones);
    static_cast<void>(hand_wood);
    static_cast<void>(droughts);
    static_cast<void>(floods);
    static_cast<void>(hand_hunters);
    static_cast<void>(moved);
    for (auto *count :
         {&births,         &starved,     &aged,          &eaten,     &caught,    &rescued, &stones_collected,
          &wedges_crafted, &wedges_used, &useful_wedges, &gathered,  &delivered, &tries,   &found,
          &fires_lit,      &huts,        &fields,        &carts,     &sown,      &ripened, &kilns,
          &smelted,        &engines,     &engine_sown,   &smothered, &mines,     &mined,   &scattered})
        visit(*count);
    if (with_hand_fires)
        visit(hand_fires);
}

template <class Counts, class Visit> void each_hand_count(Counts &tally, Visit visit) {
    visit(std::string_view("stones"), tally.hand_stones);
    visit(std::string_view("wood"), tally.hand_wood);
    visit(std::string_view("droughts"), tally.droughts);
    visit(std::string_view("floods"), tally.floods);
    visit(std::string_view("hunters"), tally.hand_hunters);
    visit(std::string_view("moved"), tally.moved);
    visit(std::string_view("newcomers"), tally.newcomers);
}

constexpr std::string_view drought_key = "drought_ticks", flood_key = "flood_ticks",
                           arrival_key = "newcomer_";

constexpr std::string_view night_first_key = "night_first", night_pack_key = "night_pack";

constexpr std::string_view food_key = "food", mutation_key = "mutation", hunters_key = "hunters",
                           auto_word = "auto", off_key = "off";

std::string arrival_name(std::size_t slot) {
    return std::string(arrival_key) + std::to_string(first_newcomer_tribe + slot);
}

bool with_hand_counts(const Tally &tally) {
    bool any = false;
    each_hand_count(tally, [&](std::string_view, std::uint64_t count) { any = any || count > 0; });
    return any;
}

void put_brain(Row &row, const Brain &brain) {
    row.reals(brain.genome());
}

struct Held {
    BrainKind kind{BrainKind::reflex};
    std::size_t genes{gene_count};
    bool bodies{};
    bool grains{};
    bool two_parents{};
};

Brain brain_from(const Held &held, std::vector<float> genes) {
    genes.resize(gene_count_of(held.kind), 0.f);
    return {held.kind, std::move(genes)};
}

Brain brain_of(Line &line, const Held &held) {
    std::vector<float> genes(held.genes);
    line.reals(genes);
    return brain_from(held, std::move(genes));
}

constexpr std::size_t seen_end = hidden_count + objects::slots * objects::count,
                      critic_end = seen_end + reward::critic_count,
                      traces_end = critic_end + reward::trace_count, mind_numbers = traces_end + 2;

bool rewarded(const MindState &mind) {
    const auto zero = [](float number) { return number == 0; };
    return !std::ranges::all_of(mind.critic, zero) || !std::ranges::all_of(mind.traces, zero) ||
           mind.reward != 0 || mind.surprise != 0;
}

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

void put_genes(Row &row, const Body &body, const Temperament &temperament, const Mutation &mutation,
               const Preferences &preferences) {
    row.reals(genes_of(body, temperament, mutation, preferences));
}

LineGenes genes_of(Line &line, bool chooses) {
    const auto text = line.word();
    if (text.size() % 8 != 0 || text.size() > (chooses ? choosing_gene_count : line_gene_count) * 8)
        line.refuse("is not the genes of a line");
    std::vector<float> genes(text.size() / 8);
    for (std::size_t gene = 0; gene < genes.size(); ++gene)
        genes[gene] =
            record::float_of(std::string_view(text).substr(gene * 8, 8), kind, "a gene beside a brain");
    const auto read = genes_from(genes);
    if (!read)
        line.refuse(genes.size() > line_gene_count
                        ? "holds a gene of a body, a temperament, a mutation or a preference out of its range"
                        : "holds a gene of a body, a temperament or a mutation out of its range");
    return *read;
}

void put(std::ostream &out, const Founder &founder, bool with_genes) {
    const auto &[brain, tribe, role, handicap, know_how, body, temperament, mutation, preferences] = founder;
    Row row(out, "f");
    row.whole(tribe)
        .whole(static_cast<unsigned>(role))
        .whole(static_cast<unsigned>(handicap))
        .whole(know_how);
    if (with_genes)
        put_genes(row, body, temperament, mutation, preferences);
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
        const auto genes = genes_of(line, held.two_parents && founder.role == Role::grazer);
        founder.body = genes.body;
        founder.temperament = genes.temperament;
        founder.mutation = genes.mutation;
        founder.preferences = genes.preferences;
    }
    founder.brain = brain_of(line, held);
    return founder;
}

void put(std::ostream &out, const Creature &creature, bool with_genes, bool bodies, bool with_grains,
         bool river) {
    const auto &[position, velocity, facing, angular_velocity, felt, action, energy, age, brain, learned,
                 mind, seen, exploring, at_rift_gate, crafting, carried, wears_road, on_road, wayfare, cart,
                 body, temperament, mutation, know_how, id, parent, generation, tribe, role, handicap, eaten,
                 children, grains, heard_from, haul, known, ate, second_parent, carried_generation,
                 preferences] = creature;
    static_cast<void>(wears_road);
    static_cast<void>(on_road);
    static_cast<void>(haul);
    static_cast<void>(known);
    static_cast<void>(ate);
    static_cast<void>(second_parent);
    static_cast<void>(carried_generation);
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
        put_genes(row, body, temperament, mutation, preferences);
    row.real(action.forward).real(action.left).real(action.call);
    row.whole(static_cast<unsigned>(materials)).whole(static_cast<unsigned>(destination));
    row.real(memory.values()[0]).real(memory.values()[1]).time(ready_at);
    row.reals(felt);
    put_brain(row, brain);
    if (learned.genome() == brain.genome())
        row.word("=");
    else
        put_brain(row, learned);
    if (brain.kind() == BrainKind::mind)
        put_mind(row, mind, seen);
    if (with_grains)
        row.whole(static_cast<std::uint64_t>(grains));
    if (!river)
        return;
    const auto &[started, since, walked, from, last, ford, stone_across, set_out, turns, path] = wayfare;
    static_cast<void>(set_out);
    static_cast<void>(turns);
    static_cast<void>(path);
    row.whole(started).whole(since).real(walked).point(from).point(last).whole(stone_across);
    row.whole(ford.has_value());
    if (ford)
        row.whole(static_cast<unsigned>(*ford));
}

Creature creature_of(std::istream &in, bool with_genes, const Held &held, bool river) {
    Line line(in, "c");
    Creature creature;
    creature.id = line.as<std::uint32_t>(most32);
    creature.parent = line.as<std::uint32_t>(most32);
    creature.generation = creature.carried_generation = line.as<std::uint32_t>(most32);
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
    if (creature.facing == kinetra::Vec2{})
        line.refuse("is a facing of zero");
    if (held.bodies)
        creature.angular_velocity = line.real();
    creature.energy = line.real();
    creature.age = line.real();
    creature.temperament.diligence = line.real();
    if (with_genes) {
        const auto genes = genes_of(line, held.two_parents && creature.role == Role::grazer);
        creature.body = genes.body;
        const float diligence = creature.temperament.diligence;
        creature.temperament = genes.temperament;
        creature.temperament.diligence = diligence;
        creature.mutation = genes.mutation;
        creature.preferences = genes.preferences;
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
    if (!river)
        return creature;
    auto &way = creature.wayfare;
    way.started = line.flag();
    way.since = line.whole(most64);
    way.walked = line.real();
    way.from = line.point();
    way.last = line.point();
    way.stone_across = line.flag();
    if (line.flag())
        way.ford = line.as<Ford>(static_cast<std::uint64_t>(Ford::wide));
    return creature;
}

void put(std::ostream &out, const Camp &camp, bool river) {
    const auto &[center, tribe, stock, hearth, fire, burn_left, shows, huts, hut_count, field, carts, kiln,
                 metal, engine, engine_due, engine_sowings, mine, ford, ford_ticks, store] = camp;
    static_cast<void>(store);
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
    if (!river)
        return;
    row.whole(ford.has_value());
    if (ford)
        row.whole(static_cast<unsigned>(*ford)).whole(ford_ticks);
}

Camp camp_of(std::istream &in, bool river) {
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
    if (river && line.flag()) {
        camp.ford = line.as<Ford>(static_cast<std::uint64_t>(Ford::wide));
        camp.ford_ticks = line.whole(most64);
    }
    return camp;
}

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

template <class Block, class Visit> void each_grid(Block &block, Visit visit) {
    visit("pl", block.plants);
    visit("li", block.litter);
    visit("pg", block.plant_grains);
    visit("so", block.soil);
    visit("lg", block.litter_grains);
    visit("fr", block.fruit);
    visit("gr", block.ground);
}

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

constexpr std::string_view ground_key = "ground", barren_key = "barren", seasons_key = "seasons",
                           carcasses_key = "carcasses", growth_key = "growth", roads_key = "roads",
                           stores_key = "stores", haul_reach_key = "haul_reach";
constexpr std::array<std::string_view, region_count> richness_keys{"meadow_richness", "maze_richness",
                                                                   "rift_richness", "river_richness"};
constexpr std::array<std::string_view, region_count> recovery_keys{"meadow_recovery", "maze_recovery",
                                                                   "rift_recovery", "river_recovery"};

template <class Settings, class Visit> void each_ground_number(Settings &ground, Visit visit) {
    visit("cell", ground.cell);
    visit("balance", ground.balance);
    visit("recovery", ground.recovery_seconds);
    visit("richest", ground.richest);
    visit("feet", ground.feet);
    visit("ash", ground.ash);
    visit("smoke", ground.smoke);
    for (std::size_t place = 0; place < region_count; ++place) {
        visit(richness_keys[place], ground.places[place].richness);
        visit(recovery_keys[place], ground.places[place].recovery);
    }
    visit("river_reach", ground.river_reach);
}

template <class Settings, class Visit> void each_climate_number(Settings &climate, Visit visit) {
    visit("year", climate.year_seconds);
    visit("swing", climate.swing);
    visit("half_year_distance", climate.half_year_distance);
}

template <class Settings, class Visit> void each_carcass_number(Settings &carcasses, Visit visit) {
    visit("carcass_seconds", carcasses.seconds);
    visit("fertility", carcasses.fertility);
}

template <class Account, class Visit> void each_carcass_sum(Account &account, Visit visit) {
    visit("laid", account.laid);
    visit("eaten_by_hunters", account.eaten_by_hunters);
    visit("eaten_by_grazers", account.eaten_by_grazers);
    visit("returned", account.returned);
}

template <class Settings, class Visit> void each_growth_number(Settings &growth, Visit visit) {
    visit("youth", growth.youth);
    visit("smallest", growth.smallest);
    visit("slowest", growth.slowest);
}

template <class Settings, class Visit> void each_road_number(Settings &roads, Visit visit) {
    visit("square", roads.square);
    visit("half_life", roads.half_life_seconds);
    visit("road_from", roads.road_from);
    visit("most_counted", roads.most_counted);
    visit("faster", roads.faster);
    visit("cart_weight", roads.cart_weight);
    visit("camp_edge", roads.camp_edge);
}

template <class State, class Visit> void each_road_sum(State &roads, Visit visit) {
    visit("walked", roads.walked);
    visit("walked_on_road", roads.walked_on_road);
}

template <class Settings, class Visit> void each_store_number(Settings &stores, Visit visit) {
    visit("store_wood", stores.wood);
    visit("store_stone", stores.stone);
    visit("store_cost", stores.cost_wood);
    visit("store_huts", stores.huts);
}

template <class Counts, class Visit> void each_store_count(Counts &tally, Visit visit) {
    visit("stores_built", tally.stores);
    visit("hauls", tally.hauls);
    visit("hauled", tally.hauled);
}

void put_layers(std::ostream &out, const WorldSettings &settings, const GroundState *ground,
                const Carcasses *carcasses, const RoadState *roads, const Tally &tally) {
    Row row(out, "layers");
    const auto put = [&](std::string_view key, float value) { row.word(key).real(value); };
    if (ground != nullptr) {
        row.word(ground_key).word(ground_mode_name(settings.ground.mode));
        each_ground_number(settings.ground, put);
        row.word(barren_key).whole(ground->barren);
    }
    if (settings.climate.seasons) {
        row.word(seasons_key).word("on");
        each_climate_number(settings.climate, put);
    }
    if (carcasses != nullptr) {
        row.word(carcasses_key).word("on");
        each_carcass_number(settings.carcasses, put);
        each_carcass_sum(carcasses->account(),
                         [&](std::string_view key, double value) { row.word(key).time(value); });
    }
    if (settings.growth.on) {
        row.word(growth_key).word("on");
        each_growth_number(settings.growth, put);
    }
    if (roads != nullptr) {
        row.word(roads_key).word(road_mode_name(settings.roads.mode));
        each_road_number(settings.roads, put);
        each_road_sum(*roads, [&](std::string_view key, double value) { row.word(key).time(value); });
    }
    if (settings.stores.on) {
        const auto whole = [&](std::string_view key, auto value) {
            row.word(key).whole(static_cast<std::uint64_t>(value));
        };
        row.word(stores_key).word("on");
        each_store_number(settings.stores, whole);
        put(haul_reach_key, settings.stores.haul_reach);
        each_store_count(tally, whole);
    }
}

struct Layers {
    GroundSettings ground;
    ClimateSettings climate;
    CarcassSettings carcasses;
    CarcassAccount account;
    GrowthSettings growth;
    RoadSettings roads;
    RoadState road_sums;
    StoreSettings stores;
    Tally store_counts;
    std::uint64_t barren{};
};

Layers layers_of(std::istream &in) {
    Layers layers;
    Line line(in, "layers");
    std::vector<std::string> seen;
    for (auto key = line.word(); !key.empty(); key = line.word()) {
        if (std::ranges::find(seen, key) != seen.end())
            line.refuse("names '" + key + "' twice");
        bool known = key == ground_key || key == barren_key || key == seasons_key || key == carcasses_key ||
                     key == growth_key || key == roads_key || key == stores_key;
        if (key == ground_key) {
            const auto mode = ground_mode_named(line.word());
            if (!mode || *mode == GroundMode::off)
                line.refuse("is neither watch nor on");
            layers.ground.mode = *mode;
        } else if (key == barren_key) {
            layers.barren = line.whole(most64);
        } else if (key == seasons_key) {
            if (line.word() != "on")
                line.refuse("has seasons that are not on");
            layers.climate.seasons = true;
        } else if (key == carcasses_key) {
            if (line.word() != "on")
                line.refuse("has carcasses that are not on");
            layers.carcasses.on = true;
        } else if (key == growth_key) {
            if (line.word() != "on")
                line.refuse("has growth that is not on");
            layers.growth.on = true;
        } else if (key == roads_key) {
            const auto mode = road_mode_named(line.word());
            if (!mode || *mode == RoadMode::off)
                line.refuse("has roads that are neither watch nor on");
            layers.roads.mode = *mode;
        } else if (key == stores_key) {
            if (line.word() != "on")
                line.refuse("has stores that are not on");
            layers.stores.on = true;
        }
        const auto read = [&](std::string_view name, float &value) {
            if (name != key)
                return;
            known = true;
            value = line.real();
        };
        each_ground_number(layers.ground, read);
        each_climate_number(layers.climate, read);
        each_carcass_number(layers.carcasses, read);
        each_growth_number(layers.growth, read);
        each_road_number(layers.roads, read);
        read(haul_reach_key, layers.stores.haul_reach);
        const auto sum = [&](std::string_view name, double &value) {
            if (name != key)
                return;
            known = true;
            value = line.time();
            if (value < 0)
                line.refuse("is less than nothing");
        };
        each_carcass_sum(layers.account, sum);
        each_road_sum(layers.road_sums, sum);
        const auto whole = [&](std::string_view name, auto &value) {
            if (name != key)
                return;
            known = true;
            value = line.as<std::remove_reference_t<decltype(value)>>(most_items);
        };
        each_store_number(layers.stores, whole);
        each_store_count(layers.store_counts, whole);
        if (!known)
            line.refuse("names no number of a layer: '" + key + "'");
        seen.push_back(std::move(key));
    }
    const bool with_ground = layers.ground.mode != GroundMode::off;
    const bool with_roads = layers.roads.mode != RoadMode::off;
    if (!with_ground && !layers.climate.seasons && !layers.carcasses.on && !layers.growth.on && !with_roads &&
        !layers.stores.on)
        line.refuse("names no layer of the world");
    const auto belongs = [&](std::string_view layer, bool present) {
        return [&, layer, present](std::string_view name, auto) {
            const bool named = std::ranges::find(seen, name) != seen.end();
            if (present && !named)
                line.refuse("is missing: the line names no '" + std::string(name) + "'");
            if (!present && named)
                line.refuse("names '" + std::string(name) + "' without '" + std::string(layer) + "'");
        };
    };
    belongs(ground_key, with_ground)(barren_key, 0);
    each_ground_number(layers.ground, belongs(ground_key, with_ground));
    each_climate_number(layers.climate, belongs(seasons_key, layers.climate.seasons));
    each_carcass_number(layers.carcasses, belongs(carcasses_key, layers.carcasses.on));
    each_carcass_sum(layers.account, belongs(carcasses_key, layers.carcasses.on));
    each_growth_number(layers.growth, belongs(growth_key, layers.growth.on));
    each_road_number(layers.roads, belongs(roads_key, with_roads));
    each_road_sum(layers.road_sums, belongs(roads_key, with_roads));
    const auto of_stores = belongs(stores_key, layers.stores.on);
    each_store_number(layers.stores, of_stores);
    of_stores(haul_reach_key, 0);
    each_store_count(layers.store_counts, of_stores);
    if (layers.road_sums.walked_on_road > layers.road_sums.walked)
        line.refuse("names more walked on roads than walked at all");
    try {
        validate(layers.ground);
        validate(layers.climate);
        validate(layers.carcasses);
        validate(layers.growth);
        validate(layers.roads);
        validate(layers.stores);
    } catch (const std::invalid_argument &error) {
        record::refuse(kind, error.what());
    }
    return layers;
}

void put_ground(std::ostream &out, const GroundState &ground) {
    Row(out, "ground").whole(ground.cells.size());
    for (const auto &[cell, richness] : ground.cells)
        Row(out, "g").signed_whole(cell.first).signed_whole(cell.second).real(richness);
}

GroundState ground_of(std::istream &in, const Layers &layers) {
    GroundState ground;
    ground.barren = layers.barren;
    const auto cells = count_of(in, "ground");
    for (std::size_t cell = 0; cell < cells; ++cell) {
        Line line(in, "g");
        const auto column = static_cast<int>(line.signed_whole(most_cell));
        const auto row = static_cast<int>(line.signed_whole(most_cell));
        const float richness = line.real();
        if (!(richness >= 0 && richness <= layers.ground.richest))
            line.refuse("is no richness from 0 to the ground's richest");
        if (!ground.cells.try_emplace({column, row}, richness).second)
            line.refuse("is of a cell the ground names twice");
    }
    return ground;
}

void put_carcasses(std::ostream &out, std::span<const Carcass> lying, bool as_shown) {
    Row(out, "carcasses").whole(lying.size());
    for (const auto &carcass : lying) {
        const auto &[id, tribe, role, cause, position, facing, body, grown, shown, tick, laid, left] =
            carcass;
        Row row(out, "d");
        row.whole(id).whole(tribe).whole(static_cast<unsigned>(role)).whole(static_cast<unsigned>(cause));
        row.point(position).point(facing);
        put_genes(row, body, {}, {}, {});
        row.real(grown).whole(tick).real(laid).real(left);
        if (as_shown && shown != grown)
            row.real(shown);
    }
}

CarcassState carcasses_of(std::istream &in, const CarcassAccount &account) {
    CarcassState state{{}, account};
    state.lying.resize(count_of(in, "carcasses"));
    for (auto &carcass : state.lying) {
        Line line(in, "d");
        carcass.id = line.as<std::uint32_t>(most32);
        carcass.tribe = line.as<std::uint8_t>(255);
        carcass.role = line.as<Role>(static_cast<std::uint64_t>(Role::hunter));
        carcass.cause = line.as<Cause>(static_cast<std::uint64_t>(Cause::caught));
        carcass.position = line.point();
        carcass.facing = line.point();
        if (carcass.facing == kinetra::Vec2{})
            line.refuse("is a facing of zero");
        carcass.body = genes_of(line, false).body;
        carcass.grown = line.real();
        if (!(carcass.grown > 0 && carcass.grown <= 1))
            line.refuse("is no share of a full size");
        carcass.tick = line.whole(most64);
        carcass.laid = line.real();
        if (carcass.laid < 0)
            line.refuse("is less than nothing");
        carcass.left = line.real();
        if (!(carcass.left >= 0 && carcass.left <= carcass.laid))
            line.refuse("is not from 0 to what the carcass held");
        carcass.shown = line.more() ? line.real() : carcass.grown;
        if (!(carcass.shown > 0 && carcass.shown <= 1))
            line.refuse("is no share of a full size");
    }
    if (!balances(state))
        record::refuse(kind, "its carcasses do not hold what its account says");
    return state;
}

constexpr std::string_view wearing_key = "wearing", on_road_key = "on_road";

void put_roads(std::ostream &out, const RoadState &roads, std::span<const Creature> creatures) {
    Row(out, "roads").whole(roads.squares.size());
    for (const auto &[column, row, wear] : roads.squares)
        Row(out, "o").signed_whole(column).signed_whole(row).real(wear);
    for (const auto &[key, flag] :
         {std::pair{wearing_key, &Creature::wears_road}, {on_road_key, &Creature::on_road}}) {
        Row row(out, key);
        row.whole(static_cast<std::uint64_t>(std::ranges::count(creatures, true, flag)));
        for (const auto &creature : creatures)
            if (creature.*flag)
                row.whole(creature.id);
    }
}

RoadState roads_of(std::istream &in, const Layers &layers, std::span<Creature> creatures) {
    auto roads = layers.road_sums;
    const auto squares = count_of(in, "roads");
    for (std::size_t at = 0; at < squares; ++at) {
        Line line(in, "o");
        RoadSquare square;
        square.column = static_cast<int>(line.signed_whole(most_cell));
        square.row = static_cast<int>(line.signed_whole(most_cell));
        square.wear = line.real();
        if (!(square.wear > 0 && square.wear <= most_wear))
            line.refuse("is no wear of a square");
        if (!roads.squares.empty() && square.place() <= roads.squares.back().place())
            line.refuse("is not of a square after the one before it");
        roads.squares.push_back(square);
    }
    const auto marked = [&](std::string_view key, bool Creature::*flag, const std::string &what,
                            const auto &fits) {
        Line line(in, key);
        const auto count = line.whole(most_items);
        for (std::uint64_t at = 0; at < count; ++at) {
            const auto found = std::ranges::find(creatures, line.as<std::uint32_t>(most32), &Creature::id);
            if (found == creatures.end() || (*found).*flag || !fits(*found))
                line.refuse("names " + what);
            (*found).*flag = true;
        }
    };
    marked(wearing_key, &Creature::wears_road, "no grazer on its way home with a load",
           [](const Creature &creature) {
               return creature.role == Role::grazer &&
                      std::ranges::any_of(creature.carried, [](std::uint8_t pieces) { return pieces > 0; });
           });
    marked(on_road_key, &Creature::on_road, "no creature that a road carries",
           [&](const Creature &) { return layers.roads.mode == RoadMode::on; });
    return roads;
}

void put_stores(std::ostream &out, std::span<const Camp> camps, std::span<const Creature> creatures) {
    Row(out, "stores").whole(static_cast<std::uint64_t>(std::ranges::count_if(camps, [](const Camp &camp) {
        return camp.store.has_value();
    })));
    for (std::size_t camp = 0; camp < camps.size(); ++camp)
        if (camps[camp].store)
            Row(out, "u").whole(camp).point(*camps[camp].store);
    Row(out, "hauls")
        .whole(static_cast<std::uint64_t>(std::ranges::count_if(
            creatures, [](const Creature &creature) { return creature.haul.has_value(); })));
    for (const auto &creature : creatures)
        if (creature.haul)
            Row(out, "h").whole(creature.id).point(creature.haul->from).point(creature.haul->to);
}

void stores_of(std::istream &in, float site_distance, std::span<Camp> camps, std::span<Creature> creatures) {
    constexpr float beside_the_site = 0.01f;
    const auto stores = count_of(in, "stores");
    for (std::size_t at = 0; at < stores; ++at) {
        Line line(in, "u");
        const auto index = line.as<std::size_t>(most_items);
        if (index >= camps.size() || camps[index].store)
            line.refuse("is a store of no camp, or of one that has a store");
        auto &camp = camps[index];
        const auto place = line.point();
        if (std::abs(kinetra::distance(place, camp.center) - site_distance) > beside_the_site)
            line.refuse("is a store on no site of its camp");
        camp.store = place;
    }
    const auto hauls = count_of(in, "hauls");
    for (std::size_t at = 0; at < hauls; ++at) {
        Line line(in, "h");
        const auto hauler = std::ranges::find(creatures, line.as<std::uint32_t>(most32), &Creature::id);
        if (hauler == creatures.end() || hauler->haul || hauler->role != Role::grazer || !hauler->cart ||
            std::ranges::none_of(hauler->carried, [](std::uint8_t pieces) { return pieces > 0; }))
            line.refuse("names no grazer with a load on its cart");
        Haul haul;
        haul.from = line.point();
        haul.to = line.point();
        hauler->haul = haul;
    }
}

template <class Settings, class Visit> void each_bond_number(Settings &bonds, Visit visit) {
    visit("reach", bonds.reach);
    visit("closeness", bonds.closeness);
    visit("fire", bonds.fire);
    visit("meal", bonds.meal);
    visit("fading", bonds.fading);
    visit("bond", bonds.bond);
}

constexpr std::string_view two_parents_key = "two_parents", acts_key = "acts";

void put_bonds(std::ostream &out, const BondSettings &bonds, bool with_layers) {
    Row row(out, "bonds");
    row.whole(with_layers);
    each_bond_number(bonds, [&](std::string_view key, float value) { row.word(key).real(value); });
    if (bonds.two_parents)
        row.word(two_parents_key).real(bonds.preference_drift);
    if (bonds.acts.any())
        row.word(acts_key).word(acts_name(bonds.acts));
}

BondSettings bonds_of(std::istream &in, bool &with_layers) {
    Line line(in, "bonds");
    BondSettings bonds;
    bonds.on = true;
    with_layers = line.flag();
    each_bond_number(bonds, [&](std::string_view key, float &value) {
        if (line.word() != key)
            line.refuse("is not the bonds' '" + std::string(key) + "'");
        value = line.real();
    });
    auto key = line.more() ? line.word() : std::string();
    if (key == two_parents_key) {
        bonds.two_parents = true;
        bonds.preference_drift = line.real();
        key = line.more() ? line.word() : std::string();
    }
    if (key == acts_key) {
        const auto names = line.word();
        const auto acts = acts_named(names);
        if (!acts || acts_name(*acts) != names)
            line.refuse("names no acts: '" + names + "'");
        bonds.acts = *acts;
    } else if (!key.empty()) {
        line.refuse("is not '" + std::string(bonds.two_parents ? acts_key : two_parents_key) + "'");
    }
    if (line.more())
        line.refuse("follows the last of the bonds: '" + line.word() + "'");
    try {
        validate(bonds);
    } catch (const std::invalid_argument &error) {
        record::refuse(kind, error.what());
    }
    return bonds;
}

void put_gifts(std::ostream &out, const Tally &tally) {
    Row row(out, "gifts");
    for (const auto &gifts : {tally.to_kin, tally.to_friends})
        row.whole(gifts.count).time(gifts.energy);
}

void gifts_of(std::istream &in, Tally &tally) {
    Line line(in, "gifts");
    for (auto *gifts : {&tally.to_kin, &tally.to_friends}) {
        gifts->count = line.whole();
        gifts->energy = line.time();
        if (!std::isfinite(gifts->energy) || gifts->energy < 0 || (gifts->count > 0) != (gifts->energy > 0))
            line.refuse("is no count of gifts and their energy");
    }
}

bool acquainted(const Creature &creature) {
    return !creature.known.empty() || creature.ate;
}

void put_acquaintances(std::ostream &out, std::span<const Creature> creatures) {
    Row(out, "acquaintances").whole(static_cast<std::uint64_t>(std::ranges::count_if(creatures, acquainted)));
    for (const auto &creature : creatures) {
        if (!acquainted(creature))
            continue;
        Row row(out, "knows");
        row.whole(creature.id).whole(creature.ate).whole(creature.known.size());
        for (const auto &[id, familiarity] : creature.known)
            row.whole(id).real(familiarity);
    }
}

void acquaintances_of(std::istream &in, std::uint32_t next_id, std::span<Creature> creatures) {
    const auto many = count_of(in, "acquaintances");
    for (std::size_t at = 0; at < many; ++at) {
        Line line(in, "knows");
        const auto creature = std::ranges::find(creatures, line.as<std::uint32_t>(most32), &Creature::id);
        if (creature == creatures.end() || creature->role != Role::grazer || acquainted(*creature))
            line.refuse("is no grazer, or one named before");
        creature->ate = line.flag();
        const auto known = line.as<std::size_t>(most_known);
        for (std::size_t entry = 0; entry < known; ++entry) {
            Acquaintance other;
            other.id = line.as<std::uint32_t>(most32);
            if (other.id == creature->id || other.id >= next_id ||
                familiarity_with(creature->known, other.id) > 0)
                line.refuse("is no other creature, or one it named before");
            if (std::ranges::any_of(creatures, [&](const Creature &one) {
                    return one.id == other.id && one.role != Role::grazer;
                }))
                line.refuse("is a hunter, whom nobody gets to know");
            if (is_parent_of(other.id, *creature) || std::ranges::any_of(creatures, [&](const Creature &one) {
                    return one.id == other.id && kin(*creature, one);
                }))
                line.refuse("is family, which is no acquaintance");
            other.familiarity = line.real();
            if (!(other.familiarity > 0 && other.familiarity <= 1))
                line.refuse("is no familiarity");
            creature->known.push_back(other);
        }
    }
}

void put_second_parents(std::ostream &out, std::span<const Creature> creatures) {
    const auto has_two = [](const Creature &creature) { return creature.second_parent.has_value(); };
    Row(out, "second_parents").whole(static_cast<std::uint64_t>(std::ranges::count_if(creatures, has_two)));
    for (const auto &creature : creatures)
        if (creature.second_parent)
            Row(out, "second").whole(creature.id).whole(*creature.second_parent);
}

void second_parents_of(std::istream &in, std::span<Creature> creatures) {
    const auto many = count_of(in, "second_parents");
    const auto living = [&](std::uint32_t id) { return std::ranges::find(creatures, id, &Creature::id); };
    std::vector<std::span<Creature>::iterator> children;
    for (std::size_t at = 0; at < many; ++at) {
        Line line(in, "second");
        const auto child = living(line.as<std::uint32_t>(most32));
        if (child == creatures.end() || child->role != Role::grazer || child->parent == child->id ||
            child->second_parent)
            line.refuse("is no grazer born here, or one named before");
        const auto parent = line.as<std::uint32_t>(most32);
        if (parent == 0 || parent >= child->id || parent == child->parent)
            line.refuse("is no other creature older than its child");
        if (const auto here = living(parent);
            here != creatures.end() &&
            (here->role != Role::grazer || here->generation >= child->generation || here->children == 0))
            line.refuse("is no parent of a creature of this generation");
        child->second_parent = parent;
        children.push_back(child);
    }
    for (const auto child : children) {
        const auto one = living(child->parent), other = living(*child->second_parent);
        const bool family = one != creatures.end() && other != creatures.end()
                                ? kin(*one, *other)
                                : (one != creatures.end() && is_parent_of(*child->second_parent, *one)) ||
                                      (other != creatures.end() && is_parent_of(child->parent, *other));
        if (family)
            record::refuse(kind, "the parents of creature " + std::to_string(child->id) +
                                     " are family, who have no child together");
    }
}

void put_carried_generations(std::ostream &out, std::span<const Creature> creatures) {
    const auto differs = [](const Creature &creature) {
        return creature.carried_generation != creature.generation;
    };
    Row(out, "carried_generations")
        .whole(static_cast<std::uint64_t>(std::ranges::count_if(creatures, differs)));
    for (const auto &creature : creatures)
        if (differs(creature))
            Row(out, "carried").whole(creature.id).whole(creature.carried_generation);
}

void carried_generations_of(std::istream &in, std::span<Creature> creatures) {
    const auto many = count_of(in, "carried_generations");
    const auto living = [&](std::uint32_t id) { return std::ranges::find(creatures, id, &Creature::id); };
    for (std::size_t at = 0; at < many; ++at) {
        Line line(in, "carried");
        const auto child = living(line.as<std::uint32_t>(most32));
        if (child == creatures.end() || child->role != Role::grazer || child->parent == child->id ||
            child->carried_generation != child->generation)
            line.refuse("is no grazer born here, or one named before");
        const auto carried = line.as<std::uint32_t>(most32);
        if (carried == 0 || carried >= child->generation)
            line.refuse("is no generation below that of the creature");
        child->carried_generation = carried;
    }
    std::map<std::uint32_t, std::uint32_t> carried_by;
    for (const auto &child : creatures) {
        if (child.role != Role::grazer || child.parent == child.id)
            continue;
        const auto carrier = living(child.parent);
        const auto sibling = carried_by.try_emplace(child.parent, child.carried_generation).first;
        if (child.carried_generation != sibling->second ||
            (carrier != creatures.end() && child.carried_generation != carrier->carried_generation + 1))
            record::refuse(kind, "creature " + std::to_string(child.id) +
                                     " is not one generation below the parent that carried it");
    }
}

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
}

void World::store(std::ostream &out) const {
    write(out, true);
}

void World::write(std::ostream &out, bool as_shown) const {
    const bool flow = plants_.has_value();
    const bool with_hand_food = std::ranges::find(food_sources_, FoodSource::hand) != food_sources_.end();
    const bool with_hand_fires = tally_.hand_fires > 0;
    const auto plain = [](const auto &holder) {
        return holder.body == Body{} && usual(holder.temperament) && usual(holder.mutation);
    };
    const bool minds = settings_.brain_kind == BrainKind::mind;
    const bool bodies = settings_.movement == Movement::body;
    const auto own = own_rules(settings_);
    const bool pack_by_day = night_pack_ > 0 && !night();
    const bool with_layers =
        ground_ || climate_ || carcasses_ || settings_.growth.on || roads_ || settings_.stores.on;
    const bool with_bonds = settings_.bonds.on;
    const bool with_rules =
        with_bonds || with_layers || has_regions() || rules_ != own || !tick_.all_enabled() || pack_by_day;
    const bool with_hand = with_rules || with_hand_counts(tally_) || drought_ticks_ > 0 || flood_;
    const bool with_pack = with_hand && (night() || pack_by_day);
    const bool with_genes = with_hand || flow || minds || bodies || !std::ranges::all_of(founders_, plain) ||
                            !std::ranges::all_of(creatures_, plain) ||
                            genome_ != std::mt19937(seed_ + genome_stream);
    Row(out, magic)
        .whole(with_bonds        ? bonds_version
               : with_layers     ? layers_version
               : has_regions()   ? regions_version
               : with_rules      ? rules_version
               : with_hand       ? hand_version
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
    if (has_regions())
        Row(out, "regions").whole(region_layout).word(region_name(settings_.start));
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
        if (flood_)
            hand.word(flood_key).whole(flood_->ticks_left).point(flood_->center);
        if (with_pack)
            hand.word(night_first_key).whole(night_first_).word(night_pack_key).whole(night_pack_);
        for (std::size_t slot = 0; slot < arrivals_.size(); ++slot)
            if (const auto &arrival = arrivals_[slot])
                hand.word(arrival_name(slot))
                    .whole(arrival->tick)
                    .whole(arrival->first)
                    .word(newcomer_word(arrival->name));
    }
    if (with_rules) {
        Row row(out, "rules");
        if (rules_.food_share != own.food_share)
            row.word(food_key).real(rules_.food_share);
        if (rules_.mutation_chance != own.mutation_chance)
            row.word(mutation_key).real(rules_.mutation_chance);
        if (rules_.night_hunters != own.night_hunters) {
            row.word(hunters_key);
            if (rules_.night_hunters)
                row.whole(static_cast<std::uint64_t>(*rules_.night_hunters));
            else
                row.word(auto_word);
        }
        for (const auto &system : tick_systems)
            if (!tick_.enabled(system.index))
                row.word(off_key).word(kinetra::system_name(system));
    }
    if (with_bonds)
        put_bonds(out, settings_.bonds, with_layers);
    if (with_layers)
        put_layers(out, settings_, ground_ ? &ground_->state() : nullptr, carcasses_ ? &*carcasses_ : nullptr,
                   roads_ ? &roads_->state() : nullptr, tally_);
    const auto cells = open_ && !has_regions() ? open_->revealed() : std::vector<kinetra::GridCell>{};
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
        put(out, creature, with_genes, bodies, flow, has_river(settings_.habitat));
    Row(out, "food").whole(food_.size());
    for (std::size_t piece = 0; piece < food_.size(); ++piece) {
        Row row(out, "p");
        row.point(food_[piece]);
        if (with_hand_food || with_genes)
            row.whole(static_cast<unsigned>(ground_ || food_sources_[piece] == FoodSource::hand
                                                ? food_sources_[piece]
                                                : FoodSource::grown));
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
        put(out, camp, has_river(settings_.habitat));
    Row(out, "chronicle").whole(chronicle_.size());
    for (const auto &event : chronicle_) {
        const auto &[tick, what, tribe, craft, region] = event;
        Row row(out, "e");
        row.whole(tick).whole(static_cast<unsigned>(what)).whole(tribe).whole(static_cast<unsigned>(craft));
        if (has_regions())
            row.whole(static_cast<unsigned>(region));
    }
    if (flow)
        put_plants(out, plants_->state());
    if (ground_)
        put_ground(out, ground_->state());
    if (carcasses_)
        put_carcasses(out, carcasses_->lying(), as_shown);
    if (roads_)
        put_roads(out, roads_->state(), creatures_);
    if (settings_.stores.on)
        put_stores(out, camps_, creatures_);
    if (settings_.bonds.two_parents) {
        put_second_parents(out, creatures_);
        put_carried_generations(out, creatures_);
    }
    if (settings_.bonds.acts.shares)
        put_gifts(out, tally_);
    if (with_bonds)
        put_acquaintances(out, creatures_);
    for (const auto *stream : {&placement_, &mutation_, &exploration_, &tool_choice_, &discovery_, &trait_})
        out << "stream " << random_state::text_of(*stream) << '\n';
    if (with_genes)
        out << "stream " << random_state::text_of(genome_) << '\n';
    if (flow)
        out << "stream " << random_state::text_of(plants_->state().random) << '\n';
    if (ground_)
        out << "stream " << random_state::text_of(ground_->state().random) << '\n';
    if (settings_.bonds.two_parents)
        out << "stream " << random_state::text_of(mating_) << '\n';
    out << "end\n";
}

std::uint64_t World::fingerprint() const {
    std::ostringstream out;
    write(out, false);
    kinetra::Fingerprint hash;
    hash.add(std::string_view(out.view()));
    return hash.value();
}

World World::restored(std::istream &in, const WorldSettings &rules) {
    const auto version = Line(in, magic).whole();
    if (version < original_version || version > bonds_version)
        record::refuse(kind, "this program reads versions " + std::to_string(original_version) + " to " +
                                 std::to_string(bonds_version));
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
    auto settings = rules;
    {
        Line habitat(in, "habitat");
        const auto name = habitat.word();
        const auto named = habitat_named(name);
        if (!named)
            record::refuse(kind, "unknown habitat '" + name + "'");
        settings.habitat = *named;
    }
    const bool with_regions = settings.habitat == Habitat::regions;
    if (version < layers_version && with_regions != (version == regions_version))
        record::refuse(kind, "a world of version " + std::to_string(version) +
                                 (with_regions ? " cannot be" : " must be") + " the large world");
    settings.start = Region::meadow;
    if (with_regions) {
        Line places(in, "regions");
        const auto layout = places.whole();
        if (layout != region_layout)
            record::refuse(kind, "its places lie as in layout " + std::to_string(layout) +
                                     ", and this program knows layout " + std::to_string(region_layout));
        const auto start = region_named(places.word());
        if (!start)
            places.refuse("names no place of the large world");
        settings.start = *start;
    }
    settings.half_extents = Line(in, "extents").point();
    {
        Line shape(in, "shape");
        settings.settling = shape.flag();
        settings.tools = shape.flag();
    }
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
    std::optional<Flood> flood;
    std::optional<std::uint32_t> night_first, night_pack;
    Arrivals arrivals;
    if (version >= hand_version) {
        Line hand(in, "hand");
        std::vector<std::string> seen;
        for (auto key = hand.word(); !key.empty(); key = hand.word()) {
            if (std::ranges::find(seen, key) != seen.end())
                hand.refuse("names '" + key + "' twice");
            bool known = key == drought_key;
            if (known)
                drought_ticks = hand.whole(most64);
            if (key == flood_key) {
                known = true;
                const auto ticks_left = hand.whole(most64);
                flood =
                    Flood{.center = hand.point(), .radius = settings.flood_radius, .ticks_left = ticks_left};
                if (ticks_left == 0)
                    hand.refuse("holds a flood that is over");
            }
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
            for (std::size_t slot = 0; slot < arrivals.size(); ++slot)
                if (key == arrival_name(slot)) {
                    known = true;
                    auto &arrival = arrivals[slot].emplace();
                    arrival.tick = hand.whole(ticks);
                    arrival.first = static_cast<std::uint32_t>(hand.whole());
                    const auto word = hand.word();
                    arrival.name = newcomer_name(newcomer_of_word(word));
                    if (word.empty() || newcomer_word(arrival.name) != word)
                        hand.refuse("is no name of a newcomer");
                }
            if (!known)
                hand.refuse("names no count of the hand: '" + key + "'");
            seen.push_back(std::move(key));
        }
        if (drought_ticks > 0 && tally.droughts == 0)
            hand.refuse("holds a drought that no hand started");
        if (flood && tally.floods == 0)
            hand.refuse("holds a flood that no hand started");
        if (night_first.has_value() != night_pack.has_value())
            hand.refuse("names a pack of the night without its first hunter or its size");
        if ((tally.newcomers > 0) !=
            std::ranges::any_of(arrivals, [](const auto &arrival) { return arrival.has_value(); }))
            hand.refuse("counts newcomers without their arrival, or an arrival without its newcomers");
    }
    std::optional<float> food_share, mutation_chance;
    std::optional<std::string> night_hunters;
    std::vector<std::string> systems_off;
    if (version >= rules_version) {
        Line line(in, "rules");
        const auto once = [&line](const auto &given, std::string_view key) {
            if (given)
                line.refuse("names '" + std::string(key) + "' twice");
        };
        for (auto key = line.word(); !key.empty(); key = line.word()) {
            if (key == food_key) {
                once(food_share, key);
                food_share = line.real();
            } else if (key == mutation_key) {
                once(mutation_chance, key);
                mutation_chance = line.real();
            } else if (key == hunters_key) {
                once(night_hunters, key);
                night_hunters = line.word();
            } else if (key == off_key) {
                auto name = line.word();
                const auto system = std::ranges::find(tick_systems, name, kinetra::system_name);
                if (system == tick_systems.end())
                    line.refuse("names no system of the tick: '" + name + "'");
                if (!system->row)
                    line.refuse("switches off a system the world cannot run without: '" + name + "'");
                systems_off.push_back(std::move(name));
            } else {
                line.refuse("names no rule: '" + key + "'");
            }
        }
    }
    std::optional<Layers> layers;
    bool with_layers = version == layers_version;
    if (version >= bonds_version)
        settings.bonds = bonds_of(in, with_layers);
    held.two_parents = version >= bonds_version && settings.bonds.two_parents;
    if (!held.two_parents && rules.bonds.two_parents) {
        settings.bonds.two_parents = true;
        settings.bonds.preference_drift = rules.bonds.preference_drift;
    }
    const auto held_acts = version >= bonds_version ? settings.bonds.acts : BondActs{};
    if (!held_acts.any())
        settings.bonds.acts = rules.bonds.acts;
    if (with_layers) {
        layers = layers_of(in);
        if (settings.ecology == Ecology::flow)
            record::refuse(kind, "a world of the ecology flow has no such layers to store");
        if (layers->ground.mode != GroundMode::off)
            settings.ground = layers->ground;
        if (layers->climate.seasons)
            settings.climate = layers->climate;
        if (layers->carcasses.on)
            settings.carcasses = layers->carcasses;
        if (layers->growth.on)
            settings.growth = layers->growth;
        if (layers->roads.mode != RoadMode::off)
            settings.roads = layers->roads;
        if (layers->stores.on) {
            settings.stores = layers->stores;
            tally.stores = layers->store_counts.stores;
            tally.hauls = layers->store_counts.hauls;
            tally.hauled = layers->store_counts.hauled;
        }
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
        creature = creature_of(in, with_genes, held, has_river(settings.habitat));
    std::vector<kinetra::Vec2> food(count_of(in, "food"));
    std::vector<FoodSource> food_sources(food.size());
    const auto last_source = version >= layers_version ? FoodSource::steady : FoodSource::hand;
    for (std::size_t piece = 0; piece < food.size(); ++piece) {
        Line line(in, "p");
        food[piece] = line.point();
        if (version >= hand_food_version)
            food_sources[piece] = line.as<FoodSource>(static_cast<std::uint64_t>(last_source));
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
        camp = camp_of(in, has_river(settings.habitat));
    std::vector<Event> chronicle(count_of(in, "chronicle"));
    for (auto &event : chronicle) {
        Line line(in, "e");
        event.tick = line.whole(most64);
        event.kind = line.as<EventKind>(static_cast<std::uint64_t>(settings.stores.on ? EventKind::store_built
                                                                   : with_regions     ? EventKind::reached
                                                                                      : EventKind::crossed));
        if (event.kind == EventKind::reached && !with_regions)
            line.refuse("reaches a place in a world without places");
        event.tribe = line.as<std::uint8_t>(255);
        event.craft = line.as<Craft>(255);
        if (std::ranges::find(ladder, event.craft) == ladder.end())
            line.refuse("is no craft");
        if (with_regions)
            event.region = line.as<Region>(region_count - 1);
    }
    const bool open = settings.habitat == Habitat::open;
    std::optional<PlantsState> plants;
    if (settings.ecology == Ecology::flow)
        plants = plants_of(in, open ? OpenTerrain::tile_size : 0.f, rules.flow.cell_size);
    std::optional<GroundState> ground;
    if (layers && layers->ground.mode != GroundMode::off)
        ground = ground_of(in, *layers);
    CarcassState carcasses;
    if (layers && layers->carcasses.on)
        carcasses = carcasses_of(in, layers->account);
    RoadState roads;
    if (layers && layers->roads.mode != RoadMode::off)
        roads = roads_of(in, *layers, creatures);
    if (layers && layers->stores.on)
        stores_of(in, settings.site_distance, camps, creatures);
    if (held.two_parents) {
        second_parents_of(in, creatures);
        carried_generations_of(in, creatures);
    }
    if (held_acts.shares)
        gifts_of(in, tally);
    if (version >= bonds_version)
        acquaintances_of(in, next_id, creatures);
    if (next_patch >= std::max<std::size_t>(patches.size(), 1))
        record::refuse(kind, "the patch that grows next is not one of its patches");
    settings.food_patches = static_cast<int>(patches.size());
    if (settings.brain_kind == BrainKind::mind && held.kind == BrainKind::reflex) {
        for (auto &founder : founders)
            founder.brain = founder.brain.as(BrainKind::mind);
        for (auto &creature : creatures) {
            creature.brain = creature.brain.as(BrainKind::mind);
            creature.learned = creature.learned.as(BrainKind::mind);
        }
    }
    settings.brain_kind = held.kind == BrainKind::mind ? BrainKind::mind : settings.brain_kind;
    if (held.bodies)
        settings.movement = Movement::body;

    World world(settings, Restored{});
    auto live = world.rules_;
    live.food_share = food_share.value_or(live.food_share);
    live.mutation_chance = mutation_chance.value_or(live.mutation_chance);
    try {
        if (night_hunters == auto_word)
            live.night_hunters.reset();
        else if (night_hunters)
            live.night_hunters = static_cast<int>(rule_value(LiveRule::hunters, *night_hunters));
        world.set_rules(live);
    } catch (const std::invalid_argument &error) {
        record::refuse(kind, error.what());
    }
    for (const auto &name : systems_off)
        kinetra::switch_system(world.tick_, tick_systems, name, false);
    world.genome_.seed(seed + genome_stream);
    world.mating_.seed(seed + mating_stream);
    std::vector<std::mt19937 *> streams{&world.placement_,   &world.mutation_,  &world.exploration_,
                                        &world.tool_choice_, &world.discovery_, &world.trait_};
    if (with_genes)
        streams.push_back(&world.genome_);
    if (plants)
        streams.push_back(&plants->random);
    if (ground)
        streams.push_back(&ground->random);
    if (held.two_parents)
        streams.push_back(&world.mating_);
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
    world.flood_ = flood;
    world.material_due_ = material_due;
    world.material_turns_ = material_turns;
    world.rescue_due_ = rescue_due;
    world.bounds_ = bounds;
    world.rift_hits_ = rift_hits;
    world.rift_gate_ = rift_gate;
    world.beyond_rift_ = beyond_rift;
    world.work_sites_ = work_sites;
    world.tally_ = tally;
    if (endless(settings.habitat)) {
        world.open_.emplace(seed, 2 * settings.creature_radius,
                            settings.rocks > 0 ? settings.rock_radius_min : 0.f,
                            settings.rocks > 0 ? settings.rock_radius_max : 0.f, with_regions);
        for (const auto &cell : cells)
            world.open_->explore(cell);
    }
    if (flood && !world.flood_reaches(flood->center))
        record::refuse(kind, "its flood lies outside the world");
    world.rocks_ = std::move(rocks);
    world.walls_ = std::move(walls);
    if (settings.habitat == Habitat::river)
        world.river_ = river_of(settings);
    if (with_regions) {
        world.river_ = region_river();
        world.reached_[static_cast<std::size_t>(settings.start)] = true;
        for (const auto &event : chronicle)
            if (event.kind == EventKind::reached)
                world.reached_[static_cast<std::size_t>(event.region)] = true;
    }
    if (settings.ground.mode != GroundMode::off) {
        const auto half = settings.half_extents;
        if (ground)
            world.ground_.emplace(settings.ground, settings.food_per_second, half, std::move(*ground),
                                  with_regions);
        else
            world.ground_.emplace(settings.ground, settings.food_per_second, half, seed, with_regions);
    }
    if (settings.roads.mode != RoadMode::off)
        world.roads_.emplace(settings.roads, std::move(roads));
    if (settings.climate.seasons)
        world.climate_.emplace(settings.climate, ticks_per_second(settings));
    if (settings.carcasses.on) {
        world.carcasses_.emplace(settings.carcasses, ticks_per_second(settings), std::move(carcasses));
        for (const auto &carcass : world.carcasses_->lying())
            if (carcass.tick >= ticks || ticks - carcass.tick > world.carcasses_->ticks() ||
                carcass.id >= next_id)
                record::refuse(kind, "a carcass is of no creature that died in its time");
    }
    world.rebuild_obstacles();
    world.founders_ = std::move(founders);
    world.creatures_ = std::move(creatures);
    world.food_ = std::move(food);
    world.food_sources_ = std::move(food_sources);
    world.patches_ = std::move(patches);
    world.stones_ = std::move(stones);
    world.materials_ = std::move(materials);
    world.camps_ = std::move(camps);
    world.chronicle_ = std::move(chronicle);
    for (std::size_t slot = 0; slot < arrivals.size(); ++slot)
        if (const auto &arrival = arrivals[slot]) {
            const auto tribe = static_cast<std::uint8_t>(first_newcomer_tribe + slot);
            if (arrival->first > next_id || next_id - arrival->first < newcomer_count ||
                std::ranges::any_of(
                    world.creatures_,
                    [&](const Creature &creature) {
                        return creature.id == arrival->first && creature.tribe != tribe;
                    }))
                record::refuse(kind, "names a creature that did not walk in as the first of '" +
                                         arrival_name(slot) + "'");
        }
    world.arrivals_ = std::move(arrivals);
    if (with_regions)
        world.explore_around();
    if (night_pack) {
        if (version < rules_version && !world.night() && *night_pack > 0)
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

}
