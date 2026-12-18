#pragma once

#include "evo/brain.h"
#include "evo/crafting.h"
#include "evo/ecology.h"
#include "evo/genes.h"
#include "evo/open_terrain.h"
#include "evo/senses.h"
#include "evo/settling.h"

#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/point_index.h>
#include <kinetra/simulation/spatial_grid.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <optional>
#include <ostream>
#include <random>
#include <span>
#include <string_view>
#include <vector>

namespace evo {

/// Terrain for a new world, from enclosed habitats to a procedurally generated open world.
enum class Habitat { meadow, maze, rift, open };
/// Every habitat, in the order of the enumeration.
inline constexpr std::array<Habitat, 4> habitats{Habitat::meadow, Habitat::maze, Habitat::rift,
                                                 Habitat::open};

/// The name of `habitat` as the program's arguments and the lab's files spell it: `meadow`,
/// `maze`, `rift` or `open`. Throws std::invalid_argument for a value outside the enumeration.
std::string_view habitat_name(Habitat habitat);
/// The habitat that `name` spells, or nothing for any other word.
std::optional<Habitat> habitat_named(std::string_view name);

/// How a creature carries out its two movement outputs (#652, `--movement`), which keep one
/// meaning under both: an acceleration in its own frame, forward and to the left, as shares of
/// the largest its body has.
/// - `glide`: it pushes in its own frame up to a hard top speed and faces where it travels.
/// - `body`: it thrusts along a heading of its own against drag, stronger sideways than
///   forward, and turns that heading within a turn rate (kinetra::step_heading_body, with the
///   limits of its BodyScale); it coasts, slips and carves.
enum class Movement : std::uint8_t { glide, body };

/// The movement of a world that the program or the launcher founds, unless `--movement` says
/// otherwise: `body` from v0.3.0 (#644, B3; #713). WorldSettings itself keeps `glide`, so a
/// school's classes, its exams and a stored world of gliders move as they did.
inline constexpr Movement default_movement = Movement::body;

/// The name of `movement` as the program's arguments spell it: `glide` or `body`.
std::string_view movement_name(Movement movement);
/// The movement that `name` spells, or nothing for any other word.
std::optional<Movement> movement_named(std::string_view name);

/// Separate approaches that must strike the rift gate before it opens.
inline constexpr int rift_hits_to_open = 12;

/// Learning rate for the experience preset in the standalone app and launcher.
inline constexpr float experience_learning_rate = 0.1f;

/// What a mind is rewarded for when WorldSettings::reward_rate is above zero (#651 step 3): a
/// piece of food eaten (for a hunter a grazer caught) and a child born, each once, and the
/// warmth of a burning fire's light, per second spent in it. Bonds wait for #638.
namespace rewards {
inline constexpr float meal = 1, child = 1, warmth_per_second = 0.1f;
} // namespace rewards

/// How a creature feeds, which its children inherit: a grazer eats the food that grows, a
/// hunter catches grazers. Both have the same body and the same brain layout; a hunter's
/// attractor is the nearest grazer it smells, and every creature senses hunters apart from
/// other bodies (evo::senses::hunters).
enum class Role : std::uint8_t { grazer, hunter };

/// The level of the food web that a creature of `role` feeds at, as the ledger of `flow` splits
/// the creatures' books (#653).
constexpr Level level_of(Role role) {
    return role == Role::hunter ? Level::hunters : Level::grazers;
}

/// What a line of descent lacks, inherited like its tribe and its role: a control for
/// measuring what calls are worth. A deaf creature hears no call: its three hearing senses
/// stay zero. A mute one never calls: its Action::call is zero, so it pays nothing for it.
/// Both keep the brain layout of every other creature.
enum class Handicap : std::uint8_t { none, deaf, mute };

/// The rules of a meadow, in world units, seconds and units of energy; one piece of food is
/// `food_energy`. Defaults are the lab's own game.
/// Night and day (#1048): a world turns day into night and back on a clock of whole ticks from
/// tick 0, `day_seconds` of light and then `night_seconds` of night. At each nightfall a pack of
/// hunters walks in: `pack` when above zero, else one draw of `pack_share` for each grazer then
/// living, at least one and at most `pack_limit`, so a larger family draws a larger pack. They
/// are mutated copies of the hunter stored with the release's open world
/// (evo::stored_open_world_hunter()), each at a free point within `edge` of the world's edge;
/// by night a hunter neither pays energy nor has children, and at dawn every hunter leaves
/// (Cause::left). Off by default; a world of one line has it (evo::found_one_line()). It needs
/// no hunters of the world's own (no `hunters`, no `hunter_rescue_below`) and food in pieces,
/// since a hunter that leaves takes its energy out of a world of `flow`'s ledger.
struct NightSettings {
    bool on{false};
    float day_seconds{240}, night_seconds{60};
    int pack{0};
    float pack_share{1.f / 6};
    int pack_limit{8};
    float edge{6};
    /// Whether the light of a burning fire and a hut keep the night's hunters off, as they
    /// keep off every hunter. Off only to measure a line without that shelter
    /// (`kinetra_evo --night unsheltered`): then a hunter smells and catches a grazer anywhere.
    bool shelter{true};
};

struct WorldSettings {
    /// Half the starting meadow's width and height; its center is the origin.
    kinetra::Vec2 half_extents{32, 20};
    /// Seconds per tick, and ticks between two decisions of a creature: it holds an action
    /// for that long, as its teachers were watched over that long.
    float tick_seconds{1.f / 60};
    int decision_ticks{6};

    /// Body radius, top speed and largest acceleration of every creature.
    float creature_radius{0.5f}, max_speed{4}, max_acceleration{12};
    /// Under Movement::body, for the round body of size 1 (BodyScale scales them): the time,
    /// in seconds, in which its turn follows the asked one, and its largest turn at rest, in
    /// radians per second. Its largest turn halves at its top speed.
    float turn_time{0.1f}, turn_rate{6};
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
    /// The hand of someone who watches (World::scatter_food): one scatter is this many pieces
    /// of food, within `hand_radius` of the point.
    int hand_pieces{12};
    float hand_radius{2.5f};
    /// Pieces of stone the hand gives a camp (World::give_stone): four, a kiln's
    /// `kiln_stone`, the largest single need, or a hearth and change.
    int hand_stones{4};
    /// A drought the hand starts (World::start_drought): for `drought_seconds`, above zero, the wild
    /// growth runs at `drought_factor` of its rate, the world over; a field's seeds ripen as
    /// before. The issue's "half the rate for a minute" (#694).
    float drought_seconds{60};
    float drought_factor{0.5f};
    /// Hunters the hand releases (World::release_hunters): a pack of three, mutated copies of
    /// the hunter founder the program gives the hand, within `hand_radius` of the point.
    int hand_hunters{3};

