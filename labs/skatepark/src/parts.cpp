#include "skatepark/parts.h"

#include <algorithm>
#include <cmath>

namespace skatepark {
namespace {

using kinetra::Vec2;

constexpr float farthest = 500, highest_base = 20;
constexpr float lowest_ground = -10, highest_ground = 30;
constexpr std::size_t grid_lines = 256;

template <class Name> constexpr std::size_t index(Name name) {
    return static_cast<std::size_t>(name);
}

constexpr std::array<std::string_view, index(PartKind::count)> kind_names{
    "ground", "terrain", "platform",   "bowl",   "bank",        "kicker",     "quarter",   "funbox",
    "pad",    "ledge",   "down ledge", "stairs", "square rail", "round rail", "down rail", "speed bump"};
constexpr std::array<std::string_view, index(Surface::count)> surface_names{"asphalt", "concrete", "metal",
                                                                            "wood",    "grass",    "sand"};
constexpr std::array<std::string_view, index(Size::count)> size_names{
    "length",       "width",       "height",       "radius",       "run",         "drop",         "deck",
    "deck width",   "crest",       "crest radius", "basin length", "basin width", "basin offset", "steps",
    "ledge length", "ledge width", "ledge height", "bench length", "bench width", "bench height"};

constexpr std::array ground_limits{SizeLimit{Size::length, 1, 200}, SizeLimit{Size::width, 1, 200}};
constexpr std::array platform_limits{SizeLimit{Size::length, 1, 50}, SizeLimit{Size::width, 1, 50},
                                     SizeLimit{Size::height, 0.1f, 5}};
constexpr std::array bowl_limits{
    SizeLimit{Size::length, 4, 50},          SizeLimit{Size::width, 4, 50},
    SizeLimit{Size::height, 0.5f, 5},        SizeLimit{Size::radius, 0.5f, 5},
    SizeLimit{Size::basin_length, 0.5f, 40}, SizeLimit{Size::basin_width, 0.5f, 40},
    SizeLimit{Size::basin_offset, -20, 20}};
constexpr std::array bank_limits{SizeLimit{Size::length, 0.5f, 15}, SizeLimit{Size::width, 0.5f, 30},
                                 SizeLimit{Size::height, 0.1f, 5}, SizeLimit{Size::deck, 0, 10}};
constexpr std::array kicker_limits{SizeLimit{Size::length, 0.8f, 10}, SizeLimit{Size::width, 0.5f, 10},
                                   SizeLimit{Size::height, 0.1f, 2}, SizeLimit{Size::crest, 0.4f, 10}};
constexpr std::array quarter_limits{SizeLimit{Size::radius, 0.5f, 6}, SizeLimit{Size::height, 0.3f, 5},
                                    SizeLimit{Size::width, 0.5f, 30}, SizeLimit{Size::deck, 0, 10}};
constexpr std::array funbox_limits{
    SizeLimit{Size::length, 1, 15},        SizeLimit{Size::width, 1, 15},
    SizeLimit{Size::height, 0.1f, 3},      SizeLimit{Size::deck, 0.2f, 10},
    SizeLimit{Size::deck_width, 0.2f, 10}, SizeLimit{Size::ledge_length, 0, 15},
    SizeLimit{Size::ledge_width, 0, 2},    SizeLimit{Size::ledge_height, 0, 3},
    SizeLimit{Size::bench_length, 0, 15},  SizeLimit{Size::bench_width, 0, 3},
    SizeLimit{Size::bench_height, 0, 1}};
constexpr std::array pad_limits{SizeLimit{Size::length, 0.5f, 15}, SizeLimit{Size::width, 0.5f, 15},
                                SizeLimit{Size::height, 0.05f, 0.5f}};
constexpr std::array ledge_limits{SizeLimit{Size::length, 0.5f, 50}, SizeLimit{Size::width, 0.2f, 3},
                                  SizeLimit{Size::height, 0.1f, 2}};
constexpr std::array down_ledge_limits{SizeLimit{Size::length, 0, 15}, SizeLimit{Size::run, 0.5f, 15},
                                       SizeLimit{Size::width, 0.2f, 3}, SizeLimit{Size::height, 0.1f, 2},
                                       SizeLimit{Size::drop, 0.1f, 5}};
constexpr std::array stairs_limits{SizeLimit{Size::length, 0.3f, 15}, SizeLimit{Size::width, 0.5f, 30},
                                   SizeLimit{Size::height, 0.1f, 5}, SizeLimit{Size::steps, 1, 30}};
constexpr std::array rail_limits{SizeLimit{Size::length, 0.5f, 30}, SizeLimit{Size::width, 0.03f, 0.2f},
                                 SizeLimit{Size::height, 0.1f, 1.5f}};
constexpr std::array down_rail_limits{SizeLimit{Size::run, 0.5f, 15}, SizeLimit{Size::width, 0.03f, 0.2f},
                                      SizeLimit{Size::height, 0.1f, 1.5f}, SizeLimit{Size::drop, 0.1f, 5}};
constexpr std::array speed_bump_limits{SizeLimit{Size::length, 0.5f, 10}, SizeLimit{Size::width, 0.3f, 20},
                                       SizeLimit{Size::height, 0.05f, 2}, SizeLimit{Size::radius, 0.1f, 10},
                                       SizeLimit{Size::crest_radius, 0.02f, 5}};

struct Pair {
    PartKind kind;
    Size smaller, larger;
};
constexpr std::array ordered_sizes{Pair{PartKind::quarter, Size::height, Size::radius},
                                   Pair{PartKind::bowl, Size::radius, Size::height},
                                   Pair{PartKind::kicker, Size::crest, Size::length},
                                   Pair{PartKind::funbox, Size::deck, Size::length},
                                   Pair{PartKind::funbox, Size::deck_width, Size::width},
                                   Pair{PartKind::funbox, Size::ledge_length, Size::width},
                                   Pair{PartKind::funbox, Size::bench_length, Size::width},
                                   Pair{PartKind::speed_bump, Size::crest_radius, Size::height}};

constexpr bool within(float value, float minimum, float maximum) {
    return value >= minimum && value <= maximum;
}

bool rising(std::span<const float> lines) {
    return std::ranges::adjacent_find(lines, [](float a, float b) { return !(a < b); }) == lines.end();
}

std::optional<std::string> grid_problem(const Part &part) {
    const auto &grid = part.grid;
    if (part.kind != PartKind::terrain) {
        if (grid != HeightGrid{})
            return std::string(name(part.kind)) + " has no height grid";
        return std::nullopt;
    }
    for (const auto *lines : {&grid.across, &grid.along}) {
        if (lines->size() < 2 || lines->size() > grid_lines)
            return "terrain needs 2 to " + std::to_string(grid_lines) + " lines each way";
        if (!std::ranges::all_of(*lines, [](float line) { return within(line, -farthest, farthest); }) ||
            !rising(*lines))
            return "terrain needs its lines in rising order within the park";
    }
    if (grid.heights.size() != grid.across.size() * grid.along.size())
        return "terrain needs one height for each crossing of its lines";
    if (!std::ranges::all_of(grid.heights,
                             [](float height) { return within(height, lowest_ground, highest_ground); }))
        return "terrain has a height out of its limits";
    return std::nullopt;
}

kinetra::Aabb centered(float length, float width) {
    const Vec2 half = Vec2{length, width} / 2;
    return {half * -1, half};
}

}

std::string_view name(PartKind kind) {
    return kind_names.at(index(kind));
}
std::string_view name(Surface surface) {
    return surface_names.at(index(surface));
}
std::string_view name(Size size) {
    return size_names.at(index(size));
}

std::span<const SizeLimit> size_limits(PartKind kind) {
    switch (kind) {
    case PartKind::ground:
        return ground_limits;
    case PartKind::platform:
        return platform_limits;
    case PartKind::bowl:
        return bowl_limits;
    case PartKind::bank:
        return bank_limits;
    case PartKind::kicker:
        return kicker_limits;
    case PartKind::quarter:
        return quarter_limits;
    case PartKind::funbox:
        return funbox_limits;
    case PartKind::pad:
        return pad_limits;
    case PartKind::ledge:
        return ledge_limits;
    case PartKind::down_ledge:
        return down_ledge_limits;
    case PartKind::stairs:
        return stairs_limits;
    case PartKind::square_rail:
    case PartKind::round_rail:
        return rail_limits;
    case PartKind::down_rail:
        return down_rail_limits;
    case PartKind::speed_bump:
        return speed_bump_limits;
    case PartKind::terrain:
    case PartKind::count:
        break;
    }
    return {};
}

std::optional<std::string> size_problem(const Part &part) {
    if (index(part.kind) >= index(PartKind::count))
        return "unknown kind of part";
    const std::string kind(name(part.kind));
    if (index(part.surface) >= index(Surface::count))
        return kind + " has an unknown surface";
    if (part.turn < 0 || part.turn >= turns)
        return kind + " has an unknown turn";
    if (!within(part.place.x, -farthest, farthest) || !within(part.place.y, -farthest, farthest) ||
        !within(part.base, 0, highest_base))
        return kind + " stands outside the park";
    const auto limits = size_limits(part.kind);
    for (std::size_t at = 0; at < index(Size::count); ++at) {
        const auto size = static_cast<Size>(at);
        const float value = part.sizes[size];
        const auto limit = std::ranges::find(limits, size, &SizeLimit::size);
        if (limit == limits.end()) {
            if (value != 0)
                return kind + " has no " + std::string(name(size));
        } else if (!within(value, limit->minimum, limit->maximum))
            return kind + " has a " + std::string(name(size)) + " out of its limits";
    }
    for (const auto &pair : ordered_sizes)
        if (part.kind == pair.kind && part.sizes[pair.smaller] > part.sizes[pair.larger])
            return kind + " has a " + std::string(name(pair.smaller)) + " above its " +
                   std::string(name(pair.larger));
    if ((part.kind == PartKind::ground || part.kind == PartKind::terrain) && part.base != 0)
        return kind + " cannot be raised";
    if (part.sizes[Size::drop] > part.base + touching)
        return kind + " ends under the ground";
    if (part.kind == PartKind::stairs) {
        const float steps = part.sizes[Size::steps];
        if (static_cast<float>(static_cast<int>(steps)) != steps)
            return kind + " needs a whole number of steps";
    }
    if (part.kind == PartKind::bowl) {
        const float reach = 2 * part.sizes[Size::radius];
        const float aside = 2 * std::abs(part.sizes[Size::basin_offset]);
        if (part.sizes[Size::basin_length] + reach > part.sizes[Size::length] ||
            part.sizes[Size::basin_width] + reach + aside > part.sizes[Size::width])
            return kind + " is wider than its deck";
    }
    return grid_problem(part);
}

float ramp_run(const Part &part) {
    if (part.kind != PartKind::quarter)
        return part.sizes[Size::length];
    const float radius = part.sizes[Size::radius];
    return radius * kinetra::cos(kinetra::asin((radius - part.sizes[Size::height]) / radius));
}

float top(const Part &part) {
    const auto whole = pieces(part);
    return part.base + std::ranges::max(whole, {}, &Piece::top).top;
}

kinetra::Aabb extent(const Part &part) {
    const auto &sizes = part.sizes;
    const float width = sizes[Size::width];
    switch (part.kind) {
    case PartKind::terrain:
        return {{part.grid.across.front(), part.grid.along.front()},
                {part.grid.across.back(), part.grid.along.back()}};
    case PartKind::bank:
    case PartKind::quarter:
        return centered(sizes[Size::deck] + ramp_run(part), width);
    case PartKind::funbox:
        return centered(sizes[Size::bench_width] + sizes[Size::ledge_width] + sizes[Size::length], width);
    case PartKind::down_ledge:
    case PartKind::down_rail:
        return centered(sizes[Size::length] + sizes[Size::run], width);
    default:
        return centered(sizes[Size::length], width);
    }
}

Vec2 heading(int turn) {
    constexpr float diagonal = 0.70710678f;
    constexpr std::array<Vec2, turns> headings{
        Vec2{1, 0},  {diagonal, diagonal},   {0, 1},  {-diagonal, diagonal},
        Vec2{-1, 0}, {-diagonal, -diagonal}, {0, -1}, {diagonal, -diagonal}};
    return headings.at(static_cast<std::size_t>(turn));
}

Vec2 in_park(const Part &part, Vec2 local) {
    const Vec2 forward = heading(part.turn);
    return part.place + forward * local.x + kinetra::perpendicular(forward) * local.y;
}

Vec2 in_part(const Part &part, Vec2 place) {
    const Vec2 forward = heading(part.turn), away = place - part.place;
    return {kinetra::dot(away, forward), kinetra::dot(away, kinetra::perpendicular(forward))};
}

kinetra::ConvexShape outline(const Part &part, const kinetra::Aabb &box) {
    const std::array corners{in_park(part, box.min), in_park(part, {box.max.x, box.min.y}),
                             in_park(part, box.max), in_park(part, {box.min.x, box.max.y})};
    return kinetra::convex_hull(corners);
}

kinetra::ConvexShape footprint(const Part &part) {
    return outline(part, extent(part));
}

std::vector<Piece> pieces(const Part &part) {
    const auto &sizes = part.sizes;
    const auto box = extent(part);
    const float height = sizes[Size::height];
    switch (part.kind) {
    case PartKind::terrain:
        return {{box, 0, std::ranges::max(part.grid.heights)}};
    case PartKind::down_ledge:
    case PartKind::down_rail: {
        const float bend = box.max.x - sizes[Size::run];
        std::vector<Piece> found{{{{bend, box.min.y}, box.max}, -sizes[Size::drop], height}};
        if (sizes[Size::length] > 0)
            found.push_back({{box.min, {bend, box.max.y}}, 0, height});
        return found;
    }
    case PartKind::funbox: {
        const float bench = box.min.x + sizes[Size::bench_width], ledge = bench + sizes[Size::ledge_width];
        std::vector<Piece> found{{{{ledge, box.min.y}, box.max}, 0, height}};
        const auto add = [&found](float from, float to, float length, float top) {
            if (from < to && length > 0 && top > 0)
                found.push_back({{{from, -length / 2}, {to, length / 2}}, 0, top});
        };
        add(bench, ledge, sizes[Size::ledge_length], sizes[Size::ledge_height]);
        add(box.min.x, bench, sizes[Size::bench_length], sizes[Size::bench_height]);
        return found;
    }
    default:
        return {{box, 0, height}};
    }
}

std::vector<Place> places(const Part &part) {
    std::vector<Place> taken;
    for (const auto &piece : pieces(part))
        taken.push_back({outline(part, piece.box), part.base + piece.bottom, part.base + piece.top});
    return taken;
}

}
