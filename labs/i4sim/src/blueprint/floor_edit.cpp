#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/simulation/detail/floor_plan.h"

#include <kinetra/simulation/collision_grid.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/weighted_grid.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <set>
#include <stdexcept>
#include <utility>

namespace i4sim {
namespace {
using detail::FloorPlan;
using kinetra::Aabb;
using kinetra::WeightedGrid;

constexpr float touching_slack_mm = 0.5f;
constexpr std::array<Vec2, 4> sides{{{0, 1}, {-1, 0}, {0, -1}, {1, 0}}};

bool station_model(Model model) {
    return model >= Model::kuka;
}
WeightedGrid grid_of(const Blueprint &floor) {
    return {floor.dimension, floor.cell_size};
}
int cell_count(const WeightedGrid &grid) {
    return grid.width() * grid.height();
}
bool has_cell(const WeightedGrid &grid, int cell) {
    return cell >= 0 && cell < cell_count(grid);
}
Aabb cell_box(const WeightedGrid &grid, int cell) {
    const Vec2 center = grid.center(cell);
    return {center - grid.cell_size() / 2, center + grid.cell_size() / 2};
}
bool overlap(Aabb a, Aabb b) {
    return a.expanded({-touching_slack_mm, -touching_slack_mm}).overlaps(b);
}
Aabb mover_box(const MoverDefinition &mover) {
    return {mover.position, mover.position + mover_spec(mover.model).dimension};
}
Aabb wall_box(const Zone &zone) {
    return {zone.position, zone.position + zone.dimension};
}
Vec2 stop_size(const Blueprint &floor) {
    return {floor.mover_max_extent, floor.mover_max_extent};
}
Aabb stop_box(const Blueprint &floor, const ProducerDefinition &station) {
    return {station.processing_position, station.processing_position + stop_size(floor)};
}
float held_on_side(float corner, float size, float length) {
    corner = std::min(corner, length - size);
    while (corner > 0 && corner + size > length)
        corner = std::nextafter(corner, 0.f);
    return corner;
}
Vec2 held_on_floor(const Blueprint &floor, Vec2 corner, Vec2 size) {
    if (on_floor(floor, corner, size))
        return corner;
    return {held_on_side(corner.x, size.x, floor.dimension.x),
            held_on_side(corner.y, size.y, floor.dimension.y)};
}
Vec2 wall_corner(const Blueprint &floor, const WeightedGrid &grid, int cell) {
    return held_on_floor(floor, cell_box(grid, cell).min, floor.cell_size);
}
void keep_on_floor(Blueprint &floor, Vec2 position, Vec2 size) {
    if (on_floor(floor, position, size))
        return;
    const Vec2 far_corner = position + size;
    floor.dimension = {std::max(floor.dimension.x, far_corner.x), std::max(floor.dimension.y, far_corner.y)};
}
bool fits(Vec2 size, Vec2 cell) {
    return size.x <= cell.x && size.y <= cell.y;
}
Vec2 centered(const WeightedGrid &grid, int cell, Vec2 size) {
    return grid.center(cell) - size / 2;
}
int beside(const WeightedGrid &grid, int cell, Vec2 side) {
    const Vec2 size = grid.cell_size();
    return grid.cell(grid.center(cell) + Vec2{side.x * size.x, side.y * size.y});
}

bool exists(const Blueprint &floor, Piece piece) {
    switch (piece.kind) {
    case PieceKind::station:
        return piece.index < floor.producers.size();
    case PieceKind::mover:
        return piece.index < floor.movers.size();
    case PieceKind::wall:
        return piece.index < floor.zones.size();
    }
    return false;
}
template <class T> void erase_at(std::vector<T> &items, std::size_t index) {
    items.erase(items.begin() + std::ptrdiff_t(index));
}
template <class T> void insert_at(std::vector<T> &items, std::size_t index, T item) {
    items.insert(items.begin() + std::ptrdiff_t(index), std::move(item));
}
Blueprint without(Blueprint floor, Piece piece) {
    switch (piece.kind) {
    case PieceKind::station:
        erase_at(floor.producers, piece.index);
        break;
    case PieceKind::mover:
        erase_at(floor.movers, piece.index);
        break;
    case PieceKind::wall:
        erase_at(floor.zones, piece.index);
        break;
    }
    return floor;
}

std::string next_id(const Blueprint &floor, const std::string &prefix) {
    std::set<std::string> used;
    for (const auto &mover : floor.movers)
        used.insert(mover.id);
    for (const auto &station : floor.producers)
        used.insert(station.id);
    for (const auto &zone : floor.zones)
        used.insert(zone.id);
    for (std::size_t number = 1;; ++number)
        if (auto id = prefix + "_" + std::to_string(number); !used.contains(id))
            return id;
}

std::optional<EditRefusal> refused(const Blueprint &floor, const FloorPlan &plan, int cell) {
    const auto &grid = plan.grid();
    if (!has_cell(grid, cell))
        return EditRefusal::outside_floor;
    if (grid.blocked(cell) || !pieces_in(floor, cell).empty())
        return EditRefusal::cell_occupied;
    if (!plan.processing_clear(cell_box(grid, cell).expanded({-touching_slack_mm, -touching_slack_mm})))
        return EditRefusal::station_stop;
    return std::nullopt;
}

std::vector<int> blocked_cells(const Blueprint &blueprint) {
    const FloorPlan plan(blueprint);
    std::vector<int> cells;
    for (int cell = 0; cell < cell_count(plan.grid()); ++cell)
        if (plan.grid().blocked(cell))
            cells.push_back(cell);
    return cells;
}
std::optional<EditRefusal> station_refused(const Blueprint &others, const FloorPlan &plan,
                                           const ProducerDefinition &station) {
    auto alone = others;
    alone.movers.clear();
    alone.zones.clear();
    alone.producers = {station};
    for (const int cell : blocked_cells(alone))
        if (const auto refusal = refused(others, plan, cell))
            return refusal;
    return std::nullopt;
}
std::optional<EditRefusal> newly_covered(const Blueprint &before, const Blueprint &after) {
    const FloorPlan old_plan(before), new_plan(after);
    const auto &was = old_plan.grid(), &now = new_plan.grid();
    std::vector<Aabb> covered;
    for (int cell = 0; cell < cell_count(now); ++cell)
        if (now.blocked(cell) && !was.blocked(was.cell(now.center(cell))))
            covered.push_back(cell_box(now, cell));
    const auto reaches_in = [&covered](Aabb body) {
        return std::ranges::any_of(covered, [body](Aabb cell) { return overlap(cell, body); });
    };
    if (std::ranges::any_of(after.movers, reaches_in, mover_box))
        return EditRefusal::cell_occupied;
    if (std::ranges::any_of(after.producers, [&](const ProducerDefinition &station) {
            return reaches_in(stop_box(after, station));
        }))
        return EditRefusal::station_stop;
    return std::nullopt;
}
EditResult unless_covered(const Blueprint &before, EditResult result) {
    if (const auto *edit = std::get_if<Edit>(&result))
        if (const auto refusal = newly_covered(before, edit->floor))
            return *refusal;
    return result;
}

std::optional<std::size_t> stop_side(const Blueprint &floor, const ProducerDefinition &station) {
    const auto grid = grid_of(floor);
    const int cell = grid.cell(station.position), stop = grid.cell(stop_box(floor, station).center());
    if (cell < 0 || stop < 0)
        return std::nullopt;
    for (std::size_t side = 0; side < sides.size(); ++side)
        if (beside(grid, cell, sides[side]) == stop)
            return side;
    return std::nullopt;
}

struct SideSearch {
    std::size_t first{};
    std::size_t count{sides.size()};
};
bool stop_beside(const Blueprint &others, ProducerDefinition &station, SideSearch search) {
    auto standing = others;
    standing.producers.push_back(station);
    const FloorPlan plan(others), blocked(standing);
    const auto &grid = plan.grid();
    const int cell = grid.cell(station.position);
    for (std::size_t turn = 0; turn < search.count; ++turn) {
        const int stop = beside(grid, cell, sides[(search.first + turn) % sides.size()]);
        if (refused(others, plan, stop) || blocked.grid().blocked(stop))
            continue;
        const Vec2 size = stop_size(others);
        station.processing_position = held_on_floor(others, centered(grid, stop, size), size);
        return true;
    }
    return false;
}

EditResult put_station(const Blueprint &others, ProducerDefinition station, int cell, std::size_t index,
                       std::size_t first_side) {
    const FloorPlan plan(others);
    if (const auto refusal = refused(others, plan, cell))
        return *refusal;
    if (!fits(stop_size(others), others.cell_size))
        return EditRefusal::too_large_for_cell;
    station.position = plan.grid().center(cell);
    if (const auto refusal = station_refused(others, plan, station))
        return *refusal;
    if (!stop_beside(others, station, {first_side}))
        return EditRefusal::no_free_side;
    auto floor = others;
    insert_at(floor.producers, index, std::move(station));
    return Edit{std::move(floor), Piece{PieceKind::station, index}, {}};
}
EditResult put_mover(const Blueprint &others, MoverDefinition mover, int cell, std::size_t index) {
    const FloorPlan plan(others);
    if (const auto refusal = refused(others, plan, cell))
        return *refusal;
    const Vec2 size = mover_spec(mover.model).dimension;
    if (!fits(size, others.cell_size))
        return EditRefusal::too_large_for_cell;
    mover.position = held_on_floor(others, centered(plan.grid(), cell, size), size);
    auto floor = others;
    insert_at(floor.movers, index, std::move(mover));
    return Edit{std::move(floor), Piece{PieceKind::mover, index}, {}};
}
void add_wall(Blueprint &floor, std::size_t index, std::string id, const WeightedGrid &grid, int cell) {
    insert_at(floor.zones, index, Zone{std::move(id), wall_corner(floor, grid, cell), floor.cell_size});
}
EditResult put_wall(const Blueprint &others, std::string id, int cell, std::size_t index) {
    const FloorPlan plan(others);
    if (const auto refusal = refused(others, plan, cell))
        return *refusal;
    auto floor = others;
    add_wall(floor, index, std::move(id), plan.grid(), cell);
    return Edit{std::move(floor), Piece{PieceKind::wall, index}, {}};
}

std::vector<int> wall_cells(const Blueprint &blueprint) {
    auto walls = blueprint;
    walls.producers.clear();
    return blocked_cells(walls);
}
bool walls_per_cell(const Blueprint &blueprint) {
    const auto grid = grid_of(blueprint);
    std::set<int> cells;
    std::set<std::string> ids;
    return std::ranges::all_of(blueprint.zones, [&](const Zone &zone) {
        const int cell = grid.cell(zone.position + zone.dimension / 2);
        return cell >= 0 && zone.position == wall_corner(blueprint, grid, cell) &&
               zone.dimension == blueprint.cell_size && cells.insert(cell).second &&
               ids.insert(zone.id).second;
    });
}

template <class T, class Keep>
void keep_only(std::vector<T> &items, std::vector<std::string> &removed, const Keep &keep) {
    std::vector<T> kept;
    for (auto &item : items)
        if (keep(item))
            kept.push_back(std::move(item));
        else
            removed.push_back(std::move(item.id));
    items = std::move(kept);
}

EditResult moved(const Blueprint &floor, Piece piece, int cell) {
    const auto others = without(floor, piece);
    switch (piece.kind) {
    case PieceKind::station:
        return put_station(others, floor.producers[piece.index], cell, piece.index,
                           stop_side(floor, floor.producers[piece.index]).value_or(0));
    case PieceKind::mover:
        return put_mover(others, floor.movers[piece.index], cell, piece.index);
    case PieceKind::wall:
        break;
    }
    return put_wall(others, floor.zones[piece.index].id, cell, piece.index);
}
}

EditResult open_floor(const Blueprint &blueprint) {
    check_blueprint(blueprint);
    const auto grid = grid_of(blueprint);
    if (cell_count(grid) > most_floor_cells)
        return EditRefusal::floor_size;
    if (std::min(blueprint.cell_size.x, blueprint.cell_size.y) < shortest_cell_side)
        return EditRefusal::cell_size;
    Edit opened{blueprint, {}, {}};
    if (walls_per_cell(blueprint))
        return opened;
    opened.floor.zones.clear();
    for (const int cell : wall_cells(blueprint))
        add_wall(opened.floor, opened.floor.zones.size(),
                 "wall_" + std::to_string(opened.floor.zones.size() + 1), grid, cell);
    return opened;
}

Blueprint starting_floor(std::string name) {
    Blueprint floor;
    floor.name = std::move(name);
    floor.time_cap = 18000;
    floor.cell_size = {240, 240};
    floor.dimension = {1680, 1200};
    floor.mover_max_extent = 235;
    floor.producer_max_queue = 2;
    const auto keep = [&floor](EditResult result) {
        auto edit = std::get<Edit>(std::move(result));
        floor = std::move(edit.floor);
        return edit.piece.value();
    };
    const auto add = [&](Model model, Vec2 position) {
        return keep(place_unit(floor, model, floor_cell(floor, position).value()));
    };
    add(Model::kuka, {360, 120});
    add(Model::staubli, {1320, 120});
    keep(turn_station(floor, add(Model::viper, {1320, 1080})));
    keep(turn_station(floor, add(Model::manuel, {360, 1080})));
    for (const float x : {600.f, 840.f, 1080.f})
        add(Model::apm4220, {x, 600});
    check_blueprint(floor);
    return floor;
}

std::optional<int> floor_cell(const Blueprint &floor, Vec2 position) {
    const int cell = grid_of(floor).cell(position);
    return cell < 0 ? std::nullopt : std::optional{cell};
}

std::vector<Piece> pieces_in(const Blueprint &floor, int cell) {
    const auto grid = grid_of(floor);
    if (!has_cell(grid, cell))
        return {};
    const Aabb box = cell_box(grid, cell);
    std::vector<Piece> pieces;
    const auto add = [&](PieceKind kind, std::size_t index, Aabb piece) {
        if (overlap(box, piece))
            pieces.push_back({kind, index});
    };
    for (std::size_t i = 0; i < floor.producers.size(); ++i)
        if (grid.cell(floor.producers[i].position) == cell)
            pieces.push_back({PieceKind::station, i});
    for (std::size_t i = 0; i < floor.movers.size(); ++i)
        add(PieceKind::mover, i, mover_box(floor.movers[i]));
    for (std::size_t i = 0; i < floor.zones.size(); ++i)
        add(PieceKind::wall, i, wall_box(floor.zones[i]));
    std::ranges::stable_partition(pieces, [&](Piece piece) {
        return piece.kind != PieceKind::mover ||
               grid.cell(mover_box(floor.movers[piece.index]).center()) == cell;
    });
    return pieces;
}

std::vector<Piece> pieces_at(const Blueprint &floor, Vec2 position) {
    const auto cell = floor_cell(floor, position);
    auto pieces = cell ? pieces_in(floor, *cell) : std::vector<Piece>{};
    const auto mover = [](Piece piece) { return piece.kind == PieceKind::mover; };
    const auto under = [&](Piece piece) {
        return mover(piece) && mover_box(floor.movers[piece.index]).overlaps({position, position});
    };
    if (std::ranges::any_of(pieces, under))
        std::erase_if(pieces, [&](Piece piece) { return mover(piece) && !under(piece); });
    return pieces;
}

const std::string &piece_id(const Blueprint &floor, Piece piece) {
    switch (piece.kind) {
    case PieceKind::station:
        return floor.producers.at(piece.index).id;
    case PieceKind::mover:
        return floor.movers.at(piece.index).id;
    case PieceKind::wall:
        return floor.zones.at(piece.index).id;
    }
    throw std::invalid_argument("Unknown kind of piece");
}

EditResult place_unit(const Blueprint &floor, Model model, int cell) {
    const auto id = next_id(floor, model_name(model));
    if (station_model(model)) {
        if (floor.producers.size() >= most_units)
            return EditRefusal::too_many_units;
        return put_station(floor, {id, model, {}, {}, model == Model::manuel}, cell, floor.producers.size(),
                           0);
    }
    if (floor.movers.size() >= most_units)
        return EditRefusal::too_many_units;
    return put_mover(floor, {id, model, {}}, cell, floor.movers.size());
}
EditResult place_wall(const Blueprint &floor, int cell) {
    if (floor.zones.size() >= most_units)
        return EditRefusal::too_many_units;
    return put_wall(floor, next_id(floor, "wall"), cell, floor.zones.size());
}

EditResult move_piece(const Blueprint &floor, Piece piece, int cell) {
    if (!exists(floor, piece))
        return EditRefusal::no_such_piece;
    return unless_covered(floor, moved(floor, piece, cell));
}

EditResult copy_piece(const Blueprint &floor, Piece piece, int cell) {
    if (!exists(floor, piece))
        return EditRefusal::no_such_piece;
    switch (piece.kind) {
    case PieceKind::station: {
        if (floor.producers.size() >= most_units)
            return EditRefusal::too_many_units;
        auto station = floor.producers[piece.index];
        station.id = next_id(floor, model_name(station.model));
        const auto side = stop_side(floor, station).value_or(0);
        return put_station(floor, std::move(station), cell, floor.producers.size(), side);
    }
    case PieceKind::mover:
        return place_unit(floor, floor.movers[piece.index].model, cell);
    case PieceKind::wall:
        break;
    }
    return place_wall(floor, cell);
}

EditResult turn_station(const Blueprint &floor, Piece piece) {
    if (!exists(floor, piece))
        return EditRefusal::no_such_piece;
    if (piece.kind != PieceKind::station)
        return EditRefusal::not_a_station;
    auto turned = floor;
    auto &station = turned.producers[piece.index];
    if (!floor_cell(floor, station.position))
        return EditRefusal::outside_floor;
    if (!fits(stop_size(floor), floor.cell_size))
        return EditRefusal::too_large_for_cell;
    const auto side = stop_side(floor, station);
    const SideSearch search = side ? SideSearch{*side + 1, sides.size() - 1} : SideSearch{};
    if (!stop_beside(without(floor, piece), station, search))
        return EditRefusal::no_free_side;
    return Edit{std::move(turned), piece, {}};
}

EditResult delete_piece(const Blueprint &floor, Piece piece) {
    if (!exists(floor, piece))
        return EditRefusal::no_such_piece;
    return unless_covered(floor, Edit{without(floor, piece), {}, {piece_id(floor, piece)}});
}

EditResult resize_floor(const Blueprint &floor, int columns, int rows) {
    if (columns < 1 || rows < 1 || columns > most_floor_cells || rows > most_floor_cells ||
        columns * rows > most_floor_cells)
        return EditRefusal::floor_size;
    Edit resized{floor, {}, {}};
    auto &result = resized.floor;
    const auto before = grid_of(floor);
    if (before.width() == columns && before.height() == rows)
        return resized;
    if (before.width() != columns)
        result.dimension.x = kinetra::grid_length(columns, floor.cell_size.x);
    if (before.height() != rows)
        result.dimension.y = kinetra::grid_length(rows, floor.cell_size.y);
    const auto after = grid_of(result);
    if (after.width() != columns || after.height() != rows)
        return EditRefusal::floor_size;
    keep_on_floor(result, cell_box(after, cell_count(after) - 1).min, result.cell_size);
    keep_only(result.movers, resized.removed, [&](const MoverDefinition &mover) {
        return on_floor(result, mover.position, mover_spec(mover.model).dimension);
    });
    keep_only(result.zones, resized.removed,
              [&](const Zone &zone) { return on_floor(result, zone.position, zone.dimension); });
    keep_only(result.producers, resized.removed, [&](const ProducerDefinition &station) {
        return floor_cell(result, station.position).has_value() ||
               (!floor_cell(floor, station.position) && near_floor(result, station.position));
    });
    for (std::size_t i = 0; i < result.producers.size();) {
        auto &station = result.producers[i];
        const Piece piece{PieceKind::station, i};
        const auto turns = [&] {
            return floor_cell(result, station.position) && fits(stop_size(result), result.cell_size) &&
                   stop_beside(without(result, piece), station, {});
        };
        if (on_floor(result, station.processing_position, stop_size(result)) || turns()) {
            ++i;
            continue;
        }
        resized.removed.push_back(station.id);
        erase_at(result.producers, i);
    }
    return unless_covered(floor, std::move(resized));
}
}
