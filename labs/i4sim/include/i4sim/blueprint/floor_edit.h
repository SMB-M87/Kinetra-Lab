#pragma once
#include "i4sim/blueprint/blueprint.h"

#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace i4sim {
enum class PieceKind {
    station,
    mover,
    wall,
};
struct Piece {
    PieceKind kind{};
    std::size_t index{};
    bool operator==(const Piece &) const = default;
};
enum class EditRefusal {
    no_such_piece,
    outside_floor,
    cell_occupied,
    station_stop,
    too_large_for_cell,
    no_free_side,
    not_a_station,
    floor_size,
    cell_size,
    too_many_units,
};
struct Edit {
    Blueprint floor;
    std::optional<Piece> piece;
    std::vector<std::string> removed;
};
using EditResult = std::variant<Edit, EditRefusal>;

inline constexpr int most_floor_cells = 10000;
inline constexpr float shortest_cell_side = 1;

EditResult open_floor(const Blueprint &blueprint);
Blueprint starting_floor(std::string name);

std::optional<int> floor_cell(const Blueprint &floor, Vec2 position);
std::vector<Piece> pieces_in(const Blueprint &floor, int cell);
std::vector<Piece> pieces_at(const Blueprint &floor, Vec2 position);
const std::string &piece_id(const Blueprint &floor, Piece piece);

EditResult place_unit(const Blueprint &floor, Model model, int cell);
EditResult place_wall(const Blueprint &floor, int cell);
EditResult move_piece(const Blueprint &floor, Piece piece, int cell);
EditResult copy_piece(const Blueprint &floor, Piece piece, int cell);
EditResult turn_station(const Blueprint &floor, Piece piece);
EditResult delete_piece(const Blueprint &floor, Piece piece);
EditResult resize_floor(const Blueprint &floor, int columns, int rows);
}
