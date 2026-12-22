#pragma once

#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace evo {

struct WorldSettings;

inline constexpr std::uint8_t across_know_how = 128;

enum class Ford : std::uint8_t { narrow, wide };
inline constexpr std::array<Ford, 2> fords{Ford::narrow, Ford::wide};

struct River {
    float near_x{}, far_x{};
    std::array<float, 2> ford_low{}, ford_high{};
    kinetra::Aabb stone_ground{};
    kinetra::Aabb bounds{};

    std::array<kinetra::Aabb, 3> walls() const;
    kinetra::Vec2 ford_center(Ford ford) const;
    kinetra::Vec2 ford_beyond(Ford ford, bool to_far) const;
    bool across(kinetra::Vec2 point) const { return point.x > far_x; }
    std::optional<Ford> ford_at(kinetra::Vec2 point) const;
    kinetra::Aabb near_bank() const;
    kinetra::Aabb far_bank() const;
    float shortest(kinetra::Vec2 from, kinetra::Vec2 to) const;
};

River river_of(const WorldSettings &settings);

struct SetOut {
    std::uint64_t tick{};
    float walked{};
    kinetra::Vec2 from{};
    float shortest{};
};

struct Trip {
    std::uint32_t id{}, generation{};
    std::uint8_t tribe{};
    std::uint64_t start_tick{}, end_tick{};
    float walked{}, shortest{};
    Ford ford{Ford::narrow};
    bool knew{};
    std::optional<SetOut> set_out;
    std::uint32_t turns{};
    std::vector<kinetra::Vec2> path;
};

struct Wayfare {
    bool started{};
    std::uint64_t since{};
    float walked{};
    kinetra::Vec2 from{}, last{};
    std::optional<Ford> ford;
    bool stone_across{};
    std::optional<SetOut> set_out;
    std::uint32_t turns{};
    std::vector<kinetra::Vec2> path;
};

inline constexpr std::size_t trip_path_limit = 240;
inline constexpr std::uint64_t trip_path_ticks = 30;
inline constexpr std::size_t trip_paths_per_generation = 8;

}
