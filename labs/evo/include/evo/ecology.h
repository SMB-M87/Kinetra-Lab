#pragma once

#include <kinetra/simulation/cell_grid.h>
#include <kinetra/simulation/geometry.h>

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <string_view>
#include <utility>
#include <vector>

namespace evo {

enum class Ecology : std::uint8_t { pieces, flow };

std::string_view ecology_name(Ecology ecology);
std::optional<Ecology> ecology_named(std::string_view name);

enum class Level : std::uint8_t { grazers, hunters };
inline constexpr std::size_t level_count = 2;

inline constexpr std::int64_t quanta_per_unit = std::int64_t{1} << 16;

struct FlowSettings {
    int day_seconds{240};
    float mean_temperature{293}, temperature_swing{6};
    float activation{6000}, reference_temperature{293};
    float cell_size{2};
    float plant_capacity{20}, plants_at_start{14};
    float growth_rate{0.14f};
    float respiration_rate{0.004f}, dieback_rate{0.002f};
    float decay_rate{0.02f};
    int soil_at_start{40};
    float soil_half{8};
    int grains_per_unit{4};
    float fruit_rate{0.035f};
    int fruit_per_cell{1};
    int spread_numerator{1}, spread_denominator{16};
    float body_grains{12}, birth_grains{8};
    float catch_share{0.25f};
    float field_growth{2};
    int smoke_loss{2};
    float smoke_dieback{0.03f};
    float bare_cover{2}, erosion_rate{0.02f};
    float open_fruit_budget{19};
    float weathering{0.01f};
};

struct Ledger {
    std::int64_t at_start{}, light{}, imported{}, explored{}, plants{}, fruit{}, litter{}, heat{}, eaten{},
        returned{}, sown{};
    double bodies{}, body_heat{}, body_imported{};
    double body_flowed{};
    std::int64_t soil{}, plant_grains{}, fruit_grains{}, litter_grains{}, body_grains{}, lost_grains{},
        grains_at_start{}, grains_arrived{}, grains_explored{}, weathered{};
    std::int64_t respired{}, died{};
    std::array<double, level_count> intake{}, level_heat{};
    std::array<std::int64_t, level_count> level_returned{};

    std::int64_t energy_error() const {
        return at_start + light + imported + explored + returned + sown -
               (plants + fruit + litter + heat + eaten);
    }
    double body_residual() const;
    std::int64_t grain_error() const {
        return soil + plant_grains + fruit_grains + litter_grains + body_grains + lost_grains -
               (grains_at_start + grains_arrived + grains_explored + weathered);
    }
};

struct Flows {
    double light{}, respired{}, died{};
    double decayed{};
    std::array<double, level_count> intake{}, heat{}, returned{};
    double imported{}, explored{}, sown{};
    std::int64_t weathered{}, lost{};

    std::optional<double> grazer_efficiency() const;
    std::optional<double> hunter_efficiency() const;
};

Flows flows_between(const Ledger &before, const Ledger &after);

struct Star {
    float light{}, temperature{}, rate{1};
};

Star star_at(const FlowSettings &flow, std::uint64_t tick, int ticks_per_second);

struct PlantBlock {
    kinetra::CellGrid<std::int64_t> plants, litter;
    kinetra::CellGrid<std::int32_t> plant_grains, soil, litter_grains, fruit;
    kinetra::CellGrid<std::uint8_t> ground;
    kinetra::CellGrid<std::uint8_t> marks;
    bool awake{true};

    PlantBlock(kinetra::Aabb box, float cell_size);
};

struct PlantsState {
    std::vector<PlantBlock> blocks;
    std::vector<std::pair<int, int>> squares;
    Ledger ledger;
    double fruit_share{1}, chances{};
    std::uint64_t sleeps{}, wakes{};
    std::mt19937 random;
};

struct PlantMark {
    static constexpr std::uint8_t field = 1;
    static constexpr std::uint8_t sown = 2;
    static constexpr std::uint8_t engine = 4;
    static constexpr std::uint8_t smoke = 8;
    static constexpr std::uint8_t water = 16;

