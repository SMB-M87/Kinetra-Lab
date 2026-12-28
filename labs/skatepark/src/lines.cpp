#include "skatepark/lines.h"

#include <kinetra/simulation/clusters.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <map>
#include <ranges>

namespace skatepark {
namespace {

using kinetra::Vec2;

constexpr float finest_cell = 0.4f, coarser = 1.25f, most_cells = 40000;
constexpr float above_everything = 100, feeler_radius = 0.25f;
constexpr float steepest = 0.8f, flat_enough = 0.98f, dead_flat = 0.99999f, bend_allowed = 0.07f;
constexpr float edge_reach = 0.15f, rolls_over = 0.12f, highest_climb = 0.9f, highest_hop = 0.65f,
                uphill = 0.2f;
constexpr float room_each = 40, second_floor = 100, start_spacing = 3;
constexpr std::array start_views{8.f, 5.f, 3.f};
constexpr float start_room = 0.8f;
constexpr int start_tries = 200, wide_berth = 3;
constexpr float berth_weight = 0.1f;
constexpr float neighbour_reach = 1.1f;
constexpr float shortest_way_out = 1.9f, longest_way_out = 5, straight_enough = 0.7f;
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
    level_at_.assign(static_cast<std::size_t>(count), -1);
    for (const int cell : open)
        if (const Vec2 place = origin_ + grid_.center(cell); level(place)) {
            level_at_[static_cast<std::size_t>(cell)] = static_cast<int>(places.size());
            places.push_back(place);
            ups.push_back(at(cell).up);
        }
    if (places.empty())
        return;
    const auto regions = kinetra::proximity_clusters(places, grid_.cell_size().x * neighbour_reach);
    for (std::size_t i = 0; i < places.size(); ++i)
        level_.push_back({places[i], regions.labels[i], ups[i]});
}

void Lines::find_lines(const Park &park, const kinetra::SolidScene &scene) {
    const float beside = grid_.cell_size().x * neighbour_reach;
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
                for (const float run_up : run_ups) {
                    const Vec2 start = line.at(-line.half_length - run_up, 0);
                    const auto *near = nearest_level(start);
                    const float climb = edge - height_at(scene, start);
                    if (!near || !level(start) || kinetra::distance(near->place, start) > beside ||
                        climb >= highest_climb)
                        continue;
                    if (line.run_ups.empty()) {
                        line.region = near->region;
                        line.uphill = climb > uphill * run_up;
                    }
                    if (near->region == line.region)
                        line.run_ups.push_back(run_up);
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
    if (const int cell = grid_.cell(on_grid(place)); cell >= 0)
        if (const int at = level_at_[static_cast<std::size_t>(cell)]; at >= 0)
            return level_[static_cast<std::size_t>(at)].region;
    const auto *near = nearest_level(place);
    return near ? std::optional(near->region) : std::nullopt;
}

bool Lines::any_from(Vec2 place) const {
    return std::ranges::any_of(lines_,
                               [region = region(place)](const Line &line) { return line.region == region; });
}

std::vector<Vec2> Lines::route(Vec2 from, Vec2 to) const {
    const auto *near = level(from) ? nullptr : nearest_level(from);
    const Vec2 start = near ? near->place : from;
    if (!level(to) || region(start) != region(to))
        return {};
    auto found = grid_.path(on_grid(start), on_grid(to), {Line::elbow_room, Line::elbow_room});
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

std::vector<Vec2> Lines::resting_places(Vec2 near, float reach) const {
    const auto here = region(near);
    std::vector<Vec2> places;
    for (const auto &level : level_)
        if (level.region == here && level.up >= flat_enough && kinetra::distance(level.place, near) <= reach)
            places.push_back(level.place);
    return places;
}

std::vector<Vec2> Lines::straight_on(Vec2 from, Vec2 way) const {
    std::vector<Vec2> goals;
    if (!level(from))
        return goals;
    const Vec2 start = on_grid(from), elbows{Line::elbow_room, Line::elbow_room};
    for (const auto &there : level_) {
        const float far = kinetra::distance(from, there.place);
        if (there.up >= flat_enough && far >= shortest_way_out && far <= longest_way_out &&
            std::abs(kinetra::dot(there.place - from, way)) >= straight_enough * far &&
            grid_.clear(start, on_grid(there.place), elbows))
            goals.push_back(there.place);
    }
    return goals;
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
    const std::size_t largest = room.empty() ? 0 : std::ranges::max(room | std::views::values);
    for (auto &[region, riders] : room) {
        const float area = static_cast<float>(riders) * cell * cell;
        riders =
            riders == largest || area >= second_floor ? 1 + static_cast<std::size_t>(area / room_each) : 0;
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