    /// Grazers and hunters at the start, each made in turn from the founders of its role
    /// given to the World: mutated copies, or exact ones with `mutate_founders` off, as for a
    /// stored generation that is looked at again. A rescued founder is always a mutated copy.
    int founders{48}, hunters{0};
    bool mutate_founders{true};
    /// Night and day, with the hunters that come by night (#1048).
    NightSettings night{};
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
    /// Whether creatures have bodies (#626): after the moves of a tick, two that overlap are
    /// pushed apart as Kinetra's controlled bodies are, without bounce or friction, so they
    /// slide past each other and a crowd spreads out. Off, they pass through each other.
    bool bodies{true};
    /// No child is born while this many creatures live.
    int population_limit{320};
    /// Below this many grazers, a mutated grazer founder walks in every `rescue_seconds`, so a
    /// meadow never stays empty; below `hunter_rescue_below` hunters, a hunter founder does,
    /// when the World has one. Zero switches rescue off.
    int rescue_below{6}, hunter_rescue_below{2};
    float rescue_seconds{1};

    /// Per gene of a child: the chance it changes and the standard deviation of the change.
    float mutation_chance{0.08f}, mutation_strength{0.12f};
    /// The kind of every brain in the world (#651, `--brain-kind`). A founder of a reflex
    /// brain in a world of minds becomes the mind that decides as it does (Brain::as()).
    BrainKind brain_kind{BrainKind::reflex};
    /// How every creature moves (#652, `--movement`); glide is the rule of every world before
    /// and of the school. A founded world takes default_movement instead.
    Movement movement{Movement::glide};
    /// Where food comes from (#653, `--ecology`): pieces that appear, or the fruit of plants
    /// that a star lights, under the rules of `flow`. A world of `flow` needs a whole number of
    /// ticks to the second (evo::ticks_per_second()) and refuses patches, settling and the open
    /// habitat, which plants do not reach yet.
    Ecology ecology{Ecology::pieces};
    FlowSettings flow{};
    /// Learning within a lifetime: at each decision a creature takes a step of gradient
    /// descent of this rate (Brain::learn) toward what its most energetic neighbor of the
    /// same role within sight sensed and did, if that neighbor holds more energy than it.
    /// What it learns is not inherited. Zero switches imitation off.
    float imitation_rate{0};
    /// Step toward an exploratory move after finding food or catching prey. Zero disables
    /// exploration and reinforcement. Applies to the creature's learned brain only.
    float experience_rate{0};
    /// Reward learning within a lifetime in a world of minds (#651 step 3, `--reward`): the
    /// rate of Brain::reinforce() at each decision, from what the creature was rewarded for
    /// since its last one (evo::rewards). It changes the output weights of the learned brain
    /// only, so it is not inherited. Zero switches it off, and the world is then exactly the
    /// world without it; above zero it needs a world of minds.
    float reward_rate{0};
    /// Enables material gathering, wedge crafting and placement in the rift habitat.
    bool tools{};

