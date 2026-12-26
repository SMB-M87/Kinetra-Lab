#pragma once

#include "dotio/ai/passing.h"
#include "dotio/ai/pursuit_search.h"
#include "dotio/ai/tracker.h"
#include "dotio/difficulty.h"
#include "dotio/entities/ally.h"
#include "dotio/entities/arrow.h"
#include "dotio/entities/bolt.h"
#include "dotio/entities/cages.h"
#include "dotio/entities/crates.h"
#include "dotio/entities/enemy.h"
#include "dotio/entities/hunts.h"
#include "dotio/entities/neighbors.h"
#include "dotio/entities/pickups.h"
#include "dotio/entities/player.h"
#include "dotio/entities/projectiles.h"
#include "dotio/moments.h"
#include "dotio/navigation/grid.h"
#include "dotio/round.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/passing_coordinator.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <istream>
#include <memory>
#include <optional>
#include <ostream>
#include <random>
#include <span>
#include <vector>

namespace dotio {
struct RandomStreams {
    std::mt19937 population{0};
    std::mt19937 wander{0};
    std::mt19937 behavior{0};
    std::mt19937 placement{0};
    std::mt19937 search{0};
    std::mt19937 gifts{0};
    std::mt19937 elites{0};
    std::mt19937 allies{0};
    std::mt19937 hunter{0};
    void seed(std::uint32_t seed);
};

class Simulation {
    float tick_rate_{1.0f / 20.0f};
    dotio::Player player_;
    dotio::Player ghost_;
    TrackerData<Enemy, 666> enemies_;
    dotio::Grid grid_;
    float spawn_credit_{};
    bool table_filled_{};
    double survival_seconds_{};
    std::uint64_t resets_{};
    std::uint64_t smoothing_fallbacks_{};
    Balance balance_;
    std::uint32_t seed_{};
    RandomStreams random_;
    int offset_row_{}, offset_column_{};
    std::array<int, 4> resident_cells_{-1, -1, -1, -1};
    Crates crates_;
    Pickups pickups_;
    Cages cages_;
    Ally ally_{this};
    Projectiles projectiles_;
    Moments moments_;
    EnemyPassing passing_;
    PursuitPlanner pursuit_;
    PursuitPlanner hunter_pursuit_{PursuitParty::hunter};
    Hunts hunts_;

    Neighbors neighbors_;

    AfterDeath after_death_{AfterDeath::restart};
    std::optional<RoundEnd> last_round_;
    bool waiting_{};
    int round_kills_{};
    std::uint64_t bolts_shot_{};
    float highest_bolt_speed_{};
    std::uint64_t round_ticks_{};
    std::array<float, RoundEnd::trace_samples - 1> trace_{};
    std::size_t trace_count_{};
    bool invulnerable_used_{};
    bool balance_changed_{};

    void start_round();
    void lay_dead_ends();
    void make_room_for_spawn(kinetra::Vec2 center, kinetra::Vec2 active_half);
    bool balance_off_preset() const;
    Simulation(const Simulation &) = default;

  public:
    explicit Simulation(Difficulty difficulty = Difficulty::medium) : balance_(difficulty) {}
    Simulation &operator=(const Simulation &) = delete;
    Neighbors &neighbors() { return neighbors_; }

    void initialize(std::uint32_t seed, Difficulty difficulty = Difficulty::medium);
    std::unique_ptr<Simulation> copy() const;
    void roll_anew(std::uint32_t dice) { random_.seed(dice); }
    void store(std::ostream &out) const;
    void restore(std::istream &in);
    std::uint64_t fingerprint() const;
    std::uint32_t seed() const { return seed_; }
    const DifficultySettings &difficulty_settings() const { return balance_.settings; }
    DifficultySettings &settings() { return balance_.settings; }
    EnemyTuning &enemy_tuning() { return balance_.tuning; }
    const EnemyTuning &enemy_tuning() const { return balance_.tuning; }
    void reset_tuning();
    std::mt19937 &wander_random() { return random_.wander; }
    std::mt19937 &behavior_random() { return random_.behavior; }
    std::mt19937 &search_random() { return random_.search; }
    std::mt19937 &hunter_random() { return random_.hunter; }

    void reset();
    std::uint64_t reset_count() const { return resets_; }
    int round_kills() const { return round_kills_; }
    std::uint64_t bolts_shot() const { return bolts_shot_; }

