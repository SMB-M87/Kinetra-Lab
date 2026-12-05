#pragma once

#include "evo/brain.h"
#include "evo/crafting.h"
#include "evo/senses.h"

#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <vector>

namespace evo {

/// Terrain for a new world: scattered rocks, or walls with alternating passages.
enum class Habitat { meadow, maze, rift };

/// Separate approaches that must strike the rift gate before it opens.
inline constexpr int rift_hits_to_open = 12;

/// Learning rate for the experience preset in the standalone app and launcher.
inline constexpr float experience_learning_rate = 0.1f;

/// How a creature feeds, which its children inherit: a grazer eats the food that grows, a
/// hunter catches grazers. Both have the same body and the same brain layout; a hunter's
/// attractor is the nearest grazer it smells, and every creature senses hunters apart from
/// other bodies (evo::senses::hunters).
enum class Role : std::uint8_t { grazer, hunter };

/// What a line of descent lacks, inherited like its tribe and its role: a control for
/// measuring what calls are worth. A deaf creature hears no call: its three hearing senses
/// stay zero. A mute one never calls: its Action::call is zero, so it pays nothing for it.
/// Both keep the brain layout of every other creature.
enum class Handicap : std::uint8_t { none, deaf, mute };

/// The rules of a meadow, in world units, seconds and units of energy; one piece of food is
/// `food_energy`. Defaults are the lab's own game.
struct WorldSettings {
    /// Half the starting meadow's width and height; its center is the origin.
    kinetra::Vec2 half_extents{32, 20};
    /// Seconds per tick, and ticks between two decisions of a creature: it holds an action
    /// for that long, as its teachers were watched over that long.
    float tick_seconds{1.f / 60};
    int decision_ticks{6};

    /// Body radius, top speed and largest acceleration of every creature.
    float creature_radius{0.5f}, max_speed{4}, max_acceleration{12};
    /// Reach of the neighbor and obstacle senses, and of hearing, in body radii.
    SenseRange sense{};
    /// A creature smells food, as its attractor, up to this many sense ranges away.
    float smell_ranges{3};

    /// Terrain used for movement, sensing and placement from the first tick.
    Habitat habitat{Habitat::meadow};
    /// Round rocks placed at random in the meadow, and the range their radius is drawn from.
    /// They keep a creature's width from each other and from the walls; a rock that finds no
    /// such place in 64 draws is left out.
    int rocks{7};
    float rock_radius_min{1.2f}, rock_radius_max{3};

    /// Food grows at `food_per_second` pieces, at random free points, up to `food_limit`
    /// pieces; the meadow starts with `food_at_start`. A piece has radius `food_radius`.
    float food_per_second{14};
    int food_limit{260}, food_at_start{160};
    float food_radius{0.25f}, food_energy{1};
    /// Food in patches. Zero lets food grow at any free point. Otherwise it grows only inside
    /// this many round patches of `patch_radius`, a piece for each patch in turn, at the same
    /// `food_per_second` and up to the same `food_limit` for the whole world. A patch that has
    /// grown `patch_pieces` pieces wilts: it grows nothing more where it stood, the pieces it
    /// left stay until they are eaten, and it sprouts again at a random free point, clear of
    /// rocks and walls. The food at the start is grown the same way.
    int food_patches{0};
    float patch_radius{3};
    int patch_pieces{160};