    /// Settling (evo/settling.h): wood and stone appear, well-fed grazers carry them to a camp
    /// of their tribe, and a creature that knows fire lays a hearth there and lights one.
    bool settling{};
    /// Loose pieces appear at this rate at random free points, two of wood and then one of
    /// stone in turn. A piece whose kind already lies loose `material_limit` times is left out.
    float material_per_second{1.5f};
    int material_limit{24};
    /// A creature delivers within `camp_radius` of the center of the nearest camp of its
    /// tribe. Camps keep `camp_spacing` between their centers: a grazer with full hands and no
    /// camp of its tribe that near founds one where it stands, if one fits there. A camp takes
    /// wood until its pile holds `pile_limit` pieces.
    float camp_radius{2}, camp_spacing{16};
    int pile_limit{12};
    /// A fire takes `hearth_stones` stones once, for its hearth, and `fire_wood` pieces of
    /// wood to light; a burning fire takes one piece every `fire_wood_seconds` and goes out
    /// when the pile is empty. Its light reaches `fire_glow` from the camp's center: there no
    /// hunter smells or catches a grazer, and a creature pays `fire_rest_share` of `rest_cost`.
    int hearth_stones{3}, fire_wood{3};
    float fire_wood_seconds{12}, fire_glow{6}, fire_rest_share{0.5f};
    /// A delivery by a creature that does not know fire, to a camp without a fire that holds
    /// what one takes, is a try: it uses the wood of a lighting and catches with this chance.
    /// A try that catches teaches the creature fire. The later crafts are tried the same way.
    float discovery_chance{0.05f};
    /// How many crafts of the ladder (evo/settling.h) can be found, from fire up: 1 is fire
    /// alone. A camp makes what the later crafts make only while its fire burns, and from the
    /// wood beyond half of `pile_limit`, which stays for the fire. A hut and a field stand
    /// `site_distance` from the camp's center, in one of six directions that is clear of
    /// rocks and walls. A try at one of them catches with `craft_chance`: such tries are
    /// rarer than tries at fire, since each waits for a pile beyond half full.
    int crafts{static_cast<int>(craft_count)};
    float site_distance{4}, craft_chance{0.15f};
    /// Building: a hut takes `hut_wood` wood and `hut_stone` stone. Within `hut_shelter` of a
    /// hut no hunter smells or catches a grazer, whether a fire burns or not.
    int hut_wood{4}, hut_stone{2};
    float hut_shelter{1.5f};
    /// Farming: a field takes `field_wood` wood and is a round plot of `field_radius`. A fed
    /// grazer that knows farming sows there: it pays `sow_cost` energy for `sow_seeds` seeds,
    /// while the field then holds `field_seeds` at most. A seed ripens every `ripen_seconds`
    /// into a piece of food on the field, while fewer than `field_pieces` lie there.
    int field_wood{4};
    float field_radius{2}, sow_cost{0.5f};
    int sow_seeds{2}, field_seeds{6}, field_pieces{8};
    float ripen_seconds{3};
    /// The wheel: a cart takes `cart_wood` wood, and a camp makes one while its tribe has
    /// fewer than `cart_limit` for each of its camps, waiting or out. A grazer that knows the
    /// wheel takes one out at its camp when a piece its tribe wants lies within smell's reach.
    /// With the cart it goes for pieces that far off, where on foot it fetches what it sees,
    /// and carries `cart_load` of them. It leaves the cart at its camp when nothing is left to
    /// fetch. A cart whose puller dies falls apart into its wood.
    int cart_wood{4}, cart_limit{2}, cart_load{6};
    /// Smelting: a kiln takes `kiln_wood` wood and `kiln_stone` stone and stands on a site of
    /// the camp, one per camp. While the camp's fire burns it makes a piece of metal every
    /// `smelt_seconds` from one stone and one piece of wood beyond the fire's reserve, until
    /// the camp holds `metal_limit` pieces; a camp with a kiln keeps `smelt_stones` stones for
    /// it. A kiln that works smokes: within `smoke_reach` of it no food grows, except on a field.
    int kiln_wood{2}, kiln_stone{4}, metal_limit{4}, smelt_stones{2};
    float smelt_seconds{6}, smoke_reach{8};
    /// The engine: it takes `engine_metal` metal and `engine_wood` wood and stands by the
    /// camp's field, one per camp. It runs while the fire burns and the camp holds metal:
    /// then it sows the field without a grazer, `sow_seeds` seeds every `engine_seconds`
    /// while the field has room, and a seed ripens in `engine_ripen` of `ripen_seconds`.
    /// Every `engine_wear` of its sowings wear out a piece of metal.
    int engine_metal{2}, engine_wood{2}, engine_wear{4};
    float engine_seconds{3}, engine_ripen{0.5f};
    /// How much a grazer of a settling world works is a trait of its line, its diligence,
    /// from 0 to 1: it works while it holds at least `breed_energy * (1 - diligence)`, so
    /// at 0 it never works and at 1 it works however hungry. A founder has `diligence`; the
    /// default is the 1.3 units of energy every grazer worked from before lines differed. A
    /// child has its parent's, changed by a normal step with a standard deviation of
    /// `diligence_drift` and kept within [0, 1]. With a drift of zero no line ever differs.
    float diligence{0.675f}, diligence_drift{0.05f};
    /// How far a child's hue and pattern stray from its parent's (evo::drifted): the standard
    /// deviation of each step, times the child's mutation strength factor. Zero, the default, keeps
    /// every body as its founder's. No rule reads hue or pattern, so their drift is neutral: what a
    /// viewer sees of a line.
    float body_drift{0};
    /// How far a child's boldness, curiosity and sociability stray from its parent's
    /// (evo::drifted), the standard deviation of each step times the child's mutation strength
    /// factor, from the same stream as its body's and drawn after them. Zero, the default, keeps
    /// every temperament as its founder's.
    float temperament_drift{0};
    /// How fast a line's mutation factors change at birth (evo::adapted, `--evolve-mutation`):
    /// the standard deviation of the log-normal step of each, drawn from the stream of its
    /// body and temperament, before them, so that a child's brain, body and temperament all
    /// change by its own factors. Zero, the default, keeps every line's factors at its
    /// founder's, so that its brain mutates with mutation_chance and mutation_strength.
    float mutation_adaptation{0};
};

/// Throws std::invalid_argument unless the settings describe a meadow that can run: finite
/// values, positive sizes, times, speeds and energies, counts of zero or more, at least one
/// decision tick, a meadow larger than its largest rock and chances within [0, 1]. A maze
/// also needs room for its creatures and food in every passage. Patches need a radius larger
/// than a piece of food, at least one piece each, and room: a diameter below the meadow's
/// smaller half extent, and in a maze a patch that fits its narrowest lane. Settling needs
/// positive sizes and times, counts of one or more, a light that reaches past the camp, camps
/// spaced at least two lights apart, shares and chances within [0, 1], no `tools`, a ladder of
/// one craft or more, huts and a field that lie in the camp's light, a cart that carries no
/// less than a creature on foot, a diligence within [0, 1] and a drift that is not negative.
/// Any world needs a body drift that is finite and not negative. A world of `flow` needs a
/// whole number of ticks to the second, positive sizes, times, temperatures and capacities, a
/// cell wider than a piece of food and plants that hold one, rates whose second leaves plants
/// and litter, grains per unit that divide evo::quanta_per_unit, food energy of whole quanta
/// and a spread share within [0, 1]; it refuses patches, settling and the open habitat.
void validate(const WorldSettings &settings);

/// The ticks of a simulated second when `1 / tick_seconds` is a whole number n, in float:
/// when `tick_seconds` is exactly `1.f / n` for one of the two whole numbers around
/// `1 / tick_seconds`; zero otherwise. A world of `flow` updates its plants in that many slices, one a tick.
int ticks_per_second(const WorldSettings &settings);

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
    /// The crafts every creature made from it knows from the start, a bit per Craft; none
    /// outside an experiment.
    std::uint8_t know_how{};
    /// The body every creature made from it is born with.
    Body body{};
    /// The temperament every creature made from it is born with, but for its diligence,
    /// which a creature takes from WorldSettings::diligence.
    Temperament temperament{};
    /// The mutation factors every creature made from it is born with.
    Mutation mutation{};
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
    /// Unit vector of the way it faces: under Movement::glide where it travels, under
    /// Movement::body its heading, which only its turn changes.
    kinetra::Vec2 facing{1, 0};
    /// How fast its heading turns, in radians per second, counterclockwise; always zero under
    /// Movement::glide.
    float angular_velocity{};
    /// What it sensed at its last decision, and what it decided, held until its next one.
    Senses felt{};
    Action action;
    float energy{}, age{};
    /// The brain it was born with: what it passes on, mutated, to its children, and what a
    /// stored generation and a creature code keep.
    Brain brain;
    /// The brain it decides with: its brain as born, shaped by learning during its life.
    Brain learned;
    /// What its mind holds from one decision to the next; at rest at birth, and untouched in
    /// a world of reflex brains.
    MindState mind{};
    /// The objects near it at its last decision, which a mind attends to (evo::objects); empty
    /// in a world of reflex brains.
    Objects seen{};
    /// Whether a meal can still reward the current exploratory action.
    bool exploring{};
    /// Contact with the rift gate, rearmed after moving a body radius away.
    bool at_rift_gate{};
    /// Tools and their learned use belong to the creature during its lifetime.
    Crafting crafting;
    /// Pieces of material it carries, indexed by Material; carry_limit at most together, or
    /// WorldSettings::cart_load with a cart.
    std::array<std::uint8_t, material_kinds> carried{};
    /// Whether it pulls a cart.
    bool cart{};
    /// Its genes beside the brain (evo/genes.h): its body, its parent's or its founder's,
    /// changed at birth by WorldSettings::body_drift; and its temperament, its parent's or its
    /// founder's, whose boldness, curiosity and sociability change at birth by
    /// WorldSettings::temperament_drift and whose diligence is how much it works in a settling
    /// world (WorldSettings::diligence), its parent's changed a little at birth; and its
    /// mutation factors, its parent's or its founder's, changed at birth by
    /// WorldSettings::mutation_adaptation, with which its own brain mutated and its body and
    /// temperament drifted.
    Body body;
    Temperament temperament;
    Mutation mutation;
    /// The crafts it knows, a bit per Craft (evo/settling.h).
    std::uint8_t know_how{};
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
    /// Grains of the nutrient its body holds under Ecology::flow (#653), always zero under
    /// pieces; stored only in a world of flow.
    std::int32_t grains{};
    /// The caller whose signal supplied the hearing input at the last decision, if any.
    /// For inspection only. Empty at birth and after restore, until a decision hears a call.
    std::optional<std::uint32_t> heard_from{};
};

