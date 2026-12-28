#include "evo/observatory.h"

#include "evo/stories.h"

#include <kinetra/simulation/collision_grid.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

namespace evo {

namespace {

constexpr std::array<std::string_view, craft_count> craft_names{"fire",     "building", "farming", "wheel",
                                                                "smelting", "engine",   "mining"};
constexpr std::array<std::string_view, material_kinds> material_names{"wood", "stone"};

double size_spread(double sum, double squares, std::uint64_t living) {
    if (living < 2)
        return 0;
    const auto count = static_cast<double>(living);
    const double mean = sum / count;
    return std::sqrt(std::max(0.0, squares / count - mean * mean));
}

std::string_view craft_name(Craft craft) {
    const auto rung = std::ranges::find(ladder, craft) - ladder.begin();
    return craft_names[static_cast<std::size_t>(rung)];
}

std::string_view role_name(Role role) {
    return role == Role::hunter ? "hunter" : "grazer";
}

std::string_view cause_name(Cause cause) {
    switch (cause) {
    case Cause::starved:
        return "starved";
    case Cause::aged:
        return "aged";
    case Cause::caught:
        return "caught";
    case Cause::left:
        break;
    }
    return "left";
}

std::string_view event_name(EventKind kind) {
    return story_name(story_of(kind));
}

class Line {
  public:
    Line &whole(std::string_view key, std::uint64_t value) {
        name(key);
        text_ += std::to_string(value);
        return *this;
    }
    Line &number(std::string_view key, double value) {
        name(key);
        append(value);
        return *this;
    }
    Line &number(std::string_view key, float value) {
        name(key);
        append(value);
        return *this;
    }
    Line &rule(std::string_view key, LiveRule rule, float value) {
        return rule == LiveRule::hunters && value == automatic_hunters ? text(key, rule_word(rule, value))
                                                                       : number(key, value);
    }
    Line &flag(std::string_view key, bool value) {
        name(key);
        text_ += value ? "true" : "false";
        return *this;
    }
    Line &text(std::string_view key, std::string_view value) {
        name(key);
        quoted(value);
        return *this;
    }
    Line &second_parent(const Creature &creature) {
        return creature.second_parent ? whole("second_parent", *creature.second_parent) : *this;
    }
    Line &crafts(std::string_view key, std::uint8_t know_how) {
        name(key);
        text_ += '[';
        bool first = true;
        for (std::size_t rung = 0; rung < craft_count; ++rung) {
            if ((know_how & static_cast<std::uint8_t>(ladder[rung])) == 0)
                continue;
            if (!first)
                text_ += ',';
            first = false;
            quoted(craft_names[rung]);
        }
        if ((know_how & across_know_how) != 0) {
            if (!first)
                text_ += ',';
            quoted("across");
        }
        text_ += ']';
        return *this;
    }
    template <class Value, std::size_t Count>
    Line &table(std::string_view key, const std::array<std::string_view, Count> &names,
                const std::array<Value, Count> &values) {
        name(key);
        Line inner;
        for (std::size_t index = 0; index < Count; ++index)
            inner.whole(names[index], static_cast<std::uint64_t>(values[index]));
        text_ += inner.done();
        return *this;
    }
    Line &points(std::string_view key, std::span<const kinetra::Vec2> values) {
        name(key);
        text_ += '[';
        for (std::size_t index = 0; index < values.size(); ++index) {
            text_ += index > 0 ? ",[" : "[";
            append(values[index].x);
            text_ += ',';
            append(values[index].y);
            text_ += ']';
        }
        text_ += ']';
        return *this;
    }
    Line &object(std::string_view key, const Line &inner) {
        name(key);
        text_ += inner.done();
        return *this;
    }
    Line &texts(std::string_view key, std::span<const std::string> values) {
        name(key);
        text_ += '[';
        for (std::size_t index = 0; index < values.size(); ++index) {
            if (index > 0)
                text_ += ',';
            quoted(values[index]);
        }
        text_ += ']';
        return *this;
    }
    std::string done() const { return text_ + '}'; }

