#pragma once

#include "evo/bonds.h"
#include "evo/brain.h"
#include "evo/carcass.h"
#include "evo/climate.h"
#include "evo/crafting.h"
#include "evo/ecology.h"
#include "evo/flood.h"
#include "evo/genes.h"
#include "evo/ground.h"
#include "evo/open_terrain.h"
#include "evo/regions.h"
#include "evo/river.h"
#include "evo/roads.h"
#include "evo/rules.h"
#include "evo/senses.h"
#include "evo/settling.h"
#include "evo/stores.h"

#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/pipeline.h>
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
#include <string>
#include <string_view>
#include <vector>

namespace evo {

enum class Habitat { meadow, maze, rift, open, river, regions };
inline constexpr std::array<Habitat, 4> habitats{Habitat::meadow, Habitat::maze, Habitat::rift,
                                                 Habitat::open};
inline constexpr std::array<Habitat, 6> all_habitats{Habitat::meadow, Habitat::maze,  Habitat::rift,
                                                     Habitat::open,   Habitat::river, Habitat::regions};
constexpr bool endless(Habitat habitat) {
    return habitat == Habitat::open || habitat == Habitat::regions;
}
constexpr bool has_river(Habitat habitat) {
    return habitat == Habitat::river || habitat == Habitat::regions;
}

std::string_view habitat_name(Habitat habitat);
std::optional<Habitat> habitat_named(std::string_view name);

enum class Movement : std::uint8_t { glide, body };

inline constexpr Movement default_movement = Movement::body;

std::string_view movement_name(Movement movement);
std::optional<Movement> movement_named(std::string_view name);

inline constexpr int rift_hits_to_open = 12;

inline constexpr float experience_learning_rate = 0.1f;

namespace rewards {
inline constexpr float meal = 1, child = 1, warmth_per_second = 0.1f;
}

enum class Role : std::uint8_t { grazer, hunter };

constexpr Level level_of(Role role) {
    return role == Role::hunter ? Level::hunters : Level::grazers;
}

enum class Handicap : std::uint8_t { none, deaf, mute };

struct NightSettings {
    bool on{false};
    float day_seconds{240}, night_seconds{60};
    int pack{0};
    float pack_share{1.f / 6};
    int pack_limit{8};
    float edge{6};
    bool shelter{true};
};

struct WorldSettings {
    kinetra::Vec2 half_extents{32, 20};
    float tick_seconds{1.f / 60};
    int decision_ticks{6};

    float creature_radius{0.5f}, max_speed{4}, max_acceleration{12};
    float turn_time{0.1f}, turn_rate{6};
    SenseRange sense{};
    float smell_ranges{3};

    Habitat habitat{Habitat::meadow};
    Region start{Region::meadow};
    int rocks{7};
    float rock_radius_min{1.2f}, rock_radius_max{3};

    float food_per_second{14};
    int food_limit{260}, food_at_start{160};
    float food_radius{0.25f}, food_energy{1};
    int food_patches{0};
    float patch_radius{3};
    int patch_pieces{160};
    int hand_pieces{12};
    float hand_radius{2.5f};
    int hand_stones{4}, hand_wood{5};
    float drought_seconds{60};
    float drought_factor{0.5f};
    float flood_radius{6}, flood_seconds{60}, flood_wash{3};
    int hand_hunters{3};

    int founders{48}, hunters{0};
    bool mutate_founders{true};
    NightSettings night{};
    float birth_energy{2}, breed_energy{4}, energy_limit{5};
    float rest_cost{0.06f}, speed_cost{0.1f}, call_cost{0.03f};
    float prey_energy{0.6f};
    float lifespan{90};
    bool bodies{true};
    int population_limit{320};
    int rescue_below{6}, hunter_rescue_below{2};
    float rescue_seconds{1};