    kinetra::Vec2 center;
    float radius{};
    std::uint8_t bits{};
    bool operator==(const PlantMark &) const = default;
};

class Plants {
  public:
    Plants(const FlowSettings &flow, kinetra::Aabb box, int ticks_per_second, float food_energy,
           float food_radius, std::uint32_t seed, const std::function<bool(kinetra::Vec2)> &ground);
    Plants(const FlowSettings &flow, float square_size, int ticks_per_second, float food_energy,
           float food_radius, std::uint32_t seed);

    Plants(const FlowSettings &flow, float square_size, int ticks_per_second, float food_energy,
           float food_radius, std::uint64_t ticks, PlantsState state);
    PlantsState state() const;

    void add_square(kinetra::GridCell square, const std::function<bool(kinetra::Vec2)> &ground,
                    bool at_start);
    std::vector<kinetra::GridCell> rest(const std::vector<std::pair<int, int>> &near);
    void return_fruit(kinetra::Vec2 point);
    std::uint64_t sleeps() const { return sleeps_; }
    std::uint64_t wakes() const { return wakes_; }
    void set_marks(const std::vector<PlantMark> &marks);
    static constexpr double most_wild_growth = 2.5;
    void set_wild_growth(double factor);
    std::int64_t sow_field(kinetra::Vec2 center, float radius, std::int64_t quanta);

    using Fits = std::function<bool(kinetra::Vec2)>;
    const std::vector<kinetra::Vec2> &update(std::uint64_t tick, const Fits &fits);
    std::optional<kinetra::Vec2> bear_anywhere(const Fits &fits);

    void sow(kinetra::GridCell cell, std::int64_t quanta);
    void eat_fruit(kinetra::Vec2 point, std::int32_t kept);
    void drop_dung(kinetra::Vec2 point, std::int32_t grains);
    void import_grains(std::int32_t grains);
    void import_fruit(kinetra::Vec2 point);

    void book_body(float before, float after, double source, bool imported, Level level = Level::grazers);
    void book_death(float energy, std::int32_t grains, kinetra::Vec2 point, Level level = Level::grazers);

    const FlowSettings &flow() const { return flow_; }
    const Star &star() const { return star_; }
    const Ledger &ledger() const { return ledger_; }
    const std::vector<PlantBlock> &blocks() const { return blocks_; }
    std::int64_t capacity() const { return capacity_; }
    std::int64_t fruit_quanta() const { return fruit_quanta_; }
    std::int64_t quanta_per_grain() const { return quanta_per_grain_; }
    std::int32_t fruit_grains() const { return fruit_grains_; }
    bool covers(kinetra::Vec2 point, float margin = 0) const;
    const PlantBlock *square(kinetra::GridCell square) const;

    Ledger audited(std::size_t food, const std::vector<float> &energies,
                   const std::vector<std::int32_t> &grains) const;

  private:
    struct Place {
        std::size_t block{}, index{};
    };
    std::pair<std::int64_t, std::int64_t> seed_block(PlantBlock &block,
                                                     const std::function<bool(kinetra::Vec2)> &ground);
    void update_cell(PlantBlock &block, std::size_t index, const Fits &fits);
    std::optional<kinetra::Vec2> bear_on(PlantBlock &block, std::size_t index, const Fits &fits);
    bool can_bear(const PlantBlock &block, std::size_t index) const;
    Place place_of(kinetra::Vec2 point) const;
    template <class Visit> void each_in(kinetra::Vec2 center, float radius, Visit visit);
    template <class Visit>
    void each_in_block(std::size_t number, kinetra::Vec2 center, float radius, Visit visit);
    void mark_block(std::size_t number);

    FlowSettings flow_;
    int ticks_per_second_{};
    Star star_;
    std::int64_t capacity_{}, fruit_quanta_{}, quanta_per_grain_{};
    std::int32_t fruit_grains_{};
    float food_radius_{};
    float square_size_{};
    std::map<std::pair<int, int>, std::size_t> squares_;
    std::vector<PlantBlock> blocks_;
    double fruit_share_{1}, budget_{}, chances_{};
    std::vector<PlantMark> marks_;
    std::vector<Place> marked_;
    double wild_growth_{1};
    std::int32_t weathering_{};
    std::uint64_t sleeps_{}, wakes_{};
    std::mt19937 random_;
    std::vector<std::int64_t> spread_scratch_;
    std::vector<std::int32_t> grain_scratch_;
    std::vector<kinetra::Vec2> born_;
    Ledger ledger_;
};

}
