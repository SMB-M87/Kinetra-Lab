#include "evo/ladder.h"

#include <algorithm>
#include <utility>

namespace evo {

std::string_view rung_name(Rung rung) {
    constexpr std::array<std::string_view, rung_count> names{"CHILD", "CAMP",   "FIRE", "HUT",
                                                             "FIELD", "ACROSS", "CART", "MINE"};
    return names.at(static_cast<std::size_t>(rung));
}

std::span<const Rung> rungs_of(Habitat habitat) {
    const std::span<const Rung> all{all_rungs};
    return all.first(static_cast<std::size_t>(has_river(habitat) ? Rung::cart : Rung::across));
}

std::vector<Rung> card_rungs_of(Habitat habitat) {
    const auto climbed = rungs_of(habitat);
    std::vector<Rung> rungs(climbed.begin(), climbed.end());
    rungs.insert(rungs.end(), {Rung::cart, Rung::mine});
    return rungs;
}

std::optional<Rung> rung_of(const Event &event) {
    switch (event.kind) {
    case EventKind::camp_founded:
        return Rung::camp;
    case EventKind::fire_lit:
        return Rung::fire;
    case EventKind::built:
        if (event.craft == Craft::building)
            return Rung::hut;
        if (event.craft == Craft::farming)
            return Rung::field;
        if (event.craft == Craft::mining)
            return Rung::mine;
        return std::nullopt;
    case EventKind::crossed:
        return Rung::across;
    case EventKind::craft_found:
    case EventKind::fire_out:
    case EventKind::camp_left:
    case EventKind::night_lit:
    case EventKind::night_dark:
    case EventKind::died_in_night:
    case EventKind::reached:
    case EventKind::store_built:
        return std::nullopt;
    }
    return std::nullopt;
}

std::optional<Rung> Ladder::next() const {
    for (const auto rung : rungs())
        if (!reached(rung))
            return rung;
    return std::nullopt;
}

void Ladder::observe(const World &world) {
    if (world.ticks() < tick_ || world.chronicle().size() < chronicle_read_)
        clear();
    tick_ = world.ticks();
    habitat_ = world.settings().habitat;
    for (const auto &creature : world.creatures())
        if (creature.role == Role::grazer)
            front_ = std::max(front_, creature.generation);
    const bool earlier = !std::exchange(observed_, true);
    const auto reach = [&](Rung rung, std::optional<std::uint64_t> tick) {
        auto &step = reached_[static_cast<std::size_t>(rung)];
        if (!step)
            step = Reached{tick, earlier ? std::nullopt : std::optional{front_}};
    };
    const auto counted = earlier ? std::nullopt : std::optional{world.ticks()};
    if (world.tally().births > 0)
        reach(Rung::child, counted);
    if (world.tally().carts > 0)
        reach(Rung::cart, counted);
    const auto chronicle = world.chronicle();
    for (; chronicle_read_ < chronicle.size(); ++chronicle_read_)
        if (const auto rung = rung_of(chronicle[chronicle_read_]))
            reach(*rung, chronicle[chronicle_read_].tick);
}

}
