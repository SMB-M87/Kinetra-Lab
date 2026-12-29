#include "evo/overlays.h"

#include "evo/relations.h"

#include <kinetra/simulation/point_index.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace evo {
namespace {
std::uint64_t cell_key(kinetra::GridCell cell) {
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(cell.column)) << 32) |
           static_cast<std::uint32_t>(cell.row);
}

kinetra::GridCell key_cell(std::uint64_t key) {
    return {.row = static_cast<std::int32_t>(static_cast<std::uint32_t>(key & 0xffffffffu)),
            .column = static_cast<std::int32_t>(static_cast<std::uint32_t>(key >> 32))};
}

Grid ground_grid(const World &world, kinetra::Aabb area, float cell) {
    return grid_over(area, world.open_terrain() ? area : world.bounds(), cell);
}

template <typename Inside>
Grid marked_grid(const World &world, kinetra::Aabb area, float cell, Inside inside) {
    auto grid = ground_grid(world, area, cell);
    for (std::size_t index = 0; index < grid.size(); ++index)
        if (inside(grid.center(grid.cell(index))))
            grid.values()[index] = 1;
    return grid;
}

kinetra::Aabb whole_cells(kinetra::Vec2 low, kinetra::Vec2 high, float cell) {
    const kinetra::Vec2 half{cell / 2, cell / 2};
    return {kinetra::grid_cell_center(kinetra::grid_cell(low, cell), cell) - half,
            kinetra::grid_cell_center(kinetra::grid_cell(high, cell), cell) + half};
}
}

Grid grid_over(kinetra::Aabb area, kinetra::Aabb bounds, float cell) {
    if (!area.overlaps(bounds))
        return Grid({bounds.min, bounds.min}, cell);
    const kinetra::Vec2 low{std::max(area.min.x, bounds.min.x), std::max(area.min.y, bounds.min.y)};
    const kinetra::Vec2 high{std::min(area.max.x, bounds.max.x), std::min(area.max.y, bounds.max.y)};
    return Grid(whole_cells(low, high, cell), cell);
}

float largest(const Grid &grid) {
    return std::max(0.f, *std::ranges::max_element(grid.values()));
}

float overlay_cell_for(kinetra::Aabb area) {
    float cell = overlay_cell;
    const auto cells = [&] {
        const auto low = kinetra::grid_cell(area.min, cell), high = kinetra::grid_cell(area.max, cell);
        return static_cast<std::size_t>(high.row - low.row + 1) *
               static_cast<std::size_t>(high.column - low.column + 1);
    };
    while (cells() > overlay_cell_limit)
        cell *= 2;
    return cell;
}

Grid food_grid(const World &world, kinetra::Aabb area, float cell) {
    auto grid = ground_grid(world, area, cell);
    for (const auto piece : world.food())
        if (const auto at = grid.cell_of(piece))
            grid.at(*at) += 1;
    return grid;
}

Grid light_grid(const World &world, kinetra::Aabb area, float cell) {
    if (std::ranges::none_of(world.camps(), [](const Camp &camp) { return camp.fire; }))
        return ground_grid(world, area, cell);
    return marked_grid(world, area, cell, [&world](kinetra::Vec2 point) { return world.lit(point); });
}

Grid smoke_grid(const World &world, kinetra::Aabb area, float cell) {
    if (std::ranges::none_of(world.camps(), [](const Camp &camp) { return camp.kiln && camp.kiln->working; }))
        return ground_grid(world, area, cell);
    return marked_grid(world, area, cell, [&world](kinetra::Vec2 point) { return world.smoky(point); });
}

Grid density_grid(const World &world, kinetra::Aabb area, float cell) {
    auto grid = ground_grid(world, area, cell);
    for (const auto &creature : world.creatures())
        if (const auto at = grid.cell_of(creature.position))
            grid.at(*at) += 1;
    return grid;
}

std::optional<Grid> richness_grid(const World &world, kinetra::Aabb area, float cell) {
    const auto *ground = world.ground();
    if (!ground || world.settings().ground.mode != GroundMode::on)
        return std::nullopt;
    const float ground_cell = world.settings().ground.cell, inside = -ground_cell / 256;
    const auto land = world.open_terrain() ? area : world.bounds().expanded({inside, inside});
    auto grid = grid_over(area, land, cell);
    const auto soil = world.open_terrain() ? grid.bounds() : whole_cells(land.min, land.max, ground_cell);
    const kinetra::Vec2 half{cell / 2, cell / 2};
    for (std::size_t index = 0; index < grid.size(); ++index) {
        const auto center = grid.center(grid.cell(index));
        if (cell == ground_cell) {
            grid.values()[index] = ground->richness(center);
            continue;
        }
        const kinetra::Vec2 low = center - half, high = center + half;
        grid.values()[index] =
            ground->mean_richness({{std::max(low.x, soil.min.x), std::max(low.y, soil.min.y)},
                                   {std::min(high.x, soil.max.x), std::min(high.y, soil.max.y)}});
    }
    return grid;
}

