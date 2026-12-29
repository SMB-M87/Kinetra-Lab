#include "evo/picking.h"
#include "evo/application.h"
#include "evo/births_deaths.h"
#include "evo/regions.h"
#include "evo/zoom_levels.h"

#include <kinetra/simulation/geometry.h>
#include <kinetra/view/ui/layout.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace evo {
using kinetra::Aabb;
using kinetra::SolidHeight;
using kinetra::Vec2;
namespace in_radii = solid_height::in_radii;
namespace footprint = footprint_in_radii;

namespace {
constexpr float leg_reach = 0.4f, tail_swing = 0.6f;
constexpr float lean_shift = 0.3f, tail_bend = 0.8f;
}

CreatureRise creature_rise(const Creature &creature, const WorldSettings &settings) {
    const float radius =
        settings.creature_radius * shown_size(creature, settings) * scale_of(creature.body).width;
    const float step =
        solid_height::lowest_creature_step +
        solid_height::between_creatures * static_cast<float>(creature.id % solid_height::creature_steps);
    const auto up_to = [&](float share) { return SolidHeight{0, share * radius + step}; };
    return {
        .limb = up_to(in_radii::limb),
        .rim = up_to(in_radii::rim),
        .body = up_to(in_radii::body),
        .hollow = up_to(in_radii::hollow),
        .mark = up_to(in_radii::mark),
        .eye = {in_radii::eye_base * radius + step, (in_radii::eye - in_radii::eye_base) * radius},
        .spark = up_to(in_radii::spark),
        .carried = {(in_radii::eye + in_radii::carried_above) * radius + step, in_radii::carried * radius},
        .load = {(in_radii::eye + in_radii::carried_above + in_radii::carried) * radius + step,
                 in_radii::load * radius}};
}

std::array<Vec2, spine_beads> body_spine(const Pose &pose, float core, float radius, float phase) {
    const auto left = kinetra::perpendicular(pose.facing);
    const auto middle = pose.position + left * (lean_shift * radius * pose.lean);
    std::array<Vec2, spine_beads> spine;
    spine.fill(middle);
    if (core <= 0)
        return spine;
    const auto side = left * (radius * (tail_swing * kinetra::sin(phase) - tail_bend * pose.swing));
    for (std::size_t bead = 0; bead < spine_beads; ++bead) {
        const float behind = static_cast<float>(bead) / static_cast<float>(spine_beads - 1);
        spine[bead] = middle + pose.facing * (core * (1 - 2 * behind)) + side * (behind * behind);
    }
    return spine;
}

Limbs limbs(const Pose &pose, float core, float radius, float phase) {
    const auto side = kinetra::perpendicular(pose.facing);
    const float swing = leg_reach * radius * kinetra::sin(phase);
    Limbs result;
    if (core > 0) {
        const auto shoulder = pose.position + pose.facing * (core * 0.5f);
        for (const float hand : {1.f, -1.f})
            result.at[result.count++] = shoulder + side * (hand * radius) + pose.facing * swing;
        return result;
    }
    for (const float hand : {1.f, -1.f})
        for (const float end : {1.f, -1.f})
            result.at[result.count++] = pose.position + side * (hand * radius) +
                                        pose.facing * (end * leg_reach * radius + hand * end * swing);
    return result;
}

Back back_of(const std::array<Vec2, spine_beads> &spine, float core, Vec2 facing) {
    const auto tail = kinetra::normalized(spine.back() - spine[spine.size() - 2]);
    return {spine.back(), core > 0 && tail != Vec2{} ? tail : -facing};
}

CreatureShape creature_shape(const Application &application, const Creature &creature) {
    const auto &settings = application.world().settings();
    const auto scale = scale_of(creature.body);
    CreatureShape shape;
    shape.pose = application.drawn(creature);
    shape.hunter = creature.role == Role::hunter;
    const float phase = application.gait_phase(creature.id).value_or(0);
    const float shown = settings.creature_radius * shown_size(creature, settings);
    shape.radius = shown * scale.width;
    shape.core = shown * scale.length - shape.radius;
    shape.spine = body_spine(shape.pose, shape.core, shape.radius, phase);
    shape.limbs = limbs(shape.pose, shape.core, shape.radius, phase);
    shape.back = back_of(shape.spine, shape.core, shape.pose.facing);
    shape.rise = creature_rise(creature, settings);
    return shape;
}

namespace {
struct Standing {
    kinetra::SolidPicker &picker;
    void disc(Vec2 center, float radius, SolidHeight rise) { picker.circle(center, radius, rise); }
    void bar(Vec2 from, Vec2 to, float half, SolidHeight rise) {
        disc(from, half, rise);
        disc(to, half, rise);
        picker.line(from, to, 2 * half, rise);
    }
};
}

void stand(kinetra::SolidPicker &picker, const CreatureShape &shape) {
    each_solid(Standing{picker}, shape);
}