    float mutation_chance{0.08f}, mutation_strength{0.12f};
    BrainKind brain_kind{BrainKind::reflex};
    Movement movement{Movement::glide};
    Ecology ecology{Ecology::pieces};
    FlowSettings flow{};
    GroundSettings ground{};
    ClimateSettings climate{};
    CarcassSettings carcasses{};
    GrowthSettings growth{};
    RoadSettings roads{};
    StoreSettings stores{};
    BondSettings bonds{};
    float imitation_rate{0};
    float experience_rate{0};
    float reward_rate{0};
    bool tools{};

    bool settling{};
    float material_per_second{1.5f};
    int material_limit{24};
    float camp_radius{2}, camp_spacing{16};
    int pile_limit{12};
    int hearth_stones{3}, fire_wood{3};
    float fire_wood_seconds{12}, fire_glow{6}, fire_rest_share{0.5f};
    float discovery_chance{0.05f};
    int crafts{static_cast<int>(craft_count)};
    float site_distance{4}, craft_chance{0.15f};
    int hut_wood{4}, hut_stone{2};
    float hut_shelter{1.5f};
    int field_wood{4};
    float field_radius{2}, sow_cost{0.5f};
    int sow_seeds{2}, field_seeds{6}, field_pieces{8};
    float ripen_seconds{3};
    int cart_wood{4}, cart_limit{2}, cart_load{6};
    int kiln_wood{2}, kiln_stone{4}, metal_limit{4}, smelt_stones{2};
    float smelt_seconds{6}, smoke_reach{8};
    int engine_metal{2}, engine_wood{2}, engine_wear{4};
    float engine_seconds{3}, engine_ripen{0.5f};
    float diligence{0.675f}, diligence_drift{0.05f};
    bool across{true};
    float body_drift{0};
    float temperament_drift{0};
    float mutation_adaptation{0};
};

void validate(const WorldSettings &settings);

int ticks_per_second(const WorldSettings &settings);

WorldRules own_rules(const WorldSettings &settings);

WorldSettings with_patches(WorldSettings settings);

struct Founder {
    Brain brain;
    std::uint8_t tribe{};
    Role role{Role::grazer};
    Handicap handicap{Handicap::none};
    std::uint8_t know_how{};
    Body body{};
    Temperament temperament{};
    Mutation mutation{};
    Preferences preferences{};
};

struct Patch {
    kinetra::Vec2 center;
    int grown{};
};

struct Creature {
    kinetra::Vec2 position, velocity;
    kinetra::Vec2 facing{1, 0};
    float angular_velocity{};
    Senses felt{};
    Action action;
    float energy{}, age{};
    Brain brain;
    Brain learned;
    MindState mind{};
    Objects seen{};
    bool exploring{};
    bool at_rift_gate{};
    Crafting crafting;
    std::array<std::uint8_t, material_kinds> carried{};
    bool wears_road{}, on_road{};
    Wayfare wayfare{};
    bool cart{};
    Body body;
    Temperament temperament;
    Mutation mutation;
    std::uint8_t know_how{};
    std::uint32_t id{}, parent{};
    std::uint32_t generation{};
    std::uint8_t tribe{};
    Role role{Role::grazer};
    Handicap handicap{Handicap::none};
    std::uint32_t eaten{}, children{};
    std::int32_t grains{};
    std::optional<std::uint32_t> heard_from{};
    std::optional<Haul> haul{};
    std::vector<Acquaintance> known{};
    bool ate{};
    std::optional<std::uint32_t> second_parent{};
    std::uint32_t carried_generation{};
    Preferences preferences{};
};

float youth_of(const Creature &creature, const WorldSettings &settings);
float grown_up(const Creature &creature, const WorldSettings &settings);
BodyScale scale_of(const Creature &creature, const WorldSettings &settings);
inline float body_radius(const Creature &creature, const WorldSettings &settings) {
    const float radius = settings.creature_radius * creature.body.size;
    return settings.growth.on ? radius * grown_size(settings.growth, grown_up(creature, settings)) : radius;
}
float most_energy(const Creature &creature, const WorldSettings &settings);
float split_energy(const Creature &creature, const WorldSettings &settings);
float flesh_of(const Creature &creature, const WorldSettings &settings);
float newborn_energy(const Creature &creature, const WorldSettings &settings);

inline constexpr float hungry_share = 0.5f;

enum class Cause : std::uint8_t { starved, aged, caught, left };

struct Death {
    std::uint32_t id{}, parent{}, generation{};
    std::uint8_t tribe{};
    Role role{Role::grazer};
    Cause cause{Cause::starved};
    kinetra::Vec2 position, facing{1, 0};
    Body body{};
    float grown{1};
    float age{};
    std::uint32_t eaten{}, children{};
    std::uint8_t know_how{};
};

struct Gifts {
    std::uint64_t count{};
    double energy{};
    bool operator==(const Gifts &) const = default;
};

struct Tally {
    std::uint64_t births{}, starved{}, aged{}, eaten{}, caught{}, rescued{};
    std::uint64_t stones_collected{}, wedges_crafted{}, wedges_used{}, useful_wedges{};
    std::uint64_t gathered{}, delivered{}, tries{}, found{}, fires_lit{};
    std::uint64_t huts{}, fields{}, carts{}, sown{}, ripened{};
    std::uint64_t kilns{}, smelted{}, engines{}, engine_sown{}, smothered{};
    std::uint64_t mines{}, mined{};
    std::uint64_t scattered{};
    std::uint64_t hand_fires{};
    std::uint64_t hand_stones{};
    std::uint64_t hand_wood{};
    std::uint64_t droughts{};
    std::uint64_t floods{};
    std::uint64_t hand_hunters{};
    std::uint64_t moved{};
    std::uint64_t nights{}, night_hunters{};
    std::uint64_t crossings{};
    std::uint64_t newcomers{};
    std::uint64_t stores{}, hauls{}, hauled{};
    Gifts to_kin{}, to_friends{};