std::vector<FamilyLink> family_links(const World &world) {
    std::unordered_set<std::uint32_t> living;
    for (const auto &creature : world.creatures())
        living.insert(creature.id);
    std::vector<FamilyLink> links;
    for (const auto &creature : world.creatures())
        for (const auto parent : parents_of(creature))
            if (living.contains(parent))
                links.push_back({parent, creature.id});
    return links;
}

void Walks::observe(const World &world) {
    const auto every =
        static_cast<std::uint64_t>(std::max(1, ticks_per_second(world.settings()) / steps_per_second));
    if (world.ticks() % every != 0)
        return;
    if (steps_.size() == steps)
        steps_.pop_front();
    auto &step = steps_.emplace_back();
    step.reserve(world.creatures().size());
    for (const auto &creature : world.creatures())
        step.emplace_back(creature.id, creature.position);
}

void Walks::forget(std::uint32_t id) {
    for (auto &step : steps_)
        std::erase_if(step, [&](const auto &entry) { return entry.first == id; });
}

std::vector<kinetra::Vec2> Walks::of(std::uint32_t id) const {
    std::vector<kinetra::Vec2> path;
    for (const auto &step : steps_) {
        const auto found =
            std::ranges::lower_bound(step, id, {}, [](const auto &entry) { return entry.first; });
        if (found != step.end() && found->first == id)
            path.push_back(found->second);
    }
    return path;
}

std::vector<HeardCall> heard_calls(const World &world) {
    std::unordered_map<std::uint32_t, const Creature *> by_id;
    for (const auto &creature : world.creatures())
        by_id.emplace(creature.id, &creature);
    std::vector<HeardCall> calls;
    for (const auto &listener : world.creatures()) {
        if (!listener.heard_from)
            continue;
        if (const auto caller = by_id.find(*listener.heard_from); caller != by_id.end())
            calls.push_back({listener.position, caller->second->position, caller->second->tribe, listener.id,
                             caller->second->id});
    }
    return calls;
}

float energy_share(const Creature &creature, const WorldSettings &settings) {
    const float most = most_energy(creature, settings);
    return most > 0 ? std::clamp(creature.energy / most, 0.f, 1.f) : 0.f;
}

void Territory::observe(const World &world) {
    const double now = world.seconds();
    for (const auto &creature : world.creatures())
        if (creature.role == Role::grazer)
            marks_[cell_key(kinetra::grid_cell(creature.position, overlay_cell))] = {now, creature.tribe};
    if (now - pruned_at_ >= 1 || now < pruned_at_) {
        std::erase_if(marks_,
                      [now](const auto &entry) { return now - entry.second.seconds > memory_seconds; });
        pruned_at_ = now;
    }
}

TerritoryGrid Territory::grid(const World &world, kinetra::Aabb area, float cell) const {
    auto freshness = ground_grid(world, area, cell);
    kinetra::CellGrid<std::uint8_t> tribes(freshness.bounds(), cell);
    const double now = world.seconds();
    for (const auto &[key, mark] : marks_) {
        const double age = now - mark.seconds;
        if (age < 0 || age > memory_seconds)
            continue;
        const auto at = freshness.cell_of(kinetra::grid_cell_center(key_cell(key), overlay_cell));
        if (!at)
            continue;
        const auto fresh = static_cast<float>(1 - age / memory_seconds);
        auto &value = freshness.at(*at);
        auto &tribe = tribes.at(*at);
        if (fresh > value || (fresh == value && mark.tribe < tribe)) {
            value = fresh;
            tribe = mark.tribe;
        }
    }
    std::vector<std::uint8_t> shown;
    for (std::size_t index = 0; index < freshness.size(); ++index)
        if (freshness.values()[index] > 0)
            shown.push_back(tribes.values()[index]);
    std::ranges::sort(shown);
    const auto [first, last] = std::ranges::unique(shown);
    shown.erase(first, last);
    return {std::move(freshness), std::move(tribes), std::move(shown)};
}

void Territory::clear() {
    marks_.clear();
    pruned_at_ = 0;
}