/// Why a creature died.
/// Why a creature left the world: it starved, died of age, was caught by a hunter, or, a
/// hunter of the night, left at dawn (NightSettings).
enum class Cause : std::uint8_t { starved, aged, caught, left };

/// Who died in a world's last tick and why, for an observer: what the creature was when it
/// died. Its body, brain and load are gone.
struct Death {
    std::uint32_t id{}, parent{}, generation{};
    std::uint8_t tribe{};
    Role role{Role::grazer};
    Cause cause{Cause::starved};
    float age{};
    std::uint32_t eaten{}, children{};
    /// The crafts it knew, a bit per Craft.
    std::uint8_t know_how{};
};

/// What happened in a world since it began.
struct Tally {
    /// Births, deaths by starving and by age, pieces of food eaten, grazers caught by hunters
    /// (which die of that), and founders that walked in.
    std::uint64_t births{}, starved{}, aged{}, eaten{}, caught{}, rescued{};
    /// Loose stones gathered, wedges crafted, placement attempts, and placements that damaged the gate.
    std::uint64_t stones_collected{}, wedges_crafted{}, wedges_used{}, useful_wedges{};
    /// Settling: loose pieces picked up, pieces delivered to a camp, tries at a craft nobody
    /// there knew, tries that found it, and fires lit; huts raised, fields laid out, carts
    /// made, sowings by grazers, and seeds that ripened into food.
    std::uint64_t gathered{}, delivered{}, tries{}, found{}, fires_lit{};
    std::uint64_t huts{}, fields{}, carts{}, sown{}, ripened{};
    /// Kilns built, pieces of metal smelted, engines made, sowings by engines, and pieces of
    /// food that did not grow because their place lay in a kiln's smoke.
    std::uint64_t kilns{}, smelted{}, engines{}, engine_sown{}, smothered{};
    /// Mines opened and pieces of stone workers extracted.
    std::uint64_t mines{}, mined{};
    /// Pieces of food a hand scattered (World::scatter_food). Above zero marks a world that
    /// was touched: what is counted in it is no longer the lab's own measurement.
    std::uint64_t scattered{};
    /// Camp fires lit by the hand. These also count in fires_lit.
    std::uint64_t hand_fires{};
    /// Pieces of stone the hand gave camps (World::give_stone).
    std::uint64_t hand_stones{};
    /// Droughts the hand started (World::start_drought).
    std::uint64_t droughts{};
    /// Hunters the hand released (World::release_hunters).
    std::uint64_t hand_hunters{};
    /// Nights that fell, and hunters that came at nightfall (NightSettings).
    std::uint64_t nights{}, night_hunters{};

    /// Whether a hand touched the world with any tool: what is counted in it is then no longer
    /// the lab's own measurement.
    bool touched() const {
        return scattered > 0 || hand_fires > 0 || hand_stones > 0 || droughts > 0 || hand_hunters > 0;
    }
};

/// A meadow: a walled rectangle with rocks, food that grows, and creatures that sense, decide
/// with their brain, move, eat, breed and die. No fitness is computed anywhere: a creature
/// that gathers enough energy has a mutated child, and one that runs out, or that a hunter
/// catches, dies.
///
/// Headless and deterministic: the same settings, seed and founders give the same world after
/// every tick, on every platform (Kinetra's portable math and random draws, and a brain
/// without C library functions). Creatures have bodies that part after the moves, unless
/// WorldSettings::bodies is off; rocks and walls stop them. A value type: a copy runs on
/// independently.
class World {
  public:
    /// A meadow of `settings` for `seed`, with `settings.founders` grazers and
    /// `settings.hunters` hunters, each made in turn from the `founders` of its role, a
    /// mutated copy at a random free point, its brain of WorldSettings::brain_kind. Throws
    /// std::invalid_argument for invalid settings, for a mind among the founders of a world of
    /// reflex brains, and for no grazer founder when the settings ask for grazers or their rescue,
    /// or no hunter founder when they ask for hunters.
    World(const WorldSettings &settings, std::uint32_t seed, std::span<const Founder> founders);

    /// Advances the world by one tick of WorldSettings::tick_seconds.
    void tick();

    /// The hand of someone who watches: scatters `settings.hand_pieces` pieces of food at
    /// free points within `settings.hand_radius` of `center`, above `food_limit` too, and
    /// counts them in tally().scattered. Returns how many it placed: fewer where rocks, walls
    /// or the bounds leave no room, and none for a point outside a walled world or one that
    /// is not finite. The places come from the world's own random stream, so a touched world
    /// goes on another way than the untouched one, and the same touches give the same world.
    int scatter_food(kinetra::Vec2 center);