    /// Grazers and hunters at the start, each made in turn from the founders of its role
    /// given to the World: mutated copies, or exact ones with `mutate_founders` off, as for a
    /// stored generation that is looked at again. A rescued founder is always a mutated copy.
    int founders{48}, hunters{0};
    bool mutate_founders{true};
    /// A creature starts with `birth_energy`, which its parent pays, and has a child as soon
    /// as it holds `breed_energy`. It stores at most `energy_limit` and eats nothing beyond.
    float birth_energy{2}, breed_energy{4}, energy_limit{5};
    /// Energy a creature uses per second: always, on top of it at top speed (the cost grows
    /// with the square of the speed), and while it calls at full loudness (in proportion).
    float rest_cost{0.06f}, speed_cost{0.1f}, call_cost{0.03f};
    /// Energy a hunter gains for a grazer it catches; the grazer dies. Little of what the
    /// grazer ate reaches its hunter: at 0.6, hunters and grazers lived side by side for
    /// twenty minutes on seeds 1 to 3, where at 2 the hunters ate the meadow empty.
    float prey_energy{0.6f};
    /// Seconds after which a creature dies of age.
    float lifespan{90};
    /// No child is born while this many creatures live.
    int population_limit{320};
    /// Below this many grazers, a mutated grazer founder walks in every `rescue_seconds`, so a
    /// meadow never stays empty; below `hunter_rescue_below` hunters, a hunter founder does,
    /// when the World has one. Zero switches rescue off.
    int rescue_below{6}, hunter_rescue_below{2};
    float rescue_seconds{1};

    /// Per gene of a child: the chance it changes and the standard deviation of the change.
    float mutation_chance{0.08f}, mutation_strength{0.12f};
    /// Learning within a lifetime: at each decision a creature takes a step of gradient
    /// descent of this rate (Brain::learn) toward what its most energetic neighbor of the
    /// same role within sight sensed and did, if that neighbor holds more energy than it.
    /// What it learns is not inherited. Zero switches imitation off.
    float imitation_rate{0};
    /// Step toward an exploratory move after finding food or catching prey. Zero disables
    /// exploration and reinforcement. Applies to the creature's learned brain only.
    float experience_rate{0};
    /// Enables material gathering, wedge crafting and placement in the rift habitat.
    bool tools{};
};

/// Throws std::invalid_argument unless the settings describe a meadow that can run: finite
/// values, positive sizes, times, speeds and energies, counts of zero or more, at least one
/// decision tick, a meadow larger than its largest rock and chances within [0, 1]. A maze
/// also needs room for its creatures and food in every passage. Patches need a radius larger
/// than a piece of food, at least one piece each, and room: a diameter below the meadow's
/// smaller half extent, and in a maze a patch that fits its narrowest lane.
void validate(const WorldSettings &settings);

/// `settings` with the lab's patch regime, where a call could carry news: three patches, a
/// sense of smell that reaches as far as sight and no farther, and hearing across most of
/// the default meadow, so a creature that has lost its patch hears others long before it
/// smells food. Everything else stays as given.
WorldSettings with_patches(WorldSettings settings);

/// A brain to start a meadow with, the tribe its descendants belong to, and their role.
struct Founder {
    Brain brain;
    /// A number the caller gives a line of descent, such as the school a founder went to.
    std::uint8_t tribe{};
    Role role{Role::grazer};
    /// What its whole line lacks; none outside an experiment.
    Handicap handicap{Handicap::none};
};

/// A place where food grows while WorldSettings::food_patches is above zero.
struct Patch {
    /// Its center in world coordinates; food grows within WorldSettings::patch_radius of it.
    kinetra::Vec2 center;
    /// Pieces it has grown since it sprouted here, below WorldSettings::patch_pieces.
    int grown{};
};

/// One creature. Positions in world units, velocity in units per second.
struct Creature {
    kinetra::Vec2 position, velocity;
    /// Unit vector of the way it faces.
    kinetra::Vec2 facing{1, 0};
    /// What it sensed at its last decision, and what it decided, held until its next one.
    Senses felt{};
    Action action;
    float energy{}, age{};
    /// The brain it was born with: what it passes on, mutated, to its children, and what a
    /// stored generation and a creature code keep.
    Brain brain;
    /// The brain it decides with: its brain as born, shaped by learning during its life.
    Brain learned;
    /// Whether a meal can still reward the current exploratory action.
    bool exploring{};
    /// Contact with the rift gate, rearmed after moving a body radius away.
    bool at_rift_gate{};
    /// Tools and their learned use belong to the creature during its lifetime.
    Crafting crafting;
    /// Its own number, unique in a world, and its parent's; a founder is its own parent.
    std::uint32_t id{}, parent{};
    /// Births between a founder and this creature; zero for a founder.
    std::uint32_t generation{};
    std::uint8_t tribe{};
    Role role{Role::grazer};
    /// What its line lacks (Founder::handicap).
    Handicap handicap{Handicap::none};
    /// Pieces of food it ate, or for a hunter grazers it caught, and children it had.
    std::uint32_t eaten{}, children{};
};

/// What happened in a world since it began.
struct Tally {
    /// Births, deaths by starving and by age, pieces of food eaten, grazers caught by hunters
    /// (which die of that), and founders that walked in.
    std::uint64_t births{}, starved{}, aged{}, eaten{}, caught{}, rescued{};
    /// Loose stones gathered, wedges crafted, placement attempts, and placements that damaged the gate.
    std::uint64_t stones_collected{}, wedges_crafted{}, wedges_used{}, useful_wedges{};
};

/// A meadow: a walled rectangle with rocks, food that grows, and creatures that sense, decide
/// with their brain, move, eat, breed and die. No fitness is computed anywhere: a creature
/// that gathers enough energy has a mutated child, and one that runs out, or that a hunter
/// catches, dies.
///
/// Headless and deterministic: the same settings, seed and founders give the same world after
/// every tick, on every platform (Kinetra's portable math and random draws, and a brain
/// without C library functions). Creatures pass through each other; rocks and walls stop
/// them. A value type: a copy runs on independently.
class World {
  public:
    /// A meadow of `settings` for `seed`, with `settings.founders` grazers and
    /// `settings.hunters` hunters, each made in turn from the `founders` of its role, a
    /// mutated copy at a random free point. Throws std::invalid_argument for invalid
    /// settings, and for no grazer founder when the settings ask for grazers or their rescue,
    /// or no hunter founder when they ask for hunters.
    World(const WorldSettings &settings, std::uint32_t seed, std::span<const Founder> founders);