    bool touched() const {
        return scattered > 0 || hand_fires > 0 || hand_stones > 0 || hand_wood > 0 || droughts > 0 ||
               floods > 0 || hand_hunters > 0 || moved > 0 || newcomers > 0;
    }
};

inline constexpr std::uint8_t first_newcomer_tribe = 4;
inline constexpr std::size_t newcomer_lines = 4, newcomer_count = 8;

struct Arrival {
    std::uint64_t tick{};
    std::uint32_t first{};
    std::string name;
};

using Arrivals = std::array<std::optional<Arrival>, newcomer_lines>;

class World {
    struct Decide {
        void run(World &world) const;
    };
    struct PrepareTick {
        void run(World &world) const;
    };
    struct MoveAndEat {
        void run(World &world) const;
    };
    struct PartBodies {
        void run(World &world) const;
    };
    struct OpenRift {
        void run(World &world) const;
    };
    struct BreedAndDie {
        void run(World &world) const;
    };
    struct GetToKnow {
        void run(World &world) const;
    };
    struct GrowFood {
        void run(World &world) const;
    };
    struct WorkCamps {
        void run(World &world) const;
    };
    struct DecayCarcasses {
        void run(World &world) const;
    };
    struct WearGround {
        void run(World &world) const;
    };
    struct GrowMaterials {
        void run(World &world) const;
    };
    struct Rescue {
        void run(World &world) const;
    };
    struct CountDrought {
        void run(World &world) const;
    };
    struct CountFlood {
        void run(World &world) const;
    };
    struct AdvanceClock {
        void run(World &world) const;
    };
    struct TurnNight {
        void run(World &world) const;
    };

  public:
    using TickPipeline =
        kinetra::Pipeline<World, Decide, PrepareTick, MoveAndEat, PartBodies, OpenRift, BreedAndDie,
                          GetToKnow, GrowFood, WorkCamps, DecayCarcasses, WearGround, GrowMaterials, Rescue,
                          CountDrought, CountFlood, AdvanceClock, TurnNight>;

    World(const WorldSettings &settings, std::uint32_t seed, std::span<const Founder> founders);

    void tick();
    TickPipeline &tick_pipeline() { return tick_; }
    const TickPipeline &tick_pipeline() const { return tick_; }

    const WorldRules &rules() const { return rules_; }
    void set_rules(const WorldRules &rules);

    int scatter_food(kinetra::Vec2 center);
    bool hand_reaches(kinetra::Vec2 point) const;

