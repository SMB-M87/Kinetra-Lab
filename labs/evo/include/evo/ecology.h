#pragma once

#include <kinetra/simulation/cell_grid.h>
#include <kinetra/simulation/geometry.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <string_view>
#include <vector>

namespace evo {

/// Where a world's food comes from (#653, `--ecology`):
/// - `pieces`: food appears from nothing, `food_per_second` pieces at free points or in
///   patches; the rule of every world before.
/// - `flow`: a star lights plants that grow in a layer of cells by light, soil grains and
///   temperature, and bear the pieces as fruit; energy and grains are kept in a ledger.
enum class Ecology : std::uint8_t { pieces, flow };

/// The name of `ecology` as the program's arguments spell it: `pieces` or `flow`.
std::string_view ecology_name(Ecology ecology);
/// The ecology that `name` spells, or nothing for any other word.
std::optional<Ecology> ecology_named(std::string_view name);

/// Energy outside the creatures is counted in whole quanta of 2^-16 units (#653), so that its
/// books balance exactly in integers.
inline constexpr std::int64_t quanta_per_unit = std::int64_t{1} << 16;

/// The rules of the `flow` ecology, in world units, seconds, kelvin, units of energy and whole
/// grains. A rate is per second and per unit (of plants or litter) at the reference
/// temperature; growth, respiration and decay scale with Arrhenius' law
/// `exp(activation (1/reference_temperature - 1/T))`.
struct FlowSettings {
    /// Simulated seconds of one day of the star: light at noon times the larger of zero and the
    /// sine of the day's phase, so the first half of a day, from tick 0, is light and the
    /// second half dark.
    int day_seconds{240};
    /// The temperature follows the light's sine around its mean, an eighth of a day later.
    float mean_temperature{293}, temperature_swing{6};
    /// Arrhenius' E/R, in kelvin, and the temperature at which the rates are as given.
    float activation{6000}, reference_temperature{293};
    /// Edge of a square cell of the plant layer.
    float cell_size{2};
    /// The most plants a cell holds, and what every cell of ground starts with, in units.
    float plant_capacity{20}, plants_at_start{14};
    /// Gross growth at noon of a cell's plants, logistic toward their capacity and limited by
    /// the scarcer of light and soil grains (Liebig): `growth_rate * P (1 - P/K) *
    /// min(light, soil / (soil + soil_half))`.
    float growth_rate{0.14f};
    /// What plants burn into heat, and what of them dies into the litter.
    float respiration_rate{0.004f}, dieback_rate{0.002f};
    /// What of the litter decays into heat, its grains into the soil (rounded up, so it ends).
    float decay_rate{0.02f};
    /// Soil grains every cell of ground starts with, and the soil at which growth is half as
    /// fast as light allows.
    int soil_at_start{40};
    float soil_half{8};
    /// Grains a unit of plants holds; quanta_per_unit must be a whole multiple of it.
    int grains_per_unit{4};
    /// A cell's plants bear a piece of fruit with this chance a second at full capacity (in
    /// proportion below it), while it holds fewer than `fruit_per_cell` pieces.
    float fruit_rate{0.035f};
    int fruit_per_cell{1};
    /// The share of a cell's plants (and their grains) that spreads to its four neighbors once
    /// a second: `spread_numerator / spread_denominator` (kinetra::spread()).
    int spread_numerator{1}, spread_denominator{16};
    /// Grains a body holds at most, and gives a child at its birth (which its parent must hold
    /// to breed, and a founder brings), per unit of its mass, truncated to whole grains.
    float body_grains{12}, birth_grains{8};
    /// The share of a caught grazer's own energy and grains its hunter takes; the rest goes
    /// with the grazer's body into the litter of its cell.
    float catch_share{0.25f};
};

/// The books of energy and grains of a world of `flow` (#653), as the world keeps them: every
/// change to a compartment is booked where it happens, and nothing re-sums the cells in a
/// tick. Energy outside the creatures is in quanta (quanta_per_unit), the creatures' in units;
/// grains are whole.
///
/// Energy: `at_start + light + imported + returned == plants + fruit + litter + heat + eaten`
/// exactly, and `eaten / quanta_per_unit + body_imported == bodies + body_heat + returned /
/// quanta_per_unit` within rounding, where `eaten` is what fruit passed to bodies and
/// `returned` what dead bodies passed to the litter. Grains: `soil + plant_grains +
/// fruit_grains + litter_grains + body_grains == grains_at_start + grains_arrived` exactly.
struct Ledger {
    /// Energy in quanta: the plants' at the start, taken from the light by the plants, arrived
    /// from outside the books (the hand's food), held by plants, fruit and litter, burnt into
    /// heat, passed in fruit to the creatures, and passed by dead creatures to the litter.
    std::int64_t at_start{}, light{}, imported{}, plants{}, fruit{}, litter{}, heat{}, eaten{}, returned{};
    /// Energy in units: held by the living, burnt or lost by them into heat (what a receiver
    /// did not take, metabolism, what of a death was less than a quantum), and arrived with
    /// founders and rescues.
    double bodies{}, body_heat{}, body_imported{};
    /// The sum of the magnitudes of every booking to the bodies, in units: the energy that
    /// flowed through them, against which their rounding is bounded.
    double body_flowed{};
    /// Grains in the soil, the plants, the fruit, the litter and the living, at the start and
    /// arrived since (with founders, rescues and the hand's food).
    std::int64_t soil{}, plant_grains{}, fruit_grains{}, litter_grains{}, body_grains{}, grains_at_start{},
        grains_arrived{};

