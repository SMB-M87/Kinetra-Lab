#pragma once

#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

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
/// carry more. Smelting builds a kiln, which makes metal from stone and wood and smokes. The
/// engine is made of metal and sows the field without a grazer. Mining opens a vein of stone.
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
/// The crafts as a ladder, from the first to find to the last: a creature tries at a craft
/// only once it knows the one before it.
inline constexpr std::array<Craft, craft_count> ladder{Craft::fire,  Craft::building, Craft::farming,
                                                       Craft::wheel, Craft::smelting, Craft::engine,
                                                       Craft::mining};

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

/// A camp's kiln: it makes metal while the camp's fire burns and it has stone and wood.
struct Kiln {
    /// Its center in world coordinates.
    kinetra::Vec2 center;
    /// Seconds of work until its next piece of metal.
    float smelt_due{};
    /// Whether it worked in the last tick, and so smokes: no food grows within
    /// WorldSettings::smoke_reach of it.
    bool working{};
};

/// A finite stone vein opened by a camp. Its workers carry the output by hand or cart.
struct Mine {
    /// The entrance in world coordinates.
    kinetra::Vec2 center;
    /// Unmined pieces of stone.
    int remaining{};
    /// Simulated time in seconds when another piece can be mined.
    double ready_at{};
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
    /// Its kiln, once one is built, and the pieces of metal it made that are not used yet.
    std::optional<Kiln> kiln;
    int metal{};
    /// Whether an engine stands by its field; seconds until its next sowing, and its sowings
    /// since it last wore out a piece of metal.
    bool engine{};
    float engine_due{};
    int engine_sowings{};
    /// The camp's mine, once opened.
    std::optional<Mine> mine;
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
    /// A hut was raised (Event::craft is building), a field laid out (farming), a kiln built
    /// (smelting) or an engine made (engine).
    built,
    /// A camp was left: the last grazer of its tribe died.
    camp_left,
    /// Night fell (NightSettings) on a tribe with a fire burning at one of its camps, or on
    /// one without: then nothing keeps the night's hunters off but a hut.
    night_lit,
    night_dark,
    /// A hunter caught the last grazer of a tribe by night.
    died_in_night,
};

/// One line of the chronicle: what happened, at which tick, to which tribe, and for
/// craft_found and built with which craft.
struct Event {
    std::uint64_t tick{};
    EventKind kind{EventKind::camp_founded};
    std::uint8_t tribe{};
    Craft craft{Craft::fire};
};

/// How the chronicle says that a camp built something with `craft` (EventKind::built): the
/// verb, the thing and its article, as "raised", "hut" and "a". Every craft has its own words,
/// so a craft is never told as another (#1007): fire is "lit a fire", the wheel "made a cart".
struct BuiltWords {
    std::string_view verb, thing, article;
};
BuiltWords built_words(Craft craft);

} // namespace evo
