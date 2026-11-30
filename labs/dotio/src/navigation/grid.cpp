#include "dotio/navigation/grid.h"
#include "dotio/entities/physics_adapter.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <random>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

namespace dotio {
Grid::Grid() : navigation_({columns * cell_size, rows * cell_size}, {cell_size, cell_size}) {
}

void Grid::set_cell(int row, int column, int value) {
    cells_[row][column] = value;
    ++revision_;
    navigation_.block(row * columns + column, value != 0);
}

void Grid::fill(int value) {
    for (int row = 0; row < rows; ++row)
        for (int column = 0; column < columns; ++column)
            set_cell(row, column, value);
}

kinetra::CollisionGrid Grid::collision_view() const {
    return {{&cells_[0][0], std::size_t(rows * columns)}, rows, columns, cell_size, origin};
}

namespace {
/// The array index of a cell or maze node, which terrain_cell() counts in `int`.
std::size_t slot(int index) {
    return static_cast<std::size_t>(index);
}

/// A value in [0, `range`), drawn as libstdc++'s std::uniform_int_distribution draws it from a
/// 32-bit generator: the high half of `draw * range`, drawing again while the low half falls
/// below the threshold that keeps every value equally likely (Lemire's method).
std::uint32_t bounded(std::mt19937 &random, std::uint32_t range) {
    std::uint64_t product = std::uint64_t{random()} * range;
    auto low = static_cast<std::uint32_t>(product);
    if (low < range) {
        const std::uint32_t threshold = (0u - range) % range;
        while (low < threshold) {
            product = std::uint64_t{random()} * range;
            low = static_cast<std::uint32_t>(product);
        }
    }
    return static_cast<std::uint32_t>(product >> 32);
}

/// Shuffles four values exactly as libstdc++'s std::shuffle does with std::mt19937. The
/// standard leaves std::shuffle's use of the generator open, and libc++ shuffles otherwise, so
/// the districts it carves would differ with Clang's standard library (CI's CLANG64 job,
/// 2026-11-30). libstdc++ swaps the second value with one of the first two, then draws one
/// value in [0, 12) for the last two swaps.
void shuffle_four(std::array<int, 4> &values, std::mt19937 &random) {
    std::swap(values[1], values[bounded(random, 2)]);
    const std::uint32_t pair = bounded(random, 3 * 4);
    std::swap(values[2], values[pair / 4]);
    std::swap(values[3], values[pair % 4]);
}
} // namespace

// Seeded depth-first mazes reproduce the narrow, irregular passages of the original
// hand-authored map. Shared edge ports join independently generated 32-cell districts.
int Grid::terrain_cell(std::uint32_t seed, int row, int column) const {
    constexpr int size = 32;
    const int y = (row % size + size) % size, x = (column % size + size) % size;
    const int dy = (row - y) / size, dx = (column - x) / size;
    using Cells = std::array<int, size * size>;
    auto &cache = terrain_cache_;
    const auto key = std::tuple{seed, dy, dx};
    if (const auto found = cache.find(key); found != cache.end())
        return found->second[slot(y * size + x)];
    if (cache.size() > 128)
        cache.clear();
    Cells cells;
    cells.fill(1);
    std::seed_seq sequence{seed, std::uint32_t(dy), std::uint32_t(dx)};
    std::mt19937 random(sequence);
    struct Node {
        int x, y;
    };
    std::array<Node, 64> nodes;
    for (int i = 0; i < 64; ++i)
        nodes[slot(i)] = {i % 8 * 4 + 1 + int(random() % 3), i / 8 * 4 + 1 + int(random() % 3)};
    const auto carve = [&](int px, int py) { cells[slot(py * size + px)] = 0; };
    // Jittered junctions and independently chosen bends avoid a visible node lattice.
    const auto connect = [&](Node from, Node to) {
        const bool horizontal_first = random() % 2;
        const auto horizontal = [&]() {
            while (from.x != to.x) {
                carve(from.x, from.y);
                from.x += from.x < to.x ? 1 : -1;
            }
        };
        const auto vertical = [&]() {
            while (from.y != to.y) {
                carve(from.x, from.y);
                from.y += from.y < to.y ? 1 : -1;
            }
        };
        if (horizontal_first) {
            horizontal();
            vertical();
        } else {
            vertical();
            horizontal();
        }
        carve(to.x, to.y);
    };
    std::array<bool, 64> visited{};
    std::vector<int> stack{0};
    visited[0] = true;
    carve(nodes[0].x, nodes[0].y);
    while (!stack.empty()) {
        const int current = stack.back(), cx = current % 8, cy = current / 8;
        std::array<int, 4> directions{0, 1, 2, 3};
        shuffle_four(directions, random);
        bool advanced = false;
        for (int direction : directions) {
            const int nx = cx + (direction == 0) - (direction == 1);
            const int ny = cy + (direction == 2) - (direction == 3);
            if (nx < 0 || nx >= 8 || ny < 0 || ny >= 8 || visited[slot(ny * 8 + nx)])
                continue;
            connect(nodes[slot(current)], nodes[slot(ny * 8 + nx)]);
            visited[slot(ny * 8 + nx)] = true;
            stack.push_back(ny * 8 + nx);
            advanced = true;
            break;
        }
        if (!advanced)
            stack.pop_back();
    }
    // Braid the spanning tree so most junctions offer alternative routes.
    for (int i = 0; i < 64; ++i) {
        if (i % 8 < 7 && random() % 100 < 65)
            connect(nodes[slot(i)], nodes[slot(i + 1)]);
        if (i / 8 < 7 && random() % 100 < 65)
            connect(nodes[slot(i)], nodes[slot(i + 8)]);
        if (random() % 4 == 0) {
            const int width = 1 + int(random() % 2), height = 1 + int(random() % 2);
            for (int ry = std::max(1, nodes[slot(i)].y - height);
                 ry <= std::min(30, nodes[slot(i)].y + height); ++ry)
                for (int rx = std::max(1, nodes[slot(i)].x - width);
                     rx <= std::min(30, nodes[slot(i)].x + width); ++rx)
                    carve(rx, ry);
        }
    }
    // Both sides seed an edge identically; multiple varied ports join adjacent districts.
    for (int edge = 0; edge < 4; ++edge) {
        const bool horizontal = edge < 2;
        std::seed_seq edge_seed{seed, std::uint32_t(dy + (edge == 1)), std::uint32_t(dx + (edge == 3)),
                                std::uint32_t(horizontal)};
        std::mt19937 edge_random(edge_seed);
        for (int section = 0; section < 4; ++section) {
            const int port = section * 8 + 1 + int(edge_random() % 6);
            const int node =
                horizontal ? (edge == 0 ? 0 : 56) + port / 4 : (port / 4) * 8 + (edge == 2 ? 0 : 7);
            connect(nodes[slot(node)],
                    horizontal ? Node{port, edge == 0 ? 0 : 31} : Node{edge == 2 ? 0 : 31, port});
        }
    }
    // Connect the launch clearing to the generated network.
    if (dy == 2 && dx == 2) {
        connect(nodes[36], {18, 18});
        for (int ry = 15; ry <= 18; ++ry)
            for (int rx = 15; rx <= 18; ++rx)
                carve(rx, ry);
    }
    const int result = cells[slot(y * size + x)];
    cache.emplace(key, cells);
    return result;
}

void Grid::generate(std::uint32_t seed, int offset_row, int offset_column) {
    for (int row = 0; row < rows; ++row)
        for (int column = 0; column < columns; ++column)
            set_cell(row, column, terrain_cell(seed, row + offset_row, column + offset_column));
}

void Grid::handle_grid_collision(dotio::PhysicsObject &object) const {
    auto body = dotio::physics_body(object);
    kinetra::collide_grid(body, collision_view());
    dotio::apply_body(object, body);
}

bool Grid::segment_intersects_circle(const kinetra::Segment &segment, const kinetra::Vec2 center,
                                     const float radius) {
    kinetra::Vec2 hit;
    return segment_circle_intersection(segment, center, radius, hit) & 1;
}

uint8_t Grid::segment_circle_intersection(const kinetra::Segment &segment, const kinetra::Vec2 center,
                                          const float radius, kinetra::Vec2 &intersection) {
    const auto start = segment.start, end = segment.end;
    const uint8_t flags = (kinetra::length(start - center) <= radius ? 2 : 0) |
                          (kinetra::length(end - center) <= radius ? 4 : 0);
    if (const auto fraction = kinetra::segment_circle(start, end, center, radius)) {
        intersection = start + (end - start) * *fraction;
        return flags | 1;
    }
    return flags;
}

bool Grid::is_intersecting_any_cell(kinetra::Segment segment, kinetra::Vec2 &intersection) const {
    if (const auto fraction = kinetra::segment_grid(segment.start, segment.end, collision_view())) {
        intersection = segment.start + (segment.end - segment.start) * *fraction;
        return true;
    }
    return false;
}

dotio::math::GridEntry Grid::generate_grid_entry(dotio::math::GridEntry around, std::mt19937 &random) const {
    const int center_row = std::clamp(around.row, 0, rows - 1);
    const int center_col = std::clamp(around.column, 0, columns - 1);
    std::vector<dotio::math::GridEntry> candidates;
    // Enumerate once: unlike rejection sampling, sealed neighborhoods cannot hang.
    for (int row = std::max(0, center_row - 5); row <= std::min(rows - 1, center_row + 5); ++row)
        for (int col = std::max(0, center_col - 5); col <= std::min(columns - 1, center_col + 5); ++col)
            if (!cells_[row][col])
                candidates.push_back({row, col});
    if (candidates.empty())
        throw std::runtime_error("No free Dotio wander cell in the local neighborhood");
    return candidates[std::size_t(kinetra::uniform_index(random, int(candidates.size())))];
}

kinetra::Vec2 Grid::generate_position(std::mt19937 &random) const {
    // Rows and columns from 3 to 152, both included, as the original game chose them.
    constexpr int margin = 3;
    constexpr int choices = rows - 2 * margin + 1;
    int row, column;
    do {
        row = margin + kinetra::uniform_index(random, choices);
        column = margin + kinetra::uniform_index(random, choices);
    } while (cells_[row][column] != 0);
    float pos_x = static_cast<float>(column) * dotio::Grid::cell_size + (dotio::Grid::cell_size * 0.5f);
    float pos_y = static_cast<float>(row) * dotio::Grid::cell_size + (dotio::Grid::cell_size * 0.5f);
    return {pos_x, pos_y};
}
} // namespace dotio