#include "skatepark/pieces.h"

#include "skatepark/surroundings.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <ranges>
#include <stdexcept>
#include <utility>

namespace skatepark {
namespace {

using kinetra::Block;
using kinetra::Pose;
using kinetra::Solid;
using kinetra::Vec2;
using kinetra::Vec3;

constexpr float least_size = 0.001f;
constexpr int crest_layers = 12;

kinetra::Quaternion facing(Vec2 direction) {
    return kinetra::rotation_between({1, 0, 0}, kinetra::at_height(direction, 0));
}

HeightGrid flat_land(const kinetra::Aabb &extent) {
    return {.across = {extent.min.x, extent.max.x},
            .along = {extent.min.y, extent.max.y},
            .heights = std::vector<float>(4, -land_below)};
}

kinetra::Field land_field(const HeightGrid &grid, const std::vector<float> &across,
                          const std::vector<float> &along) {
    std::vector<float> heights;
    for (const float y : along)
        for (const float x : across) {
            const auto column = std::ranges::find(grid.across, x), row = std::ranges::find(grid.along, y);
            const bool out = column == grid.across.end() || row == grid.along.end();
            heights.push_back(out ? -land_below
                                  : grid.at(static_cast<std::size_t>(column - grid.across.begin()),
                                            static_cast<std::size_t>(row - grid.along.begin())));
        }
    const float bottom = std::ranges::min(heights) - ground_depth;
    return {{.x = across, .y = along, .bottom = bottom}, std::move(heights)};
}

class SolidBuilder {
  public:
    explicit SolidBuilder(const Part &part) : part_(part), pose_(pose(part)) {}

    float size(Size which) const { return part_.sizes[which]; }
    void add(kinetra::SolidShape shape, const Pose &local, Surface surface) {
        found_.push_back({Solid{std::move(shape),
                                {kinetra::to_world(pose_, local.position), pose_.rotation * local.rotation}},
                          surface});
    }
    void add(kinetra::SolidShape shape, const Pose &local = {}) {
        add(std::move(shape), local, part_.surface);
    }

    void box(kinetra::Aabb box, float bottom, float top, bool slides = false) {
        prism({{box.min.x, bottom}, {box.min.x, top}, {box.max.x, top}, {box.max.x, bottom}}, box.min.y,
              box.max.y,
              slides ? std::initializer_list<std::size_t>{1, 2} : std::initializer_list<std::size_t>{},
              slides);
    }
    void prism(std::initializer_list<Vec2> profile, float right, float left,
               std::initializer_list<std::size_t> lips = {}, bool sides = false) {
        std::vector<Vec3> corners;
        for (const Vec2 point : profile) {
            corners.emplace_back(point.x, right, point.y);
            corners.emplace_back(point.x, left, point.y);
        }
        std::vector<Block::CornerPair> edges;
        for (const std::size_t lip : lips)
            edges.push_back({2 * lip, 2 * lip + 1});
        if (sides && lips.size() == 2) {
            const std::size_t from = 2 * *lips.begin(), to = 2 * *(lips.begin() + 1);
            edges.push_back({from, to});
            edges.push_back({from + 1, to + 1});
        }
        add(Block{corners, edges});
    }
    void tube(Vec3 from, Vec3 to, float radius, Surface surface) {
        const Vec3 along = to - from;
        const float room = kinetra::length(along) - 2 * radius;
        if (room < least_size)
            return;
        const Vec3 inset = kinetra::normalized(along) * radius;
        const auto placed = kinetra::tube_between(from + inset, to - inset, radius);
        add(placed.shape(), placed.pose(), surface);
    }
    void curve(float foot_x, bool climbs_back, float radius, float height) {
        const float width = size(Size::width);
        add(kinetra::Curve{{.radius = radius,
                            .height = height,
                            .width = width,
                            .arc = kinetra::arc_to_height(radius, height)}},
            {{foot_x, 0, 0}, facing({climbs_back ? -1.f : 1.f, 0})});
    }
    std::vector<PartSolid> taken() { return std::move(found_); }

