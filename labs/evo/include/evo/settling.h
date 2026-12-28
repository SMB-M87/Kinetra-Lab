#pragma once

#include "evo/regions.h"
#include "evo/river.h"

#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace evo {

enum class Material : std::uint8_t { wood, stone };
inline constexpr std::size_t material_kinds = 2;

struct Loose {
    kinetra::Vec2 position;
    Material kind{Material::wood};
};

enum class Craft : std::uint8_t {
    fire = 1,
    building = 2,
    farming = 4,
    wheel = 8,
    smelting = 16,
    engine = 32,
    mining = 64
};
inline constexpr std::size_t craft_count = 7;
inline constexpr std::array<Craft, craft_count> ladder{Craft::fire,  Craft::building, Craft::farming,
                                                       Craft::wheel, Craft::smelting, Craft::engine,
                                                       Craft::mining};

inline constexpr int carry_limit = 2;
inline constexpr std::size_t hut_limit = 3;

struct Field {
    kinetra::Vec2 center;
    int seeds{};
    float ripe_due{};
};

struct Kiln {
    kinetra::Vec2 center;
    float smelt_due{};
    bool working{};
};

struct Mine {
    kinetra::Vec2 center;
    int remaining{};
    double ready_at{};
};

struct Camp {
    kinetra::Vec2 center;
    std::uint8_t tribe{};
    std::array<int, material_kinds> stock{};
    bool hearth{}, fire{};
    float burn_left{};
    std::uint8_t shows{};
    std::array<kinetra::Vec2, hut_limit> huts{};
    std::size_t hut_count{};
    std::optional<Field> field;
    int carts{};
    std::optional<Kiln> kiln;
    int metal{};
    bool engine{};
    float engine_due{};
    int engine_sowings{};
    std::optional<Mine> mine;
    std::optional<Ford> ford;
    std::uint64_t ford_ticks{};
    std::optional<kinetra::Vec2> store{};
};

enum class EventKind : std::uint8_t {
    camp_founded,
    craft_found,
    fire_lit,
    fire_out,
    built,
    camp_left,
    night_lit,
    night_dark,
    died_in_night,
    crossed,
    reached,
    store_built,
};

struct Event {
    std::uint64_t tick{};
    EventKind kind{EventKind::camp_founded};
    std::uint8_t tribe{};
    Craft craft{Craft::fire};
    Region region{Region::meadow};
};

struct BuiltWords {
    std::string_view verb, thing, article;
};
BuiltWords built_words(Craft craft);
std::string_view craft_words(Craft craft);

}
