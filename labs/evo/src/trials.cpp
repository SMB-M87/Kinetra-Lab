#include "evo/trials.h"

#include <stdexcept>

namespace evo {

Duel duel_between(const std::array<Decoded, 2> &duelists) {
    Duel duel;
    duel.settings.founders = duel.settings.hunters = 0;
    for (std::size_t side = 0; side < duelists.size(); ++side) {
        const auto &decoded = duelists[side];
        duel.founders.push_back({.brain = decoded.brain,
                                 .tribe = static_cast<std::uint8_t>(side),
                                 .role = decoded.role,
                                 .body = decoded.body,
                                 .temperament = decoded.temperament,
                                 .mutation = decoded.mutation});
        (decoded.role == Role::hunter ? duel.settings.hunters : duel.settings.founders) +=
            decoded.role == Role::hunter ? duel_hunters : duel_grazers;
    }
    if (duel.settings.founders == 0)
        throw std::invalid_argument("Two hunters cannot duel: a duel needs a grazer");
    // One world, one kind of brain: a reflex duelist against a mind duels as the mind that
    // decides as it does (Brain::as()).
    for (const auto &decoded : duelists)
        if (decoded.brain.kind() == BrainKind::mind)
            duel.settings.brain_kind = BrainKind::mind;
    duel.settings.mutate_founders = false;
    duel.settings.rescue_below = duel.settings.hunter_rescue_below = 0;
    return duel;
}

DuelOutcome DuelResult::outcome() const {
    // Cross-multiplied, so equal shares are a draw without a division.
    const auto first = living[0] * started[1], second = living[1] * started[0];
    return first > second ? DuelOutcome::first : first < second ? DuelOutcome::second : DuelOutcome::draw;
}

DuelResult duel_result(const World &world, std::span<const Founder> founders) {
    DuelResult result;
    for (const auto &founder : founders)
        result.started[founder.tribe] =
            static_cast<std::size_t>(founder.role == Role::hunter ? duel_hunters : duel_grazers);
    for (const auto &creature : world.creatures())
        if (creature.tribe < result.living.size())
            ++result.living[creature.tribe];
    return result;
}

DuelResult fight(const Duel &duel, std::uint32_t seed, double seconds) {
    World world(duel.settings, seed, duel.founders);
    while (world.seconds() < seconds)
        world.tick();
    return duel_result(world, duel.founders);
}

std::uint64_t forage(const Brain &brain, Habitat habitat, std::uint32_t seed, double seconds) {
    WorldSettings settings;
    settings.habitat = habitat;
    settings.founders = forage_creatures;
    settings.mutate_founders = false;
    settings.rest_cost = settings.speed_cost = settings.call_cost = 0;
    // Out of reach, so no creature dies of age, breeds or is full.
    settings.lifespan = 1e9f;
    settings.breed_energy = settings.energy_limit = 1e9f;
    settings.mutation_chance = 0;
    settings.rescue_below = 0;
    settings.food_per_second = forage_food_per_second;
    settings.food_at_start = forage_food_at_start;
    settings.brain_kind = brain.kind();
    const std::vector<Founder> founders{{brain, 0}};
    World world(settings, seed, founders);
    while (world.seconds() < seconds)
        world.tick();
    return world.tally().eaten;
}

} // namespace evo
