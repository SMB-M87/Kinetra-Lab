#include "evo/inspection.h"

#include "evo/births_deaths.h"
#include "evo/genes.h"
#include "evo/overlays.h"
#include "evo/relations.h"

#include <algorithm>
#include <optional>
#include <string_view>

namespace evo {
namespace {
float size_of(float value) {
    return value < 0 ? -value : value;
}

float stronger(float one, float other) {
    return size_of(other) > size_of(one) ? other : one;
}

std::optional<std::string_view> camp_place(const Camp &camp, kinetra::Vec2 at) {
    if (camp.center == at)
        return camp.fire ? "the fire" : "the camp";
    if (camp.field && camp.field->center == at)
        return "the field";
    if (camp.mine && camp.mine->center == at)
        return "the mine";
    const auto huts = std::span(camp.huts).first(camp.hut_count);
    if (std::ranges::find(huts, at) != huts.end())
        return "a hut";
    return std::nullopt;
}

std::string_view place_words(const World &world, const Creature &creature, kinetra::Vec2 at) {
    for (const auto &camp : world.camps())
        if (camp.tribe == creature.tribe)
            if (const auto place = camp_place(camp, at))
                return *place;
    for (const auto &piece : world.materials())
        if (piece.position == at)
            return piece.kind == Material::wood ? "loose wood" : "loose stone";
    if (std::ranges::find(world.stones(), at) != world.stones().end())
        return "a loose stone";
    if (const auto sites = world.work_sites(); sites && std::ranges::find(*sites, at) != sites->end())
        return "a work site";
    if (creature.role == Role::hunter)
        return "its prey";
    if (world.settings().bonds.acts.stays_near)
        if (const auto *partner = partner_of(world, creature); partner && partner->position == at)
            return "its partner";
    if (std::ranges::find(world.food(), at) != world.food().end())
        return "food";
    if (const auto *river = world.river()) {
        if (river->stone_ground.center() == at)
            return "stone across the river";
        for (const auto ford : fords)
            if (river->ford_beyond(ford, true) == at || river->ford_beyond(ford, false) == at)
                return "the ford";
    }
    return "ground for a camp";
}

std::string carried_words(const Creature &creature) {
    const bool wood = creature.carried[static_cast<std::size_t>(Material::wood)] > 0,
               stone = creature.carried[static_cast<std::size_t>(Material::stone)] > 0;
    if (wood || stone)
        return std::string(", carrying ") + (wood && stone ? "wood and stone" : wood ? "wood" : "stone");
    switch (creature.crafting.materials) {
    case Materials::empty:
        return {};
    case Materials::one_stone:
        return ", carrying a stone";
    case Materials::two_stones:
        return ", carrying two stones";
    case Materials::wedge:
        return ", carrying a wedge";
    }
    return {};
}

float strongest(const Senses &felt, std::size_t first) {
    return *std::max_element(felt.begin() + static_cast<std::ptrdiff_t>(first),
                             felt.begin() + static_cast<std::ptrdiff_t>(first + senses::sectors));
}
}

BrainState brain_state(const World &world, const Creature &creature) {
    BrainState state;
    state.mind = creature.learned.kind() == BrainKind::mind;
    state.felt = world.senses_of(creature, nullptr, state.mind ? &state.objects : nullptr);
    state.thought = creature.learned.think(
        state.felt, creature.mind, mood_of(creature.temperament, world.settings().diligence), state.objects);
    state.thought.action.call = world.call_of(creature, state.thought.action.call);
    return state;
}

std::string goal_words(const World &world, const Creature &creature) {
    const auto goal = world.goal_of(creature);
    return (goal ? "To " + std::string(place_words(world, creature, *goal)) : "No goal in reach") +
           carried_words(creature);
}

std::array<SenseBar, sense_bar_count> sense_bars(const World &world, const Creature &creature,
                                                 const Senses &felt) {
    const auto &settings = world.settings();
    const float radius = body_radius(creature, settings);
    const float reach = settings.sense.radii * radius + radius;
    const auto within = [&](kinetra::Vec2 at, float size) {
        return kinetra::distance(at, creature.position) - size < reach;
    };
    std::size_t meals = 0, fixed = 0, hunters = 0;
    float nearest = reach;
    const auto offer = [&](kinetra::Vec2 at) {
        if (!within(at, 0))
            return;
        ++meals;
        nearest = std::min(nearest, kinetra::distance(at, creature.position));
    };
    const bool hunter = creature.role == Role::hunter;
    if (!hunter)
        for (const auto piece : world.food())
            offer(piece);
    for (const auto &other : world.creatures()) {
        if (other.id == creature.id)
            continue;
        if (hunter && other.role == Role::grazer)
            offer(other.position);
        if (other.role == Role::hunter && within(other.position, body_radius(other, settings)))
            ++hunters;
    }
    const auto disc = [](kinetra::Vec2 at, float size) {
        kinetra::ConvexShape shape;
        shape.points[0] = at;
        shape.count = 1;
        shape.radius = size;
        return shape;
    };
    const auto body = disc(creature.position, radius);
    const auto count_fixed = [&](const kinetra::ConvexShape &obstacle) {
        fixed += kinetra::distance(body, obstacle).distance < settings.sense.radii * radius ? 1u : 0u;
    };
    const auto count_box = [&](const kinetra::Aabb &box) {
        const std::array corners{box.min, kinetra::Vec2{box.max.x, box.min.y}, box.max,
                                 kinetra::Vec2{box.min.x, box.max.y}};
        count_fixed(kinetra::convex_hull(corners));
    };
    if (const auto *terrain = world.open_terrain()) {
        const auto around = kinetra::Aabb{creature.position, creature.position}.expanded({reach, reach});
        terrain->each(around, [&](const OpenTile &tile) {
            if (tile.rock.radius > 0)
                count_fixed(disc(tile.rock.position, tile.rock.radius));
        });
        if (world.has_regions()) {
            for (const auto &box : region_walls(around))
                count_box(box);
            if (const auto gate = world.rift_gate())
                count_box(*gate);
        }
    } else
        for (const auto &obstacle : world.obstacles())
            count_fixed(obstacle);
    const float heard = felt[senses::heard_loud];
    std::array<SenseBar, sense_bar_count> bars;
    bars[food_bar] = {(hunter ? "PREY  " : "FOOD  ") + std::to_string(meals) + " SEEN",
                      meals > 0 ? 1 - nearest / reach : 0};
    bars[rocks_bar] = {"ROCKS  " + std::to_string(fixed), strongest(felt, senses::obstacles)};
    bars[hunters_bar] = {"HUNTERS  " + std::to_string(hunters), strongest(felt, senses::hunters)};
    bars[heard_bar] = {heard > 0 ? "HEARD  1" : "HEARD  0", heard};
    return bars;
}

BrainAtWork brain_at_work(std::span<const float> genome, const Senses &felt,
                          const std::array<float, hidden_count> &hidden, const Action &action) {
    BrainAtWork brain;
    brain.hidden = hidden;
    brain.outputs = {action.forward, action.left, action.call};
    for (std::size_t group = 0; group < sense_groups.size(); ++group) {
        const auto [first, count] = sense_groups[group];
        for (std::size_t sense = first; sense < first + count; ++sense) {
            brain.inputs[group] = stronger(brain.inputs[group], felt[sense]);
            for (std::size_t unit = 0; unit < hidden_count; ++unit) {
                const float weight = genome[unit * (senses::count + 1) + sense];
                brain.weights_in[group][unit] = stronger(brain.weights_in[group][unit], weight);
                brain.work_in[group][unit] = stronger(brain.work_in[group][unit], weight * felt[sense]);
            }
        }
    }
    for (std::size_t unit = 0; unit < hidden_count; ++unit)
        for (std::size_t output = 0; output < output_count; ++output) {
            const float weight =
                genome[(senses::count + 1) * hidden_count + output * (hidden_count + 1) + unit];
            brain.weights_out[unit][output] = weight;
            brain.work_out[unit][output] = weight * hidden[unit];
        }
    return brain;
}

BrainAtWork brain_now(const Creature &creature) {
    const auto &brain = creature.learned;
    const auto hidden =
        brain.kind() == BrainKind::mind ? hidden_values(creature.mind) : brain.think(creature.felt).hidden;
    return brain_at_work(brain.genome(), creature.felt, hidden, creature.action);
}

CreatureDetails creature_details(const World &world, const Creature &creature) {
    const auto &settings = world.settings();
    CreatureDetails details{
        .energy = energy_share(creature, settings),
        .lived = std::clamp(creature.age / (settings.lifespan * lifetime_of(creature.body)), 0.f, 1.f),
        .seconds = creature.age,
        .heard = {}};
    const float loud = creature.felt[senses::heard_loud];
    if (creature.heard_from && loud > 0 && creature_with(world.creatures(), *creature.heard_from))
        details.heard = NearCall{*creature.heard_from, loud};
    return details;
}

}