    /// `at_start + light + imported + returned - (plants + fruit + litter + heat + eaten)`:
    /// zero when balanced.
    std::int64_t energy_error() const {
        return at_start + light + imported + returned - (plants + fruit + litter + heat + eaten);
    }
    /// `eaten / quanta_per_unit + body_imported - (bodies + body_heat + returned /
    /// quanta_per_unit)`, in units.
    double body_residual() const;
    /// `soil + plant_grains + fruit_grains + litter_grains + body_grains - (grains_at_start +
    /// grains_arrived)`.
    std::int64_t grain_error() const {
        return soil + plant_grains + fruit_grains + litter_grains + body_grains -
               (grains_at_start + grains_arrived);
    }
};

/// The star of a world of `flow` at one tick: its light, from 0 at night to 1 at noon, the
/// temperature in kelvin, and the factor its rates are scaled by (Arrhenius).
struct Star {
    float light{}, temperature{}, rate{1};
};

/// The star at tick `tick` of a world of `ticks_per_second` ticks a second: one kinetra::sin
/// for its light and one for its temperature, and one kinetra::exp for its rate.
Star star_at(const FlowSettings &flow, std::uint64_t tick, int ticks_per_second);

/// The plant layer of a world of `flow` (#653): a grid of cells over the world's box that
/// hold plants, their grains, soil grains, litter and the number of pieces of fruit on them,
/// the star of the tick, the plants' own random stream and the ledger. A value type.
///
/// Each cell is updated once a simulated second: tick t updates slice `t % ticks_per_second`
/// of `ticks_per_second` slices (kinetra::CellGrid::slice()), in row-major order, over a
/// second of growth, respiration, dieback, decay, fruit and spread.
class Plants {
  public:
    /// A layer of `flow` over `box` for a world of `ticks_per_second` whose pieces of food
    /// hold `food_energy` and have `food_radius`, with its stream seeded by `seed`; `ground(center)` tells
    /// whether the cell of that center is ground, where plants grow, or rock or wall, where they die. Every
    /// cell of ground starts with `plants_at_start` and `soil_at_start`, booked as the start.
    Plants(const FlowSettings &flow, kinetra::Aabb box, int ticks_per_second, float food_energy,
           float food_radius, std::uint32_t seed, const std::function<bool(kinetra::Vec2)> &ground);

    /// Where a piece of fruit may lie: `fits(point)` is whether a piece at `point` is clear of
    /// rocks and walls.
    using Fits = std::function<bool(kinetra::Vec2)>;
    /// Advances the star to `tick` and updates that tick's slice. A cell that bears draws a
    /// point in it from the plants' stream, up to `bearing_tries` times, until one `fits`;
    /// returns the pieces of fruit born, which the world adds to its food in this order.
    const std::vector<kinetra::Vec2> &update(std::uint64_t tick, const Fits &fits);
    /// Bears a piece of fruit on a random cell of ground that can, at a point that `fits`: the
    /// world's food at the start. A cell where no drawn point fits is passed over for the next
    /// draw of a cell. Returns where, or nothing when no cell could.
    std::optional<kinetra::Vec2> bear_anywhere(const Fits &fits);

