#include "solid_cards.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace evo {
namespace {
using kinetra::SolidHeight;
using kinetra::Vec2;

struct SolidCards {
    kinetra::ui::Frame &frame;
    std::string_view card;

    void disc(Vec2 center, float radius, SolidHeight rise) {
        const std::array core{center};
        frame.explain_world(core, radius, rise, card);
    }
    void bar(Vec2 from, Vec2 to, float half, SolidHeight rise) {
        const std::array core{from, to};
        frame.explain_world(core, half, rise, card);
    }
    void box(Vec2 center, Vec2 half, SolidHeight rise) {
        const std::array core{center - half, center + Vec2{half.x, -half.y}, center + half,
                              center + Vec2{-half.x, half.y}};
        frame.explain_world(core, 0, rise, card);
    }
};

std::string_view card_of(GroundKind kind) {
    switch (kind) {
    case GroundKind::rock:
        return "evo.object.rock";
    case GroundKind::wall:
        return "evo.object.wall";
    case GroundKind::gate:
        return "evo.object.rift_gate";
    case GroundKind::food:
        return "evo.object.food";
    case GroundKind::tool_stone:
        return "evo.object.stone";
    case GroundKind::wood:
        return "evo.object.wood";
    case GroundKind::stone:
        break;
    }
    return "evo.object.cobble";
}

std::string_view card_of(const CampPart &part) {
    switch (part.kind) {
    case PartKind::pile_wood:
    case PartKind::pile_stone:
    case PartKind::pile_metal:
        return "evo.camp.pile";
    case PartKind::hearth:
        return "evo.camp.hearth";
    case PartKind::flame:
    case PartKind::flame_core:
        return "evo.camp.fire";
    case PartKind::hut:
    case PartKind::roof:
        return "evo.camp.hut";
    case PartKind::kiln:
    case PartKind::kiln_mouth:
        return "evo.camp.kiln";
    case PartKind::smoke:
        return part.of_engine ? "evo.camp.engine" : "evo.camp.smoke";
    case PartKind::mine:
    case PartKind::shaft:
    case PartKind::beam:
    case PartKind::post:
        return "evo.camp.mine";
    case PartKind::engine:
    case PartKind::engine_wheel:
    case PartKind::engine_hub:
        return "evo.camp.engine";
    case PartKind::store:
    case PartKind::store_roof:
    case PartKind::store_door:
    case PartKind::store_empty:
    case PartKind::store_full:
        return "evo.camp.store";
    case PartKind::cart_bed:
    case PartKind::cart_wheel:
        return "evo.camp.cart";
    case PartKind::spark:
        return "evo.object.spark";
    case PartKind::held_wedge:
    case PartKind::held_stone:
        return "evo.object.carried";
    case PartKind::load_wood:
    case PartKind::load_stone:
        break;
    }
    return "evo.object.load";
}

template <class Solid>
void explain_one(kinetra::ui::Frame &frame, const Solid &solid, std::string_view card) {
    SolidCards cards{frame, card};
    if constexpr (requires { solid.is_round(); }) {
        if (solid.is_round())
            cards.disc(solid.center, solid.half_extents.x, solid.rise);
        else
            cards.box(solid.center, solid.half_extents, solid.rise);
    } else if (solid.is_round)
        cards.disc(solid.center, solid.half_extents.x, solid.rise);
    else
        cards.box(solid.center, solid.half_extents, solid.rise);
}
}

void explain_solids(kinetra::ui::Frame &frame, const Application &application, TerrainLook &look,
                    kinetra::Aabb floor, bool with_creatures, std::vector<LiveObject> *live,
                    const std::optional<BrainPlace> &brain) {
    const auto &world = application.world();
    for (const auto &solid : ground_solids(world, look, floor))
        explain_one(frame, solid, card_of(solid.kind));
    const auto shown = [&](Vec2 center, float reach) {
        return floor.expanded({reach, reach}).overlaps({center, center});
    };
    const auto note = [&](bool camp, std::uint32_t object) {
        if (live)
            live->push_back({frame.explained().entries().size(), camp, object});
    };
    for (const auto &part : camp_parts(world, CampLook::standing)) {
        if (!shown(part.center, std::max(part.half_extents.x, part.half_extents.y)))
            continue;
        note(true, static_cast<std::uint32_t>(part.camp));
        explain_one(frame, part, card_of(part));
    }
    if (!with_creatures)
        return;
    for (const auto &creature : world.creatures()) {
        const auto shape = creature_shape(application, creature);
        constexpr float reach = 4;
        if (!shown(shape.pose.position, reach * (shape.radius + shape.core)))
            continue;
        const auto first = frame.explained().entries().size();
        each_solid(SolidCards{frame, shape.hunter ? "evo.object.hunter" : "evo.object.grazer"}, shape);
        if (live)
            for (auto entry = first; entry < frame.explained().entries().size(); ++entry)
                live->push_back({entry, false, creature.id});
        for (const auto &part : belongings(creature, shape, CampLook::standing, moved_aside(brain, creature)))
            explain_one(frame, part, card_of(part));
    }
}

}