float tallest_solid(const WorldSettings &settings) {
    const float unit = settings.creature_radius;
    const float creature = (in_radii::eye + in_radii::carried_above + in_radii::carried + in_radii::load) *
                               size_range[1] * unit +
                           solid_height::between_creatures * solid_height::creature_steps;
    return std::max({solid_height::gate, solid_height::share_of_rock * settings.rock_radius_max,
                     solid_height::share_of_food * settings.food_radius, in_radii::highest_smoke * unit,
                     creature});
}

Aabb visible_floor(const kinetra::SceneCamera &eye, float tallest) {
    if (eye.view().mode == kinetra::ViewMode::flat)
        return camera_view(eye.camera());
    const Aabb floor = floor_in_view(eye, tallest);
    const Vec2 reach{farthest_floor, farthest_floor};
    const Vec2 nearest = eye.camera().position - reach, farthest = eye.camera().position + reach;
    return {{std::max(floor.min.x, nearest.x), std::max(floor.min.y, nearest.y)},
            {std::min(floor.max.x, farthest.x), std::min(floor.max.y, farthest.y)}};
}

namespace {
template <class EachTile>
std::vector<GroundSolid> solids_on(const World &world, Aabb floor, float margin, EachTile each_tile) {
    const auto &settings = world.settings();
    const float unit = settings.creature_radius;
    std::vector<GroundSolid> solids;
    const auto add = [&](GroundKind kind, Vec2 center, Vec2 half_extents, float top) {
        if (floor.expanded(half_extents + Vec2{margin, margin}).overlaps({center, center}))
            solids.push_back({kind, center, half_extents, {0, top}});
    };
    const auto add_rock = [&](const Neighbor &rock) {
        if (rock.radius > 0)
            add(GroundKind::rock, rock.position, {rock.radius, rock.radius},
                solid_height::share_of_rock * rock.radius);
    };
    const auto add_box = [&](GroundKind kind, const Aabb &box, float top) {
        add(kind, box.center(), box.half_extents(), top);
    };
    for (const auto &rock : world.rocks())
        add_rock(rock);
    if (const auto *terrain = world.open_terrain())
        each_tile(*terrain, [&](const OpenTile &tile) { add_rock(tile.rock); });
    if (!world.river())
        for (const auto &wall : world.walls())
            add_box(GroundKind::wall, wall, solid_height::wall);
    if (world.has_regions())
        for (const auto &wall : region_stone_walls(floor))
            add_box(GroundKind::wall, wall, solid_height::wall);
    if (const auto gate = world.rift_gate())
        add_box(GroundKind::gate, *gate, solid_height::gate);
    for (const auto piece : world.food())
        add(GroundKind::food, piece, {settings.food_radius, settings.food_radius},
            solid_height::share_of_food * settings.food_radius);
    for (const auto stone : world.stones())
        add(GroundKind::tool_stone, stone, footprint_in_radii::tool_stone * unit,
            in_radii::tool_stone * unit);
    for (const auto &piece : world.materials()) {
        const bool wood = piece.kind == Material::wood;
        add(wood ? GroundKind::wood : GroundKind::stone, piece.position,
            (wood ? footprint_in_radii::loose_wood : footprint_in_radii::loose_stone) * unit,
            (wood ? in_radii::loose_wood : in_radii::loose_stone) * unit);
    }
    return solids;
}
}

std::vector<GroundSolid> ground_solids(const World &world, TerrainLook &look, Aabb floor) {
    return solids_on(world, floor, 0, [&](const OpenTerrain &terrain, const auto &visit) {
        look.each(terrain, floor, visit);
    });
}

std::vector<GroundSolid> solids_from_above(const World &world, TerrainLook &look, Aabb floor, float margin) {
    return solids_on(world, floor, margin, [&](const OpenTerrain &terrain, const auto &visit) {
        look.each_from_above(terrain, floor, visit);
    });
}

void stand(kinetra::SolidPicker &picker, const GroundSolid &solid) {
    if (solid.is_round())
        picker.circle(solid.center, solid.half_extents.x, solid.rise);
    else
        picker.box(solid.center, solid.half_extents, 0, solid.rise);
}

namespace {
constexpr std::size_t pile_kinds = 3;
constexpr int most_shown_in_pile = 12;
Vec2 pile_corner(const Camp &camp, const WorldSettings &settings) {
    return camp.center + Vec2{-settings.camp_radius * .8f, -settings.camp_radius * .55f};
}

struct PileRow {
    PartKind kind;
    float rise, step;
    Vec2 half;
};

constexpr std::array<PileRow, pile_kinds> pile_rows{{{PartKind::pile_wood, .32f, .28f, {.10f, .26f}},
                                                     {PartKind::pile_stone, -.30f, .44f, {.18f, .18f}},
                                                     {PartKind::pile_metal, .95f, .44f, {.20f, .12f}}}};

std::array<int, pile_kinds> pile_counts(const Camp &camp) {
    return {std::min(most_shown_in_pile, camp.stock[0]), std::min(most_shown_in_pile, camp.stock[1]),
            std::min(most_shown_in_pile, camp.metal)};
}
}