    /// Adds `quanta` of plants to `cell` from outside the books, as an import; their grains
    /// come from the soil as the cell grows. Throws std::invalid_argument for a negative
    /// amount and std::out_of_range for a cell outside the layer.
    void sow(kinetra::GridCell cell, std::int64_t quanta);
    /// Books a piece of fruit at `point` eaten by a creature that keeps `kept` of its grains:
    /// its quanta to `eaten`, the kept grains to the bodies and the rest dropped as dung into
    /// the soil of its cell. Throws std::invalid_argument unless `kept` is between zero and
    /// fruit_grains().
    void eat_fruit(kinetra::Vec2 point, std::int32_t kept);
    /// Books `grains` a living creature drops as dung at `point` into the soil of its cell.
    /// Throws std::invalid_argument for a negative amount.
    void drop_dung(kinetra::Vec2 point, std::int32_t grains);
    /// Books `grains` a creature brings from outside the books (a founder, a rescue) as arrived.
    /// Throws std::invalid_argument for a negative amount.
    void import_grains(std::int32_t grains);
    /// Books a piece of food from outside the books (the hand, the rift's cache) at `point`
    /// as fruit: its energy and grains imported.
    void import_fruit(kinetra::Vec2 point);

    /// Books a change of a living creature's energy from `before` to `after`, both as the
    /// float it holds: what it took or gave, with `source` the units it came from (positive)
    /// or went to (negative) other than heat: what of `source` it did not take goes to heat.
    /// `imported` books the source as an import; otherwise it comes from fruit already booked
    /// as eaten, or from (or goes to) another body, whose own booking has the opposite source.
    void book_body(float before, float after, double source, bool imported);
    /// Books a creature of `energy` and `grains` that dies at `point`: its energy goes to the
    /// litter of its cell in whole quanta, what is less than a quantum (or below zero, for a
    /// starved body) to heat, and its grains to the litter as well.
    void book_death(float energy, std::int32_t grains, kinetra::Vec2 point);

    const FlowSettings &flow() const { return flow_; }
    const Star &star() const { return star_; }
    const Ledger &ledger() const { return ledger_; }
    /// The plants of each cell in quanta, their grains, the soil grains, the litter in quanta
    /// and its grains, and the pieces of fruit on it.
    const kinetra::CellGrid<std::int64_t> &plants() const { return plants_; }
    const kinetra::CellGrid<std::int32_t> &plant_grains() const { return plant_grains_; }
    const kinetra::CellGrid<std::int32_t> &soil() const { return soil_; }
    const kinetra::CellGrid<std::int64_t> &litter() const { return litter_; }
    const kinetra::CellGrid<std::int32_t> &litter_grains() const { return litter_grains_; }
    const kinetra::CellGrid<std::int32_t> &fruit() const { return fruit_; }
    /// Whether each cell is ground (1) or rock and wall (0).
    const kinetra::CellGrid<std::uint8_t> &ground() const { return ground_; }
    /// A cell's capacity, a piece of fruit and the plants a grain makes, in quanta.
    std::int64_t capacity() const { return capacity_; }
    std::int64_t fruit_quanta() const { return fruit_quanta_; }
    std::int64_t quanta_per_grain() const { return quanta_per_grain_; }
    /// The grains of a piece of fruit.
    std::int32_t fruit_grains() const { return fruit_grains_; }

    /// Writes into `ledger` every compartment re-summed from the cells, `food` (the world's
    /// pieces, as fruit), and `energies` and `grains` (the living's), keeping the flows (light,
    /// imported, returned, heat, eaten, start and arrived) of the books: the conservation test's
    /// check of them.
    Ledger audited(std::size_t food, const std::vector<float> &energies,
                   const std::vector<std::int32_t> &grains) const;

  private:
    /// One second of one cell: growth, respiration, dieback, grains, decay and fruit.
    void update_cell(std::size_t index, const Fits &fits);
    /// Bears a piece of fruit on cell `index` at a point that fits, if one is drawn; where.
    std::optional<kinetra::Vec2> bear_on(std::size_t index, const Fits &fits);
    /// Whether cell `index` can bear a piece now: ground, room for one, plants and grains.
    bool can_bear(std::size_t index) const;
    /// The cell of `point`, or of the nearest point of the layer's box.
    std::size_t index_of(kinetra::Vec2 point) const;

    FlowSettings flow_;
    int ticks_per_second_{};
    Star star_;
    std::int64_t capacity_{}, fruit_quanta_{}, quanta_per_grain_{};
    std::int32_t fruit_grains_{};
    float food_radius_{};
    kinetra::CellGrid<std::int64_t> plants_, litter_;
    kinetra::CellGrid<std::int32_t> plant_grains_, soil_, litter_grains_, fruit_;
    kinetra::CellGrid<std::uint8_t> ground_;
    std::mt19937 random_;
    std::vector<std::int64_t> spread_scratch_;
    std::vector<std::int32_t> grain_scratch_;
    std::vector<kinetra::Vec2> born_;
    Ledger ledger_;
};

} // namespace evo