    /// Advances the world by one tick of WorldSettings::tick_seconds.
    void tick();

    const WorldSettings &settings() const { return settings_; }
    /// The living creatures, oldest first.
    std::span<const Creature> creatures() const { return creatures_; }
    /// The centers of the pieces of food.
    std::span<const kinetra::Vec2> food() const { return food_; }
    /// The patches food grows in, in the order they take their turn; empty without patches.
    std::span<const Patch> patches() const { return patches_; }
    /// The rocks: centers and radii.
    std::span<const Neighbor> rocks() const { return rocks_; }
    /// Interior walls in world coordinates.
    std::span<const kinetra::Aabb> walls() const { return walls_; }
    /// Current playable rectangle in world coordinates.
    kinetra::Aabb bounds() const { return bounds_; }
    /// The rift gate's wall segment, present while closed.
    std::optional<kinetra::Aabb> rift_gate() const { return rift_gate_; }
    /// The new biome's rectangle after the rift opens.
    std::optional<kinetra::Aabb> beyond_rift() const { return beyond_rift_; }
    /// Count of separate physical impacts on the gate.
    int rift_hits() const { return rift_hits_; }
    /// Damage from impacts and useful wedges, capped at rift_hits_to_open.
    int rift_damage() const;
    /// Loose materials that creatures can pick up, in world coordinates.
    std::span<const kinetra::Vec2> stones() const { return stones_; }
    /// Target points at the gate and solid wall, in world coordinates, while tool work is available.
    std::optional<std::array<kinetra::Vec2, 2>> work_sites() const { return work_sites_; }
    const Tally &tally() const { return tally_; }
    /// What `creature`, one of creatures(), perceives as the world stands: what its brain is
    /// given at a decision. A deaf creature's hearing senses are zero.
    Senses senses_of(const Creature &creature) const;
    /// The current work target of a grazer, or the nearest food within smell range.
    /// A hunter tracks the nearest grazer within its smell range.
    std::optional<kinetra::Vec2> attractor_of(const Creature &creature) const;
    /// Ticks so far, and the simulated seconds they make.
    std::uint64_t ticks() const { return ticks_; }
    double seconds() const { return static_cast<double>(ticks_) * settings_.tick_seconds; }