std::optional<Aabb> pile_box(const Camp &camp, const WorldSettings &settings) {
    const float unit = settings.creature_radius;
    const auto corner = pile_corner(camp, settings);
    const auto counts = pile_counts(camp);
    std::optional<Aabb> box;
    for (std::size_t row = 0; row < pile_rows.size(); ++row) {
        if (counts[row] == 0)
            continue;
        const auto &shape = pile_rows[row];
        const Vec2 first = corner + Vec2{0, shape.rise * unit};
        const Vec2 last = first + Vec2{static_cast<float>(counts[row] - 1) * shape.step * unit, 0};
        const Aabb covered{first - shape.half * unit, last + shape.half * unit};
        box = box ? Aabb{{std::min(box->min.x, covered.min.x), std::min(box->min.y, covered.min.y)},
                         {std::max(box->max.x, covered.max.x), std::max(box->max.y, covered.max.y)}}
                  : covered;
    }
    return box;
}

float store_share(const Camp &camp, const StoreSettings &settings) {
    const int held = std::min(camp.stock[static_cast<std::size_t>(Material::wood)], settings.wood) +
                     std::min(camp.stock[static_cast<std::size_t>(Material::stone)], settings.stone);
    return static_cast<float>(held) / static_cast<float>(std::max(1, settings.wood + settings.stone));
}

Aabb store_box(Vec2 center, const WorldSettings &settings) {
    const float unit = settings.creature_radius;
    return {center - Vec2{footprint::store_roof,
                          footprint::store.y + footprint::store_bar_below + footprint::store_bar.y} *
                         unit,
            center + Vec2{footprint::store_roof, footprint::store.y + footprint::store_gable} * unit};
}

std::optional<Vec2> engine_center(const Camp &camp, const WorldSettings &settings) {
    if (!camp.engine || !camp.field)
        return std::nullopt;
    return camp.field->center + Vec2{0, .75f * settings.field_radius};
}

Vec2 cart_center(const Camp &camp, const WorldSettings &settings, int cart) {
    return camp.center +
           Vec2{settings.camp_radius * .6f, settings.camp_radius * (.55f - .5f * static_cast<float>(cart))};
}

std::array<CampPart, 3> cart_parts(Vec2 center, Vec2 along, float unit) {
    const auto side = kinetra::perpendicular(along) * (footprint::wheels * unit);
    const float bed = footprint::cart_bed * unit, wheel = footprint::wheel * unit;
    const auto part = [](PartKind kind, Vec2 at, float radius, float top, float detail_radius) {
        return CampPart{.kind = kind,
                        .center = at,
                        .half_extents = {radius, radius},
                        .rise = {0, top},
                        .is_round = true,
                        .detail_radius = detail_radius};
    };
    return {part(PartKind::cart_bed, center, bed, in_radii::cart * unit, 0),
            part(PartKind::cart_wheel, center + side, wheel, in_radii::cart_wheel * unit, wheel),
            part(PartKind::cart_wheel, center - side, wheel, in_radii::cart_wheel * unit, wheel)};
}

namespace {
class CampBuilder {
  public:
    CampBuilder(const World &world, CampLook look, float flicker)
        : world_(world), settings_(world.settings()), unit_(settings_.creature_radius),
          standing_(look == CampLook::standing), flicker_(flicker), puff_(world.ticks() / ticks_per_puff) {}

    std::vector<CampPart> build() {
        for (std::size_t index = 0; index < world_.camps().size(); ++index) {
            const auto &camp = world_.camps()[index];
            const auto first = parts_.size();
            add_piles(camp);
            add_hearth(camp);
            for (std::size_t hut = 0; hut < camp.hut_count; ++hut)
                add_hut(camp.huts[hut]);
            if (camp.kiln)
                add_kiln(*camp.kiln);
            if (camp.mine)
                add_mine(*camp.mine);
            if (const auto center = engine_center(camp, settings_))
                add_engine(*center, camp.fire && camp.metal > 0);
            if (camp.store)
                add_store(*camp.store, store_share(camp, settings_.stores));
            for (int cart = 0; cart < camp.carts; ++cart)
                for (const auto &part : cart_parts(cart_center(camp, settings_, cart), Vec2{1, 0}, unit_))
                    parts_.push_back(part);
            for (auto at = first; at < parts_.size(); ++at)
                parts_[at].camp = index;
        }
        return std::move(parts_);
    }

  private:
    static constexpr std::uint64_t ticks_per_puff = 20;

