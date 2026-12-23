#pragma once

#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace skatepark {

enum class PartKind {
    ground,
    terrain,
    platform,
    bowl,
    bank,
    kicker,
    quarter,
    funbox,
    pad,
    ledge,
    down_ledge,
    stairs,
    square_rail,
    round_rail,
    down_rail,
    speed_bump,
    count
};

enum class Surface { asphalt, concrete, metal, wood, grass, sand, count };

enum class Size {
    length,
    width,
    height,
    radius,
    run,
    drop,
    deck,
    deck_width,
    crest,
    crest_radius,
    basin_length,
    basin_width,
    basin_offset,
    steps,
    ledge_length,
    ledge_width,
    ledge_height,
    bench_length,
    bench_width,
    bench_height,
    count
};

std::string_view name(PartKind kind);
std::string_view name(Surface surface);
std::string_view name(Size size);

class Sizes {
  public:
    struct Entry {
        Size size;
        float value;
    };
    Sizes() = default;
    Sizes(std::initializer_list<Entry> entries) {
        for (const auto &entry : entries)
            (*this)[entry.size] = entry.value;
    }
    float &operator[](Size size) { return values_.at(static_cast<std::size_t>(size)); }
    float operator[](Size size) const { return values_.at(static_cast<std::size_t>(size)); }
    friend bool operator==(const Sizes &, const Sizes &) = default;

  private:
    std::array<float, static_cast<std::size_t>(Size::count)> values_{};
};

struct HeightGrid {
    std::vector<float> across, along;
    std::vector<float> heights;
    float at(std::size_t column, std::size_t row) const { return heights.at(row * across.size() + column); }
    friend bool operator==(const HeightGrid &, const HeightGrid &) = default;
};

inline constexpr int turns = 8;
inline constexpr float touching = 0.01f;

struct Part {
    PartKind kind{};
    Surface surface{Surface::concrete};
    kinetra::Vec2 place{};
    float base{};
    int turn{};
    Sizes sizes{};
    HeightGrid grid{};
    friend bool operator==(const Part &, const Part &) = default;
};

struct SizeLimit {
    Size size;
    float minimum, maximum;
};

std::span<const SizeLimit> size_limits(PartKind kind);

std::optional<std::string> size_problem(const Part &part);

float ramp_run(const Part &part);
float top(const Part &part);
kinetra::Aabb extent(const Part &part);
kinetra::Vec2 heading(int turn);
kinetra::Vec2 in_park(const Part &part, kinetra::Vec2 local);
kinetra::Vec2 in_part(const Part &part, kinetra::Vec2 place);
kinetra::ConvexShape outline(const Part &part, const kinetra::Aabb &box);
kinetra::ConvexShape footprint(const Part &part);

struct Piece {
    kinetra::Aabb box;
    float bottom, top;
};

std::vector<Piece> pieces(const Part &part);

struct Place {
    kinetra::ConvexShape footprint;
    float bottom, top;
};

std::vector<Place> places(const Part &part);

}
