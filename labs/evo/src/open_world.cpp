#include "evo/open_world.h"

#include "evo/code.h"
#include "evo/graduates.h"

#include <array>
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace evo {

World stored_open_world(const WorldSettings &rules) {
    std::istringstream text{std::string(stored_open_world_text())};
    return World::restored(text, rules);
}

Founder stored_open_world_hunter() {
    Decoded decoded;
    try {
        decoded = decode(stored_open_world_hunter_text());
    } catch (const std::invalid_argument &error) {
        throw std::runtime_error(std::string("The release's stored hunter is damaged: ") + error.what());
    }
    if (decoded.role != Role::hunter)
        throw std::runtime_error("The release's stored hunter holds a grazer");
    // Demo's tribe, which the hunters' pupil of Demo has (school::hunter_founder()); a code
    // keeps no tribe.
    constexpr std::uint8_t demo_tribe = 0;
    Founder founder{std::move(decoded.brain), demo_tribe, Role::hunter};
    founder.body = decoded.body;
    founder.temperament = decoded.temperament;
    founder.mutation = decoded.mutation;
    return founder;
}

std::size_t admit_release_graduates(World &world) {
    // At today's class count, a school that vanished gets one graduate from each class.
    constexpr std::size_t minimum_grazers = 8;
    std::array<std::size_t, habitats.size()> living{};
    for (const auto &creature : world.creatures())
        if (creature.role == Role::grazer && creature.tribe < living.size())
            ++living[creature.tribe];

    const auto &schools = stored_schools();
    std::vector<Founder> arrivals;
    for (std::size_t tribe = 0; tribe < living.size(); ++tribe) {
        if (living[tribe] >= minimum_grazers)
            continue;
        const auto &graduates = schools[tribe].graduates;
        if (graduates.empty())
            throw std::runtime_error("No graduates to admit from the " +
                                     std::string(habitat_name(habitats[tribe])) + " school");
        const auto needed = minimum_grazers - living[tribe];
        for (std::size_t slot = 0; slot < needed; ++slot)
            arrivals.push_back(
                {graduates[slot % graduates.size()].brain, static_cast<std::uint8_t>(tribe), Role::grazer});
    }
    world.admit_founders(arrivals);
    return arrivals.size();
}

} // namespace evo