float RoadLines::passed(double seconds) const {
    return surveyed_at_ ? static_cast<float>(std::clamp(seconds - *surveyed_at_, 0., 1.)) : 1;
}

std::vector<RoadLine> RoadLines::at(double seconds) const {
    const float share = passed(seconds);
    const auto now = [share](const Step &step) {
        return RoadPoint{.at = kinetra::lerp(step.from.at, step.to.at, share),
                         .wear = kinetra::lerp(step.from.wear, step.to.wear, share),
                         .shown = kinetra::lerp(step.from.shown, step.to.shown, share)};
    };
    std::vector<RoadLine> lines;
    lines.reserve(lines_.size());
    for (const auto &line : lines_) {
        const auto first = lines.size();
        for (const auto &[start, end] : line.pieces) {
            const auto begins = now(start), ends = now(end);
            if (lines.size() == first || lines.back().points.back().at != begins.at) {
                lines.emplace_back().points.reserve(line.pieces.size() + 1);
                lines.back().points.push_back(begins);
            } else if (lines.back().points.back() != begins)
                lines.back().points.push_back(begins);
            lines.back().points.push_back(ends);
        }
        auto &[points, closed] = lines.back();
        closed = line.closed && lines.size() == first + 1 && points.front() == points.back();
        if (closed)
            points.pop_back();
    }
    return lines;
}

void RoadLines::clear() {
    *this = {};
}

std::vector<kinetra::GridValue> RoadLines::ways(const Roads &roads) {
    const auto &squares = roads.state().squares;
    constexpr int side = 2 * squares_around + 1;
    std::array<std::size_t, side> first{};
    const auto around = [&](const RoadSquare &middle) {
        float wear = 0;
        for (int column = 0; column < side; ++column) {
            RoadSquare edge{.column = middle.column + column - squares_around,
                            .row = middle.row - squares_around};
            const auto lowest = edge.place();
            edge.row = middle.row + squares_around;
            const auto highest = edge.place();
            auto &at = first[static_cast<std::size_t>(column)];
            while (at < squares.size() && squares[at].place() < lowest)
                ++at;
            for (auto next = at; next < squares.size() && squares[next].place() <= highest; ++next)
                wear += squares[next].wear;
        }
        return wear / (side * side);
    };
    std::vector<kinetra::GridValue> found;
    std::vector<std::int64_t> places;
    for (const auto &one : squares) {
        if (one.wear < least_wear)
            continue;
        const bool was = std::ranges::binary_search(ways_, one.place());
        if (one.wear < (was ? stays_above : stands_out_above) * around(one))
            continue;
        found.push_back({.cell = {.row = one.row, .column = one.column}, .value = one.wear});
        places.push_back(one.place());
    }
    ways_ = std::move(places);
    return found;
}

std::vector<float> RoadLines::wear_under(const kinetra::RidgeLine &line, const Roads &roads) {
    const auto count = line.points.size();
    std::vector<float> worn, smooth;
    worn.reserve(count);
    for (const auto &point : line.points)
        worn.push_back(roads.worn(point.position));
    for (std::size_t at = 0; at < count; ++at) {
        const auto before = (at + count - 1) % count, after = (at + 1) % count;
        const float back = worn[at == 0 && !line.closed ? after : before],
                    ahead = worn[after == 0 && !line.closed ? before : after];
        smooth.push_back(kinetra::lerp(worn[at], kinetra::lerp(back, ahead, 0.5f), 0.5f));
    }
    return smooth;
}