  private:
    void name(std::string_view key) {
        if (text_.size() > 1)
            text_ += ',';
        quoted(key);
        text_ += ':';
    }
    void quoted(std::string_view value) {
        text_ += '"';
        for (const char letter : value) {
            if (letter == '"' || letter == '\\')
                text_ += '\\';
            text_ += letter;
        }
        text_ += '"';
    }
    template <class Float> void append(Float value) {
        if (!std::isfinite(value)) {
            text_ += "null";
            return;
        }
        std::array<char, 32> digits{};
        const auto [end, error] = std::to_chars(digits.data(), digits.data() + digits.size(), value);
        if (error != std::errc{})
            throw std::runtime_error("Cannot write a number of the observatory");
        text_.append(digits.data(), end);
    }

    std::string text_{"{"};
};

constexpr std::string_view run_file = "run.json", tribes_file = "tribes.jsonl", camps_file = "camps.jsonl",
                           events_file = "events.jsonl", lineage_file = "lineage.jsonl",
                           ledger_file = "ledger.jsonl", trips_file = "trips.jsonl",
                           ground_file = "ground.jsonl", carcasses_file = "carcasses.jsonl",
                           roads_file = "roads.jsonl", stores_file = "stores.jsonl",
                           gifts_file = "gifts.jsonl";

void write(ObservationSink &sink, std::string_view file, const Line &line) {
    sink.line(file, line.done());
}

double units(std::int64_t quanta) {
    return static_cast<double>(quanta) / static_cast<double>(quanta_per_unit);
}

double or_null(std::optional<double> share) {
    return share.value_or(std::numeric_limits<double>::quiet_NaN());
}

Line ledger_line(const World &world, const Ledger &before) {
    const auto &plants = *world.plants();
    const auto &books = plants.ledger();
    std::array<double, level_count> held{};
    for (const auto &creature : world.creatures())
        held.at(static_cast<std::size_t>(level_of(creature.role))) += creature.energy;
    const auto flows = flows_between(before, books);
    constexpr auto grazers = static_cast<std::size_t>(Level::grazers),
                   hunters = static_cast<std::size_t>(Level::hunters);
    return Line()
        .whole("tick", world.ticks())
        .number("seconds", world.seconds())
        .number("light", plants.star().light)
        .number("temperature", plants.star().temperature)
        .object("stocks", Line()
                              .number("plants", units(books.plants))
                              .number("fruit", units(books.fruit))
                              .number("litter", units(books.litter))
                              .number("grazers", held[grazers])
                              .number("hunters", held[hunters]))
        .object("grains", Line()
                              .whole("soil", static_cast<std::uint64_t>(books.soil))
                              .whole("plants", static_cast<std::uint64_t>(books.plant_grains))
                              .whole("fruit", static_cast<std::uint64_t>(books.fruit_grains))
                              .whole("litter", static_cast<std::uint64_t>(books.litter_grains))
                              .whole("bodies", static_cast<std::uint64_t>(books.body_grains))
                              .whole("lost", static_cast<std::uint64_t>(books.lost_grains)))
        .object("flows", Line()
                             .number("light", flows.light)
                             .number("respired", flows.respired)
                             .number("died", flows.died)
                             .number("eaten", flows.intake[grazers])
                             .number("caught", flows.intake[hunters])
                             .number("grazer_heat", flows.heat[grazers])
                             .number("hunter_heat", flows.heat[hunters])
                             .number("grazer_returned", flows.returned[grazers])
                             .number("hunter_returned", flows.returned[hunters])
                             .number("decayed", flows.decayed)
                             .number("imported", flows.imported)
                             .number("explored", flows.explored)
                             .number("sown", flows.sown)
                             .whole("weathered", static_cast<std::uint64_t>(flows.weathered))
                             .whole("lost", static_cast<std::uint64_t>(flows.lost)))
        .object("efficiency", Line()
                                  .number("grazers", or_null(flows.grazer_efficiency()))
                                  .number("hunters", or_null(flows.hunter_efficiency())));
}

}

Observatory::Observatory(ObservationSink &sink, const World &world, std::span<const std::string_view> tribes,
                         kinetra::Log *log)
    : sink_(&sink), tribes_(tribes), rules_at_(world.rules()), observed_at_(world.seconds()), log_(log) {
    for (const auto file : {run_file, tribes_file, camps_file, events_file, lineage_file, trips_file})
        sink.open(file);

    const auto &settings = world.settings();
    std::vector<std::string> names;
    std::set<std::uint8_t> numbers;
    for (const auto &founder : world.founders())
        numbers.insert(founder.tribe);
    for (const auto &creature : world.creatures())
        numbers.insert(creature.tribe);
    for (const auto tribe : numbers)
        names.emplace_back(tribe_name(tribe));
    Line run;
    run.whole("format", observatory_format)
        .whole("seed", world.seed())
        .text("habitat", habitat_name(settings.habitat))
        .flag("settling", settings.settling)
        .flag("bodies", settings.bodies)
        .flag("patches", settings.food_patches > 0)
        .whole("hunters", static_cast<std::uint64_t>(settings.hunters))
        .whole("crafts", static_cast<std::uint64_t>(settings.crafts))
        .flag("night", settings.night.on)
        .number("day_seconds", settings.night.day_seconds)
        .number("night_seconds", settings.night.night_seconds)
        .whole("night_pack", static_cast<std::uint64_t>(settings.night.pack))
        .number("night_pack_share", settings.night.pack_share)
        .flag("night_shelter", settings.night.shelter)
        .number("diligence_drift", settings.diligence_drift)
        .number("body_drift", settings.body_drift)
        .number("temperament_drift", settings.temperament_drift)
        .flag("evolve_mutation", settings.mutation_adaptation > 0)
        .number("mutation_adaptation", settings.mutation_adaptation)
        .number("imitation_rate", settings.imitation_rate)
        .number("experience_rate", settings.experience_rate)
        .number("lifespan", settings.lifespan)
        .number("tick_seconds", settings.tick_seconds)
        .whole("start_tick", world.ticks())
        .number("start_seconds", world.seconds())
        .number("observation_seconds", observation_seconds)
        .number("territory_cell", territory_cell)
        .texts("tribes", names);
    if (world.plants()) {
        run.text("ecology", ecology_name(settings.ecology));
        sink.open(ledger_file);
        ledger_at_ = world.plants()->ledger();
    }
    if (world.ground()) {
        const auto &ground = settings.ground;
        auto about = Line()
                         .text("mode", ground_mode_name(ground.mode))
                         .number("cell", ground.cell)
                         .number("balance", ground.balance)
                         .number("recovery_seconds", ground.recovery_seconds)
                         .number("richest", ground.richest)
                         .number("feet", ground.feet)
                         .number("ash", ground.ash)
                         .number("smoke", ground.smoke);
        if (world.has_regions()) {
            Line places;
            for (const auto region : all_regions) {
                const auto &place = ground.places.at(static_cast<std::size_t>(region));
                places.object(region_name(region),
                              Line().number("richness", place.richness).number("recovery", place.recovery));
            }
            about.object("places", places).number("river_reach", ground.river_reach);
        }
        run.object("ground", about);
    }
    if (settings.climate.seasons)
        run.object("seasons", Line()
                                  .number("year_seconds", settings.climate.year_seconds)
                                  .number("swing", settings.climate.swing)
                                  .number("half_year_distance", settings.climate.half_year_distance));
    if (world.ground() || settings.climate.seasons)
        sink.open(ground_file);
    if (world.carcasses()) {
        run.object("carcasses", Line()
                                    .number("seconds", settings.carcasses.seconds)
                                    .number("fertility", settings.carcasses.fertility));
        sink.open(carcasses_file);
        carcasses_at_ = world.carcasses()->account();
    }
    if (settings.growth.on)
        run.object("growth", Line()
                                 .number("youth", settings.growth.youth)
                                 .number("smallest", settings.growth.smallest)
                                 .number("slowest", settings.growth.slowest));
    if (settings.bonds.on) {
        Line bonds;
        bonds.number("reach", settings.bonds.reach)
            .number("closeness", settings.bonds.closeness)
            .number("fire", settings.bonds.fire)
            .number("meal", settings.bonds.meal)
            .number("fading", settings.bonds.fading)
            .number("bond", settings.bonds.bond);
        if (settings.bonds.two_parents)
            bonds.flag("two_parents", true).number("preference_drift", settings.bonds.preference_drift);
        if (settings.bonds.acts.any())
            bonds.text("acts", acts_name(settings.bonds.acts));
        if (settings.bonds.acts.shares) {
            sink.open(gifts_file);
            to_kin_at_ = world.tally().to_kin;
            to_friends_at_ = world.tally().to_friends;
        }
        run.object("bonds", bonds);
    }
    if (const auto *roads = world.roads()) {
        run.object("roads", Line()
                                .text("mode", road_mode_name(settings.roads.mode))
                                .number("square", settings.roads.square)
                                .number("half_life_seconds", settings.roads.half_life_seconds)
                                .number("road_from", settings.roads.road_from)
                                .number("most_counted", settings.roads.most_counted)
                                .number("faster", settings.roads.faster)
                                .number("cart_weight", settings.roads.cart_weight)
                                .number("camp_edge", settings.roads.camp_edge));
        sink.open(roads_file);
        walked_at_ = roads->state().walked;
        walked_on_road_at_ = roads->state().walked_on_road;
    }
    if (const auto &stores = settings.stores; stores.on) {
        run.object("stores", Line()
                                 .whole("wood", static_cast<std::uint64_t>(stores.wood))
                                 .whole("stone", static_cast<std::uint64_t>(stores.stone))
                                 .whole("cost_wood", static_cast<std::uint64_t>(stores.cost_wood))
                                 .whole("huts", static_cast<std::uint64_t>(stores.huts))
                                 .number("haul_reach", stores.haul_reach));
        sink.open(stores_file);
        hauls_at_ = world.tally().hauls;
        hauled_at_ = world.tally().hauled;
    }
    if (const auto own = own_rules(settings); rules_at_ != own) {
        Line changed;
        for (const auto rule : live_rules)
            if (rule_of(rules_at_, rule) != rule_of(own, rule))
                changed.rule(rule_name(rule), rule, rule_of(rules_at_, rule));
        run.object("rules", changed);
    }
    write(sink, run_file, run);
    sink.flush();

    for (const auto &creature : world.creatures()) {
        write(*sink_, lineage_file,
              Line()
                  .whole("tick", world.ticks())
                  .text("event", "present")
                  .whole("id", creature.id)
                  .whole("parent", creature.parent)
                  .second_parent(creature)
                  .whole("tribe", creature.tribe)
                  .text("role", role_name(creature.role))
                  .whole("generation", creature.generation)
                  .number("age", creature.age)
                  .crafts("know_how", creature.know_how));
        last_id_ = std::max(last_id_, creature.id);
        changes_.try_emplace({creature.tribe, creature.role});
    }
    events_written_ = world.chronicle().size();
    trips_written_ = world.trips().size();
}

std::string_view Observatory::tribe_name(std::uint8_t tribe) const {
    if (tribe < tribes_.size())
        return tribes_[tribe];
    static const std::array<std::string, 256> numbers = [] {
        std::array<std::string, 256> made;
        for (std::size_t index = 0; index < made.size(); ++index)
            made[index] = std::to_string(index);
        return made;
    }();
    return numbers[tribe];
}

void Observatory::rules(const World &world) {
    if (world.rules() == rules_at_)
        return;
    const auto own = own_rules(world.settings());
    for (const auto rule : live_rules)
        if (const auto value = rule_of(world.rules(), rule); value != rule_of(rules_at_, rule))
            write(*sink_, events_file,
                  Line()
                      .whole("tick", world.ticks())
                      .text("kind", "rule_changed")
                      .text("rule", rule_name(rule))
                      .rule("value", rule, value)
                      .rule("own", rule, rule_of(own, rule)));
    rules_at_ = world.rules();
}

void Observatory::observe(const World &world) {
    rules(world);
    lineage(world);
    chronicle(world);
    trips(world);
    if (world.seconds() >= observed_at_ + observation_seconds)
        observation(world);
}

void Observatory::close(const World &world) {
    if (world.seconds() > observed_at_ || observations_ == 0)
        observation(world);
    trips(world);
    sink_->close();
}

void Observatory::lineage(const World &world) {
    for (const auto &death : world.deaths()) {
        auto &changes = changes_[{death.tribe, death.role}];
        eaten_by_dead_[{death.tribe, death.role}] += death.eaten;
        if (death.cause != Cause::left)
            ++(death.cause == Cause::starved ? changes.starved
               : death.cause == Cause::aged  ? changes.aged
                                             : changes.caught);
        write(*sink_, lineage_file,
              Line()
                  .whole("tick", world.ticks())
                  .text("event", "died")
                  .whole("id", death.id)
                  .text("cause", cause_name(death.cause))
                  .number("age", death.age)
                  .whole("eaten", death.eaten)
                  .whole("children", death.children)
                  .crafts("know_how", death.know_how));
    }
    const auto creatures = world.creatures();
    auto first = creatures.size();
    while (first > 0 && creatures[first - 1].id > last_id_)
        --first;
    for (const auto &creature : creatures.subspan(first)) {
        const bool founded = creature.id == creature.parent;
        auto &changes = changes_[{creature.tribe, creature.role}];
        ++(founded ? changes.founded : changes.births);
        write(*sink_, lineage_file,
              Line()
                  .whole("tick", world.ticks())
                  .text("event", founded ? "founded" : "born")
                  .whole("id", creature.id)
                  .whole("parent", creature.parent)
                  .second_parent(creature)
                  .whole("tribe", creature.tribe)
                  .text("role", role_name(creature.role))
                  .whole("generation", creature.generation)
                  .crafts("know_how", creature.know_how));
        last_id_ = creature.id;
    }
}

void Observatory::trips(const World &world) {
    const auto trips = world.trips();
    for (; trips_written_ < trips.size(); ++trips_written_) {
        const auto &trip = trips[trips_written_];
        Line line;
        line.whole("id", trip.id)
            .whole("generation", trip.generation)
            .whole("tribe", trip.tribe)
            .whole("start_tick", trip.start_tick)
            .whole("end_tick", trip.end_tick)
            .number("walked", trip.walked)
            .number("shortest", trip.shortest)
            .text("ford", trip.ford == Ford::narrow ? "narrow" : "wide")
            .flag("knew", trip.knew)
            .whole("turns", trip.turns);
        if (trip.set_out)
            line.whole("set_out_tick", trip.set_out->tick)
                .number("set_out_walked", trip.set_out->walked)
                .number("set_out_shortest", trip.set_out->shortest);
        if (!trip.path.empty())
            line.points("path", trip.path);
        write(*sink_, trips_file, line);
    }
}

void Observatory::chronicle(const World &world) {
    const auto chronicle = world.chronicle();
    for (; events_written_ < chronicle.size(); ++events_written_) {
        const auto &event = chronicle[events_written_];
        Line line;
        line.whole("tick", event.tick)
            .text("kind", event_name(event.kind))
            .whole("tribe", event.tribe)
            .text("school", tribe_name(event.tribe));
        if (event.kind == EventKind::craft_found || event.kind == EventKind::built)
            line.text("craft", craft_name(event.craft));
        if (event.kind == EventKind::reached)
            line.text("place", region_name(event.region));
        write(*sink_, events_file, line);
        if (log_)
            log_->write_from(kinetra::LogLevel::info, "evo.observatory", [&] {
                kinetra::LogEntry entry{std::string(event_name(event.kind)),
                                        {{"tribe", static_cast<std::uint64_t>(event.tribe)},
                                         {"school", std::string(tribe_name(event.tribe))}}};
                if (event.kind == EventKind::craft_found || event.kind == EventKind::built)
                    entry.fields.emplace_back("craft", std::string(craft_name(event.craft)));
                if (event.kind == EventKind::reached)
                    entry.fields.emplace_back("place", std::string(region_name(event.region)));
                return entry;
            });
    }
}

void Observatory::observation(const World &world) {
    ++observations_;
    observed_at_ = world.seconds();
    if (log_)
        log_->debug(
            "evo.observatory", "observation",
            {{"seconds", world.seconds()}, {"living", static_cast<std::uint64_t>(world.creatures().size())}});
    struct Tribe {
        std::uint64_t living{};
        double energy{}, generation{}, diligence{}, mutation_chance{}, mutation_strength{};
        double size{}, size_squared{}, elongation{}, boldness{}, curiosity{}, sociability{};
        double time_constant{};
        std::array<double, preference_count> preferences{};
        std::uint64_t eaten{};
        std::uint32_t max_generation{};
        std::array<std::uint64_t, craft_count> knowing{};
        std::set<std::pair<int, int>> cells;
        std::uint64_t camps{}, fires{};
    };
    std::map<std::pair<std::uint8_t, Role>, Tribe> tribes;
    for (const auto &creature : world.creatures()) {
        auto &tribe = tribes[{creature.tribe, creature.role}];
        changes_.try_emplace({creature.tribe, creature.role});
        ++tribe.living;
        tribe.energy += creature.energy;
        tribe.generation += creature.generation;
        tribe.diligence += creature.temperament.diligence;
        tribe.mutation_chance += creature.mutation.chance;
        tribe.mutation_strength += creature.mutation.strength;
        tribe.size += creature.body.size;
        tribe.size_squared += static_cast<double>(creature.body.size) * creature.body.size;
        tribe.elongation += creature.body.elongation;
        tribe.boldness += creature.temperament.boldness;
        tribe.curiosity += creature.temperament.curiosity;
        tribe.sociability += creature.temperament.sociability;
        const auto &likes = creature.preferences;
        const std::array genes{likes.size, likes.color, likes.diligence, likes.know_how, likes.calling};
        for (std::size_t gene = 0; gene < genes.size(); ++gene)
            tribe.preferences.at(gene) += genes.at(gene);
        double time_constant = 0;
        for (std::size_t unit = 0; unit < hidden_count; ++unit)
            time_constant += creature.brain.time_constant(unit);
        tribe.time_constant += time_constant / static_cast<double>(hidden_count);
        tribe.eaten += creature.eaten;
        tribe.max_generation = std::max(tribe.max_generation, creature.generation);
        for (std::size_t rung = 0; rung < craft_count; ++rung)
            if ((creature.know_how & static_cast<std::uint8_t>(ladder[rung])) != 0)
                ++tribe.knowing[rung];
        const auto cell = kinetra::grid_cell(creature.position, territory_cell);
        tribe.cells.insert({cell.row, cell.column});
    }
    for (const auto &camp : world.camps()) {
        auto &tribe = tribes[{camp.tribe, Role::grazer}];
        ++tribe.camps;
        tribe.fires += camp.fire ? 1u : 0u;
    }
    for (auto &[key, changes] : changes_) {
        const auto &tribe = tribes[key];
        const double living = tribe.living > 0 ? static_cast<double>(tribe.living) : 1;
        Line line;
        line.whole("tick", world.ticks())
            .number("seconds", world.seconds())
            .whole("tribe", key.first)
            .text("school", tribe_name(key.first))
            .text("role", role_name(key.second))
            .whole("living", tribe.living)
            .whole("births", changes.births)
            .whole("founded", changes.founded)
            .whole("starved", changes.starved)
            .whole("aged", changes.aged)
            .whole("caught", changes.caught)
            .number("energy", tribe.energy / living)
            .number("generation", tribe.generation / living)
            .whole("max_generation", tribe.max_generation)
            .number("mutation_chance", tribe.living > 0 ? tribe.mutation_chance / living : 1)
            .number("mutation_strength", tribe.living > 0 ? tribe.mutation_strength / living : 1)
            .number("size", tribe.living > 0 ? tribe.size / living : 1)
            .number("size_spread", size_spread(tribe.size, tribe.size_squared, tribe.living))
            .number("elongation", tribe.living > 0 ? tribe.elongation / living : 1)
            .number("boldness", tribe.living > 0 ? tribe.boldness / living : 1)
            .number("curiosity", tribe.living > 0 ? tribe.curiosity / living : Temperament{}.curiosity)
            .number("sociability", tribe.living > 0 ? tribe.sociability / living : 1)
            .number("time_constant", tribe.living > 0 ? tribe.time_constant / living : 1)
            .whole("eaten", eaten_by_dead_[key] + tribe.eaten);
        if (key.second == Role::grazer)
            line.table("knowing", craft_names, tribe.knowing)
                .number("diligence", tribe.diligence / living)
                .number("territory",
                        static_cast<double>(tribe.cells.size()) * territory_cell * territory_cell)
                .whole("camps", tribe.camps)
                .whole("fires", tribe.fires);
        if (key.second == Role::grazer && world.settings().bonds.two_parents) {
            constexpr std::array<std::string_view, preference_count> names{"size", "color", "diligence",
                                                                           "know_how", "calling"};
            Line likes;
            for (std::size_t gene = 0; gene < names.size(); ++gene)
                likes.number(names.at(gene), tribe.preferences.at(gene) / living);
            line.object("preferences", likes);
        }
        write(*sink_, tribes_file, line);
        changes = {};
    }
    for (std::size_t index = 0; index < world.camps().size(); ++index) {
        const auto &camp = world.camps()[index];
        auto line = Line()
                        .whole("tick", world.ticks())
                        .number("seconds", world.seconds())
                        .whole("camp", index)
                        .whole("tribe", camp.tribe)
                        .text("school", tribe_name(camp.tribe))
                        .number("x", camp.center.x)
                        .number("y", camp.center.y)
                        .flag("hearth", camp.hearth)
                        .flag("fire", camp.fire)
                        .whole("huts", camp.hut_count)
                        .flag("field", camp.field.has_value())
                        .whole("carts", static_cast<std::uint64_t>(camp.carts))
                        .flag("kiln", camp.kiln.has_value())
                        .flag("engine", camp.engine)
                        .flag("mine", camp.mine.has_value())
                        .whole("metal", static_cast<std::uint64_t>(camp.metal))
                        .table("stock", material_names, camp.stock);
        if (world.settings().stores.on)
            line.flag("store", camp.store.has_value());
        write(*sink_, camps_file, line);
    }
    if (ledger_at_) {
        write(*sink_, ledger_file, ledger_line(world, *ledger_at_));
        ledger_at_ = world.plants()->ledger();
    }
    if (world.ground() || world.settings().climate.seasons)
        ground(world);
    if (world.carcasses())
        carcasses(world);
    if (world.roads())
        roads(world);
    if (world.settings().stores.on)
        stores(world);
    if (world.settings().bonds.acts.shares)
        gifts(world);
    sink_->flush();
}

void Observatory::roads(const World &world) {
    const auto &state = world.roads()->state();
    std::vector<kinetra::Vec2> camps;
    for (const auto &camp : world.camps())
        camps.push_back(camp.center);
    const auto survey = world.roads()->survey(camps);
    const auto share = [](double part, double whole) {
        return whole > 0 ? part / whole : std::numeric_limits<double>::quiet_NaN();
    };
    const double walked = state.walked - walked_at_, on_road = state.walked_on_road - walked_on_road_at_;
    write(*sink_, roads_file,
          Line()
              .whole("tick", world.ticks())
              .number("seconds", world.seconds())
              .whole("worn", survey.worn)
              .whole("road", survey.road)
              .whole("largest", survey.largest)
              .whole("camps", camps.size())
              .whole("linked", survey.linked)
              .number("linked_share",
                      share(static_cast<double>(survey.linked), static_cast<double>(camps.size())))
              .number("loaded_distance", walked)
              .number("on_road_share", share(on_road, walked)));
    walked_at_ = state.walked;
    walked_on_road_at_ = state.walked_on_road;
}

void Observatory::stores(const World &world) {
    std::uint64_t standing = 0, hauling = 0;
    std::array<int, material_kinds> stock{};
    for (const auto &camp : world.camps())
        if (camp.store) {
            ++standing;
            for (std::size_t kind = 0; kind < material_kinds; ++kind)
                stock.at(kind) += camp.stock.at(kind);
        }
    for (const auto &creature : world.creatures())
        hauling += creature.haul ? 1u : 0u;
    const auto &tally = world.tally();
    write(*sink_, stores_file,
          Line()
              .whole("tick", world.ticks())
              .number("seconds", world.seconds())
              .whole("camps", world.camps().size())
              .whole("stores", standing)
              .table("stock", material_names, stock)
              .whole("hauling", hauling)
              .whole("hauls", tally.hauls - hauls_at_)
              .whole("hauled", tally.hauled - hauled_at_));
    hauls_at_ = tally.hauls;
    hauled_at_ = tally.hauled;
}

void Observatory::gifts(const World &world) {
    const auto &[to_kin, to_friends] = std::pair(world.tally().to_kin, world.tally().to_friends);
    write(*sink_, gifts_file,
          Line()
              .whole("tick", world.ticks())
              .number("seconds", world.seconds())
              .whole("to_kin", to_kin.count - to_kin_at_.count)
              .number("energy_to_kin", to_kin.energy - to_kin_at_.energy)
              .whole("to_friends", to_friends.count - to_friends_at_.count)
              .number("energy_to_friends", to_friends.energy - to_friends_at_.energy));
    to_kin_at_ = to_kin;
    to_friends_at_ = to_friends;
}

void Observatory::carcasses(const World &world) {
    const auto lying = world.carcasses()->lying();
    const auto by = [&](Cause cause) {
        return static_cast<std::uint64_t>(std::ranges::count(lying, cause, &Carcass::cause));
    };
    double held = 0;
    for (const auto &carcass : lying)
        held += static_cast<double>(carcass.left);
    const auto now = world.carcasses()->account();
    write(*sink_, carcasses_file,
          Line()
              .whole("tick", world.ticks())
              .number("seconds", world.seconds())
              .whole("lying", lying.size())
              .whole("starved", by(Cause::starved))
              .whole("aged", by(Cause::aged))
              .whole("caught", by(Cause::caught))
              .number("held", held)
              .number("laid", now.laid - carcasses_at_.laid)
              .number("eaten_by_hunters", now.eaten_by_hunters - carcasses_at_.eaten_by_hunters)
              .number("eaten_by_grazers", now.eaten_by_grazers - carcasses_at_.eaten_by_grazers)
              .number("returned", now.returned - carcasses_at_.returned));
    carcasses_at_ = now;
}

void Observatory::ground(const World &world) {
    struct Mean {
        double sum{};
        std::uint64_t count{};

        void add(float value) {
            sum += static_cast<double>(value);
            ++count;
        }
        double value() const {
            return count > 0 ? sum / static_cast<double>(count) : std::numeric_limits<double>::quiet_NaN();
        }
    };
    struct Tribe {
        Mean grazers, camps, x, y;
    };
    const auto *ground = world.ground();
    const bool seasons = world.settings().climate.seasons;
    const auto line_of = [&](std::string_view of) {
        return Line().whole("tick", world.ticks()).number("seconds", world.seconds()).text("of", of);
    };
    std::map<std::uint8_t, Tribe> tribes;
    for (const auto &[key, changes] : changes_)
        if (key.second == Role::grazer)
            tribes.try_emplace(key.first);
    for (const auto &creature : world.creatures())
        if (creature.role == Role::grazer) {
            auto &tribe = tribes[creature.tribe];
            if (ground)
                tribe.grazers.add(ground->richness(creature.position));
            tribe.x.add(creature.position.x);
            tribe.y.add(creature.position.y);
        }
    if (ground)
        for (const auto &camp : world.camps())
            tribes[camp.tribe].camps.add(ground->richness(camp.center));
    for (const auto &[number, tribe] : tribes) {
        auto line = line_of("tribe");
        line.whole("tribe", number).text("school", tribe_name(number));
        if (ground)
            line.number("grazers", tribe.grazers.value()).number("camps", tribe.camps.value());
        if (seasons) {
            const kinetra::Vec2 middle{static_cast<float>(tribe.x.value()),
                                       static_cast<float>(tribe.y.value())};
            line.number("season", tribe.y.count > 0 ? world.season(middle).value_or(1.f)
                                                    : std::numeric_limits<float>::quiet_NaN());
        }
        write(*sink_, ground_file, line);
    }
    if (world.has_regions())
        for (const auto region : all_regions) {
            auto line = line_of("place");
            line.text("place", region_name(region));
            if (ground)
                line.number("richness", ground->mean_richness(region));
            if (const auto season = world.season(region_place(region).area.center()))
                line.number("season", *season);
            write(*sink_, ground_file, line);
        }
    if (!ground)
        return;
    const auto survey = ground->survey();
    write(*sink_, ground_file,
          line_of("world")
              .whole("worn", survey.worn)
              .whole("fed", survey.fed)
              .number("poorest_changed", survey.poorest_changed)
              .whole("barren", ground->state().barren));
}

}