    bool light_camp_fire(kinetra::Vec2 point);
    const Camp *hearth_to_light(kinetra::Vec2 point) const;
    bool give_stone(kinetra::Vec2 point);
    bool give_wood(kinetra::Vec2 point);
    const Camp *camp_at(kinetra::Vec2 point) const;
    const Camp *camp_for_hand(kinetra::Vec2 point) const;
    bool start_drought();
    std::uint64_t drought_ticks() const { return drought_ticks_; }
    double drought_left() const { return static_cast<double>(drought_ticks_) * settings_.tick_seconds; }
    bool start_flood(kinetra::Vec2 point);
    bool flood_reaches(kinetra::Vec2 point) const;
    const std::optional<Flood> &flood() const { return flood_; }
    double flood_left() const {
        return flood_ ? static_cast<double>(flood_->ticks_left) * settings_.tick_seconds : 0;
    }
    bool flooded(kinetra::Vec2 point, float margin = 0) const {
        return flood_ && flood_->covers(point, margin);
    }
    enum class Standing : std::uint8_t { free, outside, flooded, blocked, taken };
    Standing standing(kinetra::Vec2 point, float radius) const;
    bool can_stand(kinetra::Vec2 point, float radius) const {
        return standing(point, radius) == Standing::free;
    }
    Standing standing_for(const Creature &creature, kinetra::Vec2 point) const;
    bool move_creature(std::uint32_t id, kinetra::Vec2 point);
    int release_hunters(kinetra::Vec2 center, const Founder &founder);
    int pack_size(kinetra::Vec2 center, const Founder &founder) const;

    void admit_founders(std::span<const Founder> arrivals);
    std::uint8_t admit_line(const Founder &founder, const std::string &name);
    const Arrivals &arrivals() const { return arrivals_; }

    void store(std::ostream &out) const;
    static World restored(std::istream &in, const WorldSettings &rules);
    std::uint64_t fingerprint() const;

    std::uint32_t seed() const { return seed_; }
    std::span<const Founder> founders() const { return founders_; }

    const WorldSettings &settings() const { return settings_; }
    std::span<const Creature> creatures() const { return creatures_; }
    std::span<const kinetra::Vec2> food() const { return food_; }
    std::span<const Patch> patches() const { return patches_; }
    std::span<const Neighbor> rocks() const { return rocks_; }
    std::span<const kinetra::Aabb> walls() const { return walls_; }
    std::span<const kinetra::ConvexShape> obstacles() const { return obstacles_; }
    kinetra::Aabb bounds() const { return bounds_; }
    const Plants *plants() const { return plants_ ? &*plants_ : nullptr; }
    const Ground *ground() const { return ground_ ? &*ground_ : nullptr; }
    const Roads *roads() const { return roads_ ? &*roads_ : nullptr; }
    const Carcasses *carcasses() const { return carcasses_ ? &*carcasses_ : nullptr; }
    std::optional<float> season(kinetra::Vec2 point) const;
    const OpenTerrain *open_terrain() const { return open_ ? &*open_ : nullptr; }
    void explore(kinetra::Aabb view);
    std::optional<kinetra::Aabb> rift_gate() const { return rift_gate_; }
    const River *river() const { return river_ ? &*river_ : nullptr; }
    std::span<const Trip> trips() const { return trips_; }
    std::optional<kinetra::Aabb> beyond_rift() const { return beyond_rift_; }
    bool has_regions() const { return settings_.habitat == Habitat::regions; }
    bool reached(Region region) const { return reached_[static_cast<std::size_t>(region)]; }
    int rift_hits() const { return rift_hits_; }
    int rift_damage() const;
    std::span<const kinetra::Vec2> stones() const { return stones_; }
    std::optional<std::array<kinetra::Vec2, 2>> work_sites() const { return work_sites_; }
    std::span<const Loose> materials() const { return materials_; }
    std::span<const Camp> camps() const { return camps_; }
    std::span<const Camp> camps_left() const { return camps_left_; }
    std::span<const Event> chronicle() const { return chronicle_; }
    std::span<const Death> deaths() const { return deaths_; }
    bool lit(kinetra::Vec2 point) const;
    bool sheltered(kinetra::Vec2 point) const;
    bool night() const;
    bool night_hunter(const Creature &creature) const;
    struct NightClock {
        bool night{};
        bool moonlit{};
        int count{};
        int seconds_left{};
    };
    std::optional<NightClock> night_clock() const;
    bool smoky(kinetra::Vec2 point) const;
    const Tally &tally() const { return tally_; }
    Senses senses_of(const Creature &creature, std::optional<std::uint32_t> *heard_from = nullptr,
                     Objects *objects = nullptr) const;
    float call_of(const Creature &creature, float wanted) const;
    std::optional<kinetra::Vec2> goal_of(const Creature &creature) const;
    std::optional<kinetra::Vec2> attractor_of(const Creature &creature) const;
    std::uint64_t ticks() const { return ticks_; }
    double seconds() const { return static_cast<double>(ticks_) * settings_.tick_seconds; }