    SolidHeight rise(float base, float height) const { return {base * unit_, height * unit_}; }
    CampPart &box(PartKind kind, Vec2 center, Vec2 half, SolidHeight rise) {
        parts_.push_back({.kind = kind, .center = center, .half_extents = half * unit_, .rise = rise});
        return parts_.back();
    }
    CampPart &disc(PartKind kind, Vec2 center, float radius, SolidHeight rise) {
        parts_.push_back({.kind = kind,
                          .center = center,
                          .half_extents = {radius, radius},
                          .rise = rise,
                          .is_round = true});
        return parts_.back();
    }
    void detail(PartKind kind, Vec2 center, float radius, SolidHeight rise) {
        disc(kind, center, radius, rise).detail_radius = radius;
    }

    void add_piles(const Camp &camp) {
        const auto corner = pile_corner(camp, settings_);
        const auto counts = pile_counts(camp);
        for (std::size_t row = 0; row < pile_rows.size(); ++row) {
            const auto &shape = pile_rows[row];
            for (int at = 0; at < counts[row]; ++at)
                box(shape.kind, corner + Vec2{static_cast<float>(at) * shape.step, shape.rise} * unit_,
                    shape.half, rise(0, in_radii::pile));
        }
    }

    void add_hearth(const Camp &camp) {
        static constexpr std::array<Vec2, 8> around{{{1, 0},
                                                     {.707f, .707f},
                                                     {0, 1},
                                                     {-.707f, .707f},
                                                     {-1, 0},
                                                     {-.707f, -.707f},
                                                     {0, -1},
                                                     {.707f, -.707f}}};
        if (camp.hearth)
            for (const auto direction : around)
                disc(PartKind::hearth, camp.center + direction * (footprint::hearth_ring * unit_),
                     footprint::hearth_stone * unit_, rise(0, in_radii::hearth));
        if (!camp.fire)
            return;
        disc(PartKind::flame, camp.center, footprint::flame * unit_ * flicker_, rise(0, in_radii::flame));
        disc(PartKind::flame_core, camp.center, footprint::flame_core * unit_ * flicker_,
             rise(0, in_radii::flame_core))
            .detail_radius = footprint::flame_core * unit_;
    }

    void add_hut(Vec2 center) {
        box(PartKind::hut, center, footprint::hut_walls, rise(0, in_radii::hut));
        const auto roof = rise(in_radii::hut, in_radii::roof);
        if (standing_)
            box(PartKind::roof, center, footprint::standing_roof, roof);
        else
            box(PartKind::roof, center + Vec2{0, footprint::roof_rise * unit_}, footprint::hut_roof, roof);
    }

    void add_store(Vec2 center, float share) {
        const auto walls = footprint::store, bar = footprint::store_bar;
        const float full = 2 * bar.x * share, proud = footprint::store_proud;
        box(PartKind::store, center, walls, rise(0, in_radii::store));
        if (!standing_) {
            const Vec2 gable{footprint::store_roof, footprint::store_gable / 2};
            box(PartKind::store_roof, center + Vec2{0, walls.y + gable.y} * unit_, gable,
                rise(in_radii::store, in_radii::store_roof_step))
                .is_gable = true;
            const auto door = footprint::store_door;
            box(PartKind::store_door, center + Vec2{0, door.y - walls.y} * unit_, door,
                rise(0, in_radii::store));
            const Vec2 below{0, -walls.y - footprint::store_bar_below};
            box(PartKind::store_empty, center + below * unit_, bar, rise(0, in_radii::store));
            if (share > 0)
                box(PartKind::store_full, center + (below + Vec2{full / 2 - bar.x, 0}) * unit_,
                    {full / 2, bar.y}, rise(0, in_radii::store));
            return;
        }
        constexpr int roof_steps = 3;
        for (int step = 0; step < roof_steps; ++step) {
            const float narrower = 1 - static_cast<float>(step) / roof_steps;
            box(PartKind::store_roof, center, {footprint::store_roof * narrower, walls.y + 3 * proud},
                rise(in_radii::store + in_radii::store_roof_step * static_cast<float>(step),
                     in_radii::store_roof_step));
        }
        box(PartKind::store_door, center, {footprint::store_door.x, walls.y + proud},
            rise(0, in_radii::store_door));
        const auto band = rise(in_radii::store_bar_base, in_radii::store_bar);
        box(PartKind::store_empty, center, walls + Vec2{proud, proud}, band);
        if (share > 0) {
            const float reach = walls.x + 2 * proud;
            box(PartKind::store_full, center + Vec2{reach * (share - 1), 0} * unit_,
                {reach * share, walls.y + 2 * proud},
                rise(in_radii::store_bar_base - proud / 2, in_radii::store_bar + proud));
        }
    }

    void add_puff(Vec2 center, Vec2 drawn_above, float height, float radius) {
        disc(PartKind::smoke, center + Vec2{drawn_above.x, standing_ ? 0 : drawn_above.y} * unit_,
             radius * unit_, rise(height - radius / 2, radius));
    }