void RoadLines::observe(const World &world) {
    const auto *roads = world.roads();
    if (!roads || roads->settings().mode != RoadMode::on)
        return;
    const double now = world.seconds();
    const auto second = world.ticks() / static_cast<std::uint64_t>(ticks_per_second(world.settings()));
    const bool first = !surveyed_at_;
    if (!first && second == second_)
        return;
    const float faded = first ? 1 : static_cast<float>((now - *surveyed_at_) / fade_seconds);
    second_ = second;

    struct Drawn {
        RoadPoint start, end;
        bool goes_on{};
    };
    std::vector<Drawn> drawn;
    std::vector<kinetra::Vec2> ends;
    std::vector<std::pair<std::size_t, bool>> runs;
    for (const auto &[points, closed] : at(now)) {
        const auto count = points.size();
        for (std::size_t one = 0; one + (closed ? 0 : 1) < count; ++one) {
            drawn.push_back({points[one], points[(one + 1) % count]});
            ends.push_back(drawn.back().start.at);
            ends.push_back(drawn.back().end.at);
        }
        runs.emplace_back(drawn.size(), closed);
    }
    const float square = roads->settings().square;
    kinetra::PointIndex index(square);
    index.rebuild(ends);
    std::vector<std::size_t> near;
    const auto look_near = [&](kinetra::Vec2 place, float reach) {
        near.clear();
        index.query({place - kinetra::Vec2{reach, reach}, place + kinetra::Vec2{reach, reach}}, near);
    };
    std::vector<bool> renewed(ends.size());
    const auto renew = [&](kinetra::Vec2 place) {
        look_near(place, square);
        for (const auto one : near)
            if (kinetra::distance(ends[one], place) <= square)
                renewed[one] = true;
    };
    const auto known = [&](kinetra::Vec2 start, kinetra::Vec2 end) {
        look_near(start, same_place);
        std::optional<std::size_t> best;
        float strongest = 0, least = 0;
        for (const auto one : near) {
            const auto &piece = drawn[one / 2];
            const float from_start = kinetra::distance(ends[one], start),
                        from_end = kinetra::distance(ends[one ^ 1], end), away = from_start + from_end;
            if (piece.start.shown <= 0 || from_start > same_place || from_end > same_place)
                continue;
            if (!best || std::tuple{-piece.start.shown, away, one} < std::tuple{-strongest, least, *best}) {
                best = one;
                strongest = piece.start.shown;
                least = away;
            }
        }
        return best;
    };

    const auto squares = ways(*roads);
    lines_.clear();
    for (const auto &ridge : kinetra::ridge_lines(squares, {.threshold = least_wear, .cell_size = square})) {
        const auto count = ridge.points.size();
        if (count < 2)
            continue;
        const auto worn = wear_under(ridge, *roads);
        auto &line = lines_.emplace_back(Line{.pieces = {}, .closed = ridge.closed});
        const auto pieces = ridge.closed ? count : count - 1;
        line.pieces.reserve(pieces);
        std::vector<bool> stays(pieces);
        for (std::size_t one = 0; one < pieces; ++one) {
            const auto next = (one + 1) % count;
            const RoadPoint start{.at = ridge.points[one].position, .wear = worn[one]},
                end{.at = ridge.points[next].position, .wear = worn[next]};
            const float strength = first ? 1.f : 0.f;
            RoadPoint from_start{.at = start.at, .wear = start.wear, .shown = strength},
                from_end{.at = end.at, .wear = end.wear, .shown = strength};
            if (const auto same = known(start.at, end.at)) {
                auto &piece = drawn[*same / 2];
                piece.goes_on = stays[one] = true;
                from_start = *same % 2 == 0 ? piece.start : piece.end;
                from_end = *same % 2 == 0 ? piece.end : piece.start;
            }
            if (from_start.shown < 1) {
                renew(start.at);
                renew(end.at);
            }
            const float shown = std::min(1.f, from_start.shown + faded);
            line.pieces.push_back({{from_start, {.at = start.at, .wear = start.wear, .shown = shown}},
                                   {from_end, {.at = end.at, .wear = end.wear, .shown = shown}}});
        }
        for (std::size_t one = 0; one < pieces; ++one) {
            if (!stays[one])
                continue;
            const auto follow = [&](std::size_t other, Step Piece::*its, const RoadPoint &place) {
                if (stays[other])
                    return;
                auto &from = (line.pieces[other].*its).from;
                from.at = place.at;
                from.wear = place.wear;
            };
            if (one > 0 || ridge.closed)
                follow((one + pieces - 1) % pieces, &Piece::end, line.pieces[one].start.from);
            if (one + 1 < pieces || ridge.closed)
                follow((one + 1) % pieces, &Piece::start, line.pieces[one].end.from);
        }
    }

    std::size_t one = 0;
    for (const auto &[stop, closed] : runs) {
        const auto count = stop - one;
        Line leaving;
        const auto leave = [&] {
            if (leaving.pieces.empty())
                return;
            leaving.closed = closed && leaving.pieces.size() == count;
            lines_.push_back(std::exchange(leaving, {}));
        };
        for (; one < stop; ++one) {
            const auto &[start, end, goes_on] = drawn[one];
            if (goes_on || start.shown <= 0) {
                leave();
                continue;
            }
            auto last_start = start, last_end = end;
            if (!renewed[2 * one] || !renewed[2 * one + 1])
                last_start.shown = last_end.shown = std::max(0.f, start.shown - faded);
            leaving.pieces.push_back({{start, last_start}, {end, last_end}});
        }
        leave();
    }
    surveyed_at_ = now;
    ++surveys_;
}

}
