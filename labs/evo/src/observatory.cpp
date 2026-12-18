#include "evo/observatory.h"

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

namespace evo {

namespace {

/// The crafts by their place on the ladder, as the files name them.
constexpr std::array<std::string_view, craft_count> craft_names{"fire",     "building", "farming", "wheel",
                                                                "smelting", "engine",   "mining"};
constexpr std::array<std::string_view, material_kinds> material_names{"wood", "stone"};

/// The standard deviation of `living` sizes from their sum and the sum of their squares; 0 for
/// fewer than two.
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
    switch (kind) {
    case EventKind::camp_founded:
        return "camp_founded";
    case EventKind::craft_found:
        return "craft_found";
    case EventKind::fire_lit:
        return "fire_lit";
    case EventKind::fire_out:
        return "fire_out";
    case EventKind::built:
        return "built";
    case EventKind::camp_left:
        return "camp_left";
    case EventKind::night_lit:
        return "night_lit";
    case EventKind::night_dark:
        return "night_dark";
    case EventKind::died_in_night:
        break;
    }
    return "died_in_night";
}

/// One JSON object, written field by field. Keys and text are the program's own words and
/// school names, which need no escaping but a quote or backslash, which are escaped anyway.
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
    /// A list of the names of the crafts in `know_how`, a bit per Craft, in ladder order.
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
        text_ += ']';
        return *this;
    }
    /// An object of `names` to `values`.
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
    /// An object, as `inner` holds it.
    Line &object(std::string_view key, const Line &inner) {
        name(key);
        text_ += inner.done();
        return *this;
    }
    /// A list of strings.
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
    /// The object, closed.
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
    /// The shortest digits that read back as `value`; JSON has no infinity or NaN, so null.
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

std::ofstream opened(const std::filesystem::path &path) {
    std::ofstream file(path, std::ios::binary);
    if (!file)
        throw std::runtime_error("Cannot write " + path.string());
    return file;
}

void write(std::ofstream &file, const Line &line) {
    file << line.done() << '\n';
}

double units(std::int64_t quanta) {
    return static_cast<double>(quanta) / static_cast<double>(quanta_per_unit);
}

/// A share that holds, or null.
double or_null(std::optional<double> share) {
    return share.value_or(std::numeric_limits<double>::quiet_NaN());
}

/// The line of ledger.jsonl for `world` at an observation, with the flows since `before`.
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

} // namespace

Observatory::Observatory(const std::filesystem::path &directory, const World &world,
                         std::span<const std::string_view> tribes, kinetra::Log *log)
    : directory_(directory), tribes_(tribes), observed_at_(world.seconds()), log_(log) {
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error)
        throw std::runtime_error("Cannot make " + directory.string() + ": " + error.message());
    run_ = opened(directory / "run.json");
    tribe_lines_ = opened(directory / "tribes.jsonl");
    camps_ = opened(directory / "camps.jsonl");
    events_ = opened(directory / "events.jsonl");
    lineage_ = opened(directory / "lineage.jsonl");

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
    // A world of pieces writes its files as before #653: no ecology, no ledger.
    if (world.plants()) {
        run.text("ecology", ecology_name(settings.ecology));
        ledger_lines_ = opened(directory / "ledger.jsonl");
        ledger_at_ = world.plants()->ledger();
    }
    write(run_, run);
    run_.flush();

    // The living at the start: a stored world's have parents that no line names.
    for (const auto &creature : world.creatures()) {
        write(lineage_, Line()
                            .whole("tick", world.ticks())
                            .text("event", "present")
                            .whole("id", creature.id)
                            .whole("parent", creature.parent)
                            .whole("tribe", creature.tribe)
                            .text("role", role_name(creature.role))
                            .whole("generation", creature.generation)
                            .number("age", creature.age)
                            .crafts("know_how", creature.know_how));
        last_id_ = std::max(last_id_, creature.id);
        changes_.try_emplace({creature.tribe, creature.role});
    }
    // The chronicle of a stored world is its past, already told.
    events_written_ = world.chronicle().size();
}

