#include "skatepark/lines.h"

#include <kinetra/simulation/clusters.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <map>
#include <numeric>

namespace skatepark {
namespace {

using kinetra::Vec2;

constexpr float detour = 1.3f, room_to_turn = 6;
constexpr int most_looked = 36000;
constexpr float finest_cell = 0.4f, coarser = 1.25f, most_cells = 40000;
constexpr float above_everything = 100, feeler_radius = 0.25f;
constexpr float steepest = 0.8f, flat_enough = 0.98f, dead_flat = 0.99999f, bend_allowed = 0.07f;
constexpr float edge_reach = 0.15f, rolls_over = 0.12f, highest_climb = 0.9f, highest_hop = 0.65f;
constexpr float room_each = 40, second_floor = 100, start_spacing = 3;
constexpr std::array start_views{8.f, 5.f, 3.f};
constexpr float start_room = 0.8f;
constexpr int start_tries = 200, wide_berth = 3;
constexpr float berth_weight = 0.1f;
constexpr float neighbour_reach = 1.1f;
constexpr std::array run_ups{2.f, 3.f, 4.f, 5.f, 6.f, 8.f};

float cell_for(Vec2 room) {
    float cell = finest_cell;
    while (room.x / cell * (room.y / cell) > most_cells)
        cell *= coarser;
    return cell;
}

kinetra::WeightedGrid grid_over(Vec2 room) {
    const float cell = cell_for(room);
    return {{std::max(room.x, cell), std::max(room.y, cell)}, {cell, cell}};
}

float height_at(const kinetra::SolidScene &scene, Vec2 place) {
    const auto hit =
        scene.cast({kinetra::at_height(place, above_everything), {0, 0, -1}}, 2 * above_everything);
    return hit ? hit->point().z : -above_everything;
}

float step_up(const kinetra::SolidScene &scene, const Line &line) {
    const float inside = std::min(line.half_length, edge_reach);
    return height_at(scene, line.at(inside - line.half_length, 0)) -
           height_at(scene, line.at(-line.half_length - edge_reach, 0));
}

}

Lines::Lines(const Park &park, const ParkScene &place)
    : origin_(park_extent(park).min), grid_(grid_over(park_extent(park).half_extents() * 2)) {
    find_level_ground(place);
    find_lines(park, place.scene);
}

void Lines::find_level_ground(const ParkScene &whole) {
    const int width = grid_.width(), count = width * grid_.height();
    struct Ground {
        float height{};
        float up{};
        bool level() const { return up >= steepest; }
    };
    std::vector<Ground> ground(static_cast<std::size_t>(count));
    const auto at = [&ground](int cell) -> Ground & { return ground[static_cast<std::size_t>(cell)]; };
    for (int cell = 0; cell < count; ++cell) {
        const Vec2 place = origin_ + grid_.center(cell);
        const auto hit = whole.scene.sweep(kinetra::at_height(place, above_everything),
                                           kinetra::at_height(place, -above_everything), feeler_radius);
        if (hit && std::ranges::find(whole.land, hit->solid) == whole.land.end())
            at(cell) = {hit->center.z, hit->surface.normal.z};
    }
    const auto smooth = [&](int cell, int step) {
        const Ground before = at(cell - step), here = at(cell), after = at(cell + step);
        return before.level() && after.level() &&
               std::abs(before.height + after.height - 2 * here.height) <= bend_allowed;
    };
    std::vector<int> open;
    for (int cell = 0; cell < count; ++cell) {
        const int column = cell % width, row = cell / width;
        const bool inside = column > 0 && row > 0 && column + 1 < width && row + 1 < grid_.height();
        if (inside && at(cell).level() && smooth(cell, 1) && smooth(cell, width))
            open.push_back(cell);
        else
            grid_.block(cell);
    }
    std::vector<float> weights(static_cast<std::size_t>(count));
    for (const int cell : open) {
        int closed = 0;
        for (int row = -wide_berth; row <= wide_berth; ++row)
            for (int column = -wide_berth; column <= wide_berth; ++column)
                closed += grid_.blocked(cell + row * width + column) ? 1 : 0;
        weights[static_cast<std::size_t>(cell)] = static_cast<float>(closed) * berth_weight;
    }
    grid_.weights(weights);
    std::vector<Vec2> places;
    std::vector<float> ups;
    for (const int cell : open)
        if (const Vec2 place = origin_ + grid_.center(cell); level(place)) {
            places.push_back(place);
            ups.push_back(at(cell).up);
        }
    if (places.empty())
        return;
    const auto regions = kinetra::proximity_clusters(places, grid_.cell_size().x * neighbour_reach);
    for (std::size_t i = 0; i < places.size(); ++i)
        level_.push_back({places[i], regions.labels[i], ups[i]});
    const auto biggest = std::ranges::max_element(regions.clusters, {}, &kinetra::Cluster::count);
    largest_ = static_cast<std::uint32_t>(biggest - regions.clusters.begin());
}

void Lines::find_lines(const Park &park, const kinetra::SolidScene &scene) {
    for (std::size_t part = 0; part < park.size(); ++part) {
        if (park[part].kind == PartKind::ground || park[part].kind == PartKind::terrain)
            continue;
        for (const auto &piece : pieces(park[part])) {
            const Vec2 half = piece.box.half_extents(), middle = in_park(park[part], piece.box.center());
            for (int quarter = 0; quarter < turns; quarter += turns / 4) {
                const bool lengthwise = quarter % (turns / 2) == 0;
                Line line{part,
                          lines_.size(),
                          middle,
                          heading((park[part].turn + quarter) % turns),
                          lengthwise ? half.x : half.y,
                          lengthwise ? half.y : half.x};
                const float edge = height_at(scene, line.at(-line.half_length - edge_reach, 0));
                for (const float run_up : run_ups)
                    if (const Vec2 start = line.at(-line.half_length - run_up, 0);
                        level(start) && edge - height_at(scene, start) < highest_climb) {
                        line.run_ups.push_back(run_up);
                        line.region = nearest_level(start)->region;
                    }
                const float step = step_up(scene, line);
                line.hop = step > rolls_over;
                if (!line.run_ups.empty() && step < highest_hop)
                    lines_.push_back(std::move(line));
            }
        }
    }
}

const Lines::LevelPlace *Lines::nearest_level(Vec2 place) const {
    if (level_.empty())
        return nullptr;
    return &*std::ranges::min_element(
        level_, {}, [place](const LevelPlace &level) { return kinetra::distance(level.place, place); });
}

bool Lines::level(Vec2 place) const {
    const Vec2 at = on_grid(place);
    return grid_.clear(at, at, {Line::elbow_room, Line::elbow_room});
}

std::optional<std::uint32_t> Lines::region(Vec2 place) const {
    const auto *near = nearest_level(place);
    return near ? std::optional(near->region) : std::nullopt;
}

std::vector<Vec2> Lines::route(Vec2 from, Vec2 to) const {
    const auto *near = level(from) ? nullptr : nearest_level(from);
    const Vec2 start = near ? near->place : from;
    const Vec2 first = on_grid(start), last = on_grid(to);
    if (!level(to))
        return {};
    const float longest = kinetra::distance(first, last) * detour + room_to_turn;
    int looked = 0;
    const auto worth_a_look = [&](int cell) {
        const Vec2 at = grid_.center(cell);
        return ++looked <= most_looked &&
               kinetra::distance(first, at) + kinetra::distance(at, last) <= longest;
    };
    const int goal = grid_.cell(last);
    auto found = grid_.search(first, [goal](int cell) { return cell == goal; }, worth_a_look,
                              {Line::elbow_room, Line::elbow_room});
    if (!found.empty())
        found.back() = last;
    if (near && !found.empty())
        found.insert(found.begin(), on_grid(start));
    for (Vec2 &corner : found)
        corner += origin_;
    return found;
}

Vec2 Lines::ahead(Vec2 place, std::vector<Vec2> &route, float sight) const {
    if (route.empty())
        return place;
    for (Vec2 &corner : route)
        corner -= origin_;
    const Vec2 target =
        kinetra::route_target(on_grid(place), route, grid_,
                              {.lookahead = sight, .half_extents = {Line::elbow_room, Line::elbow_room}});
    for (Vec2 &corner : route)
        corner += origin_;
    return origin_ + target;
}

std::optional<Vec2> Lines::resting_place(Vec2 near, float reach, std::mt19937 &random) const {
    const auto here = region(near);
    std::vector<Vec2> places;
    for (const auto &level : level_)
        if (level.region == here && level.up >= flat_enough && kinetra::distance(level.place, near) <= reach)
            places.push_back(level.place);
    if (places.empty())
        return std::nullopt;
    return places[static_cast<std::size_t>(kinetra::uniform_index(random, static_cast<int>(places.size())))];
}

std::vector<Spot> Lines::starts(std::size_t count, std::mt19937 &random,
                                const std::function<bool(const Spot &)> &stands) const {
    std::vector<Spot> found;
    std::vector<LevelPlace> places;
    std::ranges::copy_if(level_, std::back_inserter(places),
                         [](const LevelPlace &level) { return level.up >= dead_flat; });
    const float cell = grid_.cell_size().x;
    std::map<std::uint32_t, std::size_t> room;
    for (const auto &level : places)
        ++room[level.region];
    for (auto &[region, riders] : room) {
        const float area = static_cast<float>(riders) * cell * cell;
        riders =
            region == largest_ || area >= second_floor ? 1 + static_cast<std::size_t>(area / room_each) : 0;
    }
    const auto facing = [&](Vec2 place, float view) -> std::optional<int> {
        const int first = kinetra::uniform_index(random, turns);
        for (int next = 0; next < turns; ++next) {
            const int turn = (first + next) % turns;
            if (grid_.clear(on_grid(place), on_grid(place + heading(turn) * view), {start_room, start_room}))
                return turn;
        }
        return std::nullopt;
    };
    for (const float view : start_views)
        for (int i = 0; i < start_tries && found.size() < count && !places.empty(); ++i) {
            const auto &[place, region, up] = places[static_cast<std::size_t>(
                kinetra::uniform_index(random, static_cast<int>(places.size())))];
            if (room[region] == 0 || std::ranges::any_of(found, [&place](const Spot &other) {
                    return kinetra::distance(other.place, place) < start_spacing;
                }))
                continue;
            if (const auto turn = facing(place, view); turn && stands({place, *turn})) {
                found.push_back({place, *turn});
                --room[region];
            }
        }
    return found;
}

}