  private:
    const Part &part_;
    Pose pose_;
    std::vector<PartSolid> found_;
};

constexpr float coping_inset = coping_radius - coping_rise;

void build_ground(SolidBuilder &builder, kinetra::Aabb box) {
    const auto foot = box.expanded({ground_spread, ground_spread});
    const std::array corners{Vec3{box.min.x, box.min.y, 0},
                             Vec3{box.max.x, box.min.y, 0},
                             Vec3{box.max.x, box.max.y, 0},
                             Vec3{box.min.x, box.max.y, 0},
                             Vec3{foot.min.x, foot.min.y, -ground_depth},
                             Vec3{foot.max.x, foot.min.y, -ground_depth},
                             Vec3{foot.max.x, foot.max.y, -ground_depth},
                             Vec3{foot.min.x, foot.max.y, -ground_depth}};
    builder.add(Block{corners});
}

void build_bowl(SolidBuilder &builder, kinetra::Aabb box) {
    const float height = builder.size(Size::height), radius = builder.size(Size::radius);
    const float aside = builder.size(Size::basin_offset);
    const Vec2 flat = Vec2{builder.size(Size::basin_length), builder.size(Size::basin_width)} / 2;
    const Vec2 slab{std::max(box.max.x, flat.x + radius + least_size),
                    std::max(box.max.y - std::abs(aside), flat.y + radius + least_size)};
    builder.add(kinetra::Basin{{.flat_half_extents = flat,
                                .radius = radius,
                                .slab_half_extents = slab,
                                .slab_depth = height + ground_depth}},
                {{0, aside, height}, {}});
    const float right = aside - slab.y, left = aside + slab.y;
    if (right - box.min.y > least_size)
        builder.box({box.min, {box.max.x, right + touching}}, 0, height);
    if (box.max.y - left > least_size)
        builder.box({{box.min.x, left - touching}, box.max}, 0, height);

    const float level = height - coping_inset, around = radius + coping_inset;
    const Vec2 center{0, aside};
    for (int turn = 0; turn < turns; turn += 2) {
        const Vec2 out = heading(turn), on = kinetra::perpendicular(out);
        const bool lengthwise = turn % 4 != 0;
        const float half = lengthwise ? flat.x : flat.y, reach = lengthwise ? flat.y : flat.x;
        const Vec2 end = center + out * (reach + around) + on * half;
        const Vec2 start = end - on * (2 * half);
        const auto straight = kinetra::tube_between(kinetra::at_height(start, level),
                                                    kinetra::at_height(end, level), coping_radius);
        builder.add(straight.shape(), straight.pose(), Surface::metal);
        builder.add(
            kinetra::Tube{{.radius = coping_radius, .length = kinetra::asin(1) * around, .bend = around}},
            {kinetra::at_height(end, level), facing(on)}, Surface::metal);
    }
}

void build_quarter(SolidBuilder &builder, kinetra::Aabb box) {
    const float height = builder.size(Size::height), deck = builder.size(Size::deck);
    const float lip = box.min.x + deck;
    builder.curve(box.max.x, true, builder.size(Size::radius), height);
    if (deck > least_size)
        builder.box({box.min, {lip, box.max.y}}, 0, height);
    const float along = std::max(lip - coping_inset, box.min.x + coping_radius);
    const float level = height - coping_inset;
    builder.tube({along, box.min.y, level}, {along, box.max.y, level}, coping_radius, Surface::metal);
}

void build_bank(SolidBuilder &builder, kinetra::Aabb box) {
    const float height = builder.size(Size::height), deck = builder.size(Size::deck);
    const float lip = box.min.x + deck;
    if (deck > least_size)
        builder.prism({{box.min.x, 0}, {box.max.x, 0}, {lip, height}, {box.min.x, height}}, box.min.y,
                      box.max.y, {2});
    else
        builder.prism({{box.min.x, 0}, {box.max.x, 0}, {box.min.x, height}}, box.min.y, box.max.y, {2});
}

void build_funbox(SolidBuilder &builder, const Part &part) {
    const auto whole = pieces(part);
    const auto box = whole.front().box;
    const float deck = box.min.x + builder.size(Size::deck);
    const float half_deck = builder.size(Size::deck_width) / 2, height = builder.size(Size::height);
    const std::array corners{Vec3{box.min.x, box.min.y, 0},       Vec3{box.max.x, box.min.y, 0},
                             Vec3{box.max.x, box.max.y, 0},       Vec3{box.min.x, box.max.y, 0},
                             Vec3{box.min.x, -half_deck, height}, Vec3{deck, -half_deck, height},
                             Vec3{deck, half_deck, height},       Vec3{box.min.x, half_deck, height}};
    const std::array lips{Block::CornerPair{4, 5}, Block::CornerPair{5, 6}, Block::CornerPair{6, 7}};
    builder.add(Block{corners, lips});
    for (const auto &piece : whole | std::views::drop(1))
        builder.box(piece.box, piece.bottom, piece.top, true);
}

void build_stairs(SolidBuilder &builder, kinetra::Aabb box) {
    const auto steps = static_cast<int>(builder.size(Size::steps));
    const float count = static_cast<float>(steps);
    const Vec2 top{box.min.x, builder.size(Size::height)}, foot{box.max.x, 0};
    for (int step = 0; step < steps; ++step) {
        const auto from = kinetra::lerp(top, foot, static_cast<float>(step) / count);
        const auto to = kinetra::lerp(top, foot, static_cast<float>(step + 1) / count);
        builder.box({{from.x, box.min.y}, {to.x, box.max.y}}, step + 1 < steps ? 0 : -ground_depth, to.y);
    }
}

void build_rail(SolidBuilder &builder, kinetra::Aabb box, bool round) {
    const float width = builder.size(Size::width), height = builder.size(Size::height);
    const float half = width / 2, middle = height - half;
    if (round)
        builder.tube({box.min.x, 0, middle}, {box.max.x, 0, middle}, half, Surface::metal);
    else
        builder.box(box, height - width, height, true);
    const float first = box.min.x + width, last = box.max.x - width;
    const int gaps = 1 + static_cast<int>((last - first) / post_spacing);
    for (int post = 0; post <= gaps; ++post) {
        const float at =
            kinetra::lerp(Vec2{first, 0}, Vec2{last, 0}, static_cast<float>(post) / static_cast<float>(gaps))
                .x;
        if (round)
            builder.tube({at, 0, 0}, {at, 0, middle + half}, half, Surface::metal);
        else
            builder.box({{at - half, -half}, {at + half, half}}, 0, height - half);
    }
}

void build_down_rail(SolidBuilder &builder, kinetra::Aabb box) {
    const float width = builder.size(Size::width), height = builder.size(Size::height);
    const float drop = builder.size(Size::drop), half = width / 2;
    const Vec2 top{box.min.x, height}, end{box.max.x, height - drop}, thick{0, width};
    builder.prism({top - thick, top, end, end - thick}, box.min.y, box.max.y, {1, 2}, true);
    const float inset = width / builder.size(Size::run);
    for (const float share : {inset, 1 - inset}) {
        const Vec2 at = kinetra::lerp(top, end, share);
        builder.box({{at.x - half, -half}, {at.x + half, half}}, -drop, at.y - half);
    }
}

void build_down_ledge(SolidBuilder &builder, const Part &part) {
    const float drop = builder.size(Size::drop);
    for (const auto &piece : pieces(part)) {
        const auto &box = piece.box;
        if (piece.bottom < 0)
            builder.prism({{box.min.x, -drop},
                           {box.min.x, piece.top},
                           {box.max.x, piece.top - drop},
                           {box.max.x, -drop}},
                          box.min.y, box.max.y, {1, 2}, true);
        else
            builder.box(box, piece.bottom, piece.top, true);
    }
}

void build_speed_bump(SolidBuilder &builder, kinetra::Aabb box) {
    const float half = box.max.x, height = builder.size(Size::height);
    const float crest =
        std::min({builder.size(Size::crest_radius), half, (half * half + height * height) / (2 * height)});
    const Vec2 crown{0, height - crest};
    const float touching_sides =
        (kinetra::dot(crown, crown) + (half - crest) * (half + crest)) / (2 * height);
    const float radius = std::min(builder.size(Size::radius), touching_sides);
    Vec2 low{-half, 0};
    if (radius > least_size) {
        const Vec2 center{-half, radius};
        const Vec2 joint = center + kinetra::normalized(crown - center) * radius;
        if (joint.y > least_size) {
            const kinetra::Curve side{{.radius = radius,
                                       .height = std::min(joint.y, radius),
                                       .width = box.max.y - box.min.y,
                                       .arc = kinetra::arc_to_height(radius, std::min(joint.y, radius))}};
            low = {side.run() - half, side.size().height};
            builder.curve(-half, false, radius, low.y);
            builder.curve(half, true, radius, low.y);
        }
    }
    if (low.y > 0 && low.x < -least_size)
        builder.box({{low.x, box.min.y}, {-low.x, box.max.y}}, 0, low.y);
    const Vec2 high = crown + kinetra::normalized(low - crown) * crest;
    if (high.y > low.y + least_size && high.x < -least_size && low.x < -least_size)
        builder.prism({low, {-low.x, low.y}, {-high.x, high.y}, high}, box.min.y, box.max.y);
    const Vec2 upright{kinetra::asin(1), 0};
    const Vec2 start{kinetra::signed_angle({1, 0}, Vec2{-high.x, high.y} - crown), 0};
    Vec2 below{-high.x, high.y};
    for (int layer = 1; layer <= crest_layers; ++layer) {
        const float angle =
            kinetra::lerp(start, upright, static_cast<float>(layer) / static_cast<float>(crest_layers)).x;
        const Vec2 above = crown + kinetra::unit_vector(angle) * crest;
        if (layer == crest_layers)
            builder.prism({{-below.x, below.y}, below, {0, height}}, box.min.y, box.max.y);
        else
            builder.prism({{-below.x, below.y}, below, above, {-above.x, above.y}}, box.min.y, box.max.y);
        below = above;
    }
}

}

Pose pose(const Part &part) {
    return {kinetra::at_height(part.place, part.base), facing(heading(part.turn))};
}

std::vector<PartSolid> solids(const Part &part) {
    SolidBuilder builder(part);
    const auto box = extent(part);
    const float height = part.sizes[Size::height];
    switch (part.kind) {
    case PartKind::terrain:
        builder.add(kinetra::Field{{.x = part.grid.across,
                                    .y = part.grid.along,
                                    .bottom = std::ranges::min(part.grid.heights) - ground_depth},
                                   part.grid.heights});
        break;
    case PartKind::ground:
        build_ground(builder, box);
        break;
    case PartKind::platform:
    case PartKind::pad:
    case PartKind::ledge:
        builder.box(box, 0, height, true);
        break;
    case PartKind::bowl:
        build_bowl(builder, box);
        break;
    case PartKind::quarter:
        build_quarter(builder, box);
        break;
    case PartKind::bank:
        build_bank(builder, box);
        break;
    case PartKind::kicker:
        builder.prism({{box.min.x, 0}, {box.max.x, 0}, {box.min.x + part.sizes[Size::crest], height}},
                      box.min.y, box.max.y, {2});
        break;
    case PartKind::funbox:
        build_funbox(builder, part);
        break;
    case PartKind::stairs:
        build_stairs(builder, box);
        break;
    case PartKind::square_rail:
    case PartKind::round_rail:
        build_rail(builder, box, part.kind == PartKind::round_rail);
        break;
    case PartKind::down_rail:
        build_down_rail(builder, box);
        break;
    case PartKind::down_ledge:
        build_down_ledge(builder, part);
        break;
    case PartKind::speed_bump:
        build_speed_bump(builder, box);
        break;
    case PartKind::count:
        break;
    }
    return builder.taken();
}

std::vector<Solid> land_around(const Park &park) {
    const auto terrain = std::ranges::find(park, PartKind::terrain, &Part::kind);
    const bool found = terrain != park.end();
    const auto grid = found ? terrain->grid : flat_land(park_extent(park));
    const Pose at = found ? pose(*terrain) : Pose{};
    const auto &x = grid.across, &y = grid.along;
    const std::vector<float> west{x.front() - land_reaches, x.front() - land_slopes_out, x.front()};
    const std::vector<float> east{x.back(), x.back() + land_slopes_out, x.back() + land_reaches};
    const std::vector<float> south{y.front() - land_reaches, y.front() - land_slopes_out, y.front()};
    const std::vector<float> north{y.back(), y.back() + land_slopes_out, y.back() + land_reaches};
    auto whole = south;
    whole.insert(whole.end(), y.begin() + 1, y.end() - 1);
    whole.insert(whole.end(), north.begin(), north.end());
    std::vector<Solid> land;
    const auto add = [&](const std::vector<float> &across, const std::vector<float> &along) {
        land.emplace_back(land_field(grid, across, along), at);
    };
    add(west, whole);
    add(east, whole);
    add(x, south);
    add(x, north);
    if (!found)
        add(x, y);
    return land;
}

std::optional<std::string> build_problem(const Part &part) {
    try {
        static_cast<void>(park_scene({part}));
        return std::nullopt;
    } catch (const std::logic_error &) {
        return std::string(name(part.kind)) + " cannot be built in these sizes";
    }
}

ParkScene park_scene(const Park &park) {
    ParkScene built;
    built.parts.reserve(park.size());
    for (const auto &part : park) {
        auto &handles = built.parts.emplace_back();
        for (auto &each : solids(part))
            handles.push_back(built.scene.insert(std::move(each.solid)));
    }
    for (auto &each : land_around(park))
        built.land.push_back(built.scene.insert(std::move(each)));
    for (auto &each : solids(surroundings(park)))
        built.around.push_back(built.scene.insert(std::move(each)));
    return built;
}

}