    /// Lights the cold hearth of the nearest camp under this world point. The hand provides
    /// one normal charge of fuel. Returns false if there is no camp within the camp radius,
    /// the camp has no hearth or it is already lit, or the point is not finite.
    bool light_camp_fire(kinetra::Vec2 point);
    /// The camp whose cold hearth light_camp_fire(point) would light, or nullptr where it
    /// would return false. Changes nothing, so the hand can show it before a click (#628).
    const Camp *hearth_to_light(kinetra::Vec2 point) const;
    /// Gives `settings.hand_stones` pieces of stone to the stock of the camp under this world
    /// point, the nearest within the camp radius, and counts them in tally().hand_stones; above
    /// what the camp asks for too. Returns false where there is no such camp, the world does
    /// not settle, or the point is not finite. Stone is no energy, so under Ecology::flow there
    /// is nothing to book.
    bool give_stone(kinetra::Vec2 point);
    /// The camp give_stone(point) would give stone to, or nullptr where it would return false.
    /// Changes nothing, so the hand can show it before a click.
    const Camp *camp_for_stone(kinetra::Vec2 point) const;
    /// Starts a drought of `settings.drought_seconds` in whole ticks (kinetra::ticks_in): until it ends,
    /// the wild growth runs at `settings.drought_factor` of its rate, `food_per_second` under
    /// Ecology::pieces and the plants' growth outside a sown field under Ecology::flow; a
    /// field's seeds ripen as before. Counts it in tally().droughts. Returns false, changing
    /// nothing, while a drought runs.
    bool start_drought();
    /// The ticks the running drought has left, zero when none runs; each tick() takes one.
    std::uint64_t drought_ticks() const { return drought_ticks_; }
    /// drought_ticks() in simulated seconds.
    double drought_left() const { return static_cast<double>(drought_ticks_) * settings_.tick_seconds; }
    /// Releases a pack of up to `settings.hand_hunters` hunters at free points within
    /// `settings.hand_radius` of `center`, as scatter_food() places its pieces, from the world's
    /// own random stream: each a mutated copy of `founder`, which arrives from outside the
    /// books as a rescued founder does (under Ecology::flow its body and grains are imports).
    /// Counts them in tally().hand_hunters. `founder` is not added to founders(), so no hunter
    /// rescue starts from it: the pack lives or dies by itself. Returns how many it placed:
    /// pack_size(center, founder) at most, fewer where rocks, walls or the bounds leave no room. Throws
    /// std::invalid_argument for a founder that is no hunter, and as the constructor does for
    /// a mind in a world of reflex brains.
    int release_hunters(kinetra::Vec2 center, const Founder &founder);
    /// How many hunters release_hunters(center, founder) would try to place: `settings.hand_hunters`,
    /// fewer where the population limit or the supply of creature IDs leaves less room, and
    /// none for a point that is not finite or where a body of `founder`'s size has no ground
    /// within reach in a walled world. From the same inputs as release_hunters(), and changes
    /// nothing, so the hand can show the pack before a click.
    int pack_size(kinetra::Vec2 center, const Founder &founder) const;

    /// Appends living copies of the given founders at the world's usual start positions.
    /// Consumes the same placement stream as initial founders and counts each arrival in
    /// tally().rescued. Throws std::runtime_error before adding any if the population limit
    /// or the supply of creature IDs cannot fit the whole group.
    void admit_founders(std::span<const Founder> arrivals);

    /// Writes the world as it stands, whole, as text: its creatures with their brains, places
    /// and traits, its founders, the food and the material, the camps and what stands there,
    /// the chronicle, the terrain, the tally and the state of its random streams. Every float
    /// is written as the hexadecimal digits of its bits. Not written: the settings, which are
    /// the rules of the program that reads the world, except those that are the world's own
    /// shape (see restored()). A world of Ecology::flow adds its plant layer, its books and its
    /// plants' random stream (version 8); its FlowSettings are rules too.
    void store(std::ostream &out) const;
    /// The world store() wrote, to live on under `rules`. The stored world's own shape
    /// replaces that of `rules`: its habitat, the half extents it started with, whether it
    /// settles and has tools, and the number of its patches. A world of minds stays one; a world
    /// of reflex brains becomes one when `rules` ask for minds, each brain the mind that decides
    /// as it did, at rest (Brain::as()). Under the settings it was stored with, the world goes
    /// on tick for tick as the stored one would have, on every platform. A stored world keeps
    /// its Ecology, whatever `rules` say: a world of flow is refused unless its plants, food
    /// and bodies hold what its ledger says and the ledger balances.
    /// Throws std::runtime_error that says what is wrong for anything that is not a stored
    /// world of this program's brains (another format, version or layout, a missing or
    /// malformed line, a number out of range, a value that is not finite), and
    /// std::invalid_argument as the constructor does for settings it refuses.
    static World restored(std::istream &in, const WorldSettings &rules);
    /// A hash of everything store() writes (kinetra::Fingerprint over its text): equal for a
    /// world and the one restored() makes of it, and for two runs that went alike. It stores
    /// the world to hash it, so it costs as much as store().
    std::uint64_t fingerprint() const;

    /// The seed the world was made for.
    std::uint32_t seed() const { return seed_; }
    /// The founders the world was given, which a rescue draws from.
    std::span<const Founder> founders() const { return founders_; }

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
    /// Playable walls in enclosed habitats, or the starting rectangle in an open world.
    kinetra::Aabb bounds() const { return bounds_; }
    /// The plant layer of a world of `flow`, or null in a world of `pieces`.
    const Plants *plants() const { return plants_ ? &*plants_ : nullptr; }
    /// The open world's generated terrain, or null in an enclosed habitat.
    const OpenTerrain *open_terrain() const { return open_ ? &*open_ : nullptr; }
    /// Reveals the squares in the camera's world-space view in the open habitat.
    void explore(kinetra::Aabb view);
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
    /// Loose wood and stone in a settling world.
    std::span<const Loose> materials() const { return materials_; }
    /// The camps, oldest first.
    std::span<const Camp> camps() const { return camps_; }
    /// What happened in a settling world, oldest first (EventKind).
    std::span<const Event> chronicle() const { return chronicle_; }
    /// The creatures that died in the last tick, in the order they left: the caught first.
    /// Not stored: a restored world has had no tick yet, so it has none.
    std::span<const Death> deaths() const { return deaths_; }
    /// Whether `point` lies in the light of a burning fire.
    bool lit(kinetra::Vec2 point) const;
    /// Whether a grazer at `point` is out of a hunter's reach: in the light of a fire, or by a
    /// hut; nowhere in a world whose night's hunters ignore shelter (NightSettings::shelter).
    bool sheltered(kinetra::Vec2 point) const;
    /// Whether it is night now (NightSettings): never in a world without nights.
    bool night() const;
    /// The clock of a world with nights (NightSettings), nothing without: whether it is night,
    /// which day or night it is, counted from 1, and the whole seconds until the next nightfall or
    /// dawn, rounded up; and whether the night is moonlit: every other night, the first of them
    /// set by the seed, so a seed's nights alternate between moonlit and dark (the user, #1048).
    /// The moon is for the eye: it changes no rule.
    struct NightClock {
        bool night{};
        bool moonlit{};
        int count{};
        int seconds_left{};
    };
    std::optional<NightClock> night_clock() const;
    /// Whether `point` lies in the smoke of a kiln that works: no food grows there.
    bool smoky(kinetra::Vec2 point) const;
    const Tally &tally() const { return tally_; }
    /// What `creature`, one of creatures(), perceives as the world stands: what its brain is
    /// given at a decision. If `heard_from` is given, it receives the caller's ID.
    /// A deaf creature's hearing senses are zero and it has no caller. If `objects` is given, it
    /// receives the objects a mind attends to (evo::objects): its attractor, the creatures it
    /// senses (kin of its tribe, strangers of another, hunters) and the burning fires of camps.
    Senses senses_of(const Creature &creature, std::optional<std::uint32_t> *heard_from = nullptr,
                     Objects *objects = nullptr) const;
    /// The current work target of a grazer, or the nearest food within smell range.
    /// A hunter tracks the nearest grazer within its smell range.
    std::optional<kinetra::Vec2> attractor_of(const Creature &creature) const;
    /// Ticks so far, and the simulated seconds they make.
    std::uint64_t ticks() const { return ticks_; }
    double seconds() const { return static_cast<double>(ticks_) * settings_.tick_seconds; }