    void add_kiln(const Kiln &kiln) {
        box(PartKind::kiln, kiln.center, footprint::kiln, rise(0, in_radii::kiln));
        const float ahead = standing_ ? footprint::kiln.y : .5f;
        disc(PartKind::kiln_mouth, kiln.center + Vec2{0, -ahead * unit_}, .45f * unit_,
             rise(0, in_radii::kiln_mouth))
            .working = kiln.working;
        if (!kiln.working)
            return;
        const auto phase = static_cast<float>(puff_ % 3);
        for (int puff = 0; puff < 3; ++puff) {
            const auto place = static_cast<float>(puff);
            add_puff(kiln.center, {.25f * place, 1.6f + .9f * place + .3f * phase},
                     in_radii::kiln + in_radii::smoke_above + .9f * place + .3f * phase, .38f + .14f * place);
        }
    }

    void add_mine(const Mine &mine) {
        box(PartKind::mine, mine.center, footprint::mine, rise(0, in_radii::mine));
        box(PartKind::shaft, mine.center, {1.2f, .85f}, rise(0, in_radii::shaft));
        box(PartKind::beam, standing_ ? mine.center : mine.center + Vec2{0, .85f} * unit_, {1.45f, .25f},
            rise(in_radii::mine + in_radii::post, in_radii::mine_beam))
            .working = mine.remaining > 0;
        const Vec2 post{1.25f, standing_ ? 0.f : -.15f}, half{.18f, standing_ ? .2f : .8f};
        for (const float side : {-1.f, 1.f})
            box(PartKind::post, mine.center + Vec2{side * post.x, post.y} * unit_, half,
                rise(in_radii::mine, in_radii::post));
    }

    void add_engine(Vec2 center, bool running) {
        box(PartKind::engine, center, {.9f, .6f}, rise(0, in_radii::engine));
        const Vec2 wheel = center + Vec2{-.4f, standing_ ? -.6f : -.3f} * unit_;
        detail(PartKind::engine_wheel, wheel, .38f * unit_, rise(0, in_radii::engine_wheel));
        detail(PartKind::engine_hub, wheel, .14f * unit_, rise(0, in_radii::engine_hub));
        if (!running)
            return;
        const float phase = .3f * static_cast<float>(puff_ % 2);
        add_puff(center, {.5f, 1.f + phase}, in_radii::engine + in_radii::smoke_above + phase, .28f);
        parts_.back().of_engine = true;
    }

    const World &world_;
    const WorldSettings &settings_;
    float unit_;
    bool standing_;
    float flicker_;
    std::uint64_t puff_;
    std::vector<CampPart> parts_;
};
}

std::vector<CampPart> camp_parts(const World &world, CampLook look, float flicker) {
    return CampBuilder(world, look, flicker).build();
}

void stand(kinetra::SolidPicker &picker, const CampPart &part) {
    if (part.is_round)
        picker.circle(part.center, part.half_extents.x, part.rise);
    else if (part.is_gable)
        picker.polygon(part.gable(), part.rise);
    else
        picker.box(part.center, part.half_extents, 0, part.rise);
}

std::vector<CampPart> belongings(const Creature &creature, const CreatureShape &shape, CampLook look,
                                 const MovedAside &aside) {
    std::vector<CampPart> parts;
    const float radius = shape.radius;
    const auto disc = [&](PartKind kind, Vec2 center, float size, SolidHeight rise, float detail) {
        parts.push_back({.kind = kind,
                         .center = center,
                         .half_extents = {size, size},
                         .rise = rise,
                         .is_round = true,
                         .detail_radius = detail});
    };
    const auto box = [&](PartKind kind, Vec2 center, Vec2 half, SolidHeight rise) {
        parts.push_back({.kind = kind, .center = center, .half_extents = half, .rise = rise});
    };
    const auto [back, behind] = shape.back;
    if ((creature.know_how & static_cast<std::uint8_t>(Craft::fire)) != 0)
        disc(PartKind::spark, back + behind * (radius * footprint::spark_behind + aside.spark),
             radius * footprint::spark,
             {shape.rise.spark.base + aside.spark_base, shape.rise.spark.height - aside.spark_base}, 0);
    if (creature.cart)
        for (const auto &part :
             cart_parts(back + behind * (footprint::cart_behind * radius), -behind, radius))
            parts.push_back(part);
    const Vec2 above =
        shape.pose.position +
        (look == CampLook::from_above ? Vec2{0, footprint::carried_above * radius} : aside.carried);
    const auto held = creature.crafting.materials;
    if (held == Materials::wedge)
        box(PartKind::held_wedge, above, footprint::wedge * radius, shape.rise.carried);
    else if (held != Materials::empty) {
        const Vec2 beside{footprint::stone_side * radius, 0};
        const float size = footprint::stone * radius;
        disc(PartKind::held_stone, above - beside, size, shape.rise.carried, size);
        if (held == Materials::two_stones)
            disc(PartKind::held_stone, above + beside, size, shape.rise.carried, size);
    }
    Vec2 at = above + Vec2{-footprint::load_start * radius, 0};
    for (const auto kind : {Material::wood, Material::stone})
        for (int piece = 0; piece < creature.carried[static_cast<std::size_t>(kind)]; ++piece) {
            const bool wood = kind == Material::wood;
            box(wood ? PartKind::load_wood : PartKind::load_stone, at,
                (wood ? footprint::load_wood : footprint::load_stone) * radius, shape.rise.load);
            at.x += footprint::load_step * radius;
        }
    return parts;
}