std::string_view Observatory::tribe_name(std::uint8_t tribe) const {
    if (tribe < tribes_.size())
        return tribes_[tribe];
    // Names of tribes past the census's live as long as the observatory.
    static const std::array<std::string, 256> numbers = [] {
        std::array<std::string, 256> made;
        for (std::size_t index = 0; index < made.size(); ++index)
            made[index] = std::to_string(index);
        return made;
    }();
    return numbers[tribe];
}

void Observatory::observe(const World &world) {
    lineage(world);
    chronicle(world);
    if (world.seconds() >= observed_at_ + observation_seconds)
        observation(world);
}

void Observatory::close(const World &world) {
    if (world.seconds() > observed_at_ || observations_ == 0)
        observation(world);
    for (auto *file : {&run_, &tribe_lines_, &camps_, &events_, &lineage_, &ledger_lines_}) {
        if (file == &ledger_lines_ && !ledger_at_)
            continue;
        file->flush();
        if (!*file)
            throw std::runtime_error("Cannot write the observatory in " + directory_.string());
    }
}

void Observatory::lineage(const World &world) {
    for (const auto &death : world.deaths()) {
        auto &changes = changes_[{death.tribe, death.role}];
        eaten_by_dead_[{death.tribe, death.role}] += death.eaten;
        // A hunter that leaves at dawn is no death of the census.
        if (death.cause != Cause::left)
            ++(death.cause == Cause::starved ? changes.starved
               : death.cause == Cause::aged  ? changes.aged
                                             : changes.caught);
        write(lineage_, Line()
                            .whole("tick", world.ticks())
                            .text("event", "died")
                            .whole("id", death.id)
                            .text("cause", cause_name(death.cause))
                            .number("age", death.age)
                            .whole("eaten", death.eaten)
                            .whole("children", death.children)
                            .crafts("know_how", death.know_how));
    }
    // New creatures are appended, with ids higher than any before them.
    const auto creatures = world.creatures();
    auto first = creatures.size();
    while (first > 0 && creatures[first - 1].id > last_id_)
        --first;
    for (const auto &creature : creatures.subspan(first)) {
        // A founder that walks in, a rescue or a graduate let in, is its own parent.
        const bool founded = creature.id == creature.parent;
        auto &changes = changes_[{creature.tribe, creature.role}];
        ++(founded ? changes.founded : changes.births);
        write(lineage_, Line()
                            .whole("tick", world.ticks())
                            .text("event", founded ? "founded" : "born")
                            .whole("id", creature.id)
                            .whole("parent", creature.parent)
                            .whole("tribe", creature.tribe)
                            .text("role", role_name(creature.role))
                            .whole("generation", creature.generation)
                            .crafts("know_how", creature.know_how));
        last_id_ = creature.id;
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
        write(events_, line);
        if (log_)
            log_->write_from(kinetra::LogLevel::info, "evo.observatory", [&] {
                kinetra::LogEntry entry{std::string(event_name(event.kind)),
                                        {{"tribe", static_cast<std::uint64_t>(event.tribe)},
                                         {"school", std::string(tribe_name(event.tribe))}}};
                if (event.kind == EventKind::craft_found || event.kind == EventKind::built)
                    entry.fields.emplace_back("craft", std::string(craft_name(event.craft)));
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
        // Sums of the genes beside the brain, and of size squared for its spread.
        double size{}, size_squared{}, elongation{}, boldness{}, curiosity{}, sociability{};
        // The sum over the living of their hidden units' mean time constant (1 for reflex).
        double time_constant{};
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
        write(tribe_lines_, line);
        changes = {};
    }
    for (std::size_t index = 0; index < world.camps().size(); ++index) {
        const auto &camp = world.camps()[index];
        write(camps_, Line()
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
                          .table("stock", material_names, camp.stock));
    }
    if (ledger_at_) {
        write(ledger_lines_, ledger_line(world, *ledger_at_));
        ledger_at_ = world.plants()->ledger();
        ledger_lines_.flush();
    }
    tribe_lines_.flush();
    camps_.flush();
    events_.flush();
    lineage_.flush();
}

} // namespace evo