  private:
    /// An empty world of `settings`, for restored() to fill.
    struct Restored {};
    World(const WorldSettings &settings, Restored);
    /// Makes obstacles_ again from the rocks, the walls and the bounds, in the order the
    /// world made them.
    void rebuild_obstacles();

    WorldSettings settings_;
    std::uint32_t seed_{};
    std::vector<Founder> founders_;
    std::vector<Creature> creatures_;
    std::vector<kinetra::Vec2> food_;
    /// Whether each piece of food_ came from the hand (scatter_food()): one per piece, in its
    /// order. The open world moves food that lies far from every creature, but not these.
    std::vector<std::uint8_t> food_by_hand_;
    std::vector<Patch> patches_;
    /// The patch that grows the next piece.
    std::size_t next_patch_{};
    std::vector<kinetra::Vec2> stones_;
    std::vector<Loose> materials_;
    std::vector<Camp> camps_;
    std::vector<Event> chronicle_;
    /// Pieces due to appear, and how many have had their turn, which decides the next kind.
    float material_due_{};
    std::uint64_t material_turns_{};
    std::vector<Neighbor> rocks_;
    std::vector<kinetra::Aabb> walls_;
    kinetra::Aabb bounds_;
    std::optional<OpenTerrain> open_;
    /// The plant layer, its star and its books under Ecology::flow (#653).
    std::optional<Plants> plants_;
    std::optional<kinetra::Aabb> rift_gate_, beyond_rift_;
    std::optional<std::array<kinetra::Vec2, 2>> work_sites_;
    int rift_hits_{};
    /// The rocks and walls as the shapes sense() takes.
    std::vector<kinetra::ConvexShape> obstacles_;
    Tally tally_;
    /// The hunter whose copies come by night, in a world with nights (NightSettings).
    std::optional<Founder> night_hunter_;
    /// The ids of the pack out tonight, night_pack_ from night_first_ on; none by day. A hunter
    /// the hand releases is no part of it (night_hunter()).
    std::uint32_t night_first_{}, night_pack_{};
    std::uint64_t ticks_{};
    std::uint32_t next_id_{1};
    /// The founder each role takes next, in turn.
    std::array<std::size_t, 2> next_founder_{};
    float food_due_{};
    /// Ticks left of the drought the hand started (start_drought()); zero when none runs.
    std::uint64_t drought_ticks_{};
    /// Seconds toward the next rescue, per role.
    std::array<float, 2> rescue_due_{};
    /// Separate streams, so that a draw for one purpose shifts no other: where things appear,
    /// how genes change, which moves a creature tries, which work site it chooses, whether a
    /// try at a craft succeeds, how a child's diligence steps, and how the genes of its body
    /// drift (evo/genes.h).
    std::mt19937 placement_, mutation_, exploration_, tool_choice_, discovery_, trait_, genome_;
    /// The seed of genome_ is the world's plus this. A world stored before genome_ existed
    /// never drew from it, so it is restored freshly seeded.
    static constexpr std::uint32_t genome_stream = 0x47454e45u;
    /// The seed of the plants' stream (Plants) is the world's plus this.
    static constexpr std::uint32_t plants_stream = 0x504c4e54u;