namespace {
bool hides(GroundKind kind) {
    return kind == GroundKind::rock || kind == GroundKind::wall || kind == GroundKind::gate;
}

bool hides(PartKind kind) {
    switch (kind) {
    case PartKind::hut:
    case PartKind::roof:
    case PartKind::kiln:
    case PartKind::kiln_mouth:
    case PartKind::smoke:
    case PartKind::mine:
    case PartKind::shaft:
    case PartKind::beam:
    case PartKind::post:
    case PartKind::engine:
    case PartKind::engine_wheel:
    case PartKind::engine_hub:
    case PartKind::store:
    case PartKind::store_roof:
    case PartKind::store_door:
    case PartKind::store_empty:
    case PartKind::store_full:
        return true;
    default:
        return false;
    }
}

struct Seen {
    std::optional<std::uint32_t> creature;
    bool hides{};
};

struct SeenSolids {
    kinetra::SolidPicker picker;
    std::vector<Seen> seen;

    void add(const auto &solid, Seen as) {
        stand(picker, solid);
        seen.resize(picker.size(), as);
    }
    void add_places(const World &world, TerrainLook &look, Aabb floor, bool with_smoke = true) {
        for (const auto &solid : ground_solids(world, look, floor))
            add(solid, {std::nullopt, hides(solid.kind)});
        for (const auto &part : camp_parts(world, CampLook::standing))
            if ((with_smoke || part.kind != PartKind::smoke) &&
                floor.overlaps({part.center - part.half_extents, part.center + part.half_extents}))
                add(part, {std::nullopt, hides(part.kind)});
    }
    const Seen *nearest(const kinetra::SceneCamera &eye, Vec2 pixel) const {
        const auto index = picker.nearest(eye, pixel);
        return index ? &seen[*index] : nullptr;
    }
};

Aabb floor_below(const World &world, const kinetra::SceneCamera &eye, Vec2 pixel) {
    const Vec2 floor = eye.ground(pixel), above = eye.ground(pixel, tallest_solid(world.settings()));
    return Aabb{above, above}.merged({floor, floor});
}
}

bool creatures_shown(const Application &application, const kinetra::SceneCamera &eye) {
    return !application.world().open_terrain() || zoom_shares(eye.camera().pixels_per_unit).creatures > 0;
}

bool dots_shown(const Application &application, const kinetra::SceneCamera &eye) {
    return creature_shares(application.world(), eye.camera().pixels_per_unit).dot >= explained_share;
}

bool bodies_shown(const Application &application, const kinetra::SceneCamera &eye) {
    return creature_shares(application.world(), eye.camera().pixels_per_unit).body >= explained_share;
}

kinetra::Vec3 dot_place(const Application &application, const Creature &creature) {
    return kinetra::at_height(application.drawn(creature).position,
                              creature_rise(creature, application.world().settings()).top());
}

bool lands_shown(const Application &application, const kinetra::SceneCamera &eye) {
    return application.world().open_terrain() &&
           zoom_shares(eye.camera().pixels_per_unit).territory >= explained_share;
}

const Camp *camp_at(const Application &application, const kinetra::SceneCamera &eye, Vec2 pixel) {
    const auto &world = application.world();
    const Vec2 floor = eye.ground(pixel);
    const Camp *nearest = world.camp_for_hand(floor);
    if (nearest || camp_light_share(world, eye.camera().pixels_per_unit) < explained_share)
        return nearest;
    for (const auto &camp : world.camps()) {
        const float away = kinetra::distance(camp.center, floor);
        if (away <= eye.camera().world_length(camp_light_reach(camp.fire)) &&
            (!nearest || away < kinetra::distance(nearest->center, floor)))
            nearest = &camp;
    }
    return nearest;
}

namespace {
std::optional<Vec2> center_in_window(const Application &application, const kinetra::SceneCamera &eye,
                                     const Creature &creature) {
    const auto center = eye.screen(kinetra::at_height(application.drawn(creature).position, 0));
    return center && kinetra::ui::Rect{{}, eye.camera().viewport}.contains(*center) ? center : std::nullopt;
}

struct InWindow {
    const kinetra::SceneCamera &eye;
    bool seen{};
    void look(Aabb floor, SolidHeight rise) {
        const auto drawn = kinetra::screen_bounds(eye, floor, rise.base, rise.height);
        const auto window = eye.camera().viewport;
        seen = seen || (drawn && drawn->right() >= 0 && drawn->bottom() >= 0 && drawn->left() <= window.x &&
                        drawn->top() <= window.y);
    }
    void disc(Vec2 center, float radius, SolidHeight rise) {
        look(Aabb{center, center}.expanded({radius, radius}), rise);
    }
    void bar(Vec2 from, Vec2 to, float half, SolidHeight rise) {
        look(Aabb{from, from}.merged({to, to}).expanded({half, half}), rise);
    }
};
}

