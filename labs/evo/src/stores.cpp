#include "evo/stores.h"

#include "evo/world.h"

#include <algorithm>
#include <stdexcept>

namespace evo {
namespace {
constexpr std::size_t wood = static_cast<std::size_t>(Material::wood);
constexpr std::size_t stone = static_cast<std::size_t>(Material::stone);
constexpr int most_pieces = 1000;
constexpr float store_ground = 1;

bool knows(const Creature &creature, Craft craft) {
    return (creature.know_how & static_cast<std::uint8_t>(craft)) != 0;
}
}

void validate(const StoreSettings &settings) {
    const auto within = [](auto value, auto least, auto most) { return value >= least && value <= most; };
    if (!(within(settings.wood, 1, most_pieces) && within(settings.stone, 1, most_pieces) &&
          within(settings.cost_wood, 0, most_pieces) &&
          within(settings.huts, 0, static_cast<int>(hut_limit)) && within(settings.haul_reach, 0.f, 1e6f)))
        throw std::invalid_argument("Invalid settings of the stores");
}

int World::pile_wanted(const Camp &camp, std::size_t kind) const {
    return kind == wood ? settings_.pile_limit : stones_wanted(camp);
}

int World::pile_limit_of(const Camp &camp, std::size_t kind) const {
    const int wanted = pile_wanted(camp, kind);
    if (!camp.store)
        return wanted;
    return std::max(kind == wood ? settings_.stores.wood : settings_.stores.stone, wanted);
}

bool World::raise_store(Camp &camp, const Creature &creature) {
    const auto &stores = settings_.stores;
    if (!stores.on || camp.store || !knows(creature, Craft::building) ||
        camp.hut_count < static_cast<std::size_t>(stores.huts) ||
        camp.stock[wood] < stores.cost_wood + settings_.pile_limit / 2)
        return false;
    camp.store = free_site(camp, store_ground);
    if (!camp.store)
        return false;
    camp.stock[wood] -= stores.cost_wood;
    ++tally_.stores;
    chronicle_.push_back({ticks_, EventKind::store_built, camp.tribe});
    return true;
}

int World::under_way_to(const Camp &camp, std::size_t kind) const {
    int pieces = 0;
    for (const auto &creature : creatures_)
        if (creature.haul && creature.tribe == camp.tribe && creature.haul->to == camp.center)
            pieces += creature.carried[kind];
    return pieces;
}

std::optional<World::Load> World::load_to_haul(const Camp &giver) const {
    if (!giver.store)
        return std::nullopt;
    for (const auto kind : {wood, stone}) {
        const int held = giver.stock[kind];
        const int spare = held - (kind == wood ? settings_.pile_limit / 2 : stones_wanted(giver));
        if (2 * spare < settings_.cart_load)
            continue;
        std::optional<Load> load;
        int least = 0;
        for (std::size_t index = 0; index < camps_.size(); ++index) {
            const auto &camp = camps_[index];
            if (&camp == &giver || camp.tribe != giver.tribe || !takes(camp, kind) ||
                2 * camp.stock[kind] >= held ||
                kinetra::distance(camp.center, giver.center) > settings_.stores.haul_reach ||
                walled_off(giver.center, camp.center))
                continue;
            const int expected = camp.stock[kind] + under_way_to(camp, kind);
            const int room = pile_limit_of(camp, kind) - expected;
            if (room <= 0 || 2 * expected >= held || (load && expected >= least))
                continue;
            load = Load{.to = index, .kind = kind, .pieces = std::min({settings_.cart_load, room, spare})};
            least = expected;
        }
        if (load)
            return load;
    }
    return std::nullopt;
}

bool World::set_out_with_load(Creature &creature, Camp &giver) {
    if (!creature.cart && (giver.carts == 0 || !knows(creature, Craft::wheel)))
        return false;
    const auto load = load_to_haul(giver);
    if (!load)
        return false;
    if (!creature.cart) {
        --giver.carts;
        creature.cart = true;
    }
    giver.stock[load->kind] -= load->pieces;
    creature.carried[load->kind] = static_cast<std::uint8_t>(load->pieces);
    creature.haul = Haul{.from = giver.center, .to = camps_[load->to].center};
    ++tally_.hauls;
    return true;
}

std::optional<std::size_t> World::haul_end(const Creature &creature) const {
    if (!creature.haul)
        return std::nullopt;
    std::optional<std::size_t> nearest;
    for (std::size_t index = 0; index < camps_.size(); ++index) {
        const auto &camp = camps_[index];
        const bool has_room = (creature.carried[wood] > 0 && takes(camp, wood)) ||
                              (creature.carried[stone] > 0 && takes(camp, stone));
        if (camp.tribe != creature.tribe || !has_room || camp.center == creature.haul->from)
            continue;
        if (camp.center == creature.haul->to)
            return index;
        if (!nearest || kinetra::distance(camp.center, creature.position) <
                            kinetra::distance(camps_[*nearest].center, creature.position))
            nearest = index;
    }
    return nearest;
}

}
