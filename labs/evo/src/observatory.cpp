#include "evo/observatory.h"

#include <kinetra/simulation/collision_grid.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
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
        break;
    }
    return "caught";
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
        break;
    }
    return "camp_left";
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

} // namespace

Observatory::Observatory(const std::filesystem::path &directory, const World &world,
                         std::span<const std::string_view> tribes)
    : directory_(directory), tribes_(tribes), observed_at_(world.seconds()) {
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
    write(run_, Line()
                    .whole("format", observatory_format)
                    .whole("seed", world.seed())
                    .text("habitat", habitat_name(settings.habitat))
                    .flag("settling", settings.settling)
                    .flag("bodies", settings.bodies)
                    .flag("patches", settings.food_patches > 0)
                    .whole("hunters", static_cast<std::uint64_t>(settings.hunters))
                    .whole("crafts", static_cast<std::uint64_t>(settings.crafts))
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
                    .texts("tribes", names));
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
    for (auto *file : {&run_, &tribe_lines_, &camps_, &events_, &lineage_}) {
        file->flush();
        if (!*file)
            throw std::runtime_error("Cannot write the observatory in " + directory_.string());
    }
}

void Observatory::lineage(const World &world) {
    for (const auto &death : world.deaths()) {
        auto &changes = changes_[{death.tribe, death.role}];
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
    }
}

void Observatory::observation(const World &world) {
    ++observations_;
    observed_at_ = world.seconds();
    struct Tribe {
        std::uint64_t living{};
        double energy{}, generation{}, diligence{}, mutation_chance{}, mutation_strength{};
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
            .number("mutation_strength", tribe.living > 0 ? tribe.mutation_strength / living : 1);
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
    tribe_lines_.flush();
    camps_.flush();
    events_.flush();
    lineage_.flush();
}

} // namespace evo