  private:
    struct Restored {};
    World(const WorldSettings &settings, Restored);
    void rebuild_obstacles();

    enum class FoodSource : std::uint8_t { grown, hand, steady };

    TickPipeline tick_;
    WorldSettings settings_;
    WorldRules rules_;
    std::uint32_t seed_{};
    std::vector<Founder> founders_;
    std::vector<Creature> creatures_;
    std::vector<kinetra::Vec2> food_;
    std::vector<FoodSource> food_sources_;
    std::vector<Patch> patches_;
    std::size_t next_patch_{};
    std::vector<kinetra::Vec2> stones_;
    std::vector<Loose> materials_;
    std::vector<Camp> camps_;
    std::vector<Event> chronicle_;
    float material_due_{};
    std::uint64_t material_turns_{};
    std::vector<Neighbor> rocks_;
    std::vector<kinetra::Aabb> walls_;
    kinetra::Aabb bounds_;
    std::optional<OpenTerrain> open_;
    std::optional<Plants> plants_;
    std::optional<Ground> ground_;
    std::optional<Roads> roads_;
    std::optional<Climate> climate_;
    std::optional<Carcasses> carcasses_;
    std::optional<kinetra::Aabb> rift_gate_, beyond_rift_;
    std::array<bool, region_count> reached_{};
    std::optional<River> river_;
    std::vector<Trip> trips_;
    std::vector<std::size_t> trip_paths_;
    std::optional<std::array<kinetra::Vec2, 2>> work_sites_;
    int rift_hits_{};
    std::vector<kinetra::ConvexShape> obstacles_;
    Tally tally_;
    std::optional<Founder> night_hunter_;
    std::uint32_t night_first_{}, night_pack_{};
    std::uint64_t ticks_{};
    std::uint32_t next_id_{1};
    std::array<std::size_t, 2> next_founder_{};
    float food_due_{};
    std::uint64_t drought_ticks_{};
    std::optional<Flood> flood_;
    std::vector<WayOut> ways_out_;
    std::array<float, 2> rescue_due_{};
    std::mt19937 placement_, mutation_, exploration_, tool_choice_, discovery_, trait_, genome_, mating_;
    static constexpr std::uint32_t genome_stream = 0x47454e45u;
    static constexpr std::uint32_t mating_stream = 0x4d415445u;
    static constexpr std::uint32_t plants_stream = 0x504c4e54u;