std::optional<std::uint32_t> dot_at(const Application &application, const kinetra::SceneCamera &eye,
                                    Vec2 pixel) {
    if (!dots_shown(application, eye))
        return std::nullopt;
    const float radius = eye.camera().world_length(dot_pixels);
    std::optional<std::uint32_t> found;
    float nearest = 1;
    for (const auto &creature : application.world().creatures()) {
        const auto top = dot_place(application, creature);
        const auto center = eye.screen(top);
        if (!center)
            continue;
        const float away = kinetra::distance(*center, pixel) / (radius * eye.pixels_per_unit(top));
        if (away <= nearest) {
            nearest = away;
            found = creature.id;
        }
    }
    return found;
}

std::optional<std::uint32_t> creature_at(const Application &application, TerrainLook &look,
                                         const kinetra::SceneCamera &eye, Vec2 pixel) {
    const Vec2 floor = eye.ground(pixel);
    if (!kinetra::ui::Rect{{}, eye.camera().viewport}.contains(pixel))
        return application.creature_near(floor);
    if (const auto dot = dot_at(application, eye, pixel))
        return dot;
    const bool with_bodies = bodies_shown(application, eye);
    const auto near = [&] {
        return application.creature_near(floor, [&](const Creature &creature) {
            return center_in_window(application, eye, creature).has_value();
        });
    };
    if (eye.view().mode == kinetra::ViewMode::flat) {
        const Creature *clicked = nullptr;
        for (const auto &creature : application.world().creatures())
            if (with_bodies && on_body(application, eye, pixel, creature) &&
                (!clicked ||
                 kinetra::distance(creature.position, floor) < kinetra::distance(clicked->position, floor)))
                clicked = &creature;
        return clicked ? std::optional{clicked->id} : near();
    }
    const auto &world = application.world();
    const auto brain = brain_place(application, eye);
    SeenSolids solids;
    solids.add_places(world, look, floor_below(world, eye, pixel));
    for (const auto &creature : world.creatures()) {
        if (!with_bodies)
            break;
        const auto shape = creature_shape(application, creature);
        solids.add(shape, {creature.id});
        for (const auto &part : belongings(creature, shape, CampLook::standing, moved_aside(brain, creature)))
            solids.add(part, {creature.id});
    }
    const auto *nearest = solids.nearest(eye, pixel);
    if (nearest && (nearest->creature || nearest->hides))
        return nearest->creature;
    return near();
}

namespace {
constexpr float looked_at_from_middle = 0.7f, covered_and_gone = 1.f / 3;
constexpr float farthest_belongings = 3;

float share_in_sight(const Application &application, const kinetra::SceneCamera &eye,
                     const Creature &creature, const CreatureShape &shape, Vec2 middle, Vec2 radii) {
    if (eye.view().mode == kinetra::ViewMode::flat)
        return 1;
    const auto &world = application.world();
    const Vec2 reach = radii * looked_at_from_middle;
    std::array<Vec2, 9> pixels;
    auto floor = floor_below(world, eye, middle);
    for (std::size_t spot = 0; spot < pixels.size(); ++spot) {
        const std::size_t line = spot / 3, place_in_line = spot % 3;
        const float column = static_cast<float>(place_in_line) - 1, row = static_cast<float>(line) - 1;
        pixels[spot] = middle + Vec2{column * reach.x, row * reach.y} *
                                    (column != 0 && row != 0 ? looked_at_from_middle : 1.f);
        floor = floor.merged(floor_below(world, eye, pixels[spot]));
    }
    TerrainLook look;
    SeenSolids solids;
    solids.add_places(world, look, floor, false);
    solids.add(shape, {creature.id});
    for (const auto &other : world.creatures())
        if (&other != &creature) {
            const auto body = creature_shape(application, other);
            const Aabb around = Aabb{body.pose.position, body.pose.position};
            if (floor.overlaps(
                    around.expanded(Vec2{1, 1} * (body.core + farthest_belongings * body.outer())))) {
                solids.add(body, {other.id});
                for (const auto &part : belongings(other, body, CampLook::standing))
                    solids.add(part, {other.id});
            }
        }
    const auto covered = std::ranges::count_if(pixels, [&](Vec2 pixel) {
        const auto *nearest = solids.nearest(eye, pixel);
        return nearest && (nearest->hides || (nearest->creature && *nearest->creature != creature.id));
    });
    const float part = static_cast<float>(covered) / static_cast<float>(pixels.size());
    return std::max(0.f, 1 - part / covered_and_gone);
}

void add_to(std::optional<Aabb> &box, const kinetra::SceneCamera &eye, const CampPart &part) {
    const Aabb floor{part.center - part.half_extents, part.center + part.half_extents};
    if (const auto drawn = kinetra::screen_bounds(eye, floor, part.rise.base, part.rise.height)) {
        const Aabb seen{drawn->corner, drawn->corner + drawn->size};
        box = box ? box->merged(seen) : seen;
    }
}

CampLook held_look(const kinetra::SceneCamera &eye) {
    return eye.view().mode == kinetra::ViewMode::flat ? CampLook::from_above : CampLook::standing;
}
}