  private:
    WorldSettings settings_;
    std::vector<Founder> founders_;
    std::vector<Creature> creatures_;
    std::vector<kinetra::Vec2> food_;
    std::vector<Patch> patches_;
    /// The patch that grows the next piece.
    std::size_t next_patch_{};
    std::vector<kinetra::Vec2> stones_;
    std::vector<Neighbor> rocks_;
    std::vector<kinetra::Aabb> walls_;
    kinetra::Aabb bounds_;
    std::optional<kinetra::Aabb> rift_gate_, beyond_rift_;
    std::optional<std::array<kinetra::Vec2, 2>> work_sites_;
    int rift_hits_{};
    /// The rocks and walls as the shapes sense() takes.
    std::vector<kinetra::ConvexShape> obstacles_;
    Tally tally_;
    std::uint64_t ticks_{};
    std::uint32_t next_id_{1};
    /// The founder each role takes next, in turn.
    std::array<std::size_t, 2> next_founder_{};
    float food_due_{};
    /// Seconds toward the next rescue, per role.
    std::array<float, 2> rescue_due_{};
    /// Separate streams, so that a draw for one purpose shifts no other: where things appear,
    /// how genes change, which moves a creature tries, and which work site it chooses.
    std::mt19937 placement_, mutation_, exploration_, tool_choice_;

    /// Draws a point for a body of radius `margin`; the maze falls back to its clear center.
    kinetra::Vec2 free_point(float margin);
    /// Draws a free point within a specific part of the world.
    kinetra::Vec2 free_point(float margin, kinetra::Aabb region);
    void add_wall(kinetra::Aabb bounds);
    void add_boundary_obstacles();
    void open_rift(kinetra::Aabb gate);
    void set_up_crafting();
    void add_stones(int count);
    void work(Creature &creature);
    void drop_materials(const Creature &creature);
    bool can_work(const Creature &creature) const;
    std::optional<kinetra::Vec2> work_target(const Creature &creature, float reach) const;
    std::optional<std::size_t> nearest_stone(kinetra::Vec2 position, float reach) const;
    /// Clips a single-axis displacement against the maze walls.
    kinetra::Vec2 clear_maze_step(kinetra::Vec2 position, kinetra::Vec2 step) const;
    void grow_food();
    /// Adds one piece of food: at a free point, or in the patch whose turn it is.
    void grow_piece();
    /// A point for a piece of food inside `patch`.
    kinetra::Vec2 patch_point(const Patch &patch);
    void rescue();
    void decide();
    /// Each creature's step toward its model, after every creature has decided.
    void imitate();
    void move(Creature &creature);
    void eat(Creature &creature);
    void hunt(Creature &hunter);
    void breed_and_die();
    /// Whether a founder of `role` was given.
    bool has_founder(Role role) const;
    Creature founder_creature(bool mutate, Role role);
    /// Grazers caught this tick, by index into creatures_; they die at its end.
    std::vector<bool> caught_;
};

/// A count of a world at one moment.
struct Census {
    std::size_t population{}, food{};
    /// Mean and largest generation, and mean energy, of the living; zero for none.
    float mean_generation{}, mean_energy{};
    std::uint32_t max_generation{};
    /// The living grazers per tribe, indexed by tribe; as long as the largest tribe alive
    /// needs. Hunters are counted apart, all tribes together.
    std::vector<std::size_t> tribes;
    std::size_t hunters{};
    /// The living that call (Action::call above zero), hunters included.
    std::size_t calling{};
};

/// Counts `world` as it stands.
Census census(const World &world);

} // namespace evo