    kinetra::Vec2 free_point(float margin);
    kinetra::Vec2 free_point(float margin, kinetra::Aabb region);
    kinetra::Vec2 free_point(float margin, kinetra::Aabb region, std::mt19937 &random);
    kinetra::Aabb box_round(kinetra::Vec2 center) const;
    std::vector<kinetra::Vec2> homes() const;
    struct ResourceBox {
        kinetra::Aabb area;
        bool round_creature{};
    };
    struct ResourcePoint {
        kinetra::Vec2 at;
        bool round_creature{};
    };
    ResourceBox region_resource_box(float home_share, std::mt19937 &random);
    kinetra::Aabb first_ground() const;
    bool on_first_ground() const { return has_regions() && settings_.settling && tally_.fires_lit == 0; }
    ResourceBox resource_box(std::mt19937 &random);
    ResourcePoint resource_point(float margin, std::mt19937 &random);
    void grow_wood_near_bank();
    void grow_stone_across();
    bool on_stone_ground(const Loose &piece) const;
    kinetra::Aabb prey_box();
    std::optional<kinetra::Vec2> night_point(float margin, kinetra::Aabb around);
    void see_regions();
    void explore_around();
    std::span<const kinetra::Aabb> walls_at(kinetra::Vec2 position);
    std::span<const kinetra::Aabb> walls_and_edges();
    bool shut_in(kinetra::Vec2 point, float margin) const;
    bool walled_off(kinetra::Vec2 from, kinetra::Vec2 to) const;
    void open_region_rift(kinetra::Aabb gate);
    void touch_region_gate(Creature &creature, float wanted, float radius);
    bool far_from_creatures(kinetra::Vec2 point) const;
    void add_wall(kinetra::Aabb bounds);
    std::array<kinetra::Aabb, 4> boundary_walls() const;
    void add_boundary_obstacles();
    void open_rift(kinetra::Aabb gate);
    void set_up_crafting();
    void add_stones(int count);
    void work(Creature &creature);
    void drop_materials(const Creature &creature);
    void settle(Creature &creature);
    void wayfare(Creature &creature);
    void begin_trip(Creature &creature) const;
    void begin_trip_knowing_ford(Creature &creature) const;
    void end_trip(Creature &creature, kinetra::Vec2 stone);
    void bring_across(Creature &creature, Camp &camp);
    std::optional<Ford> dry_ford(Ford known) const;
    float off_the_way(kinetra::Vec2 position, const Camp &camp) const;
    const Camp *camp_whose_way(const Creature &creature) const;
    std::optional<Ford> sets_out(const Creature &creature, int stone_wanted) const;
    std::optional<kinetra::Vec2> way_across(const Creature &creature, int carrying, int stone_wanted) const;
    void lay_hearth_stones();
    void use_camp(Camp &camp, Creature &creature);
    bool tend_fire(Camp &camp, Creature &creature);
    void start_fire(Camp &camp);
    bool wants(const Camp &camp, Craft craft) const;
    void raise(Camp &camp, Craft craft);
    std::optional<kinetra::Vec2> free_site(const Camp &camp, float radius) const;
    bool clear(kinetra::Vec2 center, float radius) const;
    bool off_rocks(kinetra::Vec2 center, float radius, bool also_unseen = false) const;
    bool within_world(kinetra::Vec2 point, float radius) const;
    bool on_land(kinetra::Vec2 point, float radius) const;
    const WayOut &way_out(float radius);
    int stones_wanted(const Camp &camp) const;
    std::optional<std::size_t> mine_for(const Creature &creature, float reach, int stone_needed) const;
    bool mine_stone(Creature &creature, int stone_needed);
    int load_limit(const Creature &creature) const;
    float haul_reach() const;
    float home_range(const Creature &creature) const;
    void grow_materials();
    void lay_material(kinetra::Vec2 point, Material kind);
    void burn_fires();
    void ripen_fields();
    void smelt();
    void run_engines();
    struct Cost {
        int wood{}, stone{}, metal{};
    };
    Cost cost_of(Craft craft) const;
    void leave_camps();
    void drop_carried(const Creature &creature);
    bool can_settle(const Creature &creature) const;
    struct Errand {
        kinetra::Vec2 at;
        bool heads_home{}, to_camp{};
    };
    std::optional<Errand> settle_target(const Creature &creature, float reach) const;
    std::optional<std::size_t> home_of(const Creature &creature, bool dry = false) const;
    kinetra::Vec2 disc_point(kinetra::Vec2 center, float radius, std::mt19937 &random);
    int pile_wanted(const Camp &camp, std::size_t kind) const;
    int pile_limit_of(const Camp &camp, std::size_t kind) const;
    bool takes(const Camp &camp, std::size_t kind) const;
    bool raise_store(Camp &camp, const Creature &creature);
    struct Load {
        std::size_t to{}, kind{};
        int pieces{};
    };
    int under_way_to(const Camp &camp, std::size_t kind) const;
    std::optional<Load> load_to_haul(const Camp &giver) const;
    bool set_out_with_load(Creature &creature, Camp &giver);
    std::optional<std::size_t> haul_end(const Creature &creature) const;
    std::array<int, material_kinds> demand_of(std::uint8_t tribe) const;
    void count_carried();
    void count_carried(const Creature &creature, int sign);
    std::optional<std::size_t> camp_for(const Creature &creature) const;
    std::optional<std::size_t> wanted_piece(kinetra::Vec2 position, float reach,
                                            const std::array<int, material_kinds> &demand) const;
    bool camp_fits(kinetra::Vec2 center, std::uint8_t tribe) const;
    bool region_camp_fits(kinetra::Vec2 center, std::uint8_t tribe) const;
    bool hunter_in_sight(const Creature &creature) const;
    bool can_work(const Creature &creature) const;
    std::optional<kinetra::Vec2> work_target(const Creature &creature, float reach) const;
    std::optional<std::size_t> nearest_stone(kinetra::Vec2 position, float reach) const;
    kinetra::Vec2 clear_wall_step(std::span<const kinetra::Aabb> walls, kinetra::Vec2 position,
                                  kinetra::Vec2 step, float radius) const;
    kinetra::Vec2 slide(Creature &creature, std::span<const kinetra::Aabb> walls, kinetra::Vec2 step,
                        float radius) const;
    void grow_out_of_walls(Creature &creature, std::span<const kinetra::Aabb> walls, float radius) const;
    void turn_night();
    void tell_night_deaths();
    void grow_food();
    void grow_plants();
    bool fruit_fits(kinetra::Vec2 point) const;
    void cover_revealed(bool at_start = false);
    void rest_squares();
    std::vector<PlantMark> plant_marks() const;
    bool in_gate(kinetra::Vec2 point, float margin) const;
    bool make_room();
    struct FoodSeason {
        float round_creatures{1}, most{1};
    };
    FoodSeason food_season() const;
    void grow_piece(const std::optional<FoodSeason> &season);
    void lay_food(kinetra::Vec2 point, FoodSource source);
    void wear_ground();
    float field_pace(kinetra::Vec2 field) const;
    kinetra::Vec2 patch_point(const Patch &patch, std::mt19937 &random);
    void rescue();
    struct Places {
        kinetra::PointIndex creatures{creatures_cell}, food{creatures_cell};
        kinetra::SpatialGrid obstacles{places_cell};
        std::vector<std::size_t> found;
        float largest{};
        kinetra::PointIndex heard{creatures_cell};
        std::vector<std::uint32_t> heard_starts, heard_near;
        std::vector<Neighbor> near;
        std::vector<kinetra::ConvexShape> obstacles_near;
        std::vector<kinetra::Vec2> fires;
        bool heads_home{};
    };
    static constexpr float places_cell = 6;
    static constexpr float creatures_cell = 4, touch_cell = 2;
    void index_tick();
    void index_places();
    std::vector<kinetra::Vec2> fires() const;
    Senses senses_near(const Creature &creature, std::optional<std::uint32_t> *heard_from, Places *places,
                       Objects *objects = nullptr) const;
    std::optional<Errand> errand_near(const Creature &creature, Places *places) const;
    std::optional<kinetra::Vec2> attractor_near(const Creature &creature, Places *places) const;
    void decide();
    void imitate();
    void part();
    struct Parting {
        std::vector<kinetra::Vec2> bounds;
        std::vector<bool> active, touched;
        float touch{}, listed{}, pushed{};
        bool pressed{};
    };
    static constexpr float parting_listed = touch_cell * 0.98f;
    float radius_of(const Creature &creature) const;
    float largest_radius() const;
    void part_pair(Parting &parting, std::size_t first, std::size_t second);
    void part_by_lookup(Parting &parting, std::size_t first);
    bool part_lists_hold(const Parting &parting) const;
    void part_pass(Parting &parting);
    void live(Creature &creature);
    void move(Creature &creature, float pace);
    void move_body(Creature &creature, const BodyScale &scale, float pace);
    float pace_of(const Creature &creature) const { return creature.on_road ? settings_.roads.faster : 1.f; }
    bool in_camp(kinetra::Vec2 point) const;
    bool blocked(kinetra::Vec2 from, kinetra::Vec2 to) const;
    bool water_between(kinetra::Vec2 from, kinetra::Vec2 to) const;
    void travel(Creature &creature, kinetra::Vec2 step, float wash = 0);
    void travel_by_water(Creature &creature, kinetra::Vec2 step, float wash);
    void walk(Creature &creature, kinetra::Vec2 step);
    float wash_step() const { return settings_.flood_wash * settings_.tick_seconds; }
    void eat(Creature &creature);
    void hunt(Creature &hunter);
    void take_share(Creature &hunter, Creature &prey);
    bool fed(const Creature &creature) const;
    Creature *mate_of(const Creature &creature);
    Preferences preferences_held(const Founder &founder) const;
    void breed_and_die();
    void meet();
    void share();
    bool in_range(const Creature &from, const Creature &to, float radii) const;
    bool close_to(const Creature &one, const Creature &other) const;
    std::optional<kinetra::Vec2> way_to_partner(const Creature &creature) const;
    bool calls_a_friend(const Creature &creature) const;
    void write(std::ostream &out, bool as_shown) const;
    void record_death(const Creature &creature, Cause cause);
    void lay_carcass(const Creature &creature, Cause cause, float swallowed = 0);
    void feed_on_carcasses();
    void decay_carcasses();
    bool has_founder(Role role) const;
    Creature founder_creature(bool mutate, Role role);
    float pack_margin(const Founder &founder) const;
    Creature make_founder_creature(const Founder &founder, bool mutate, std::optional<kinetra::Vec2> at = {},
                                   kinetra::Vec2 toward = {});
    std::optional<kinetra::Aabb> hand_square(kinetra::Vec2 center, float radius, float margin) const;
    std::optional<kinetra::Vec2> hand_point(kinetra::Vec2 center, kinetra::Aabb square, float radius,
                                            float margin);
    Brain kind_of_world(const Brain &brain) const;
    std::vector<bool> caught_;
    std::vector<float> swallowed_;
    std::vector<MindState> earlier_minds_;
    std::vector<Death> deaths_;
    std::vector<Camp> camps_left_;
    std::array<std::array<int, material_kinds>, 256> carried_by_tribe_{};
    bool carried_counted_{};
    const Creature *settling_{};
    Places places_;
    kinetra::PointIndex food_at_tick_{touch_cell};
    kinetra::SpatialGrid rocks_at_tick_{places_cell};
    kinetra::PointIndex creatures_at_tick_{touch_cell};
    float moved_most_{};
    float largest_at_tick_{};
    kinetra::PointIndex parted_{touch_cell};
    std::vector<std::size_t> found_at_tick_;
    std::vector<kinetra::Aabb> walls_and_edges_;
    std::vector<std::uint32_t> near_starts_, near_at_tick_;
    std::vector<std::uint32_t> crowded_at_tick_;
    std::vector<std::size_t> food_now_, food_first_;
    Arrivals arrivals_{};
};

struct Census {
    std::size_t population{}, food{};
    float mean_generation{}, mean_energy{};
    std::uint32_t max_generation{};
    std::vector<std::size_t> tribes;
    std::size_t hunters{};
    std::size_t calling{};
    std::array<std::size_t, craft_count> knowing{};
    std::size_t camps{}, fires{}, huts{}, fields{}, carts{};
    std::size_t kilns{}, smoking{}, engines{}, metal{}, mines{}, stores{};
    float diligence{}, least_diligence{}, most_diligence{};
    float mutation_chance{1}, mutation_strength{1};
};

enum class Counted : std::uint8_t { everyone, residents };
Census census(const World &world, Counted counted = Counted::everyone);

}