std::optional<BrainPlace> brain_place(const Application &application, const kinetra::SceneCamera &eye) {
    const auto *creature = application.creature_up_close(eye.camera());
    if (!creature || (application.debug && (application.overlays.energy || application.layers.velocity)))
        return std::nullopt;
    const auto shape = creature_shape(application, *creature);
    const float rise = shape.hunter ? shape.rise.hollow.top() : shape.rise.body.top();
    const auto middle = shape.spine[shape.spine.size() / 2];
    const auto away = kinetra::rotated(Vec2{0, 1}, eye.view().turn);
    const auto on_top = [&](Vec2 at) { return eye.screen(kinetra::at_height(at, rise)); };
    const auto center = on_top(shape.pose.position), body = on_top(middle),
               far = on_top(middle + away * shape.outer()), near = on_top(middle - away * shape.outer()),
               front = on_top(shape.spine.front() + shape.pose.facing * shape.outer());
    const auto lifted = eye.screen(kinetra::at_height(middle, shape.rise.carried.base));
    if (!center || !body || !far || !near || !front || !lifted)
        return std::nullopt;
    const float radius = shape.outer() * eye.pixels_per_unit(kinetra::at_height(middle, rise));
    const float height = std::min(kinetra::distance(*far, *body), kinetra::distance(*near, *body));
    float share = brain_share(eye.camera().pixels_per_unit, radius);
    if (share > 0)
        share *= share_in_sight(application, eye, *creature, shape, *body, {radius, height});
    if (share <= 0)
        return std::nullopt;
    const float moved = std::min(1.f, share / explained_share);
    const float beyond = std::max(0.f, footprint::carried_above * shape.radius -
                                           shape.outer() * kinetra::distance(*lifted, *body) / height);
    BrainPlace place{.creature = creature,
                     .share = share,
                     .radius = radius,
                     .height = height,
                     .center = *center,
                     .body = *body,
                     .front = *front,
                     .aside = {.carried = away * (moved * beyond),
                               .spark = moved * (footprint::spark_beside_brain * shape.outer() -
                                                 footprint::spark_behind * shape.radius),
                               .spark_base = moved * footprint::spark_base_beside_brain * shape.radius},
                     .carried = {},
                     .spark = {}};
    for (const auto &part : belongings(*creature, shape, held_look(eye), place.aside))
        if (part.kind == PartKind::spark)
            add_to(place.spark, eye, part);
        else if (part.kind != PartKind::cart_bed && part.kind != PartKind::cart_wheel)
            add_to(place.carried, eye, part);
    return place;
}

MovedAside moved_aside(const std::optional<BrainPlace> &brain, const Creature &creature) {
    return brain && brain->creature == &creature ? brain->aside : MovedAside{};
}

bool on_body(const Application &application, const kinetra::SceneCamera &eye, Vec2 pixel,
             const Creature &creature) {
    kinetra::SolidPicker picker;
    stand(picker, creature_shape(application, creature));
    return picker.nearest(eye, pixel).has_value();
}

bool on_belongings(const Application &application, const kinetra::SceneCamera &eye, Vec2 pixel,
                   const Creature &creature) {
    kinetra::SolidPicker picker;
    for (const auto &part : belongings(creature, creature_shape(application, creature), held_look(eye),
                                       moved_aside(brain_place(application, eye), creature)))
        stand(picker, part);
    return picker.nearest(eye, pixel).has_value();
}

std::optional<Vec2> spot_in_window(const Application &application, const kinetra::SceneCamera &eye,
                                   std::uint32_t id) {
    const auto *creature = creature_with(application.world().creatures(), id);
    if (!creature)
        return std::nullopt;
    if (const auto inside = center_in_window(application, eye, *creature))
        return inside;
    const auto shape = creature_shape(application, *creature);
    const auto center = eye.screen(kinetra::at_height(shape.pose.position, 0));
    InWindow body{eye};
    each_solid(body, shape);
    if (!center || !body.seen)
        return std::nullopt;
    const auto window = eye.camera().viewport;
    return Vec2{std::clamp(center->x, 0.f, window.x), std::clamp(center->y, 0.f, window.y)};
}

}