    AfterDeath after_death() const { return after_death_; }
    void set_after_death(AfterDeath after_death) { after_death_ = after_death; }
    void end_round(DeathCause cause, kinetra::Vec2 from);
    const RoundEnd *round_over() const { return waiting_ ? &*last_round_ : nullptr; }
    const std::optional<RoundEnd> &last_round() const { return last_round_; }
    bool round_counts() const;
    std::span<const Moment> moments() const { return moments_.all(); }
    void clear_moments() { moments_.clear(); }
    void add_moment(const Moment &moment) { moments_.add(moment); }
    void continue_round();
    void finish_tick(bool invulnerable);
    std::uint64_t smoothing_fallbacks() const { return smoothing_fallbacks_; }
    void count_smoothing_fallbacks(int fallbacks) { smoothing_fallbacks_ += std::uint64_t(fallbacks); }
    double survival_seconds() const { return survival_seconds_; }
    float round_progress() const { return float(std::clamp(survival_seconds_ / 300.0, 0.0, 1.0)); }
    float elite_share() const {
        const auto &settings = balance_.settings;
        return kinetra::lerp(settings.first_elite_share, settings.later_elite_share, round_progress());
    }
    kinetra::Vec2 spawn_half(kinetra::Vec2 normal_half, kinetra::Vec2 active_half) const {
        const float progress = round_progress();
        const auto initial = normal_half * 1.75f;
        return {std::min(active_half.x, initial.x + (active_half.x - initial.x) * progress),
                std::min(active_half.y, initial.y + (active_half.y - initial.y) * progress)};
    }
    kinetra::Vec2 stream_around_player();
    math::GridEntry window_corner() const { return {offset_row_, offset_column_}; }
    kinetra::Vec2 world_offset() const {
        return {float(offset_column_) * Grid::cell_size, float(offset_row_) * Grid::cell_size};
    }
    math::GridEntry absolute_cell(kinetra::Vec2 place) const {
        const auto cell = Grid::cell_of(place);
        return {cell.row + offset_row_, cell.column + offset_column_};
    }
    kinetra::Vec2 place_of(math::GridEntry absolute) const {
        return Grid::center_of({absolute.row - offset_row_, absolute.column - offset_column_});
    }
    int terrain_cell(int row, int column) const {
        return grid_.terrain_cell(seed_, row + offset_row_, column + offset_column_);
    }
    int teleport_cell(int row, int column) const {
        if (row >= resident_cells_[0] && column >= resident_cells_[1] && row <= resident_cells_[2] &&
            column <= resident_cells_[3] && row >= 0 && column >= 0 && row < Grid::rows &&
            column < Grid::columns)
            return grid_.cell(row, column);
        return terrain_cell(row, column);
    }
    void stream_enemies(kinetra::Vec2 center, kinetra::Vec2 normal_half, kinetra::Vec2 active_half,
                        kinetra::Vec2 retained_half, float elapsed = 0);
    void update_objects(float delta);
    const auto &get_objects() const { return crates_.all(); }
    const std::vector<Gift> &gifts() const { return pickups_.all(); }
    const std::vector<math::GridEntry> &taken_gifts() const { return pickups_.taken(); }
    const Pickups &pickups() const { return pickups_; }
    const Crates &crates() const { return crates_; }
    void add_gift(const Gift &gift) { pickups_.add(gift); }
    void take_gifts();
    const Cages &cages() const { return cages_; }
    Ally &ally() { return ally_; }
    const Ally &ally() const { return ally_; }
    void free_ally(const Cage &cage);
    void add_ally_bolt(kinetra::Vec2 position, kinetra::Vec2 velocity);
    void drop_ally_gift(kinetra::Vec2 at, float chance);
    const Hunts &hunts() const { return hunts_; }
    Enemy *hunter();
    const Enemy *hunter() const;

    float get_tick_rate() const;

    void set_player(dotio::Player player);

    dotio::Player &get_player();

    void set_ghost(dotio::Player ghost);

    dotio::Player &get_ghost();

    void add_enemy(kinetra::Vec2 position, kinetra::Vec2 target, const float fear);

    void add_arrow(kinetra::Vec2 position, kinetra::Vec2 velocity);

    void add_bolt(const kinetra::Vec2 position, const kinetra::Vec2 velocity);

    void pass_enemies();
    void update_enemies(const float delta, const bool invulnerable);

    void plan_pursuits() {
        pursuit_.plan(*this);
        hunter_pursuit_.plan(*this);
    }
    const std::optional<PursuitGroup> &pursuit_group() const { return pursuit_.group(); }
    std::optional<ExpectedPursuit> expected_pursuit() const { return pursuit_.expected(); }
    const std::optional<PursuitGroup> &hunter_search() const { return hunter_pursuit_.group(); }
    void override_strength_level(std::optional<StrengthLevel> level) { pursuit_.override_level(level); }

    bool passing() const { return passing_.on(); }
    void set_passing(bool passing);
    std::vector<kinetra::PassingPlanState> passing_plans() const { return passing_.plans(); }
    std::span<const kinetra::PassingEvent> passing_events() const { return passing_.events(); }

    void update_arrows(const float delta, const bool invulnerable);

    void update_bolts(const float delta);

    [[nodiscard]] Tracker<Enemy> &get_enemies();

    [[nodiscard]] Tracker<Arrow> &get_arrows();

    [[nodiscard]] Tracker<Bolt> &get_bolts();

    [[nodiscard]] Tracker<Bolt> &get_ally_bolts();

    dotio::Grid &grid() { return grid_; }
    const dotio::Grid &grid() const { return grid_; }
};
}
