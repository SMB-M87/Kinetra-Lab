#pragma once

#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>
#include <cstdint>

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
/// trying at a camp, or learns it in the light of a fire of its own tribe. It dies with its
/// last knower.
enum class Craft : std::uint8_t { fire = 1 };

/// Pieces of material a creature carries at most, of both kinds together.
inline constexpr int carry_limit = 2;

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
};

/// What a chronicle keeps of a settling world.
enum class EventKind : std::uint8_t {
    /// A tribe founded a camp.
    camp_founded,
    /// A creature found fire by trying.
    fire_found,
    /// A fire was lit, and a fire went out for want of wood.
    fire_lit,
    fire_out,
    /// A camp was left: the last grazer of its tribe died.
    camp_left,
};

/// One line of the chronicle: what happened, at which tick, to which tribe.
struct Event {
    std::uint64_t tick{};
    EventKind kind{EventKind::camp_founded};
    std::uint8_t tribe{};
};

} // namespace evo
