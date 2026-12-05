#pragma once

#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace evo {

/// What lies loose in a settling world, and what a camp is built from.
enum class Material : std::uint8_t { wood, stone };
inline constexpr std::size_t material_kinds = 2;

/// A loose piece of material on the ground, in world coordinates.
struct Loose {
    kinetra::Vec2 position;
    Material kind{Material::wood};
};

/// What a line of descent can know how to make; each value is one bit of Creature::know_how.
/// Know-how is not in the genes: a creature has it from its parent at birth, finds it by
/// trying at a camp, or learns it in the light of a fire of its own tribe, at a camp where
/// that craft made something. It dies with its last knower.
///
/// Fire keeps hunters off and warms. Building raises huts, which shelter without a fire.
/// Farming lays out a field, where a seed sown becomes food. The wheel makes carts, which
/// carry more.
enum class Craft : std::uint8_t { fire = 1, building = 2, farming = 4, wheel = 8 };
inline constexpr std::size_t craft_count = 4;
/// The crafts as a ladder, from the first to find to the last: a creature tries at a craft
/// only once it knows the one before it.
inline constexpr std::array<Craft, craft_count> ladder{Craft::fire, Craft::building, Craft::farming,
                                                       Craft::wheel};

/// Pieces of material a creature carries at most on foot, of both kinds together; with a
/// cart it carries WorldSettings::cart_load.
inline constexpr int carry_limit = 2;
/// Huts a camp has room for.
inline constexpr std::size_t hut_limit = 3;

/// A camp's field: a round plot of WorldSettings::field_radius where sown seeds ripen.
struct Field {
    /// Its center in world coordinates.
    kinetra::Vec2 center;
    /// Seeds sown and not ripe yet.
    int seeds{};
    /// Seconds until the next seed ripens into a piece of food, while seeds wait.
    float ripe_due{};
};

/// A camp: the place the grazers of one tribe carry material to. Its pile and its hearth lie
/// within WorldSettings::camp_radius of its center.
struct Camp {
    /// Its center in world coordinates.
    kinetra::Vec2 center;
    std::uint8_t tribe{};
    /// Pieces carried in and not used yet, indexed by Material.
    std::array<int, material_kinds> stock{};
    /// Whether its ring of stones is laid, and whether a fire burns in it.
    bool hearth{}, fire{};
    /// Seconds until a burning fire takes its next piece of wood from the stock.
    float burn_left{};
    /// The crafts that made something here, a bit per Craft: what a grazer of the tribe
    /// learns in the light of this camp's fire, besides fire.
    std::uint8_t shows{};
    /// The centers of its huts: the first `hut_count` of `huts`.
    std::array<kinetra::Vec2, hut_limit> huts{};
    std::size_t hut_count{};
    /// Its field, once one is laid out.
    std::optional<Field> field;
    /// Carts that wait here for a grazer to take one.
    int carts{};
};

/// What a chronicle keeps of a settling world.
enum class EventKind : std::uint8_t {
    /// A tribe founded a camp.
    camp_founded,
    /// A creature found Event::craft by trying.
    craft_found,
    /// A fire was lit, and a fire went out for want of wood.
    fire_lit,
    fire_out,
    /// A hut was raised (Event::craft is building) or a field laid out (farming).
    built,
    /// A camp was left: the last grazer of its tribe died.
    camp_left,
};

/// One line of the chronicle: what happened, at which tick, to which tribe, and for
/// craft_found and built with which craft.
struct Event {
    std::uint64_t tick{};
    EventKind kind{EventKind::camp_founded};
    std::uint8_t tribe{};
    Craft craft{Craft::fire};
};

} // namespace evo