    /// Draws a point for a body of radius `margin`; the maze falls back to its clear center.
    kinetra::Vec2 free_point(float margin);
    /// Draws a free point within a specific part of the world.
    kinetra::Vec2 free_point(float margin, kinetra::Aabb region);
    kinetra::Vec2 resource_point(float margin);
    bool far_from_creatures(kinetra::Vec2 point) const;
    void add_wall(kinetra::Aabb bounds);
    void add_boundary_obstacles();
    void open_rift(kinetra::Aabb gate);
    void set_up_crafting();
    void add_stones(int count);
    void work(Creature &creature);
    void drop_materials(const Creature &creature);
    /// Settling, in settling.cpp. A creature's turn at a decision: it learns at a fire of its
    /// tribe, picks up, founds a camp, delivers and uses what the camp holds.
    void settle(Creature &creature);
    void use_camp(Camp &camp, Creature &creature);
    /// Lays the hearth and lights the fire, or tries to; whether it lit or tried.
    bool tend_fire(Camp &camp, Creature &creature);
    /// Starts a fire on an existing hearth with its first charge already supplied.
    void start_fire(Camp &camp);
    /// Whether `camp` has use and room for one more of what `craft` makes.
    bool wants(const Camp &camp, Craft craft) const;
    void raise(Camp &camp, Craft craft);
    /// A place for a hut or a field of `radius` at `camp`, clear of rocks, walls and what stands there.
    std::optional<kinetra::Vec2> free_site(const Camp &camp, float radius) const;
    bool clear(kinetra::Vec2 center, float radius) const;
    int stones_wanted(const Camp &camp) const;
    /// The nearest usable mine of the creature's tribe within `reach`, as a camp index.
    std::optional<std::size_t> mine_for(const Creature &creature, float reach, int stone_needed) const;
    /// Tries to extract a piece of needed stone and carry it home.
    bool mine_stone(Creature &creature, int stone_needed);
    int load_limit(const Creature &creature) const;
    /// How far a creature with a cart goes for a piece: as far as it smells food.
    float haul_reach() const;
    /// How far from its camp `creature` counts as near home: WorldSettings::camp_spacing
    /// scaled by its sociability.
    float home_range(const Creature &creature) const;
    void grow_materials();
    void burn_fires();
    void ripen_fields();
    /// The kilns' work of one tick: metal from stone and wood, and whether each smokes.
    void smelt();
    /// The engines' work of one tick: sowings without a grazer, and their wear.
    void run_engines();
    /// What a piece of work of `craft` takes from a camp.
    struct Cost {
        int wood{}, stone{}, metal{};
    };
    Cost cost_of(Craft craft) const;
    void leave_camps();
    void drop_carried(const Creature &creature);
    bool can_settle(const Creature &creature) const;
    /// Where settling draws `creature`: a piece its camp wants, its camp, or nowhere.
    std::optional<kinetra::Vec2> settle_target(const Creature &creature, float reach) const;
    /// The nearest camp of its tribe, as an index into camps_.
    std::optional<std::size_t> home_of(const Creature &creature) const;
    /// A point in the disc of `radius` around `center` for a piece of food, clear of rocks and walls.
    kinetra::Vec2 disc_point(kinetra::Vec2 center, float radius);
    /// Whether `camp` takes more of the material `kind`, an index by Material.
    bool takes(const Camp &camp, std::size_t kind) const;
    /// How many more pieces of each kind `tribe` has use for: what its camps have room for,
    /// less what its creatures carry. Above zero for every kind while it has no camp.
    std::array<int, material_kinds> demand_of(std::uint8_t tribe) const;
    /// Counts what the grazers of each tribe carry into carried_by_tribe_, for demand_of().
    void count_carried();
    /// Adds `sign` times what `creature`, if a grazer, carries to its tribe's count.
    void count_carried(const Creature &creature, int sign);
    /// The camp `creature` carries its load to: the nearest of its tribe that takes a kind it
    /// carries, or else the nearest of its tribe.
    std::optional<std::size_t> camp_for(const Creature &creature) const;
    /// The nearest loose piece within `reach` of a kind that `demand` is above zero for.
    std::optional<std::size_t> wanted_piece(kinetra::Vec2 position, float reach,
                                            const std::array<int, material_kinds> &demand) const;
    bool camp_fits(kinetra::Vec2 center) const;
    /// Whether a hunter is within `creature`'s sight of threat: two body radii beyond its
    /// senses, scaled by (2 - boldness).
    bool hunter_in_sight(const Creature &creature) const;
    bool can_work(const Creature &creature) const;
    std::optional<kinetra::Vec2> work_target(const Creature &creature, float reach) const;
    std::optional<std::size_t> nearest_stone(kinetra::Vec2 position, float reach) const;
    /// Clips a single-axis displacement against the maze walls.
    kinetra::Vec2 clear_maze_step(kinetra::Vec2 position, kinetra::Vec2 step, float radius) const;
    void turn_night();
    /// Whether this creature is a hunter of tonight's pack, which pays no energy, has no children
    /// and leaves at dawn.
    bool night_hunter(const Creature &creature) const;
    void tell_night_deaths();
    void grow_food();
    /// Under Ecology::flow: the plants' slice of this tick, and the fruit they bore as food.
    void grow_plants();
    /// Whether a piece of fruit fits at `point`: clear of rocks, walls and the rift's gate,
    /// and inside the plant layer.
    bool fruit_fits(kinetra::Vec2 point) const;
    /// Under Ecology::flow in the open world: gives every revealed square without plants its
    /// block, booked as explored (or as the start, from the constructor).
    void cover_revealed(bool at_start = false);
    /// Under Ecology::flow in the open world, once a second: the squares a living creature sees
    /// into wake, every other sleeps, and the fruit lying on a square that fell
    /// asleep goes back into its plants (Plants::rest()); the hand's food stays.
    void rest_squares();
    /// Under Ecology::flow with settling: the marks of the plant layer this tick, from the
    /// camps' fields, engines and kilns (PlantMark).
    std::vector<PlantMark> plant_marks() const;
    /// Whether `point` lies within `margin` of the rift's closed gate.
    bool in_gate(kinetra::Vec2 point, float margin) const;
    /// Adds one piece of food: at a free point, or in the patch whose turn it is.
    void grow_piece();
    /// A point for a piece of food inside `patch`.
    kinetra::Vec2 patch_point(const Patch &patch);
    void rescue();
    /// The creatures and the food indexed by place for one decision (#649): what a creature
    /// senses, smells and imitates is looked up among those near it, not among all of them.
    /// Each lookup visits its matches in the order of creatures_ and food_, as a pass over all
    /// of them does, so a decision is the same with the index as without, bit for bit.
    struct Places {
        kinetra::PointIndex creatures{creatures_cell}, food{creatures_cell};
        /// The bounds of obstacles_, in an enclosed habitat; the open one finds its rocks by tile.
        kinetra::SpatialGrid obstacles{places_cell};
        /// The indices of the last lookup, kept for their storage.
        std::vector<std::size_t> found;
        /// The largest radius alive at the decision, which the sensing lists reach from.
        float largest{};
        /// Each creature's neighbors within the reach of its senses, widened as a lookup
        /// widens it, from one pass over `heard` (#649): those of creature i are
        /// heard_near[heard_starts[i]] up to heard_near[heard_starts[i + 1]], ascending.
        kinetra::PointIndex heard{creatures_cell};
        std::vector<std::uint32_t> heard_starts, heard_near;
        /// The neighbors and obstacles of the creature being sensed, kept for their storage.
        std::vector<Neighbor> near;
        std::vector<kinetra::ConvexShape> obstacles_near;
        /// The centers of the camps whose fire burns, which a mind can attend to.
        std::vector<kinetra::Vec2> fires;
    };
    /// World units per cell of the indices: about the reach of sight, so that a lookup of
    /// sight or hearing covers a few cells and each cell holds a few creatures.
    static constexpr float places_cell = 6;
    /// Cells of the point indices (kinetra::PointIndex), in world units, as measured fastest
    /// at 1,000 creatures (#649): a lookup of sight or hearing over several small cells tests
    /// fewer points than over a few large ones, and one of a touch mostly stays in one cell.
    static constexpr float creatures_cell = 4, touch_cell = 2;
    /// Indexes the food, the rocks and, with hunters, the creatures as a tick finds them, for
    /// its moves: food_at_tick_, rocks_at_tick_ and creatures_at_tick_.
    void index_tick();
    /// Indexes the creatures and the food where they stand now, into places_.
    void index_places();
    /// The centers of the camps whose fire burns.
    std::vector<kinetra::Vec2> fires() const;
    /// senses_of() and attractor_of(), looking up neighbors and food in `places` when given,
    /// which must hold the world as it stands, and among all of them otherwise.
    Senses senses_near(const Creature &creature, std::optional<std::uint32_t> *heard_from, Places *places,
                       Objects *objects = nullptr) const;
    std::optional<kinetra::Vec2> attractor_near(const Creature &creature, Places *places) const;
    void decide();
    /// Each creature's step toward its model, after every creature has decided.
    void imitate();
    /// Pushes overlapping creatures apart after the moves of a tick (WorldSettings::bodies),
    /// in up to `part_passes` passes, until no pair overlaps by more than Kinetra's slop.
    void part();
    /// What part() keeps over its passes: where parted_ holds each creature, who takes part
    /// in a pass and who touched another in it, the farthest a creature was pushed from where
    /// parted_ holds it, and whether a pair still pressed into each other.
    struct Parting {
        std::vector<kinetra::Vec2> bounds;
        std::vector<bool> active, touched;
        /// The longest touch, twice the largest radius alive, and how far the lists reach.
        float touch{}, listed{}, pushed{};
        bool pressed{};
    };
    /// How far apart part()'s lists hold pairs for bodies of size 1: below the cells of parted_.
    static constexpr float parting_listed = touch_cell * 0.98f;
    /// A creature's radius, by its size (BodyScale), and the largest of those alive; the
    /// largest is never below WorldSettings::creature_radius, so that the lookups of a world of
    /// small bodies reach as far as those of a world of size 1.
    float radius_of(const Creature &creature) const;
    float largest_radius() const;
    /// Takes the pair of `first` and `second` if they are both in the pass and touch: pushes
    /// them apart and counts them as touched.
    void part_pair(Parting &parting, std::size_t first, std::size_t second);
    /// Takes the pairs of `first` that a lookup in parted_ finds.
    void part_by_lookup(Parting &parting, std::size_t first);
    /// Whether part()'s lists still hold every pair a lookup would find, at the current push.
    bool part_lists_hold(const Parting &parting) const;
    /// One pass of part(): from the lists while they hold, by lookups after.
    void part_pass(Parting &parting);
    /// Accelerates `creature` as it decided and lets it travel for a tick.
    void move(Creature &creature);
    /// move() under Movement::body: one kinetra::step_heading_body() with the limits of its
    /// `scale`, then travel().
    void move_body(Creature &creature, const BodyScale &scale);
    /// Moves `creature` by `step` as far as the maze's walls let it, then puts it back at the
    /// surface of a rock it entered and inside the bounds, keeping only the part of its velocity
    /// along what stopped it; it counts a hit on the rift's gate and turns it to its velocity.
    void travel(Creature &creature, kinetra::Vec2 step);
    void eat(Creature &creature);
    void hunt(Creature &hunter);
    /// Under Ecology::flow: `hunter` takes FlowSettings::catch_share of what the caught `prey`
    /// holds, energy and grains, up to its limits (the energy beyond to heat, the grains as
    /// dung); the rest stays with the prey until it dies into the litter.
    void take_share(Creature &hunter, Creature &prey);
    void breed_and_die();
    /// Keeps `creature`, which dies of `cause` in this tick, in deaths_.
    void record_death(const Creature &creature, Cause cause);
    /// Whether a founder of `role` was given.
    bool has_founder(Role role) const;
    Creature founder_creature(bool mutate, Role role);
    /// The margin a body of `founder`'s size keeps from walls and bounds, for the hand's pack.
    float pack_margin(const Founder &founder) const;
    /// A creature of `founder`, at `at` or else at a free point of the world.
    Creature make_founder_creature(const Founder &founder, bool mutate, std::optional<kinetra::Vec2> at = {});
    /// The square within `radius` of the hand's `center` where a disc of `margin` may stand,
    /// clipped to a walled world's bounds; nullopt where none is left or `center` is not finite.
    std::optional<kinetra::Aabb> hand_square(kinetra::Vec2 center, float radius, float margin) const;
    /// A free point within `radius` of `center` in `square` (hand_square()) for a disc of
    /// `margin`, drawn from the placement stream as scatter_food() draws; nullopt when no try
    /// found one.
    std::optional<kinetra::Vec2> hand_point(kinetra::Vec2 center, kinetra::Aabb square, float radius,
                                            float margin);
    /// `brain` as a brain of the world's kind (Brain::as()); refuses a mind in a world of
    /// reflex brains with std::invalid_argument.
    Brain kind_of_world(const Brain &brain) const;
    /// Grazers caught this tick, by index into creatures_; they die at its end.
    std::vector<bool> caught_;
    /// During a decision with reward on: each creature's mind as it was before it decided.
    std::vector<MindState> earlier_minds_;
    /// Who died in the last tick (deaths()).
    std::vector<Death> deaths_;
    /// Settling, during a decision: what the grazers of each tribe carry, by tribe and kind,
    /// so that demand_of() need not count every creature for each one that asks (#649). Valid
    /// while `carried_counted_`; it leaves out `settling_`, the grazer settle() is at, whose
    /// load changes while it settles and is read as it stands.
    std::array<std::array<int, material_kinds>, 256> carried_by_tribe_{};
    bool carried_counted_{};
    const Creature *settling_{};
    /// The index of the last decision; see Places.
    Places places_;
    /// The food as it lay at the start of this tick's moves, for eat(): during the moves food
    /// is only eaten, never added, so a creature with no piece of it in reach eats nothing.
    kinetra::PointIndex food_at_tick_{touch_cell};
    /// The rocks of an enclosed habitat, for move(): a creature with no rock in reach as the
    /// tick moves it is stopped by none.
    kinetra::SpatialGrid rocks_at_tick_{places_cell};
    /// In a world with hunters, the creatures where the tick found them, for hunt(), and the
    /// farthest any of them has moved since: a grazer in a hunter's touch stood within that
    /// much more of it.
    kinetra::PointIndex creatures_at_tick_{touch_cell};
    float moved_most_{};
    /// The largest radius alive as the tick starts, for hunt().
    float largest_at_tick_{};
    /// The creatures where the moves of the tick left them, for part().
    kinetra::PointIndex parted_{touch_cell};
    /// The indices of the last lookup in food_at_tick_, rocks_at_tick_ or creatures_at_tick_.
    std::vector<std::size_t> found_at_tick_;
    /// Each creature's neighbors as part() lists them: those of creature i are
    /// near_at_tick_[near_starts_[i]] up to near_at_tick_[near_starts_[i + 1]]. Kept for
    /// their storage.
    std::vector<std::uint32_t> near_starts_, near_at_tick_;
    /// The creatures with a neighbor in part()'s lists, ascending.
    std::vector<std::uint32_t> crowded_at_tick_;
    /// During the moves of a tick: where each piece of food_at_tick_ lies now in food_, or
    /// past the end once it is eaten, and the reverse, which piece of the tick's start lies
    /// at each place of food_.
    std::vector<std::size_t> food_now_, food_first_;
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
    /// Settling: the grazers that know each craft, in the order of the ladder; the camps, the
    /// fires that burn, the huts and fields that stand, and the grazers that pull a cart; the
    /// kilns and engines that stand, the kilns that smoke, and the metal the camps hold.
    std::array<std::size_t, craft_count> knowing{};
    std::size_t camps{}, fires{}, huts{}, fields{}, carts{};
    std::size_t kilns{}, smoking{}, engines{}, metal{}, mines{};
    /// The mean diligence of the grazers, and the lowest and highest among them; zero without any.
    float diligence{}, least_diligence{}, most_diligence{};
    /// The mean mutation factors of the living, hunters included (Creature::mutation); 1
    /// without any.
    float mutation_chance{1}, mutation_strength{1};
};

/// Counts `world` as it stands.
Census census(const World &world);

} // namespace evo
