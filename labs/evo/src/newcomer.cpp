#include "evo/newcomer.h"

#include "evo/application.h"
#include "evo/code.h"
#include "evo/configuration.h"

#include <algorithm>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <utility>

namespace evo {
namespace {
constexpr int place_tries = 64;
constexpr std::string_view byte_order_mark = "\xEF\xBB\xBF";
constexpr std::string_view refused = "No newcomer: ";

[[noreturn]] void refuse(const std::string &why) {
    throw std::invalid_argument(std::string(refused) + why);
}

bool blank(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

std::size_t code_start(std::string_view text) {
    for (std::size_t at = text.rfind("EVO"); at != std::string_view::npos;
         at = at == 0 ? std::string_view::npos : text.rfind("EVO", at - 1))
        if (text.size() > at + 4 && text[at + 3] >= '0' && text[at + 3] <= '9' && text[at + 4] == '-' &&
            (at == 0 || blank(text[at - 1])))
            return at;
    return std::string_view::npos;
}

std::string duration(double seconds) {
    const auto whole = static_cast<std::uint64_t>(seconds);
    return std::to_string(whole / 60) + " min " + std::to_string(whole % 60) + " s";
}

double seconds_between(const World &world, std::uint64_t from, std::uint64_t to) {
    return static_cast<double>(to - from) * world.settings().tick_seconds;
}
}

std::string newcomer_name(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    auto name = creature_name(first == std::string_view::npos ? std::string_view{} : text.substr(first));
    name.erase(0, std::min(name.find_first_not_of(' '), name.size()));
    while (name.ends_with(' '))
        name.pop_back();
    return name;
}

std::string newcomer_word(std::string_view name) {
    std::string word(name);
    std::ranges::replace(word, ' ', '_');
    return word;
}

std::string newcomer_of_word(std::string_view word) {
    std::string name(word);
    std::ranges::replace(name, '_', ' ');
    return name;
}

Newcomer read_newcomer(std::string_view text) {
    if (text.size() > newcomer_text_limit)
        refuse("a creature's file holds at most " + std::to_string(newcomer_text_limit) + " bytes");
    if (text.starts_with(byte_order_mark))
        text.remove_prefix(byte_order_mark.size());
    const auto start = code_start(text);
    if (start == std::string_view::npos)
        refuse("this holds no creature code, which starts with EVO");
    Newcomer newcomer{newcomer_name(text.substr(0, start)), {}, {}};
    std::ranges::copy_if(text.substr(start), std::back_inserter(newcomer.code),
                         [](char c) { return !blank(c); });
    auto decoded = decode(newcomer.code);
    if (decoded.role != Role::grazer)
        refuse("a hunter's line cannot be followed, so only a grazer walks in");
    if (std::ranges::any_of(decoded.brain.genome(), [](float weight) {
            return weight > newcomer_weight_limit || weight < -newcomer_weight_limit;
        }))
        refuse("its brain holds a weight beyond what a life can grow");
    if (newcomer.name.empty())
        newcomer.name = newcomer_name("Newcomer " + newcomer.code.substr(newcomer.code.size() - 4));
    newcomer.founder = Founder{std::move(decoded.brain), 0, Role::grazer};
    newcomer.founder.body = decoded.body;
    newcomer.founder.temperament = decoded.temperament;
    newcomer.founder.mutation = decoded.mutation;
    newcomer.founder.preferences = decoded.preferences;
    return newcomer;
}

std::string newcomer_text(std::string_view name, const Creature &creature) {
    return newcomer_name(name) + ' ' +
           encode(creature.brain, creature.role, creature.body, creature.temperament, creature.mutation,
                  creature.preferences) +
           '\n';
}

std::string send_command(const Newcomer &newcomer) {
    return "send " + newcomer_word(newcomer.name) + ' ' + newcomer.code;
}

const Creature *most_children(std::span<const Creature> creatures, std::optional<Role> role) {
    const Creature *best = nullptr;
    for (const auto &creature : creatures)
        if ((!role || creature.role == *role) && (!best || creature.children > best->children))
            best = &creature;
    return best;
}

void Leaver::observe(const World &world) {
    const auto *best = most_children(world.creatures(), Role::grazer);
    if (best && (!most_ever_ || best->children > most_ever_->children))
        most_ever_ = *best;
}

const Creature *Leaver::of(const World &world) const {
    if (const auto *living = most_children(world.creatures(), Role::grazer))
        return living;
    return most_ever_ ? &*most_ever_ : nullptr;
}

const Arrival *newest_arrival(const World &world) {
    const Arrival *newest = nullptr;
    for (const auto &arrival : world.arrivals())
        if (arrival && (!newest || arrival->first > newest->first))
            newest = &*arrival;
    return newest;
}

std::string refusal(std::string_view name, std::string_view reason) {
    if (reason.starts_with(refused))
        reason.remove_prefix(refused.size());
    return std::string(name) + " cannot walk in: " + std::string(reason) + '.';
}

const Creature *name_bearer(const World &world, std::uint8_t tribe) {
    const Creature *bearer = nullptr;
    for (const auto &creature : world.creatures())
        if (creature.tribe == tribe && (!bearer || creature.id < bearer->id))
            bearer = &creature;
    return bearer;
}

std::string_view carried_name(const World &world, std::uint32_t id) {
    for (std::size_t slot = 0; slot < newcomer_lines; ++slot)
        if (const auto &arrival = world.arrivals()[slot])
            if (const auto *bearer =
                    name_bearer(world, static_cast<std::uint8_t>(first_newcomer_tribe + slot));
                bearer && bearer->id == id)
                return arrival->name;
    return {};
}

std::string_view newcomer_line_name(const World &world, std::uint8_t tribe) {
    if (tribe < first_newcomer_tribe || tribe >= first_newcomer_tribe + newcomer_lines)
        return {};
    const auto &arrival = world.arrivals()[tribe - first_newcomer_tribe];
    return arrival ? std::string_view{arrival->name} : std::string_view{};
}

std::uint8_t World::admit_line(const Founder &founder, const std::string &name) {
    if (name.empty() || newcomer_name(name) != name)
        refuse("its name is not one of letters, digits, spaces and hyphens");
    if (founder.role != Role::grazer)
        refuse("only a grazer walks in");
    if (tells_one_line(settings_))
        refuse("this world tells the story of one line, so no second line walks in");
    static_cast<void>(kind_of_world(founder.brain));
    const auto free = [this](std::uint8_t tribe) {
        const auto same = [tribe](const auto &each) { return each.tribe == tribe; };
        return !arrivals_[tribe - first_newcomer_tribe] && std::ranges::none_of(creatures_, same) &&
               std::ranges::none_of(founders_, same) && std::ranges::none_of(camps_, same);
    };
    std::uint8_t tribe = first_newcomer_tribe;
    while (tribe < first_newcomer_tribe + newcomer_lines && !free(tribe))
        ++tribe;
    if (tribe == first_newcomer_tribe + newcomer_lines)
        refuse("this world has no tribe left for another line");
    const auto limit = static_cast<std::size_t>(settings_.population_limit);
    if (creatures_.size() + newcomer_count > limit)
        refuse("this world has no room for " + std::to_string(newcomer_count) + " more: " +
               std::to_string(creatures_.size()) + " of at most " + std::to_string(limit) + " live here");
    if (std::numeric_limits<std::uint32_t>::max() - next_id_ < newcomer_count)
        refuse("this world has no creature IDs left");

    World next(*this);
    auto family = founder;
    family.tribe = tribe;
    const float margin = pack_margin(family);
    const auto place = [&]() -> std::optional<kinetra::Vec2> {
        for (int attempt = 0; attempt < place_tries; ++attempt) {
            const auto point = next.free_point(margin, next.first_ground());
            if (next.clear(point, margin) && std::ranges::none_of(camps_, [&](const Camp &camp) {
                    return kinetra::distance(point, camp.center) <= settings_.camp_radius;
                }))
                return point;
        }
        return std::nullopt;
    };
    next.arrivals_[tribe - first_newcomer_tribe] = Arrival{ticks_, next.next_id_, name};
    for (std::size_t member = 0; member < newcomer_count; ++member) {
        const auto point = place();
        if (!point)
            refuse("this world has no free place outside its camps");
        next.creatures_.push_back(next.make_founder_creature(family, false, point));
    }
    next.tally_.newcomers += newcomer_count;
    *this = std::move(next);
    return tribe;
}

void NewcomerWatch::observe(const World &world) {
    for (std::size_t slot = 0; slot < newcomer_lines; ++slot) {
        const auto &arrival = world.arrivals()[slot];
        if (!arrival)
            continue;
        const auto tribe = static_cast<std::uint8_t>(first_newcomer_tribe + slot);
        auto line = std::ranges::find(lines_, tribe, &NewcomerLine::tribe);
        const bool fresh = line == lines_.end();
        if (fresh) {
            line = lines_.insert(lines_.end(), NewcomerLine{tribe, *arrival});
            line->watched = world.ticks();
        }
        const bool told = line->lasted;
        const auto before = line->living;
        line->living = 0;
        for (const auto &creature : world.creatures())
            if (creature.tribe == tribe) {
                ++line->living;
                line->generation = std::max(line->generation, creature.carried_generation);
            }
        line->most = std::max(line->most, line->living);
        if (line->living == 0) {
            if (!fresh && before > 0)
                line->ended = world.ticks();
        } else if (seconds_between(world, arrival->tick, world.ticks()) >=
                   static_cast<double>(newcomer_line_seconds))
            line->lasted = true;
        if (!fresh && !told && (line->lasted || (before > 0 && line->living == 0)))
            untold_.push_back({*line, world.ticks()});
    }
}

NewcomerEnd as_it_is_now(NewcomerEnd end, std::span<const NewcomerLine> lines, std::uint64_t tick) {
    const auto now = std::ranges::find(lines, end.line.tribe, &NewcomerLine::tribe);
    if (!end.lasted() || now == lines.end())
        return end;
    return {*now, now->ended.value_or(tick)};
}

void NewcomerWatch::tell() {
    if (!untold_.empty())
        untold_.erase(untold_.begin());
}

std::string line_report(const NewcomerLine &line, const World &world) {
    const auto extremes = " (tribe " + std::to_string(line.tribe) + "; in this run most " +
                          std::to_string(line.most) + ", generation " + std::to_string(line.generation) + ")";
    const std::string lasted = line.lasted ? ": it lasted" : "";
    if (line.living > 0)
        return line.arrival.name + "'s line: " + std::to_string(line.living) + " live after " +
               duration(seconds_between(world, line.arrival.tick, world.ticks())) + extremes +
               (line.lasted
                    ? lasted
                    : ": not yet the " + std::to_string(newcomer_line_seconds / 60) + " min it must last");
    if (!line.ended)
        return line.arrival.name + "'s line (tribe " + std::to_string(line.tribe) +
               ") had died out before this run began";
    return line.arrival.name + "'s line died out after " +
           duration(seconds_between(world, line.arrival.tick, *line.ended)) + extremes + lasted;
}

}
